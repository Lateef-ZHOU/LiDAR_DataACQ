#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QDateTime>
#include <QDir>
#include <QObject>
#include <QString>
#include <QVector>

#include "Algorithm/Geometry/GimbalModel.h"                // WorldModel（采集上下文的朝向）
#include "Device/DAQ/AcqSaver.h"          // sessionDir（落盘目录由本层算好写入采集上下文）
#include "Device/DAQ/DAQDevice.h"             // DAQDeviceBase（族级设备口）
#include "Device/Base/DeviceCoro.h" // DeviceCoro / LockRequest / HeldLock / RunAwaiter
#include "Device/GMB/GMBCollector.h"          // 云台族收集器（到位斗：读 measured() 实测位形）
#include "Device/GMB/GMBDevice.h"             // GMBDeviceBase
#include "Algorithm/Wind/WindProfile.h" // kBeams：四轴走法的束数 = 反演环长（唯一事实源）
#include "Task/RunPlan.h"               // RunPlan
#include "Task/TaskShape.h"             // 启动时选择对应协程

// ============================================================
// AcqTask — **一个采集任务**：一台云台 + 多张采集卡 + 一个协程槽。
//
// **为什么是"任务对象"而不是"管理器"**：软件要支持多个任务同时跑（例：铭辰配国实、视强配两台国耀）。
// 一个任务一个对象，任务页只是它的界面；日后"＋ 新任务"就是多造几个，本类一个字不改。任务之间的
// 互斥全交设备锁。
//
// **设备不在构造时绑定，每次开始时交进来**（用户定）：任务页右栏选的云台与采集卡是运行参数，与
// 方位角、累积时间同属一次开始的快照——开始时生成斗集合，参数就定了，运行中改右栏不影响本次。
// 只认设备族，不认型号。
//
// **一种编排对应一个协程函数**：start 只选择一次，此后由各自的顺序控制流表达移动、采集与同步。
//   · runFixed —— 0 到位一次，此后原地连续采集；不触发风廓线计算，整个任务使用同一会话；
//   · runCycle —— 循环 0,1,2,3，末束带同步位，采齐后更新会话时刻；
//   · runSnake —— 先采 0，再循环 1,2,3,2,1,0；两个转向端点带同步位，采齐后更新会话时刻。
// 到位与驻留归云台 Collector，不额外睡眠。全部卡同时开采、全部成功才推进下一束；
// 各卡完成即自行提交 worker，已完成帧不随整批失败丢弃。协程不等待 worker 计算完成。
// 公共操作只构造等待器或同步执行；所有 co_await 留在所选顶层协程内，共用本帧的锁与取消铃。
//
// **拿锁一次锁全体**：`LockRequest{任务名, {云台, 卡…}}` 交给协程的**准备模块**（promise 的构造函数），
// 占用者名字就是任务名（合集栏据此显示谁在用）；放锁由**后处理模块**（promise 的析构 / final_suspend）做，
// 协程体里既无序幕也无收尾。
// 拿锁后每张卡 prepare 一次（国耀卡在此下发累积时间），任一张失败整任务放弃。
//
// **停止只有一种：立即停止**（用户定：不设"本轮采完后停止"——价值不高、状态维护成本高、易出 bug）。
// 协程槽 reset → ~DeviceCoro 经令牌唤醒当前挂起的等待器 → 等待器析构撤单 → co_return → 放锁。
// **进度推、结束不推**：协程体每走到一个节点就 `step()` 一次，界面据 `progressed` 画当前束与阶段
// （详见该信号上方）。**结束不推**，理由是结构性的：协程无论怎么收尾都会放锁（后处理模块），而
// 放锁是事件（DeviceBase::statusChanged），工作台收到就重扫一遍，那时 `running()` 已为假，进度自会
// 归零——收尾落在**必经点**上，而不是在协程体的十来个 co_return 各补一发。**没拿到锁就失败**的
// 那条路：压根没推过进度，且 `start` 返回后任务页当场就刷一次，原因同时在日志里。
//
// **落盘**：saveRoot 空 = 不落盘。会话目录名 = 该组开始时刻 + **该卡的 objectName**（官邸自设的 ASCII 标识，
// 如 LidarQ450）——同一任务两台同型号卡不撞名。
//
// **安装标定不由本类写**：标定在设备页"安装标定"里设，本类只读（经 gimbalOf / worldOf）。
//
// **寿命**：协程持设备引用，本对象必须先于设备析构（工作台成员序：装配根在前、任务页在后）。
// ============================================================
class AcqTask final : public QObject
{
    Q_OBJECT

public:
    using Cards = std::vector<std::reference_wrapper<DAQDeviceBase>>;

    // 内循环走到哪一步了（界面画进度用）——枚举顺序就是一束的走法。
    enum class Phase
    {
        Idle,      // 没在跑；或刚开始、还没进内循环（拿锁与逐卡 prepare 那一小段）
        Moving,    // 云台前往（含进圈后的驻留，斗里判）
        Acquiring, // 全部卡同采 → 交付
    };
    Q_ENUM(Phase)

    // name = 任务名（拿锁时作占用者名字）；QML 直接监听本对象的日志信号，任务页设置也发这个信号。
    explicit AcqTask(QString name, QObject *parent = nullptr)
        : QObject(parent), name_(std::move(name))
    {
    }

    // 协程在跑吗（任务页点开始 / 停止时刷新用；协程自行结束不推送，见类注）。
    // 入口装槽期间也算在跑（starting_，见 launch）：体内第一发进度就发生在那一拍。
    [[nodiscard]] bool running() const { return starting_ || (coro_ && !coro_->done()); }
    // 任务的开始时刻 = 第一组的会话时刻（协程里取的；任务页显示它，不自己取）。没跑过 = 无效时刻。
    [[nodiscard]] QDateTime startedAt() const { return startedAt_; }

    // 上一次开始有没有真拿到锁（**准备模块**在协程体第一条语句之前就试完了，故 start 当场答得出）。
    [[nodiscard]] bool locked() const { return coro_ && coro_->locked(); }

    // 形状 → 束数：定轴 1；四轴 = WindProfile::kBeams，与 worker 的反演环长一致。
    // 循环与蛇形的首个同步位都落在第 N 次写入，确保 N 格环已被本轮写满。
    [[nodiscard]] static int beamsOf(const TaskShape shape) noexcept
    {
        return shape == TaskShape::Fixed ? 1 : WindProfile::kBeams;
    }

    // ── 入口：先查槽空闲与卡数，再就地建计划（下单即快照），计划无效就不开 ──────────────
    // 方位角要恰好 beamsOf(shape) 个（任务页按形状交）。
    bool start(GMBDeviceBase &gmb, Cards cards, const TaskShape shape, const QVector<double> &worldAzimuths,
               const double worldElevation, const int settleSec, const int accumSec, std::optional<QDir> saveRoot)
    {
        if (!ready(cards))
            return false;
        if (static_cast<int>(worldAzimuths.size()) != beamsOf(shape))
        {
            Q_EMIT logMessage("目标数与任务形状不符，已拒绝开始");
            return false;
        }
        RunPlan plan(worldAzimuths, worldElevation, gmb, std::chrono::seconds(settleSec)); // 停稳等待就是每只斗的驻留
        if (!planValid(plan.valid()))
            return false;
        // **锁请求先装进局部量再交**：`lockList(gmb, cards)` 要读 cards，而实参求值次序未指定
        // ——与同一调用里的 `std::move(cards)` 撞上就是读一个已被搬空的名单。分两句即定序。
        LockRequest request{name_, lockList(gmb, cards)};
        switch (shape)
        {
        case TaskShape::Fixed:
            return launch([&] {
                return runFixed(std::move(request), gmb, std::move(cards), std::move(plan), accumSec, std::move(saveRoot));
            });
        case TaskShape::Cycle:
            return launch([&] {
                return runCycle(std::move(request), gmb, std::move(cards), std::move(plan), accumSec, std::move(saveRoot));
            });
        case TaskShape::Snake:
            return launch([&] {
                return runSnake(std::move(request), gmb, std::move(cards), std::move(plan), accumSec, std::move(saveRoot));
            });
        }
        return false;
    }

    // 立即停止（唯一的停止方式，见类注）。没在跑就只说一句实话——界面不做门控，按钮照常可按。
    void stop()
    {
        if (!running())
        {
            Q_EMIT logMessage("没有在跑的任务");
            return;
        }
        coro_.reset();
        Q_EMIT logMessage("任务已停止");
    }

Q_SIGNALS:
    void logMessage(const QString &text) const;
    // ── 运行进度 ──────────────────────────
    // beam = 计划下标（定轴恒 0）、phase = 正在做什么、delivered = 本次开始以来交付了几次。
    // **协程体是全栈唯一知道"走到哪了"的地方**，故由它在每个节点推一次；日志那条线本就写在同样的
    // 位置，两者遂并进同一个出口 `step()`——不会一处改了另一处忘。
    //
    // **没有"任务结束"那一发**，这是刻意的：收尾要落在**必经点**上，而协程体里有十来个 co_return，
    // 逐个补一发信号正是"协程函数返回 ≠ 协程结束"那条教训要避开的写法。真正的必经点已经有事件了——
    // 协程无论怎么收尾都会放锁（promise 的后处理模块），而放锁即 `DeviceBase::statusChanged`，
    // 工作台收到就重扫一遍，那时 `running()` 已为假，界面自会把进度归零（含"没拿到锁"那条路：
    // 那一路压根没推过进度，且 start 返回后任务页当场就刷）。
    //
    // **`delivered` 是定轴任务唯一会动的那个量**：它的 beam 恒 0、phase 恒在采集上打转，
    // 没有这个计数，界面看上去就是死的。
    void progressed(int beam, AcqTask::Phase phase, int delivered);

private:
    using DaqOrders = RunAwaiter<DAQDeviceBase>::Orders;
    using GmbOrders = RunAwaiter<GMBDeviceBase>::Orders;

    // ── 前置检查 ────────────────────────────────────────────────────────────
    [[nodiscard]] bool ready(const Cards &cards)
    {
        if (running())
        {
            Q_EMIT logMessage("任务正在进行中");
            return false;
        }
        if (cards.empty())
        {
            Q_EMIT logMessage("至少选一张采集卡");
            return false;
        }
        delivered_ = 0; // 每次开始都重新计数。
        return true;
    }

    // 报一次进度：推 (束, 阶段, 已交付)，msg 非空时顺带写一条日志。
    // **进度与日志同出一口**：它们说的本就是同一件事，分两处写迟早要分家。
    void step(const int beam, const Phase phase, const QString &msg = {})
    {
        if (!msg.isEmpty())
            Q_EMIT logMessage(msg);
        Q_EMIT progressed(beam, phase, delivered_);
    }

    [[nodiscard]] bool planValid(const bool valid)
    {
        if (!valid)
            Q_EMIT logMessage("计划无效：有束超出云台行程，已拒绝开始");
        return valid;
    }

    // ── 三条协程共用的非挂起片段 ─────────────────────────────────────────────
    // 拿锁名单：云台 + 全部卡（卡数开始时才知道，故是运行期名单）。
    [[nodiscard]] static std::vector<std::reference_wrapper<DeviceBase>> lockList(GMBDeviceBase &gmb,
                                                                                   const Cards &cards)
    {
        std::vector<std::reference_wrapper<DeviceBase>> devs{gmb.device()};
        devs.reserve(cards.size() + 1);
        for (DAQDeviceBase &card : cards)
            devs.emplace_back(card.device());
        return devs;
    }

    // 拿锁后逐卡准备（国耀卡在此下发累积时间）；任一张失败即整任务放弃。
    [[nodiscard]] bool prepareAll(const Cards &cards, const int accumSec, const std::shared_ptr<const DeviceLock> &lock)
    {
        if (!lock)
        {
            Q_EMIT logMessage("云台 / 采集卡 已被占用或未连接");
            return false;
        }
        for (DAQDeviceBase &card : cards)
            if (!card.prepare(accumSec, lock))
            {
                Q_EMIT logMessage(QString("采集卡 %1 准备失败（参数未下发 / 设备未连接）").arg(card.device().displayName()));
                return false;
            }
        return true;
    }

    // 全部卡同时下单的名单（交 RunAwaiter，全部到齐才恢复）。
    // 云台已到位后、所有卡启动前确定上下文；完成帧不依赖协程再回送。
    [[nodiscard]] static DaqOrders acquireAll(const Cards &cards, const int accumSec,
        const GmbOrders &moved, const GMBDeviceBase &gmb, const std::optional<QDir> &saveRoot,
        const QDateTime &sessionTime, const bool sync)
    {
        const auto measured = moved[0].collector->measured();
        const auto world = measured ? std::optional{gmb.worldOf(*measured)} : std::nullopt;
        DaqOrders orders;
        orders.reserve(cards.size());
        for (DAQDeviceBase &card : cards)
            orders.push_back({card, card.acquire(accumSec, {world, saveRoot,
                AcqSaver::sessionDir(sessionTime, card.device().objectName()), sync})});
        return orders;
    }

    [[nodiscard]] static QString saveHint(const std::optional<QDir> &saveRoot)
    {
        return saveRoot ? QStringLiteral("（落盘）") : QStringLiteral("（不落盘）");
    }

    // 只构造本次移动的等待器；挂起和失败后的退出由调用它的协程直接表达。
    [[nodiscard]] RunAwaiter<GMBDeviceBase> moveTo(const std::shared_ptr<DeviceLock> &lock,
        GMBDeviceBase &gmb, const RunPlan &plan, const int beam)
    {
        const auto &collector = plan[beam];
        const auto target = collector->target();
        step(beam, Phase::Moving,
             QString("云台 前往 (水平 %1°, 俯仰 %2°)...").arg(target.pan(), 0, 'f', 2).arg(target.tilt(), 0, 'f', 2));
        return RunAwaiter<GMBDeviceBase>{lock, gmb, collector};
    }

    // sync 随本束上下文预先交给各卡；完成时由 onConsume 触发 worker，不由协程回送数据。
    [[nodiscard]] RunAwaiter<DAQDeviceBase> acquireAt(const std::shared_ptr<DeviceLock> &lock,
        GMBDeviceBase &gmb, const Cards &cards, const GmbOrders &moved, const int beam, const int accumSec,
        const std::optional<QDir> &saveRoot, const QDateTime &sessionTime, const bool sync)
    {
        step(beam, Phase::Acquiring,
             QString("%1 张卡同时采集%2...").arg(static_cast<int>(cards.size())).arg(saveHint(saveRoot)));
        return RunAwaiter<DAQDeviceBase>{lock, acquireAll(cards, accumSec, moved, gmb, saveRoot, sessionTime, sync)};
    }

    // 定点：只前往一次；此后采集循环不再下发云台移动，也不切换会话。
    DeviceCoro runFixed(LockRequest, GMBDeviceBase &gmb, Cards cards, RunPlan plan, int accumSec,
                       std::optional<QDir> saveRoot)
    {
        const auto lock = co_await HeldLock{};
        if (!prepareAll(cards, accumSec, lock))
            co_return;
        const QDateTime sessionTime = startedAt_ = QDateTime::currentDateTime();
        const auto moved = co_await moveTo(lock, gmb, plan, 0);
        if (moved.empty())
        {
            Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
            co_return;
        }
        for (;;)
        {
            const auto framed = co_await acquireAt(lock, gmb, cards, moved, 0, accumSec, saveRoot, sessionTime, false);
            if (framed.empty())
            {
                Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                co_return;
            }
            ++delivered_;
        }
    }

    // 循环：0→1→2→3；末束触发风廓线计算，整轮采齐后给下一轮换会话时刻。
    DeviceCoro runCycle(LockRequest, GMBDeviceBase &gmb, Cards cards, RunPlan plan, int accumSec,
                       std::optional<QDir> saveRoot)
    {
        const auto lock = co_await HeldLock{};
        if (!prepareAll(cards, accumSec, lock))
            co_return;
        QDateTime sessionTime = startedAt_ = QDateTime::currentDateTime();
        constexpr int last = WindProfile::kBeams - 1;
        for (;;)
        {
            for (int beam = 0; beam <= last; ++beam)
            {
                const auto moved = co_await moveTo(lock, gmb, plan, beam);
                if (moved.empty())
                {
                    Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                const auto framed = co_await acquireAt(lock, gmb, cards, moved, beam, accumSec, saveRoot, sessionTime, beam == last);
                if (framed.empty())
                {
                    Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                ++delivered_;
            }
            sessionTime = QDateTime::currentDateTime();
        }
    }

    // 蛇形：首个 0 在循环外；正向 1→2→3 与反向 2→1→0 各自以同步束收尾。
    // 首次同步前写满 kBeams 束，之后每段写 kBeams−1 束，环中保留的另一端点补成四个互异方位。
    DeviceCoro runSnake(LockRequest, GMBDeviceBase &gmb, Cards cards, RunPlan plan, int accumSec,
                       std::optional<QDir> saveRoot)
    {
        const auto lock = co_await HeldLock{};
        if (!prepareAll(cards, accumSec, lock))
            co_return;
        QDateTime sessionTime = startedAt_ = QDateTime::currentDateTime();
        {
            const auto moved = co_await moveTo(lock, gmb, plan, 0);
            if (moved.empty())
            {
                Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                co_return;
            }
            const auto framed = co_await acquireAt(lock, gmb, cards, moved, 0, accumSec, saveRoot, sessionTime, false);
            if (framed.empty())
            {
                Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                co_return;
            }
            ++delivered_;
        }
        constexpr int last = WindProfile::kBeams - 1;
        for (;;)
        {
            for (int beam = 1; beam <= last; ++beam)
            {
                const auto moved = co_await moveTo(lock, gmb, plan, beam);
                if (moved.empty())
                {
                    Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                const auto framed = co_await acquireAt(lock, gmb, cards, moved, beam, accumSec, saveRoot, sessionTime, beam == last);
                if (framed.empty())
                {
                    Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                ++delivered_;
            }
            sessionTime = QDateTime::currentDateTime();

            for (int beam = last - 1; beam >= 0; --beam)
            {
                const auto moved = co_await moveTo(lock, gmb, plan, beam);
                if (moved.empty())
                {
                    Q_EMIT logMessage("云台 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                const auto framed = co_await acquireAt(lock, gmb, cards, moved, beam, accumSec, saveRoot, sessionTime, beam == 0);
                if (framed.empty())
                {
                    Q_EMIT logMessage("采集卡 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                ++delivered_;
            }
            sessionTime = QDateTime::currentDateTime();
        }
    }

    // 三条协程共用的落槽。**协程是急启动的**：体内第一发进度（step）在本函数返回、槽装上之前就发出去了，
    // 那一拍 running() 若只看槽读到的是空；故装槽期间先把 starting_ 立着，running() 把它算进去。
    // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
    template <typename MakeCoro>
    bool launch(MakeCoro &&make)
    {
        starting_ = true;
        coro_.reset(new DeviceCoro(make()));
        starting_ = false;
        return locked(); // 准备模块当场试完锁，此处即知成败
    }

    const QString name_; // 任务名：拿锁时作占用者名字
    int delivered_ = 0; // 本次开始以来成功采齐的组数（ready() 清零、整组成功后加一）[仅主]
    bool starting_ = false; // 入口正在装槽（见 launch）[仅主]
    QDateTime startedAt_;   // 第一组的会话时刻（所选协程启动时写）[仅主]
    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的协程 cancel 到 co_return，此时本对象其余成员与设备都还活着。
    std::unique_ptr<DeviceCoro> coro_;
};
