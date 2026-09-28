#pragma once
#include <chrono>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QList>
#include "Algorithm/SO3.h"             // PanTiltModel（目标 / 实测位形；distance）
#include "Device/DeviceBase/RunBase.h" // Collector<FeedT> 契约基类

// ============================================================
// GMBCollector.h — **云台族的收集器**：族级具体类，不分型号（2026-09-16 用户裁定）。
//
// **一只斗 = 一次"前往某个位形并停稳"**。云台的扇扫 / 循环 / 方向键连动都只直发、不造斗（它们没有"到位"
// 可判），协程里只剩定位这一种 run——判法两台云台完全一样，于是型号收集器（McztCollector / SqafCollector）
// 删除，判到位写在这里一处。型号知识只在造斗那一刻由官邸交进来：启动 / 停机指令（字节）、容差、驻留时长、时限。
//
// **喂料是位形**（`Collector<PanTiltModel>`）：族层常态灶把**每一口**解得出位形的上行都喂进来。本类不认识
// double，也不认识任何字节布局。
//
// ── 判据：到位 + **驻留**（2026-09-25 换模型）────────────────────────────────────────
// `settled()` = 「进入容差圈」与「最近一次仍在容差圈内」之间隔了 ≥ `hold_`。
// 只存**两个时刻**（首次达标 / 最近一次达标），不再存两次位形。
//
// **换掉了什么**：从前判「静止 且 到位」——静止 = 相邻两次采样彼此距离 < 容差。那个判据逼出了族层
// 0.5 s 的采样节拍（相邻两帧间隔太短，运动中的云台看起来也是静止的，见 GMBDevice::onStream 的旧注），
// 于是节拍成了判据的**承重件**，改节拍就改判据。时间模型把这层耦合去掉：喂多密都不影响结论，
// 族层的节拍遂可以删（同日已删）。
//
// **为什么这个模型对"抽搐"更有效**：新云台会在目标角附近做极小幅摆动，永远停不住。按「相邻两次距离」
// 判，那点摆动的幅度未必小于容差，于是斗永远不判齐、等待器只能等到看门狗超时。按时间判，摆动只要
// **没出容差圈**就不打断计时——「在目标位置上稳住了 hold_ 这么久」本来就是"到位"想说的话，静止只是
// 它的一个代理量。稳不住就把 `hold_` 加长，判据不用改。
//
// **已知代价（用户 2026-09-25 明示不管）**：两次达标之间掉出容差圈**不重置计时**。因此"掠过目标 →
// 荡出去 → 0.6 s 后荡回来"会在荡回的那一瞬判齐，实际驻留为零。真要收紧就在 `onFeed` 的早退那行改成
// `{ firstHitAt_.reset(); return; }` ——一行，且不伤抽搐（抽搐在容差圈**内**，压根不算掉出）。
//
// **时刻用 `steady_clock` 不用 `QDateTime`**：这里量的是**时长**，系统时间被回拨不该让已经停稳的云台
// 重新开始计时（族层从前的采样节拍也是为同一个理由用的单调钟）。
//
// **为什么单独一个文件而不是并进 GMBDevice.h**：编排层（AcqTask / RunPlan）与探针只要收集器，不必拖进
// GMBDevice.h 的设备栈与 Widgets；本文件只拉 RunBase + SO3 + chrono。
// ============================================================
class GMBCollector final : public Collector<PanTiltModel>
{
public:
    using Clock = std::chrono::steady_clock;

    // 官邸造斗（族可变点 makeMoveCollector）时交齐一次 run 的全部指示区：目标位形、判到位容差（°）、
    // **驻留时长**（进圈后要稳住多久才算到位；两台各取自家宪法的 settleHold）、启动 / 停机指令（与设备页
    // 直发同一份）、单次尝试时限（ms，非正 = 不设看门狗）。
    // 容差与驻留相邻摆放是有意的：它们是同一条判据的两半（多近算到、待多久算稳），型号调参时一起看。
    GMBCollector(PanTiltModel target, const double tolerance, const std::chrono::milliseconds hold,
                 QList<QByteArray> start, QList<QByteArray> stop, const int timeoutMs)
        : target_(std::move(target)), tolerance_(tolerance), hold_(hold), start_(std::move(start)),
          stop_(std::move(stop)), timeoutMs_(timeoutMs)
    {
    }
    // 公开析构：本类是族级具体类，斗由 make_shared 造、控制块销毁（从前是抽象族基，析构 protected）。
    ~GMBCollector() = default;

    // 门随 Collector：四扇全封——斗从出生就住堆上，只以份额示人（全文见 RunBase.h::Collector 的封门注）。
    // 本层显式再写一遍是为了**说话算数**：特殊成员逐类判，光看基类看不出本层的态。
    GMBCollector(const GMBCollector &) = delete;
    GMBCollector &operator=(const GMBCollector &) = delete;
    GMBCollector(GMBCollector &&) = delete;
    GMBCollector &operator=(GMBCollector &&) = delete;

    // 判到位的**全部条件**，写成一处——`feed` 末尾直接返它，`settled()` 也就是它。
    // **"没收到过"不得冒充"收到过"**（2026-09-10 那条真 bug 的教训：从前 `~RunAwaiter` 会因此把单子判成
    // 已收场、漏发停机命令）：这里结构性成立——一口没进圈则 `firstHitAt_` 无值，`&&` 当场短路。
    [[nodiscard]] bool settled() const override
    {
        return firstHitAt_ && (lastHitAt_ - *firstHitAt_) >= hold_;
    }

    // 本次尝试的**实测位形**：最近一次采样（进没进圈都记）。判齐之后由编排层读出，交给族基 `worldOf(位形)`
    // 换成世界朝向。**空 = 还没收到过采样**。
    [[nodiscard]] std::optional<PanTiltModel> measured() const { return last_; }

    // 本次 run **被命令去的**位形——`collectorFor` 的反方向（收集器 → 位形）。每只斗都有目标，故不再是 optional
    // （2026-09-16：扇扫 / 循环 / 方向键不再造斗，"没有单一目标"的斗不存在了）。
    [[nodiscard]] PanTiltModel target() const { return target_; }

    [[nodiscard]] QList<QByteArray> buildStart() const override { return start_; }
    [[nodiscard]] QList<QByteArray> buildStop() const override { return stop_; }
    [[nodiscard]] int timeoutMs() const override { return timeoutMs_; }

    // 造一只同参数的新斗（换斗即重试）。**const，故证明性地只读指示区**，造出来的收集区必然干净
    // ——包括那两个时刻：重试从零开始计驻留，而不是继承上一只斗走到一半的计时。
    // 直接返份额，就地 make_shared 一次成型，中间不经任何拷贝或移动（四扇门全封）。
    [[nodiscard]] std::shared_ptr<GMBCollector> makeSelf() const
    {
        return std::make_shared<GMBCollector>(target_, tolerance_, hold_, start_, stop_, timeoutMs_);
    }

private:
    // [worker] 吃一格采样：记下它，然后只问一件事——这一格在不在容差圈里。
    // 在圈里就盖时刻（第一次盖 `firstHitAt_`，每次都刷 `lastHitAt_`）；不在就什么也不做（见类注的"已知代价"）。
    // 判不判齐由 `settled()` 一处答，本口不答。
    // **不收 at**（形参留空名）：本口量的是**时长**（进容差圈后驻留多久），而 at 是墙钟
    // （system_clock），会被 NTP 回拨——已经停稳的云台不该因为系统对了一次时就重新计时。
    // 拿 at 换来的那点精度（≤ 一个唤醒间隔 ~20 ms）对 500 ms 的驻留判据是噪声，
    // 换掉单调钟的免疫力不划算。判据：**量时长用单调钟，记时刻才用墙钟。**
    void onFeed(const PanTiltModel &sample, RxTime) override
    {
        last_ = sample;
        if (PanTiltModel::distance(sample, target_) >= tolerance_)
            return;
        const auto now = Clock::now();
        if (!firstHitAt_)
            firstHitAt_ = now;
        lastHitAt_ = now;
    }

    // ── 指示区（const：出生即定，多线程只读）──
    const PanTiltModel target_;
    const double tolerance_;
    const std::chrono::milliseconds hold_;
    const QList<QByteArray> start_;
    const QList<QByteArray> stop_;
    const int timeoutMs_;
    // ── 收集区（[仅 worker] 可写；判齐后 worker 不再触斗，主线程只读）──
    std::optional<PanTiltModel> last_;       // 最近一次采样（给 measured()，与判据无关）
    std::optional<Clock::time_point> firstHitAt_; // 第一次落进容差圈的时刻（**空 = 还没进过圈**）
    Clock::time_point lastHitAt_{};               // 最近一次落进容差圈的时刻（firstHitAt_ 有值时才有意义）
};
