#pragma once
#include <array>
#include <memory>
#include <optional>
#include <random>
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QString>
#include <QVector>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "Algorithm/Geometry/GimbalModel.h" // WorldModel（本束的世界朝向）
#include "Algorithm/Sim/LidarForward.h"     // 正向模型：风场 + 朝向 → 一帧谱
#include "Algorithm/Sim/WindField.h"        // 虚拟风场
#include "Algorithm/Wind/RadialWind.h"      // 谱 → 逐门径向风速 / CNR（与真卡同一份）
#include "Algorithm/Wind/WindProfile.h"     // 多波束 → 风廓线（同上）
#include "Device/DAQ/AcqSaver.h"            // 族级落盘
#include "Device/DAQ/DAQWorker.h"           // 族级帧处理契约（兼投递锚点）
#include "Device/DAQ/Sim/SimCardRunSide.h"  // 宪法 + 收集器 + 线协议

// ============================================================
// SimCardWorker —— 虚拟采集卡的 [工作线程] 帧处理：收据 → 合成谱 → 与真卡同一条反演链
//
// 真卡的 worker 从帧字节里抽谱；本卡的"帧"只是一张收据（句柄到点吐的帧号 + 累积秒数），谱在这里按
// 场景现合成——这正是虚拟卡与真卡唯一的不同，合成之后（3D 谱 / 径向风 / 风廓线 / 三类落盘）逐句与
// LidarQWorker 相同，走的是同一份 RadialWind / WindProfile / AcqSaver。
//
// **场景是快照**：风场、探测器、环境折减住官邸（页面编辑的是那一份）；官邸每改一次就把整份
// 快照经队列投到本线程（setScene），本线程只读自己这份，无锁——与 consume 投帧同一条路，先投的先到，
// 所以改场景之后到的帧一定按新场景合成。
// **朝向**：任务链交来的 pose 是真值（虚拟云台的实测位形经 worldOf 换好）；单卡测试没有云台，pose 为空，
// 合成就按宪法里的固定指向（竖直向上），但进风廓线环时仍记空（族级口径：没有云台的束不参与反演）。
// **随机源住本线程**：固定种子起算，同一种子同一场景同一序列，误差表可复现；reseed 也经队列投递。
// ============================================================
class SimCardWorker final : public DAQWorker<SimCardCollector>
{
    Q_OBJECT
public:
    // 一份场景：合成一帧所需的全部输入（累积帧数来自收据、朝向来自任务链，不在其列）。
    struct Scene
    {
        WindField field;
        LidarForward::Detector detector;
        double penaltyDb;
    };

    SimCardWorker(Scene initial, const unsigned seed) : scene_(std::move(initial)), rng_(seed) {}

Q_SIGNALS:
    void specReady(vtkSmartPointer<vtkUnsignedLongLongArray> spec);
    void wsReady(QVector<double> ws);
    void cnrReady(QVector<double> cnr);
    void profileReady(QDateTime time, QVector<double> high, QVector<double> hSpeed, QVector<double> hDir);

public:
    // [工作线程] 官邸经队列投递来调（QMetaObject::invokeMethod 收可调用体，不必是槽）。
    void setScene(Scene s) { scene_ = std::move(s); }
    void reseed(const unsigned seed) { rng_.seed(seed); }

    // [工作线程] 处理逻辑。实现见类外。
    void operator()(const std::shared_ptr<const SimCardCollector> &collector, const std::optional<WorldModel> &pose,
                    const std::optional<QDir> &saveRoot, const QString &sessionDir, bool sync) override;

private:
    Scene scene_;
    std::mt19937 rng_;
    // 风廓线环（形制与国耀卡相同，详注见 HfnlWorker::operator() 上方的环注）。
    std::array<WindProfile::Input, WindProfile::kBeams> ring_{};
    int ringW_ = 0;
};

// [worker 线程] 顺序与 LidarQWorker 相同：谱 → 3D / 落盘；径向风 → 2D / 落盘；进环 → 同步位为真就反演。
// 落盘标签 "SIM"：与真卡的产物同目录结构、不同通道名，一眼分得出是仿真。
inline void SimCardWorker::operator()(const std::shared_ptr<const SimCardCollector> &collector,
                                      const std::optional<WorldModel> &pose, const std::optional<QDir> &saveRoot,
                                      const QString &sessionDir, const bool sync)
{
    if (!collector)
        return; // 防御：空份额（判空归消费端）
    const auto receipt = SimCardWire::decode<SimCardWire::Receipt>(collector->frame());
    if (!receipt)
        return; // 齐了的斗里只会是收据；不是就不认
    const QString fileStem = AcqSaver::fileStem(collector->frameTime());
    static const QString tag = QStringLiteral("SIM");

    // 1. 合成谱 → 推 GUI → 落盘。累积帧数由这一帧真累积的秒数定，噪声随之。
    LidarForward::Detector det = scene_.detector;
    det.accumFrames = receipt->accumSec * SimCardConfig::framesPerSec;
    const WorldModel beam = pose ? *pose : WorldModel(SimCardConfig::testBeamAzimuth, SimCardConfig::testBeamElevation);
    const auto counts = LidarForward::synthesize(det, scene_.penaltyDb, scene_.field, beam, rng_);
    auto specArray = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    specArray->SetNumberOfComponents(1);
    specArray->SetNumberOfTuples(static_cast<vtkIdType>(counts.size()));
    std::copy(counts.begin(), counts.end(), specArray->GetPointer(0));
    Q_EMIT specReady(specArray); // 发出后本数组只读（GUI 的 3D 模块直接接住这份份额）
    if (saveRoot)
        AcqSaver::saveSpec(*saveRoot, sessionDir, fileStem, specArray, tag);

    // 2. 径向风 + CNR：与真卡同一条算法，用同一组标定（斜率 / 截距就是合成时用的那两个数）
    const auto [ws, cnr] =
        RadialWind::Calc(specArray, det.rows, det.cols, det.freq2WsSlope, det.freq2WsIntercept);
    Q_EMIT wsReady(ws);
    Q_EMIT cnrReady(cnr);
    if (saveRoot)
        AcqSaver::saveRadialWind(*saveRoot, sessionDir, fileStem, AcqSaver::timeStem(collector->frameTime()),
                                 {{tag, {ws, cnr}}});

    // 3. 风廓线：进环记的是任务链交来的朝向（测试时为空 → 整组拒绝，与真卡同口径）。
    ring_[ringW_] = {pose, ws};
    ringW_ = (ringW_ + 1) % WindProfile::kBeams;
    if (!sync)
        return;
    const auto profile = WindProfile::Calc(ring_, det.gateSpacingM);
    if (!profile)
        return;
    const QDateTime now = collector->frameTime();
    Q_EMIT profileReady(now, profile->high, profile->hSpeed, profile->hDir);
    if (saveRoot)
        AcqSaver::saveWindProfile(*profile, now, *saveRoot, sessionDir, tag);
}
