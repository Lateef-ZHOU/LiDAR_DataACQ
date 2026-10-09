#pragma once
#include <QByteArray>
#include <QList>

#include "Device/DAQ/DAQCollector.h"         // DAQCollector + toQDateTime
#include "Device/DAQ/LidarQ/LidarQRunSide.h" // LidarQGeometry / LidarQConfig：虚拟卡照国耀 450×200 的形状合成
#include "Device/Handle/SimCardHandle.h"     // 线协议 SimCardWire（官邸、收集器、worker 与句柄共用）

// ============================================================
// 虚拟采集卡的宪法常量店 + 收集器
//
// 形状与标定照国耀 450×200（门数、频点数、频点 → 风速的斜率与截距），合成出来的谱才与真卡同形、
// 走同一条反演链；门距是本型号自己的数（真卡的 DBinDist 回填后两边对齐）。探测器灵敏度与环境折减的
// 默认值也住这里，页面从这儿取初值。没有云台的单卡测试按一个固定指向合成（竖直向上：没有扫描器的雷达
// 就是竖直凝视），它不上页面——真卡的测试采集软件同样不知道指向，只出谱与径向风、不反演。
// 收集器一次收齐：句柄到点吐一张收据（帧号 + 累积秒数），收到即是成品；谱在 consume 时由 worker 合成。
// ============================================================
namespace SimCardConfig
{
inline constexpr const LidarQGeometry &geometry = LidarQGeometry::Geo450x200;
inline constexpr int AccumSecDefault = 2;
inline constexpr int AccumSecMin = 1;
inline constexpr int AccumSecMax = 3600;
inline constexpr double gateSpacingM = 60.0; // 门距（m）
inline constexpr int framesPerSec = 10;      // 累积帧率：累积帧数 = 秒数 × 它，决定噪声 1/√N
inline constexpr double cnrAt1kmDefault = 10.0;      // dB
inline constexpr double extinctionDefault = 2.0;     // dB/km，双程
inline constexpr double overlapRangeDefault = 500.0; // m
inline constexpr double floorCountsDefault = 50.0;
inline constexpr double peakWidthDefault = 3.0; // 频点
inline constexpr double maxCounts = LidarQConfig::Plt3dValMax;
inline constexpr double temperatureDefault = 20.0; // ℃
inline constexpr double lowCDefault = -20.0;
inline constexpr double highCDefault = 40.0;
inline constexpr double dbPerDegBelowDefault = 0.3;
inline constexpr double dbPerDegAboveDefault = 0.5;
inline constexpr double testBeamAzimuth = 0.0; // 没有云台时的固定指向：竖直向上
inline constexpr double testBeamElevation = 90.0;
inline constexpr unsigned seedDefault = 7; // 随机种子：同一种子同一场景，合成结果可复现
} // namespace SimCardConfig

class SimCardCollector final : public DAQCollector
{
public:
    explicit SimCardCollector(const int accumSec) : accumSec_(accumSec) {}
    [[nodiscard]] bool settled() const override { return received_; }
    [[nodiscard]] QList<QByteArray> buildStart() const override
    {
        return {SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Accumulate, accumSec_})};
    }
    [[nodiscard]] QList<QByteArray> buildStop() const override
    {
        return {SimCardWire::encode(SimCardWire::Command{SimCardWire::Command::Stop, 0})};
    }
    // 看门狗：累积时长之外再给两秒余量
    [[nodiscard]] int timeoutMs() const override { return accumSec_ * 1000 + 2000; }
    [[nodiscard]] std::shared_ptr<DAQCollector> makeSelf() const override
    {
        return std::make_shared<SimCardCollector>(accumSec_);
    }

private:
    void onFeed(const QByteArray &raw, const RxTime at) override
    {
        if (!SimCardWire::decode<SimCardWire::Receipt>(raw))
            return; // 不是收据：不认
        buf_ = raw;
        frameTime_ = toQDateTime(at);
        received_ = true;
    }
    const int accumSec_;
    bool received_ = false;
};
