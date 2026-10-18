#pragma once
#include <array>
#include <memory>
#include <optional>
#include <QDateTime>
#include <QDir>
#include <QString>
#include <QVector>

#include "Algorithm/Geometry/GimbalModel.h" // WorldModel（本束的世界朝向，编排层交来）
#include "Algorithm/Wind/RadialWind.h"      // 谱 → 逐门径向风速 / CNR（与真卡同一份）
#include "Algorithm/Wind/WindProfile.h"     // 多波束 → 风廓线（同上）
#include "Device/DAQ/AcqSaver.h"            // 族级落盘
#include "Device/DAQ/DAQWorker.h"           // 族级帧处理契约（兼投递锚点）
#include "Device/DAQ/Sim/SimCardRunSide.h"  // 宪法 + 收集器

// ============================================================
// SimCardWorker —— 虚拟采集卡的 [工作线程] 帧处理：与真卡同一条链
//
// 句柄仍合成行主序 quint16，Collector 转成 double 后交本层；与国耀卡共享后续流程形状：
// 3D 谱 / 落盘 → 径向风 → 2D / 落盘 → 进环 → 同步位为真就反演。
// 不另共享实现的理由只有常量：门距（国耀卡那边是待回填的占位）与落盘标签（"SIM"）。
// 朝向只在风廓线这一步用：任务链交来的 pose 进环；单卡测试 pose 为空 → 进环记空、整组不反演（族级口径，
// 与真卡一致——软件不知道那一帧是哪个角度下采的，谱本身已经体现了）。
// ============================================================
class SimCardWorker final : public DAQWorker<SimCardCollector>
{
    Q_OBJECT
public:
    SimCardWorker() = default;

Q_SIGNALS:
    void specReady(QVector<double> spec);
    void wsReady(QVector<double> ws);
    void cnrReady(QVector<double> cnr);
    void profileReady(QDateTime time, QVector<double> high, QVector<double> hSpeed, QVector<double> hDir);

public:
    // [工作线程] 处理逻辑。实现见类外。
    void operator()(const std::shared_ptr<const SimCardCollector> &collector) override;

private:
    // 风廓线环（形制与国耀卡相同，详注见 HfnlWorker::operator() 上方的环注）。
    std::array<WindProfile::Input, WindProfile::kBeams> ring_{};
    int ringW_ = 0;
};

inline void SimCardWorker::operator()(const std::shared_ptr<const SimCardCollector> &collector)
{
    if (!collector || !collector->settled())
        return; // 只处理完整帧
    const auto &[pose, saveRoot, sessionDir, sync] = collector->context();
    const auto &specArray = collector->constFrame();
    const QString fileStem = AcqSaver::fileStem(collector->frameTime());
    static const QString tag = QStringLiteral("SIM");
    const LidarQGeometry &geo = SimCardConfig::geometry;

    // 1. double 谱 → 推 GUI → 落盘。发出后本数组只读（GUI 的 3D 模块直接接住这份份额）。
    Q_EMIT specReady(specArray);
    if (saveRoot)
        AcqSaver::saveSpec(*saveRoot, sessionDir, fileStem, specArray, tag);

    // 2. 径向风 + CNR：与真卡同一条算法、同一组标定（合成时用的就是这两个数）。
    const auto [ws, cnr] =
        RadialWind::Calc(specArray, geo.row, geo.col, LidarQConfig::Freq2WsSlope, geo.freq2WsIntercept());
    Q_EMIT wsReady(ws);
    Q_EMIT cnrReady(cnr);
    if (saveRoot)
        AcqSaver::saveRadialWind(*saveRoot, sessionDir, fileStem, AcqSaver::timeStem(collector->frameTime()),
                                 {{tag, {ws, cnr}}});

    // 3. 风廓线：进环记任务链交来的朝向（测试时为空 → 整组拒绝）。
    ring_[ringW_] = {pose, ws};
    ringW_ = (ringW_ + 1) % WindProfile::kBeams;
    if (!sync)
        return;
    const auto profile = WindProfile::Calc(ring_, SimCardConfig::gateSpacingM);
    if (!profile)
        return;
    const QDateTime now = collector->frameTime();
    Q_EMIT profileReady(now, profile->high, profile->hSpeed, profile->hDir);
    if (saveRoot)
        AcqSaver::saveWindProfile(*profile, now, *saveRoot, sessionDir, tag);
}
