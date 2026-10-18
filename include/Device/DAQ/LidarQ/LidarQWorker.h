#pragma once
#include <array>
#include <memory>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

#include "Algorithm/Wind/RadialWind.h"           // 谱 → 逐门径向风速/CNR（算法层，与国实卡共用同一份）
#include "Algorithm/Geometry/GimbalModel.h"                  // WorldModel（本束的世界朝向，编排层已换好）
#include "Algorithm/Wind/WindProfile.h"          // 多波束 → 风廓线（算法层，同样与国实卡共用）
#include "Device/DAQ/AcqSaver.h"            // 族级落盘：功率谱 / 径向风 / 风廓线
#include "Device/DAQ/DAQWorker.h"               // 族级帧处理契约（兼投递锚点）
#include "Device/DAQ/LidarQ/LidarQRunSide.h" // 运行侧：常量 + 形状 + 收集器

// ============================================================
// LidarQWorker.h — 国耀采集卡的 [工作线程] 帧处理（对仗 DAQ/Hfnl/HfnlWorker.h）。
//
// **与国实卡的三处实质差异**（不是抄一遍改名）：
//   ① **单通道**：本卡一帧就是一张 row×col 的谱（row=距离门 / col=频率 bin），没有 HOM/CDL
//      之分——参考工程图像维度使用频点、距离门的顺序，与国实卡的
//      `(colMax, rowMax)` 同构，轴向由此确定，不是猜的。故三路数据汇而非六路。
//   ② **元素是 quint16 且不做字节序转换**：参考工程只对帧头（帧号/包序）`qFromBigEndian`，
//      载荷一路 `memcpy` 后直接按 quint16 解释。国实卡那边 `extractHOM/CDL` 的 `qbswap` +
//      位域拆解是它自家的 21bit I/Q 打包格式，**照抄到本卡会算出垃圾**。本卡的抽谱只做
//      一件事：转换成统一的 double 列表。
//   ③ **物理常量是占位**：斜率与门距见 LidarQConfig::Freq2WsSlope / DBinDist（=1 的占位，
//      待实测回填）。占位期风速数值无物理意义，但**管线是真的**——真常量一到只改常量店。
//
// 本文件与 HfnlWorker **只共享契约、不共享实现**：两者都继承族级 `DAQWorker`（只有一个
// `operator()` 纯虚口）。信号写在具体类上（moc 吃"具体 Q_OBJECT 类 + 模板 QObject 基类"），
// 停线程归族层，worker 不持图表引用。真正可共享的**算法**住 Algorithm/RadialWind.h 与
// WindProfile.h，两卡直接共用，没有复制的数值代码。
// ============================================================

// ============================================================
// LidarQWorker — 工作线程承载者：状态 + 处理逻辑（寿命与线程归属见 DAQWorker.h 类注）。
// 不持任何控件：算完发信号，图表由官邸接线。风廓线环是本类私有状态，只有那条线程碰，无锁。
// ============================================================
template <LidarQGeometry Geometry>
class LidarQWorker : public DAQWorker<LidarQCollector<Geometry>>
{
protected:
    virtual void specReady(QVector<double> spec) = 0;
    virtual void wsReady(QVector<double> ws) = 0;
    virtual void cnrReady(QVector<double> cnr) = 0;
    virtual void profileReady(QDateTime time, QVector<double> high, QVector<double> hSpeed,
                      QVector<double> hDir) = 0;

public:

    // [工作线程] 真正的处理逻辑（边算边推）。实现见类外。形参含义见 DAQWorker.h 的契约注。
    // 判空与取材归本槽自解（代客解引用禁令）。
    void operator()(const std::shared_ptr<const LidarQCollector<Geometry>> &collector) override;

private:
    // [仅 worker] 风廓线环：本卡单通道，一份"最近 kBeams 束"。定长回绕，不必清空——不变量见
    // HfnlWorker::operator() 上方的环注。
    std::array<WindProfile::Input, WindProfile::kBeams> ring_{};
    int ringW_ = 0;

    // 帧字节（行主序 quint16，**主机序，不 swap**）→ double 列表。
    [[nodiscard]] static QVector<double>
    extractSpectrum(const QByteArray &frame, int n);

    static constexpr LidarQGeometry geo_ = Geometry;

};

// ============================================================
// LidarQWorker — inline 实现
// ============================================================

// [worker 线程] 顺序：
//   1. 抽谱（加宽）→ 3D → 异步落盘（rawSpec）
//   2. RadialWind → 2D 风速 + CNR → 落盘径向风
//   3. 本束进风廓线环；同步位为真就反演一次
// **原始帧不落盘**：本卡的帧本就是谱本身（抽谱只做加宽），与 rawSpec 是同一份信息（族级也不存
// 原始帧，见 AcqSaver 类注）。
// **落盘标签 "CDL"**：本卡只有一路，本不需要名字区分，但名义上这一路就叫 CDL（用户定名）——
// 与国实卡的通道名对齐：`Rawspec/CDL_<ts>.bin` 与 `Windprofile/CDL_<session>.txt`。
// **与国实卡同名不撞车**：风廓线文件名里没有 frameTime（`Windprofile/CDL_<sessionDir>.txt`），而
//   任务（AcqTask）与采集测试的 sessionDir 都带**该卡的 objectName**（装配根起的 ASCII 标识，如
//   LidarQ450 / LidarQ640），一卡一个名字。
// **径向风照落**：族级 AcqSaver::saveRadialWind 收通道名单，本卡传一路。
template <LidarQGeometry Geometry>
inline void LidarQWorker<Geometry>::operator()(const std::shared_ptr<const LidarQCollector<Geometry>> &collector)
{
    if (!collector)
        return; // 防御：空份额（判空归消费端）
    const auto &[pose, saveRoot, sessionDir, sync] = collector->context();
    const QByteArray frame = collector->frame(); // COW 份额，零深拷（取件口在族基 DAQCollector：齐了才是成品）

    // 目录名由编排层给（一组一个会话目录，同步之后换新的）；文件名来自这一帧的产物。
    const QString fileStem = AcqSaver::fileStem(collector->frameTime());

    // 1. 谱 → 推 GUI → 异步落盘（立刻起线程，不等后续计算）
    // 局部名 specArray：谱数组与"规格"无关，只是本卡的谱恰好也叫 spec，故加后缀避歧义。
    const auto specArray = extractSpectrum(frame, geo_.row * geo_.col);
    // **发出后本数组只读**：GUI 的 3D 模块直接接住这份份额、不深拷，故之后径向风计算与落盘
    // 都只许读它。
    Q_EMIT specReady(specArray);
    if (saveRoot)
        AcqSaver::saveSpec(*saveRoot, sessionDir, fileStem, specArray, QStringLiteral("CDL"));

    // 2. 2D 风速 + CNR（斜率是占位，见 LidarQConfig::Freq2WsSlope——管线真、数值假）
    const auto [ws, cnr] = RadialWind::Calc(specArray, geo_.row, geo_.col,
                                            LidarQConfig::Freq2WsSlope, geo_.freq2WsIntercept());
    Q_EMIT wsReady(ws);
    Q_EMIT cnrReady(cnr);
    if (saveRoot)
        AcqSaver::saveRadialWind(*saveRoot, sessionDir, fileStem, AcqSaver::timeStem(collector->frameTime()),
                                 {{QStringLiteral("CDL"), {ws, cnr}}});

    // 3. 风廓线：本束进环 → 同步位为真就反演一次。形制与国实卡逐条相同（环长 / 不必清空的
    //    不变量 / 无云台时的两道防火墙），详注只写在 HfnlWorker::operator() 上方，此处不重复。
    //    本卡单通道，故只有一份环。
    ring_[ringW_] = {pose, ws};
    ringW_ = (ringW_ + 1) % WindProfile::kBeams;
    if (!sync)
        return;
    const auto profile = WindProfile::Calc(ring_, LidarQConfig::DBinDist); // 环以 span 交出，只看不拷
    if (!profile)
        return; // 几何退化（含"环里有无效朝向"那一支）
    const QDateTime now = collector->frameTime();
    Q_EMIT profileReady(now, profile->high, profile->hSpeed, profile->hDir);
    if (saveRoot)
        AcqSaver::saveWindProfile(*profile, now, *saveRoot, sessionDir, QStringLiteral("CDL"));
}

// 加宽即全部：本卡载荷是**主机序 quint16 裸数组**（参考工程只对帧头 qFromBigEndian，载荷
// memcpy 后直接当 quint16 用），无位域打包、无字节序转换；统一成 double 后交算法、图表与落盘。
template <LidarQGeometry Geometry>
inline QVector<double>
LidarQWorker<Geometry>::extractSpectrum(const QByteArray &frame, const int n)
{
    const auto *rawPtr = reinterpret_cast<const quint16 *>(frame.constData());
    QVector<double> arr(n);
    double *const out = arr.data();
#pragma omp parallel for
    for (int i = 0; i < n; ++i)
        out[i] = rawPtr[i];
    return arr;
}

class LidarQ450x200Worker final : public LidarQWorker<LidarQGeometry::Geo450x200>
{
    Q_OBJECT
Q_SIGNALS:
    void specReady(QVector<double> spec) final;
    void wsReady(QVector<double> ws) final;
    void cnrReady(QVector<double> cnr) final;
    void profileReady(QDateTime time, QVector<double> high, QVector<double> hSpeed, QVector<double> hDir) final;
};

class LidarQ640x128Worker final : public LidarQWorker<LidarQGeometry::Geo640x128>
{
    Q_OBJECT
Q_SIGNALS:
    void specReady(QVector<double> spec) final;
    void wsReady(QVector<double> ws) final;
    void cnrReady(QVector<double> cnr) final;
    void profileReady(QDateTime time, QVector<double> high, QVector<double> hSpeed, QVector<double> hDir) final;
};
