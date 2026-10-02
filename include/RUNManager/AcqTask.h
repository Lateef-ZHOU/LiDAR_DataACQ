#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVector>
#include "Algorithm/SO3.h"                // WorldModel（consume 的朝向那一半）
#include "Device/Acq/AcqSaver.h"          // sessionDir（落盘目录由本层算好交 consume）
#include "Device/DAQCollector.h"          // 采集卡族收集器标签（consume 的成品那一半）
#include "Device/DAQDevice.h"             // DAQDeviceBase（族级设备口）
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / LockRequest / HeldLock / RunAwaiter / SleepAwaiter
#include "Device/GMBCollector.h"          // 云台族收集器（到位斗：读 measured() 实测位形）
#include "Device/GMBDevice.h"             // GMBDeviceBase
#include "RUNManager/RunPlan.h"           // FixedAxisPlan / FourAxisPlan

// ============================================================
// AcqTask — **一个采集任务**：一台云台 + 多张采集卡 + 一个协程槽（2026-09-14 由 RUNManager 拆来）。
//
// **为什么是"任务对象"而不是"管理器"**：软件要支持多个任务同时跑（例：铭辰配国实、视强配两台国耀）。
// 从前的 RUNManager 构造时绑死一台云台一张卡、只有一个协程槽，形状就是"全局唯一的编排器"。如今一个任务
// 一个对象，任务页只是它的界面；日后"＋ 新任务"就是多造几个，本类一个字不改。任务之间的互斥全交设备锁。
//
// **设备不在构造时绑定，每次开始时交进来**：任务页右栏选的云台与采集卡是运行参数，与方位角、累积时间同属
// 一次开始的快照——开始时生成斗集合，参数就定了，运行中改右栏不影响本次（用户 2026-09-14）。
// 只认设备族，不认型号（2026-09-06 起未变）。
//
// **三条协程，三种任务形状**（遍历顺序与同步位不同，内循环同形）：
//   · 定轴  runFixed —— 到位一次，此后原地连续采集。永不发同步位（一个方位解不出风廓线），整条 run 一个会话；
//   · 循环四轴 runCycle —— 0,1,2,3 循环，同步位打在末束。轮末跨零绕回近一圈；
//   · 蛇形四轴 runSnake —— 0,1,2,3,2,1,0,… 往复，同步位打在两个端点（首束除外），省掉轮末那一跳。
// 内循环：云台前往 → 等停稳 → **全部采集卡同时开采、全部到齐**（RunAwaiter 名单形，一张没成整批没成）→ 逐卡 consume。
// 三条各自成篇是自觉的取舍：子协程形当年被否过（一帧一令牌，子 promise 的令牌过不了 lockMatches）。
//
// **拿锁一次锁全体**：`LockRequest{任务名, {云台, 卡…}}` 交给协程的**准备模块**（promise 的构造函数），
// 占用者名字就是任务名（合集栏据此显示谁在用）；放锁由**后处理模块**（promise 的析构 / final_suspend）做，
// 协程体里既无序幕也无收尾。
// 拿锁后每张卡 prepare 一次（国耀卡在此下发累积时间），任一张失败整任务放弃。
//
// **停止只有一种：立即停止**（2026-09-14 用户裁定：删掉"本轮采完后停止"——价值不高、状态维护成本高、易出 bug）。
// 协程槽 reset → ~DeviceCoro 经令牌唤醒当前挂起的等待器 → 等待器析构撤单 → co_return → 放锁。
// **进度推、结束不推**（2026-09-21 用户要"任务运行进度显示"）：协程体每走到一个节点就 `step()` 一次，
// 界面据 `progressed` 画当前束与阶段（详见该信号上方）。**结束仍不推**，理由是结构性的：
// 协程无论怎么收尾都会放锁（后处理模块），而放锁如今是事件（DeviceBase::statusChanged），
// 窗口收到就重扫一遍，那时 `running()` 已为假，进度自会归零——收尾落在**必经点**上，
// 而不是在协程体的十来个 co_return 各补一发。**没拿到锁就失败**的那条路也补齐了：
// 那一路压根没推过进度，且 `startXxx` 返回后任务页当场就刷一次，原因同时在日志里。
//
// **落盘**：saveRoot 空 = 不落盘。会话目录名 = 该组开始时刻 + **该卡的 objectName**（装配根起的 ASCII 标识，
// 如 LidarQ450）——同一任务两台同型号卡从此不撞名。
//
// **安装标定不再由本类写**：从前每次开始采集都先 setMounting（旧 UI 的忠实照搬，注里挂着 TODO）；
// 如今标定在设备页"安装标定"里设，本类只读（经 gimbalOf / worldOf）。
//
// **寿命**：协程持设备引用，本对象必须先于设备析构（窗口成员序：装配根在前、任务在后）。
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
    [[nodiscard]] bool running() const { return coro_ && !coro_->done(); }

    // 上一次开始有没有真拿到锁（**准备模块**在协程体第一条语句之前就试完了，故 startXxx 当场答得出）。
    [[nodiscard]] bool locked() const { return coro_ && coro_->locked(); }

    // ── 三个入口：先查槽空闲与卡数，再就地建计划（下单即快照），计划无效就不开 ──────────────
    // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
    bool startFixed(GMBDeviceBase &gmb, Cards cards, const double worldAzimuth, const double worldElevation,
                    const int settleSec, const int accumSec, std::optional<QString> saveRoot)
    {
        if (!ready(cards))
            return false;
        FixedAxisPlan plan(worldAzimuth, worldElevation, gmb);
        if (!planValid(plan.valid()))
            return false;
        // **锁请求先装进局部量再交**：`lockList(gmb, cards)` 要读 cards，而实参求值次序未指定
        // ——与同一调用里的 `std::move(cards)` 撞上就是读一个已被搬空的名单。分两句即定序。
        LockRequest request{name_, lockList(gmb, cards)};
        coro_.reset(new DeviceCoro(runFixed(std::move(request), gmb, std::move(cards), std::move(plan),
                                      settleSec, accumSec, std::move(saveRoot))));
        return locked(); // 准备模块当场试完锁，此处即知成败
    }

    bool startCycle(GMBDeviceBase &gmb, Cards cards, const QVector<double> &worldAzimuths,
                    const double worldElevation, const int settleSec, const int accumSec,
                    std::optional<QString> saveRoot)
    {
        if (!ready(cards))
            return false;
        FourAxisPlan plan(worldAzimuths, worldElevation, gmb);
        if (!planValid(plan.valid()))
            return false;
        // **锁请求先装进局部量再交**：`lockList(gmb, cards)` 要读 cards，而实参求值次序未指定
        // ——与同一调用里的 `std::move(cards)` 撞上就是读一个已被搬空的名单。分两句即定序。
        LockRequest request{name_, lockList(gmb, cards)};
        coro_.reset(new DeviceCoro(runCycle(std::move(request), gmb, std::move(cards), std::move(plan),
                                      settleSec, accumSec, std::move(saveRoot))));
        return locked(); // 准备模块当场试完锁，此处即知成败
    }

    bool startSnake(GMBDeviceBase &gmb, Cards cards, const QVector<double> &worldAzimuths,
                    const double worldElevation, const int settleSec, const int accumSec,
                    std::optional<QString> saveRoot)
    {
        if (!ready(cards))
            return false;
        FourAxisPlan plan(worldAzimuths, worldElevation, gmb);
        if (!planValid(plan.valid()))
            return false;
        // **锁请求先装进局部量再交**：`lockList(gmb, cards)` 要读 cards，而实参求值次序未指定
        // ——与同一调用里的 `std::move(cards)` 撞上就是读一个已被搬空的名单。分两句即定序。
        LockRequest request{name_, lockList(gmb, cards)};
        coro_.reset(new DeviceCoro(runSnake(std::move(request), gmb, std::move(cards), std::move(plan),
                                      settleSec, accumSec, std::move(saveRoot))));
        return locked(); // 准备模块当场试完锁，此处即知成败
    }

    // 立即停止（唯一的停止方式，见类注）。槽空时 reset 是空动作。
    void stop()
    {
        coro_.reset();
        showMsg_("任务已停止");
    }

Q_SIGNALS:
    // ── 运行进度（2026-09-21 用户：任务运行进度显示）──────────────────────────
    // beam = 计划下标（定轴恒 0）、phase = 正在做什么、delivered = 本次开始以来交付了几次。
    // **协程体是全栈唯一知道"走到哪了"的地方**，故由它在每个节点推一次；日志那条线本就写在同样的
    // 位置，两者遂并进同一个出口 `step()`——不会一处改了另一处忘。
    //
    // **没有"任务结束"那一发**，这是刻意的：收尾要落在**必经点**上，而协程体里有十来个 co_return，
    // 逐个补 emit 正是"协程函数返回 ≠ 协程结束"那条教训要避开的写法。真正的必经点已经有事件了——
    // 协程无论怎么收尾都会放锁（promise 的后处理模块），而放锁即 `DeviceBase::statusChanged`，
    // 窗口收到就重扫一遍，那时 `running()` 已为假，界面自会把进度归零（含"没拿到锁"那条路：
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
                showMsg_(QString("采集卡 %1 准备失败（参数未下发 / 设备未连接）").arg(card.device().objectName()));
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
    // 两步分开写：收集器是收集器、位形是位形（2026-09-15 用户）。等待器交回的名单非空时斗必有值，判空只判位形。
    // 设备与它的成品在名单里成对，不靠下标对号。验锁在 consume 内。
    static void deliver(const std::shared_ptr<const DeviceLock> &lock, const DaqOrders &framed,
                        const GmbOrders &moved, const GMBDeviceBase &gmb,
                        const std::optional<QString> &saveRoot, const QDateTime &sessionTime, const bool sync)
    {
        const auto measured = moved[0].collector->measured();                               // 斗 → 实测位形
        const auto pose = measured ? gmb.worldOf(*measured) : std::optional<WorldModel>{}; // 位形 → 世界朝向
        for (const auto &o : framed)
            o.dev.consume(lock, o.collector, pose, saveRoot,
                          AcqSaver::sessionDir(sessionTime, o.dev.device().objectName()), sync);
    }

    [[nodiscard]] static QString saveHint(const std::optional<QString> &saveRoot)
    {
        return saveRoot ? QStringLiteral("（落盘）") : QStringLiteral("（不落盘）");
    }

    // ╔══ 定轴：到位一次，原地死循环采集 ════════════════════════════════════╗
    // 云台不再动，故那只到位斗**一直复用**——朝向恒定。永不发同步位，整条 run 共用一个会话时刻。
    DeviceCoro runFixed(LockRequest, GMBDeviceBase &gmb, Cards cards, FixedAxisPlan plan, int settleSec, int accumSec,
                        std::optional<QString> saveRoot)
    {
        // 试锁已由**准备模块**（promise 的构造函数）在本行之前做完；这里只把那枚令牌取过来
        // ——consume / prepare 是直呼，此后要出示它验锁。空令牌 = 没锁上。
        const auto lock = co_await HeldLock{};
        if (!lock)
        {
            showMsg_("云台 / 采集卡 已被占用或未连接");
            co_return false;
        }
        if (!prepareAll(cards, accumSec, lock))
            co_return false;

        // 斗在建表时就下好了（含够不着的校验），此处只取用。报的是云台系目标角——斗自报。
        const auto &c = plan.target();
        const auto g = c->target();
        step(0, Phase::Moving,
             QString("云台 前往 (水平 %1°, 俯仰 %2°)...").arg(g.pan(), 0, 'f', 2).arg(g.tilt(), 0, 'f', 2));
        const auto moved = co_await RunAwaiter{lock, gmb, c};
        if (moved.empty())
        {
            showMsg_("云台 失败 / 设备断开 / 任务停止");
            co_return false;
        }
        if (settleSec > 0)
        {
            step(0, Phase::Settling, QString("等待云台停稳 (%1 秒)...").arg(settleSec));
            if (!co_await SleepAwaiter(lock, settleSec * 1000)) // falsy = 没睡满 = 被打断
            {
                showMsg_("等待停稳被取消");
                co_return false;
            }
        }

        const QDateTime sessionTime = QDateTime::currentDateTime(); // 一次凝视 = 一个会话
        while (true)
        {
            step(0, Phase::Acquiring,
                 QString("%1 张卡同时采集%2...").arg(static_cast<int>(cards.size())).arg(saveHint(saveRoot)));
            const auto framed = co_await RunAwaiter<DAQDeviceBase>(lock, acquireAll(cards, accumSec));
            if (framed.empty())
            {
                showMsg_("采集卡 失败 / 设备断开 / 任务停止");
                co_return false;
            }
            deliver(lock, framed, moved, gmb, saveRoot, sessionTime, /*sync=*/false);
            ++delivered_; // 计数只在交付处加；下一次 step() 顺带把新值推出去
        }
    }

    // ╔══ 循环四轴：0,1,2,3 循环，同步位打在末束 ═════════════════════════════╗
    // 轮末从 3 回到 0 要跨零：**有没有滑环决定那一跳怎么走**（族口 hasSlipRing——铭辰有、视强没有），
    // 但无论哪种走法都落在测量窗口之外，故本条协程一字不差，只是任务页的预览画法不同。
    DeviceCoro runCycle(LockRequest, GMBDeviceBase &gmb, Cards cards, FourAxisPlan plan, int settleSec, int accumSec,
                        std::optional<QString> saveRoot)
    {
        const auto lock = co_await HeldLock{}; // 试锁归准备模块，本行只取令牌
        if (!lock)
        {
            showMsg_("云台 / 采集卡 已被占用或未连接");
            co_return false;
        }
        if (!prepareAll(cards, accumSec, lock))
            co_return false;

        QDateTime sessionTime = QDateTime::currentDateTime();
        for (int i = 0;; i = (i + 1) % FourAxisPlan::kBeams)
        {
            const bool sync = (i == FourAxisPlan::kBeams - 1); // 末束成组
            const auto &c = plan[i];
            const auto g = c->target(); // 云台系目标角（斗自报）
            step(i, Phase::Moving,
                 QString("云台 前往 (水平 %1°, 俯仰 %2°)...").arg(g.pan(), 0, 'f', 2).arg(g.tilt(), 0, 'f', 2));
            const auto moved = co_await RunAwaiter{lock, gmb, c};
            if (moved.empty())
            {
                showMsg_("云台 失败 / 设备断开 / 任务停止");
                co_return false;
            }
            if (settleSec > 0)
            {
                step(i, Phase::Settling, QString("等待云台停稳 (%1 秒)...").arg(settleSec));
                if (!co_await SleepAwaiter(lock, settleSec * 1000))
                {
                    showMsg_("等待停稳被取消");
                    co_return false;
                }
            }
            step(i, Phase::Acquiring,
                 QString("%1 张卡同时采集%2...").arg(static_cast<int>(cards.size())).arg(saveHint(saveRoot)));
            const auto framed = co_await RunAwaiter<DAQDeviceBase>(lock, acquireAll(cards, accumSec));
            if (framed.empty())
            {
                showMsg_("采集卡 失败 / 设备断开 / 任务停止");
                co_return false;
            }
            deliver(lock, framed, moved, gmb, saveRoot, sessionTime, sync);
            ++delivered_; // 计数只在交付处加；下一次 step() 顺带把新值推出去
            if (sync)
                sessionTime = QDateTime::currentDateTime(); // 一组一个会话目录
        }
    }

    // ╔══ 蛇形四轴：0,1,2,3,2,1,0,… 往复，同步位打在两个端点 ══════════════════╗
    // 序列即 0,1,2,3,2,1,0,1,2,3,… —— 首束（那个 0）不发同步位，此后每到端点发一次。
    // **两次同步之间恰好 kBeams−1 束**，而处理器的环有 kBeams 格，活下来的那一格正好是另一个端点
    // ⇒ 每次同步时环里恒是 kBeams 个互异方位（不变量详注见 HfnlWorker::process 上方）。
    DeviceCoro runSnake(LockRequest, GMBDeviceBase &gmb, Cards cards, FourAxisPlan plan, int settleSec, int accumSec,
                        std::optional<QString> saveRoot)
    {
        const auto lock = co_await HeldLock{}; // 试锁归准备模块，本行只取令牌
        if (!lock)
        {
            showMsg_("云台 / 采集卡 已被占用或未连接");
            co_return false;
        }
        if (!prepareAll(cards, accumSec, lock))
            co_return false;

        QDateTime sessionTime = QDateTime::currentDateTime();
        int i = 0, stride = 1; // stride 不叫 step：那个名字归上面报进度的那口成员函数
        for (bool first = true;; first = false)
        {
            // 首束不发同步位：环这时还没写满 kBeams 格，发了就是拿半组去反演。
            const bool sync = !first && (i == 0 || i == FourAxisPlan::kBeams - 1);
            const auto &c = plan[i];
            const auto g = c->target(); // 云台系目标角（斗自报）
            step(i, Phase::Moving,
                 QString("云台 前往 (水平 %1°, 俯仰 %2°)...").arg(g.pan(), 0, 'f', 2).arg(g.tilt(), 0, 'f', 2));
            const auto moved = co_await RunAwaiter{lock, gmb, c};
            if (moved.empty())
            {
                showMsg_("云台 失败 / 设备断开 / 任务停止");
                co_return false;
            }
            if (settleSec > 0)
            {
                step(i, Phase::Settling, QString("等待云台停稳 (%1 秒)...").arg(settleSec));
                if (!co_await SleepAwaiter(lock, settleSec * 1000))
                {
                    showMsg_("等待停稳被取消");
                    co_return false;
                }
            }
            step(i, Phase::Acquiring,
                 QString("%1 张卡同时采集%2...").arg(static_cast<int>(cards.size())).arg(saveHint(saveRoot)));
            const auto framed = co_await RunAwaiter<DAQDeviceBase>(lock, acquireAll(cards, accumSec));
            if (framed.empty())
            {
                showMsg_("采集卡 失败 / 设备断开 / 任务停止");
                co_return false;
            }
            deliver(lock, framed, moved, gmb, saveRoot, sessionTime, sync);
            ++delivered_; // 计数只在交付处加；下一次 step() 顺带把新值推出去
            if (sync)
                sessionTime = QDateTime::currentDateTime();
            // 端点掉头：末束 → 往下，0 → 往上。
            if (i == FourAxisPlan::kBeams - 1)
                stride = -1;
            else if (i == 0)
                stride = 1;
            i += stride;
        }
    }

    // （内循环"前往 → 等停稳 → 全卡同采 → 交付"在三条协程里各写一遍，**不抽成子协程**：取消铃登记在
    //  当前挂起那一帧的令牌上，子协程帧的令牌不是外层拿锁的那一枚——一帧一令牌，同 RUNManager 时代的否决案。）

    const QString name_; // 任务名：拿锁时作占用者名字
    const std::function<void(const QString &)> showMsg_;
    int delivered_ = 0; // 本次开始以来交付了几次（ready() 清零、deliver 后加一）[仅主]
    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的协程 cancel 到 co_return，此时本对象其余成员与设备都还活着。
    std::unique_ptr<DeviceCoro> coro_;
};
