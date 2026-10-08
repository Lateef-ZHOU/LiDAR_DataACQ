#pragma once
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

#include "Algorithm/Geometry/GimbalModel.h"                // WorldModel（consume 的朝向那一半）
#include "Device/DAQ/AcqSaver.h"          // sessionDir（落盘目录由本层算好交 consume）
#include "Device/DAQ/DAQDevice.h"             // DAQDeviceBase（族级设备口）
#include "Device/Base/DeviceCoro.h" // DeviceCoro / LockRequest / HeldLock / RunAwaiter / SleepAwaiter
#include "Device/GMB/GMBCollector.h"          // 云台族收集器（到位斗：读 measured() 实测位形）
#include "Device/GMB/GMBDevice.h"             // GMBDeviceBase
#include "Algorithm/Wind/WindProfile.h" // kBeams：四轴走法的束数 = 反演环长（唯一事实源）
#include "Task/RunPlan.h"               // RunPlan
#include "Task/TaskShape.h"             // 走法按它分支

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
// **一条协程，三种走法**（TaskShape）：走法只回答两个问题——下一束是哪一束（nextBeam）、这一束采完发不发
// 同步位（syncAt）；协程体一份：云台**只在束变了才前往** → 等停稳 → **全部采集卡同时开采、全部到齐**
// （RunAwaiter 名单形，一张没成整批没成）→ 逐卡 consume。
//   · 定轴    —— 束永远是 0：到位一次，此后原地连续采集。永不发同步位（一个方位解不出风廓线），整条 run 一个会话；
//   · 循环四轴 —— 0,1,2,3 循环，同步位打在末束。轮末跨零绕回近一圈；
//   · 蛇形四轴 —— 0,1,2,3,2,1,0,… 往复，同步位打在两个端点（首束除外）。**由来**：没有滑环的云台跨不过 360°
//     （族口 hasSlipRing），输入排成水平角单调时轮末要逆向绕回近一圈（用户反映效率太低），蛇形走到端点就掉头。
// 不抽子协程：取消铃登记在当前挂起那一帧的令牌上，子协程帧的令牌不是外层拿锁的那一枚——一帧一令牌；
// 一条协程靠走法参数区分三种形状，仍是一帧。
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
// 那条路：压根没推过进度，且 `startXxx` 返回后任务页当场就刷一次，原因同时在日志里。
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
        Moving,    // 云台前往
        Settling,  // 等云台停稳（**不叫「沉降」**：那是土力学的词，这里只是给云台一点缓冲把自己停住）
        Acquiring, // 全部卡同采 → 交付
    };
    Q_ENUM(Phase)

    // name = 任务名（拿锁时作占用者名字）；showMsg = 任务日志出口（任务页给）。
    AcqTask(QString name, std::function<void(const QString &)> showMsg, QObject *parent = nullptr)
        : QObject(parent), name_(std::move(name)), showMsg_(std::move(showMsg))
    {
    }

    // 协程在跑吗（任务页点开始 / 停止时刷新用；协程自行结束不推送，见类注）。
    // 入口装槽期间也算在跑（starting_，见 launch）：体内第一发进度就发生在那一拍。
    [[nodiscard]] bool running() const { return starting_ || (coro_ && !coro_->done()); }
    // 任务的开始时刻 = 第一组的会话时刻（协程里取的；任务页显示它，不自己取）。没跑过 = 无效时刻。
    [[nodiscard]] QDateTime startedAt() const { return startedAt_; }

    // 上一次开始有没有真拿到锁（**准备模块**在协程体第一条语句之前就试完了，故 startXxx 当场答得出）。
    [[nodiscard]] bool locked() const { return coro_ && coro_->locked(); }

    // 形状 → 束数：定轴 1；四轴 = WindProfile::kBeams。**同一个数**：反演环长、worker 的环、协程的同步位间隔
    // 都建立在"计划束数 == 环长"上——首个同步位落在第 N 次写入，N 格环遂必被本轮写满。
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
            showMsg_("目标数与任务形状不符，已拒绝开始");
            return false;
        }
        RunPlan plan(worldAzimuths, worldElevation, gmb);
        if (!planValid(plan.valid()))
            return false;
        // **锁请求先装进局部量再交**：`lockList(gmb, cards)` 要读 cards，而实参求值次序未指定
        // ——与同一调用里的 `std::move(cards)` 撞上就是读一个已被搬空的名单。分两句即定序。
        LockRequest request{name_, lockList(gmb, cards)};
        return launch([&] {
            return run(std::move(request), gmb, std::move(cards), std::move(plan), shape, settleSec, accumSec,
                       std::move(saveRoot));
        });
    }

    // 立即停止（唯一的停止方式，见类注）。没在跑就只说一句实话——界面不做门控，按钮照常可按。
    void stop()
    {
        if (!running())
        {
            showMsg_("没有在跑的任务");
            return;
        }
        coro_.reset();
        showMsg_("任务已停止");
    }

Q_SIGNALS:
    // ── 运行进度 ──────────────────────────
    // beam = 计划下标（定轴恒 0）、phase = 正在做什么、delivered = 本次开始以来交付了几次。
    // **协程体是全栈唯一知道"走到哪了"的地方**，故由它在每个节点推一次；日志那条线本就写在同样的
    // 位置，两者遂并进同一个出口 `step()`——不会一处改了另一处忘。
    //
    // **没有"任务结束"那一发**，这是刻意的：收尾要落在**必经点**上，而协程体里有十来个 co_return，
    // 逐个补一发信号正是"协程函数返回 ≠ 协程结束"那条教训要避开的写法。真正的必经点已经有事件了——
    // 协程无论怎么收尾都会放锁（promise 的后处理模块），而放锁即 `DeviceBase::statusChanged`，
    // 工作台收到就重扫一遍，那时 `running()` 已为假，界面自会把进度归零（含"没拿到锁"那条路：
    // 那一路压根没推过进度，且 startXxx 返回后任务页当场就刷）。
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
            showMsg_("任务正在进行中");
            return false;
        }
        if (cards.empty())
        {
            showMsg_("至少选一张采集卡");
            return false;
        }
        delivered_ = 0; // 计数随每次开始清零——本口是三个入口的必经处
        return true;
    }

    // 报一次进度：推 (束, 阶段, 已交付)，msg 非空时顺带写一条日志。
    // **进度与日志同出一口**：它们说的本就是同一件事，分两处写迟早要分家。
    void step(const int beam, const Phase phase, const QString &msg = {})
    {
        if (!msg.isEmpty())
            showMsg_(msg);
        Q_EMIT progressed(beam, phase, delivered_);
    }

    [[nodiscard]] bool planValid(const bool valid)
    {
        if (!valid)
            showMsg_("计划无效：目标角越界、解不出云台位形，或位形超出云台行程，已拒绝开始");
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
        for (DAQDeviceBase &card : cards)
            if (!card.prepare(accumSec, lock))
            {
                showMsg_(QString("采集卡 %1 准备失败（参数未下发 / 设备未连接）").arg(card.device().displayName()));
                return false;
            }
        return true;
    }

    // 全部卡同时下单的名单（交 RunAwaiter，全部到齐才恢复）。
    [[nodiscard]] static DaqOrders acquireAll(const Cards &cards, const int accumSec)
    {
        DaqOrders orders;
        orders.reserve(cards.size());
        for (DAQDeviceBase &card : cards)
            orders.push_back({card, card.acquire(accumSec)});
        return orders;
    }

    // 逐卡交付：先从到位斗读出实测位形，再经族基 worldOf 换成世界朝向（算一次，全卡共用——同一束同一个朝向）。
    // 两步分开写：收集器是收集器、位形是位形（用户定）。等待器交回的名单非空时斗必有值，判空只判位形。
    // 设备与它的成品在名单里成对，不靠下标对号。验锁在 consume 内。
    static void deliver(const std::shared_ptr<const DeviceLock> &lock, const DaqOrders &framed,
                        const GmbOrders &moved, const GMBDeviceBase &gmb,
                        const std::optional<QDir> &saveRoot, const QDateTime &sessionTime, const bool sync)
    {
        const auto measured = moved[0].collector->measured();                               // 斗 → 实测位形
        const auto world = measured ? gmb.worldOf(*measured) : std::optional<WorldModel>{}; // 位形 → 世界朝向
        for (const auto &o : framed)
            o.dev.consume(lock, o.collector, world, saveRoot,
                          AcqSaver::sessionDir(sessionTime, o.dev.device().objectName()), sync);
    }

    [[nodiscard]] static QString saveHint(const std::optional<QDir> &saveRoot)
    {
        return saveRoot ? QStringLiteral("（落盘）") : QStringLiteral("（不落盘）");
    }

    // ── 走法：三种形状只在这两口上不同 ────────────────────────────────────
    // 下一束是哪一束。定轴永远 0；循环 0,1,2,3 轮转；蛇形往复（stride 在端点掉头：末束 → 往下，0 → 往上）。
    [[nodiscard]] static int nextBeam(const TaskShape shape, const int i, int &stride) noexcept
    {
        constexpr int last = WindProfile::kBeams - 1;
        switch (shape)
        {
        case TaskShape::Fixed:
            return 0;
        case TaskShape::Cycle:
            return (i + 1) % WindProfile::kBeams;
        case TaskShape::Snake:
            if (i == last)
                stride = -1;
            else if (i == 0)
                stride = 1;
            return i + stride;
        }
        return 0;
    }
    // 这一束采完发不发同步位（告诉卡"一组够了，反演一次"）。定轴永不（一个方位解不出风廓线）；循环打在末束；
    // 蛇形打在两个端点、首束除外——环那时还没写满 kBeams 格，发了就是拿半组去反演。
    // 蛇形**两次同步之间恰好 kBeams−1 束**，而 worker 的环有 kBeams 格，活下来的那一格正好是另一个端点
    // ⇒ 每次同步时环里恒是 kBeams 个互异方位（不变量详注见 HfnlWorker::operator() 上方）。
    [[nodiscard]] static bool syncAt(const TaskShape shape, const int i, const bool first) noexcept
    {
        constexpr int last = WindProfile::kBeams - 1;
        switch (shape)
        {
        case TaskShape::Fixed:
            return false;
        case TaskShape::Cycle:
            return i == last;
        case TaskShape::Snake:
            return !first && (i == 0 || i == last);
        }
        return false;
    }

    // ╔══ 一条协程：取令牌 → 逐卡准备 → 循环 [束变了才前往 → 等停稳] → 全卡同采 → 交付 ═══════════╗
    // 定轴的束从不变，故云台只前往一次、那只到位斗一直复用（朝向恒定）；四轴束束都变。
    // 会话时刻：开始时取一次，每发一次同步位（一组采齐）再换一个——一组一个会话目录；定轴永不同步，整条 run 一个会话。
    DeviceCoro run(LockRequest, GMBDeviceBase &gmb, Cards cards, RunPlan plan, TaskShape shape, int settleSec,
                   int accumSec, std::optional<QDir> saveRoot)
    {
        // 试锁已由**准备模块**（promise 的构造函数）在本行之前做完；这里只把那枚令牌取过来
        // ——consume / prepare 是直呼，此后要出示它验锁。空令牌 = 没锁上。
        const auto lock = co_await HeldLock{};
        if (!lock)
        {
            showMsg_("云台 / 采集卡 已被占用或未连接");
            co_return;
        }
        if (!prepareAll(cards, accumSec, lock))
            co_return;

        // 会话时刻 = 本任务的时间源头之一（另一处是收集器的盖章；图表与落盘都不自己取时刻，用户定）：
        // 第一组的会话时刻兼作任务的开始时刻（任务页显示它）。
        QDateTime sessionTime = startedAt_ = QDateTime::currentDateTime();
        GmbOrders moved;       // 最近一次前往的到位斗（交付时从它读实测位形）
        int at = -1;           // 云台此刻停在哪一束（-1 = 还没去过）
        int i = 0, stride = 1; // stride 只有蛇形用（端点掉头）；不叫 step——那个名字归报进度的那口
        for (bool first = true;; first = false)
        {
            const bool sync = syncAt(shape, i, first);
            if (i != at)
            {
                // 斗在建表时就下好了（含够不着的校验），此处只取用。报的是云台系目标角——斗自报。
                const auto &c = plan[i];
                const auto g = c->target();
                step(i, Phase::Moving,
                     QString("云台 前往 (水平 %1°, 俯仰 %2°)...").arg(g.pan(), 0, 'f', 2).arg(g.tilt(), 0, 'f', 2));
                moved = co_await RunAwaiter{lock, gmb, c};
                if (moved.empty())
                {
                    showMsg_("云台 失败 / 设备断开 / 任务停止");
                    co_return;
                }
                if (settleSec > 0)
                {
                    step(i, Phase::Settling, QString("等待云台停稳 (%1 秒)...").arg(settleSec));
                    if (!co_await SleepAwaiter(lock, settleSec * 1000)) // falsy = 没睡满 = 被打断
                    {
                        showMsg_("等待停稳被取消");
                        co_return;
                    }
                }
                at = i;
            }
            step(i, Phase::Acquiring,
                 QString("%1 张卡同时采集%2...").arg(static_cast<int>(cards.size())).arg(saveHint(saveRoot)));
            const auto framed = co_await RunAwaiter<DAQDeviceBase>(lock, acquireAll(cards, accumSec));
            if (framed.empty())
            {
                showMsg_("采集卡 失败 / 设备断开 / 任务停止");
                co_return;
            }
            deliver(lock, framed, moved, gmb, saveRoot, sessionTime, sync);
            ++delivered_; // 计数只在交付处加；下一次 step() 顺带把新值推出去
            if (sync)
                sessionTime = QDateTime::currentDateTime(); // 一组一个会话目录
            i = nextBeam(shape, i, stride);
        }
    }

    // 内循环不抽成子协程：取消铃登记在当前挂起那一帧的令牌上，子协程帧的令牌不是外层拿锁的那一枚——一帧一令牌。

    // 三个入口共用的落槽。**协程是急启动的**：体内第一发进度（step）在本函数返回、槽装上之前就发出去了，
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
    const std::function<void(const QString &)> showMsg_;
    int delivered_ = 0; // 本次开始以来交付了几次（ready() 清零、deliver 后加一）[仅主]
    bool starting_ = false; // 入口正在装槽（见 launch）[仅主]
    QDateTime startedAt_;   // 第一组的会话时刻（run 里写）[仅主]
    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的协程 cancel 到 co_return，此时本对象其余成员与设备都还活着。
    std::unique_ptr<DeviceCoro> coro_;
};
