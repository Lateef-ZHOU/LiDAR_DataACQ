#pragma once
#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QList>

#include "Algorithm/Geometry/GimbalModel.h"             // PanTiltModel（目标 / 实测位形；distance）
#include "Device/Base/RunBase.h" // Collector<FeedT> 契约基类

// 云台族公共到位/驻留判据与位形读口；型号以 TypedGMBCollector 的标签区分。
// 指示区不可变，收集区只由收包线程写，完成后按 const 份额交付。
class GMBCollector : public Collector<PanTiltModel>
{
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::milliseconds kMinHold{2000}; // 驻留下限：任务页的输入框同此下限，斗再兜一道

    // 官邸造斗（族可变点 makeMoveCollector）时交齐一次 run 的全部指示区：目标位形、判到位容差（°）、
    // **驻留时长**（进圈后要稳住多久才算到位；任务页的"停稳等待"就是它，本类设下限 kMinHold，收到更短的按下限算
    // ——10-13 用户定）、启动 / 停机指令（与设备页
    // 直发同一份）、单次尝试时限（ms，非正 = 不设看门狗）。
    // 容差与驻留相邻摆放是有意的：它们是同一条判据的两半（多近算到、待多久算稳），型号调参时一起看。
protected:
    GMBCollector(PanTiltModel target, const double tolerance, const std::chrono::milliseconds hold,
                 QList<QByteArray> start, QList<QByteArray> stop, const int timeoutMs)
        : target_(std::move(target)), tolerance_(tolerance), hold_(std::max(hold, kMinHold)), start_(std::move(start)),
          stop_(std::move(stop)), timeoutMs_(timeoutMs)
    {
    }
    // 族基不拥有对象，销毁由具体类型的 shared_ptr 控制块负责。
    ~GMBCollector() = default;

public:

    // 一次尝试不可复制或搬移；生产链通过 shared_ptr 共享同一个对象。
    GMBCollector(const GMBCollector &) = delete;
    GMBCollector &operator=(const GMBCollector &) = delete;
    GMBCollector(GMBCollector &&) = delete;
    GMBCollector &operator=(GMBCollector &&) = delete;

    // 判到位的**全部条件**，写成一处。
    // **"没收到过"不得冒充"收到过"**（否则 `~RunAwaiter` 会把单子判成已收场、漏发停机命令）：
    // 这里结构性成立——一口没进圈则 `firstHitAt_` 无值，`&&` 当场短路。
    [[nodiscard]] bool settled() const override
    {
        return firstHitAt_ && (lastHitAt_ - *firstHitAt_) >= hold_;
    }

    // 本次尝试的**实测位形**：最近一次采样（进没进圈都记）。判齐之后由编排层读出，交给族基 `worldOf(位形)`
    // 换成世界朝向。**空 = 还没收到过采样**。
    [[nodiscard]] std::optional<PanTiltModel> measured() const { return last_; }

    // 本次 run **被命令去的**位形——`collectorFor` 的反方向（收集器 → 位形）。每只斗都有目标
    // （扇扫 / 循环 / 方向键不造斗），故不是 optional。
    [[nodiscard]] PanTiltModel target() const { return target_; }

    [[nodiscard]] QList<QByteArray> buildStart() const override { return start_; }
    [[nodiscard]] QList<QByteArray> buildStop() const override { return stop_; }
    [[nodiscard]] int timeoutMs() const override { return timeoutMs_; }


private:
    // [worker] 吃一格采样：记下它，然后只问一件事——这一格在不在容差圈里。
    // 在圈里就盖时刻（第一次盖 `firstHitAt_`，每次都刷 `lastHitAt_`）；不在就什么也不做（见类注的"已知代价"）。
    // 判不判齐由 `settled()` 一处答，本口不答。
    // **不收 at**（形参留空名）：本口量的是**时长**（进容差圈后驻留多久），而 at 是墙钟
    // （system_clock），会被 NTP 回拨——已经停稳的云台不该因为系统对了一次时就重新计时。
    // 拿 at 换来的那点精度（≤ 一个唤醒间隔，GMBDeviceBase::kPcapReadTimeout）对驻留判据（秒级）是噪声，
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
protected:
    const PanTiltModel target_;
    const double tolerance_;
    const std::chrono::milliseconds hold_;
    const QList<QByteArray> start_;
    const QList<QByteArray> stop_;
    const int timeoutMs_;
    // ── 收集区（[仅 worker] 可写；判齐后 worker 不再触斗，主线程只读）──
private:
    std::optional<PanTiltModel> last_;       // 最近一次采样（给 measured()，与判据无关）
    std::optional<Clock::time_point> firstHitAt_; // 第一次落进容差圈的时刻（**空 = 还没进过圈**）
    Clock::time_point lastHitAt_{};               // 最近一次落进容差圈的时刻（firstHitAt_ 有值时才有意义）
};

// 标签只决定 C++ 身份；三型号共享同一到位/驻留实现和重试工厂。
template <typename Model>
class TypedGMBCollector final : public GMBCollector
{
public:
    [[nodiscard]] static std::shared_ptr<const TypedGMBCollector> createPrototype(
        PanTiltModel target, double tolerance, std::chrono::milliseconds hold,
        QList<QByteArray> start, QList<QByteArray> stop, int timeoutMs)
    {
        return std::shared_ptr<const TypedGMBCollector>(new const TypedGMBCollector(
            std::move(target), tolerance, hold, std::move(start), std::move(stop), timeoutMs));
    }

    // 云台收集区是内嵌的到位观测，不需谱数组；每次创建独立初始观测。
    [[nodiscard]] std::shared_ptr<TypedGMBCollector> makeSelf() const
    {
        return std::shared_ptr<TypedGMBCollector>(new TypedGMBCollector(target_, tolerance_, hold_, start_, stop_, timeoutMs_));
    }

private:
    TypedGMBCollector(PanTiltModel target, double tolerance, std::chrono::milliseconds hold,
                      QList<QByteArray> start, QList<QByteArray> stop, int timeoutMs)
        : GMBCollector(std::move(target), tolerance, hold, std::move(start), std::move(stop), timeoutMs) {}
};

template <typename C>
concept GMBCollectorLike = std::derived_from<C, GMBCollector> && CollectorLike<C>;
