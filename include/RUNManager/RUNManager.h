#pragma once
#include <optional>
#include <memory>
#include <QDateTime>
#include <QObject>
#include <QString>
#include "Algorithm/SO3.h"                 // WorldModel（零位标定 / 世界目标，同类不同值）
#include "Device/Acq/AcqSaver.h"           // sessionDir（落盘目录由本层算好交 consume）
#include "Device/DAQDevice.h"              // DAQDeviceBase（族级设备口）
#include "Device/DeviceBase/DeviceCoro.h"  // DeviceCoro / TryLock / RunAwaiter / SleepAwaiter
#include "Device/DAQCollector.h"           // 采集卡族收集器标签（consume 的成品那一半）
#include "Device/GMBCollector.h"           // 云台族收集器（到位斗，交 worldOf 换世界朝向）
#include "Device/GMBDevice.h"              // GMBDeviceBase（同上）
#include "RUNManager/RunPlan.h"            // FixedAxisPlan / FourAxisPlan
#include <functional>
#include <optional>
#include <QDir>
#include <utility>
// 本层（采集编排）对 UI 零认知：不 include 任何 Dock，statusBar 作为"消息口"由上层注入。
// 对处理器与图表亦零认知：成品经族口 consume 交回采集卡官邸，本层只判成败 + 决定同步位。

// ============================================================
// RUNManager — 采集编排。**只认设备族，不认型号**（2026-09-06）：持 GMBDeviceBase& 与
// DAQDeviceBase& 两个引用，设备本体归装配根 DeviceHub 所有。加一个型号本层一个字不用改。
//
// **三条协程，三种任务形状**（三份 RunPlan 之外的差别全在遍历顺序与同步位上）：
//   · 定轴  runFixedCoro —— 到位一次，此后原地死循环采集。**永不发同步位**（一个方位解不出
//     风廓线），云台不再动，故那只到位斗一直复用，朝向恒定。
//   · 循环四轴 runCycleCoro —— 0,1,2,3 循环，同步位打在末束。轮末跨零绕回近一圈。
//   · 蛇形四轴 runSnakeCoro —— 0,1,2,3,2,1,0,… 往复，同步位打在两个端点（首束除外）。
//     省掉轮末那一跳（本云台无滑环，跨不过 360°，回程本来要逆时针绕近一圈）。
// 三条各自成篇是自觉的取舍：内循环那段（到位 → 沉降 → 采集 → 消费）遂有三份。抽不出去——
// 子协程形当年被否过（一帧一令牌，子 promise 的令牌过不了 lockMatches）。
//
// **同步位与会话时刻**：同步位 = "攒够一组了，用环里现有的 N 束反演一次"，一位 bool（取代原先
// ProfilePhase 的三值相位——环形数组自覆盖，起组不必清空，只剩"末束"这一件事要说）。
// 每发完一次同步位就换新的 sessionTime：一组 = 一个落盘会话目录。
//
// **"运行模块" = start + stop + 协程体**（锁是协程内 per-run，不是成员）：
//   · start：只判协程槽空闲 + 计划有效，启协程（拿锁 / 报错 / 收尾全在协程内）；
//   · stop：协程槽 reset()——~DeviceCoro 经令牌唤醒当前挂起的等待器再拆帧；
//   · 本轮后停：只置标志，协程在一轮末束交付后自己 co_return（2026-09-14；不设"本束后停"）；
//   · 协程体：首行 TryLock 试锁（败即 co_return）；放锁 = final_suspend 令牌自杀。
// 中断两路殊途同归：手动 stop（槽 reset）+ 设备主动断开（扔锁 → 令牌 → 收当前等待）。超时不是
// 中断源（看门狗在 Device 内换斗重发，重试是设备内政）。
// ============================================================
class RUNManager : public QObject
{
    Q_OBJECT
public:
    // 设备按**族基引用**注入（本层不拥有设备，也不认识型号）。
    RUNManager(GMBDeviceBase &gmb, DAQDeviceBase &daq, std::function<void(const QString &)> showMsg,
               QObject *parent = nullptr)
        : QObject(parent), gmb_(gmb), daq_(daq), showMsg_(std::move(showMsg))
    {
    }

    ~RUNManager() override = default;

    // ── 三个入口：形状不同，前置检查同形（协程槽空闲 + 计划有效）──────────────
    // 采集时长不经本层：它是**型号自己的**参数（国实卡编进启动命令并据以算看门狗，国耀卡是
    // 常发流压根没有这概念），由型号专属 UI 直接设在那台卡上。本层只说"采一帧"。
    bool startFixedAcq(const WorldModel &zeroPose, const double worldAzimuth,
                       const double worldElevation, const bool save, QString tag, int accumSec)
    {
        // 安装标定是**设备的属性**：写进去，此后由它连同逆运动学一并换算。
        // TODO(UI 轮)：本行该搬到标定页——算出标定那一刻写一次即可，不必每次开始采集
        // 都写（现状是忠实照搬旧行为）。
        // 验锁（2026-09-13）：空令牌 = "我不持锁"，只在云台空闲时写得进（理由见族口注）。
        if (!gmb_.setMounting(zeroPose, {}))
        {
            showMsg_("云台 正被占用，安装标定未写入，已拒绝采集");
            return false;
        }
        FixedAxisPlan plan(worldAzimuth, worldElevation, gmb_);
        if (!ready(plan.valid()))
            return false;
        acqCoro_.reset(new DeviceCoro(runFixedCoro(plan, kSettleSec, save, std::move(tag), accumSec)));
        return true;
    }

    bool startCycleAcq(const WorldModel &zeroPose, const QVector<double> &worldAzimuths,
                       const double worldElevation, const bool save, QString tag, int accumSec)
    {
        // 安装标定是**设备的属性**：写进去，此后由它连同逆运动学一并换算。
        // TODO(UI 轮)：本行该搬到标定页——算出标定那一刻写一次即可，不必每次开始采集
        // 都写（现状是忠实照搬旧行为）。
        // 验锁（2026-09-13）：空令牌 = "我不持锁"，只在云台空闲时写得进（理由见族口注）。
        if (!gmb_.setMounting(zeroPose, {}))
        {
            showMsg_("云台 正被占用，安装标定未写入，已拒绝采集");
            return false;
        }
        FourAxisPlan plan(worldAzimuths, worldElevation, gmb_);
        if (!ready(plan.valid()))
            return false;
        acqCoro_.reset(new DeviceCoro(runCycleCoro(plan, kSettleSec, save, std::move(tag), accumSec)));
        return true;
    }

    bool startSnakeAcq(const WorldModel &zeroPose, const QVector<double> &worldAzimuths,
                       const double worldElevation, const bool save, QString tag, int accumSec)
    {
        // 安装标定是**设备的属性**：写进去，此后由它连同逆运动学一并换算。
        // TODO(UI 轮)：本行该搬到标定页——算出标定那一刻写一次即可，不必每次开始采集
        // 都写（现状是忠实照搬旧行为）。
        // 验锁（2026-09-13）：空令牌 = "我不持锁"，只在云台空闲时写得进（理由见族口注）。
        if (!gmb_.setMounting(zeroPose, {}))
        {
            showMsg_("云台 正被占用，安装标定未写入，已拒绝采集");
            return false;
        }
        FourAxisPlan plan(worldAzimuths, worldElevation, gmb_);
        if (!ready(plan.valid()))
            return false;
        acqCoro_.reset(new DeviceCoro(runSnakeCoro(plan, kSettleSec, save, std::move(tag), accumSec)));
        return true;
    }

    void stopAcq()
    {
        // 不碰设备：槽 reset——~DeviceCoro 经令牌唤醒当前挂起的等待器，由它给在跑的那台设备
        // 下 stop → 协程恢复拿空结果 → co_return → final_suspend 放锁。
        acqCoro_.reset();
        showMsg_("采集已停止");
    }

    // 本轮采完后停止（2026-09-14 用户定：停止只留"本轮采完后"与"立即"两种，不设"本束"）。
    // **不需要协程句柄**：协程体是本类成员函数，读本类的标志即可。它在一轮的末束（发同步位那一束）交付之后
    // 自己 co_return——停下时刚好反演完一组完整风廓线，收尾与立即停止同一出口（final_suspend 放锁）。
    // 定轴没有"轮"，按一帧算：当前这帧交付后停。协程与按钮都在主线程，普通 bool 即可。
    void stopAcqAfterRound()
    {
        if (!acqCoro_ || acqCoro_->done())
        {
            showMsg_("没有正在进行的采集");
            return;
        }
        stopAfterRound_ = true;
        showMsg_("将在本轮采完后停止");
    }

private:
    // 云台沉降等待默认（秒）：本模块自持默认值（谁用谁定）。
    static constexpr int kSettleSec = 2;

    // [主] "本轮采完后停止"请求（见 stopAcqAfterRound）；每次开始时清零。
    bool stopAfterRound_ = false;

    // 三个入口共用的前置检查（裸 new 刻意：make_unique 走转发必索 move，而 DeviceCoro 不可动；
    // prvalue 直构保证省略——故 reset(new …) 留在各入口，本口只判能不能开）。
    [[nodiscard]] bool ready(const bool planValid)
    {
        if (acqCoro_ && !acqCoro_->done())
        {
            showMsg_("采集正在进行中");
            return false;
        }
        if (!planValid)
        {
            showMsg_("目标经站点标定换算后超出云台关节作动范围，已拒绝采集");
            return false;
        }
        stopAfterRound_ = false; // 新一次运行：清掉上一次留下的停止请求
        return true;
    }

    // 三条协程共用的**非挂起**一步：把两只斗交给采集卡族口。
    // **两只斗在本层会合**——本帧指向世界的哪个方向，答案在云台的斗里，不在采集卡的斗里；
    // 从前它经采集卡的 meta 传是错层，也正是 ProfilePhase 一族被摘掉的病根。
    // **云台斗先经族口 `worldOf` 换成世界朝向再交**（2026-09-13）：换算要安装标定，而那只有
    // 云台知道。从前交的是斗本身，采集卡拿云台角当世界角用，基座一歪就指错且不响。
    // 验锁在 consume 内（本口是直呼，没有 start 的闲忙门替它把关）。
    // **两只斗都已族级有型**（2026-09-09 等待器按族模板化）：账本元素就是族斗份额，直接下标
    // 取用即可——从前那两句 `as<族基>(i)` 的运行期下行转型不再需要（槽位与族的对应从人的约定
    // 变成静态类型的事实）。
    void deliver(const std::weak_ptr<const DeviceLock> &lock,
                 const std::vector<RunOrder<DAQDeviceBase>> &framed,
                 const std::vector<RunOrder<GMBDeviceBase>> &moved,
                 const bool save, const QDateTime &sessionTime, const QString &tag,
                 const bool sync)
    {
        // 落盘根目录暂取当前工作目录（与改造前"相对当前目录"一致）；任务页重建时再给选择。
        daq_.consume(lock, framed[0].collector, gmb_.worldOf(moved[0].collector),
                     save ? std::optional<QString>(QDir::currentPath()) : std::nullopt,
                     AcqSaver::sessionDir(sessionTime, tag),
                     sync);
    }

    // ╔══ 定轴：到位一次，原地死循环采集 ════════════════════════════════════╗
    // 云台不再动，故那只到位斗**一直复用**——朝向恒定，重新问一次也是同一个答案。
    // 永不发同步位 ⇒ 环里的束攒得再多也不反演，整条 run 共用一个 sessionTime。
    DeviceCoro runFixedCoro(FixedAxisPlan plan, int gapSec, bool save, QString tag, int accumSec)
    {
        const auto lock = co_await TryLock{QStringLiteral("采集任务"), gmb_.device(), daq_.device()};
        if (lock.expired()) // 空令牌 = 没锁上（consume 是直呼，此后要出示它）
        {
            showMsg_("云台 / 采集卡 已被占用或 设备 未连接");
            co_return false;
        }
        if (!daq_.prepare(accumSec, lock)) // 拿锁后、开采前一次（族口：国耀卡在此下发累积时间）
        {
            showMsg_("采集卡 准备失败（参数未下发 / 设备未连接）");
            co_return false;
        }

        // 斗在建表时就下好了（含够不着的校验），此处只取用。报的是**云台系**的目标角——
        // 斗说得出的就是它自己被命令去的位形。
        const auto &c = plan.target();
        const auto g = c->commanded();
        showMsg_(QString("云台 前往 (水平 %1°, 俯仰 %2°)...")
                                   .arg(g->pan(), 0, 'f', 2)
                                   .arg(g->tilt(), 0, 'f', 2));
        const auto moved = co_await RunAwaiter{gmb_, c};
        if (moved.empty())
        {
            showMsg_("云台 任务失败 / 设备断开 / 采集取消");
            co_return false;
        }
        if (gapSec > 0)
        {
            showMsg_(QString("沉降等待 (%1 秒)...").arg(gapSec));
            if (!co_await SleepAwaiter(gapSec * 1000)) // falsy = 没睡满 = 被打断
            {
                showMsg_("沉降等待被取消");
                co_return false;
            }
        }

        const QDateTime sessionTime = QDateTime::currentDateTime(); // 一次凝视 = 一个会话
        while (true)
        {
            showMsg_(QString("定轴采集中%1...").arg(save ? "（落盘）" : "（不落盘）"));
            const auto framed = co_await RunAwaiter{daq_, daq_.acquire(accumSec)};
            if (framed.empty())
            {
                showMsg_("采集卡 任务失败 / 设备断开 / 采集取消");
                co_return false;
            }
            deliver(lock, framed, moved, save, sessionTime, tag, /*sync=*/false);
            if (stopAfterRound_) // 定轴没有轮：本帧即一轮
            {
                showMsg_("本帧已采完，采集停止");
                co_return true;
            }
        }
    }

    // ╔══ 循环四轴：0,1,2,3 循环，同步位打在末束 ═════════════════════════════╗
    // 轮末从 3 回到 0 要跨零（本云台无滑环），那一跳落在测量窗口之外。
    DeviceCoro runCycleCoro(FourAxisPlan plan, int gapSec, bool save, QString tag, int accumSec)
    {
        const auto lock = co_await TryLock{QStringLiteral("采集任务"), gmb_.device(), daq_.device()};
        if (lock.expired()) // 空令牌 = 没锁上（consume 是直呼，此后要出示它）
        {
            showMsg_("云台 / 采集卡 已被占用或 设备 未连接");
            co_return false;
        }
        if (!daq_.prepare(accumSec, lock)) // 拿锁后、开采前一次（族口：国耀卡在此下发累积时间）
        {
            showMsg_("采集卡 准备失败（参数未下发 / 设备未连接）");
            co_return false;
        }

        QDateTime sessionTime = QDateTime::currentDateTime();
        for (int i = 0;; i = (i + 1) % FourAxisPlan::kBeams)
        {
            const bool sync = (i == FourAxisPlan::kBeams - 1); // 末束成组
            const auto &c = plan[i];
            const auto g = c->commanded(); // 云台系目标角（斗自报）
            showMsg_(QString("云台 前往 (水平 %1°, 俯仰 %2°)...")
                                       .arg(g->pan(), 0, 'f', 2)
                                       .arg(g->tilt(), 0, 'f', 2));
            const auto moved = co_await RunAwaiter{gmb_, c};
            if (moved.empty())
            {
                showMsg_("云台 任务失败 / 设备断开 / 采集取消");
                co_return false;
            }
            if (gapSec > 0 && !co_await SleepAwaiter(gapSec * 1000))
            {
                showMsg_("沉降等待被取消");
                co_return false;
            }
            showMsg_(QString("采集中%1...").arg(save ? "（落盘）" : "（不落盘）"));
            const auto framed = co_await RunAwaiter{daq_, daq_.acquire(accumSec)};
            if (framed.empty())
            {
                showMsg_("采集卡 任务失败 / 设备断开 / 采集取消");
                co_return false;
            }
            deliver(lock, framed, moved, save, sessionTime, tag, sync);
            if (sync && stopAfterRound_) // 末束交付即一轮完整（风廓线已反演）
            {
                showMsg_("本轮已采完，采集停止");
                co_return true;
            }
            if (sync)
                sessionTime = QDateTime::currentDateTime(); // 一组一个会话目录
        }
    }

    // ╔══ 蛇形四轴：0,1,2,3,2,1,0,… 往复，同步位打在两个端点 ══════════════════╗
    // **一个循环走完全部**：索引在 [0, kBeams) 之间往复，碰到端点掉头。序列即
    // 0,1,2,3,2,1,0,1,2,3,… —— 首束（那个 0）不发同步位，此后每到端点发一次。
    // **两次同步之间恰好 kBeams−1 束**，而处理器的环有 kBeams 格，活下来的那一格正好是另一个
    // 端点 ⇒ 每次同步时环里恒是 kBeams 个互异方位（不变量详注见 HfnlWorker::process 上方）。
    DeviceCoro runSnakeCoro(FourAxisPlan plan, int gapSec, bool save, QString tag, int accumSec)
    {
        const auto lock = co_await TryLock{QStringLiteral("采集任务"), gmb_.device(), daq_.device()};
        if (lock.expired()) // 空令牌 = 没锁上（consume 是直呼，此后要出示它）
        {
            showMsg_("云台 / 采集卡 已被占用或 设备 未连接");
            co_return false;
        }
        if (!daq_.prepare(accumSec, lock)) // 拿锁后、开采前一次（族口：国耀卡在此下发累积时间）
        {
            showMsg_("采集卡 准备失败（参数未下发 / 设备未连接）");
            co_return false;
        }

        QDateTime sessionTime = QDateTime::currentDateTime();
        int i = 0, step = 1;
        for (bool first = true;; first = false)
        {
            // 首束不发同步位：环这时还没写满 kBeams 格，发了就是拿半组去反演。
            const bool sync = !first && (i == 0 || i == FourAxisPlan::kBeams - 1);
            const auto &c = plan[i];
            const auto g = c->commanded(); // 云台系目标角（斗自报）
            showMsg_(QString("云台 前往 (水平 %1°, 俯仰 %2°)...")
                                       .arg(g->pan(), 0, 'f', 2)
                                       .arg(g->tilt(), 0, 'f', 2));
            const auto moved = co_await RunAwaiter{gmb_, c};
            if (moved.empty())
            {
                showMsg_("云台 任务失败 / 设备断开 / 采集取消");
                co_return false;
            }
            if (gapSec > 0 && !co_await SleepAwaiter(gapSec * 1000))
            {
                showMsg_("沉降等待被取消");
                co_return false;
            }
            showMsg_(QString("采集中%1...").arg(save ? "（落盘）" : "（不落盘）"));
            const auto framed = co_await RunAwaiter{daq_, daq_.acquire(accumSec)};
            if (framed.empty())
            {
                showMsg_("采集卡 任务失败 / 设备断开 / 采集取消");
                co_return false;
            }
            deliver(lock, framed, moved, save, sessionTime, tag, sync);
            if (sync && stopAfterRound_) // 末束交付即一轮完整（风廓线已反演）
            {
                showMsg_("本轮已采完，采集停止");
                co_return true;
            }
            if (sync)
                sessionTime = QDateTime::currentDateTime();
            // 端点掉头：0 → 往上，末束 → 往下。
            if (i == FourAxisPlan::kBeams - 1)
                step = -1;
            else if (i == 0)
                step = 1;
            i += step;
        }
    }

    // ── 设备（**族基引用**，本层不拥有：本体归装配根 DeviceHub）────────────────
    GMBDeviceBase &gmb_;
    DAQDeviceBase &daq_;

    // 消息出口（2026-09-14 全局状态栏退役后改收回调）。任务页做出来时再定它接到哪——任务窗口
    // 自己就是宏观日志。
    const std::function<void(const QString &)> showMsg_;

    // ── 协程槽（unique_ptr 包装：start reset(new …) / 停车 reset() / 空闲 = !槽 || done）。
    //    锁不是成员——per-run 锁由 promise 出生自造，随协程帧亡。
    //    声明最末 → 最先析构：~DeviceCoro 收协程时设备引用都还有效。──
    std::unique_ptr<DeviceCoro> acqCoro_;
};
