#pragma once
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
// 删除，判到位写在这里一处。型号知识只在造斗那一刻由官邸交进来：启动 / 停机指令（字节）、容差、时限。
//
// **喂料是位形**（`Collector<PanTiltModel>`）：族层常态灶每 0.5 s 采一格实测位形喂进来（节拍理由见
// GMBDevice::onStream）。本类不认识 double，也不认识任何字节布局。
//
// **判到位 = 静止 且 到位**（两条都是位形之间的距离，`PanTiltModel::distance`：两轴圆周差取较大者）：
//   · 静止：相邻两次采样距离 < 容差（onFeed 比较并替换：上一次让位给这一次）；
//   · 到位：最近一次采样离目标 < 容差。
// 只判静止分不清"停下了"与"还没起转"（指令发出去 0.5 s 内云台还没动，读数也是静止），会在错的位置判齐、
// 而且不响；加上到位这一条，那个坑结构性不存在（从前 Sqaf 方向键模式"攒够几格才判"的保险随之退役）。
// MCZT 上行直报的速度量不再参与判据（用户：丢掉无伤，按 0.5 s 间隔判位形反而更好）。
//
// **为什么单独一个文件而不是并进 GMBDevice.h**：编排层（AcqTask / RunPlan）与探针只要收集器，不必拖进
// GMBDevice.h 的设备栈与 Widgets；本文件只拉 RunBase + SO3。
// ============================================================
class GMBCollector final : public Collector<PanTiltModel>
{
public:
    // 官邸造斗（族可变点 makeMoveCollector）时交齐一次 run 的全部指示区：目标位形、判到位容差（°）、
    // 启动 / 停机指令（与设备页直发同一份）、单次尝试时限（ms，非正 = 不设看门狗）。
    GMBCollector(PanTiltModel target, const double tolerance, QList<QByteArray> start, QList<QByteArray> stop,
                 const int timeoutMs)
        : target_(std::move(target)), tolerance_(tolerance), start_(std::move(start)), stop_(std::move(stop)),
          timeoutMs_(timeoutMs)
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
    // **先判收到过两次采样**：出生态两格都空，新斗不得自称到位（2026-09-10 那条真 bug 的教训：
    // "没收到过"不得冒充"收到过"——从前 `~RunAwaiter` 会因此把单子判成已收场、漏发停机命令）。
    [[nodiscard]] bool settled() const override
    {
        return prev_ && last_ && PanTiltModel::distance(*prev_, *last_) < tolerance_ &&
               PanTiltModel::distance(*last_, target_) < tolerance_;
    }

    // 本次尝试的**实测位形**：最近一次采样。判齐之后由编排层读出，交给族基 `worldOf(位形)` 换成世界朝向。
    // **空 = 还没收到过采样**。
    [[nodiscard]] std::optional<PanTiltModel> measured() const { return last_; }

    // 本次 run **被命令去的**位形——`collectorFor` 的反方向（收集器 → 位形）。每只斗都有目标，故不再是 optional
    // （2026-09-16：扇扫 / 循环 / 方向键不再造斗，"没有单一目标"的斗不存在了）。
    [[nodiscard]] PanTiltModel target() const { return target_; }

    [[nodiscard]] QList<QByteArray> buildStart() const override { return start_; }
    [[nodiscard]] QList<QByteArray> buildStop() const override { return stop_; }
    [[nodiscard]] int timeoutMs() const override { return timeoutMs_; }

    // 造一只同参数的新斗（换斗即重试）。**const，故证明性地只读指示区**，造出来的收集区必然干净；
    // 直接返份额，就地 make_shared 一次成型，中间不经任何拷贝或移动（四扇门全封）。
    [[nodiscard]] std::shared_ptr<GMBCollector> makeSelf() const
    {
        return std::make_shared<GMBCollector>(target_, tolerance_, start_, stop_, timeoutMs_);
    }

private:
    // [worker] 吃一格采样：比较并替换——上一次让位给这一次。判不判齐由 settled 一处答，本口不答。
    void onFeed(const PanTiltModel &sample) override
    {
        prev_ = std::move(last_);
        last_ = sample;
    }

    // ── 指示区（const：出生即定，多线程只读）──
    const PanTiltModel target_;
    const double tolerance_;
    const QList<QByteArray> start_;
    const QList<QByteArray> stop_;
    const int timeoutMs_;
    // ── 收集区（[仅 worker] 可写；判齐后 worker 不再触斗，主线程只读）──
    std::optional<PanTiltModel> prev_; // 上一次采样
    std::optional<PanTiltModel> last_; // 最近一次采样
};
