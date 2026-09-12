#pragma once
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QMetaObject>
#include <QString>
#include <QThread>
#include <array>
#include <QVector>
#include <Qt>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "Device/DAQWorker.h" // 族级帧处理契约（兼投递锚点）
#include "Algorithm/RadialWind.h"  // 谱 → 逐门径向风速/CNR（原本类私有静态，已归位算法层）
#include "Algorithm/WindProfile.h"
#include "Device/hfnlDAQ/HfnlRunSide.h" // 运行侧：谱维度/换算/量程 + 收集器 + 规格
#include "Device/Acq/AcqSaver.h"
#include "Device/GMBCollector.h" // 云台族收集器（本束的实测朝向） // 族级落盘：功率谱 / 径向风 / 风廓线（rawData 那条已处决）
#include "QCP2DBase.h"
#include "VTK3DController.h"
#include "VTKTab.h" // 3D 上壳（算 + 汇 + 图 + 上壳一体）
#include "Widgets/AppStatusBar.h" // showMessage（const 信号，跨线程安全）——本类直收状态栏
#include "WindBarbChart.h"

// ============================================================
// HfnlWorker — worker 线程承载者：状态 + 处理逻辑。
// 由官邸值持有，只被它的 `onFrame` 碰；而 `onFrame` 只在族层那条工作线程上跑，无
// moveToThread。持 widget 引用（主线程对象）：worker 只读指针调 invokeMethod 投事件到
// GUI，不访问 widget 内部状态。风廓线累积器是 worker 私有状态，无锁。
// ============================================================
class HfnlWorker final : public DAQWorker<HfnlCollector>
{
public:
    // 算法常量（抽谱偏移 / 谱维度 / 物理换算）直读宪法 HfnlConfig——本类是型号夹居民。
    explicit HfnlWorker(VTK3DController &hom3D, VTK3DController &cdl3D,
                        QCP2DBase &hom2D, QCP2DBase &cdl2D,
                        WindBarbChart &homBarb, WindBarbChart &cdlBarb)
        : hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D),
          homBarb_(homBarb), cdlBarb_(cdlBarb) {}

    // [工作线程] 真正的处理逻辑（边算边推）。实现见类外。
    // **本类不再是 QObject**（2026-09-12）：从前它靠信号槽收活，故得有 Q_OBJECT 与线程亲和；
    // 如今族层 `DAQDevice` 自带工作线程，官邸的 `onFrame` 在那条线程上直呼本口，收活这件事
    // 不再需要 Qt 的机制。喂图仍走 invokeMethod（图是主线程对象），那是另一回事。
    // **收本卡的斗 + 同一束的云台斗 + 三样消费侧参数**（2026-09-06 起，取代原先"一只斗走天下"）：
    //   · collector —— 本卡这一帧（判空与取材归本槽自解，代客解引用禁令）；
    //   · pose —— 同一束的云台斗，**可空**（单卡测试没有云台）。空 = 朝向未知，该束照常出图
    //     落盘，只是进环时记一个无效朝向，反演那步自会因几何退化而拒绝；
    //   · save / sessionDir —— 落盘开关与本组会话目录（编排层算好，斗里不再背）；
    //   · sync —— 风廓线同步位：本束写进环之后，若为真就用环里 N 束反演一次。
    // 份额跨线程保活；斗上此时已无写者（判齐后 Handle worker 不再触斗），指示区自出生即 const。
    void operator()(const std::shared_ptr<const HfnlCollector> &collector,
                    const std::shared_ptr<const GMBCollector> &pose, bool save,
                    const QString &sessionDir, bool sync) override;

private:
    // [仅 worker] 风廓线环：两通道各一份"最近 N 束"，共用一个写指针（两路同束同时写）。
    // 定长数组不是 vector：长度是常量，且"不必清空"那条不变量正建立在定长回绕上。
    std::array<WindProfile::Input, WindProfile::kBeams> homRing_{};
    std::array<WindProfile::Input, WindProfile::kBeams> cdlRing_{};
    int ringW_ = 0;

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractHOM(const QByteArray &frame, const int &n, const int &offset);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractCDL(const QByteArray &frame, const int &n, const int &offset);


    // ── 下游（主线程对象，worker 经引用读指针投事件）──
    VTK3DController &hom3D_;
    VTK3DController &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
    WindBarbChart &homBarb_; // HOM 风羽图（80 档 @150m）
    WindBarbChart &cdlBarb_; // CDL 风羽图（400 档 @60m）

};

// ============================================================
// HfnlWorker — inline 实现
// ============================================================

// [worker 线程] 真正的处理逻辑。
//
// 边算边推：每算出一项就 invokeMethod 排到 GUI，frame/meta 从斗里就地取出——帧/meta 皆值
// 语义 COW 浅拷，lambda 与本函数互不干扰。
//
// 顺序：
//   1. extractHOM   → 3D HOM     → homSpec（原始帧不再落盘，见 AcqSaver 类注）
//   2. extractCDL   → 3D CDL     → cdlSpec
//   3. RadialWind(HOM) → 2D HOM ×2  → homWS / homCNR
//   4. RadialWind(CDL) → 2D CDL ×2  → cdlWS / cdlCNR
//   5. 落盘径向风
//   （第 6 步"风廓线累积"已于 2026-09-05 随 ProfilePhase 摘除，见函数尾注。）
// ── 风廓线环：**长 N 的环形数组 + 同步位**（2026-09-06，取代原先 ProfilePhase 的三值相位）──
// 写指针每束前进一格、模 N 回绕；同步位为真即用环里现有的 N 束反演一次。
// **为什么不必清空**：每种任务的**首个同步位恰好落在第 N 次写入**（循环四轴同步在第 4 束；
// 蛇形是开头 1 束 + 循环里的 2、3、4，也是第 4 束），N 次写入进 N 格环，每一格都必然被本轮
// 覆盖过——上一轮写到哪儿、写了几束，一概无关。这条性质是 **RunPlan 构造出来的**，不是环自带
// 的：将来若有人加一种任务形状、首个同步位落在第 3 束，残留就会混进第一组。约束该钉在 RunPlan
// 上（首个 sync 的下标 ≥ N−1），不在这里补计数器。
// **为什么两次同步之间的 N 格恒是 N 个互异方位**：蛇形序列 1,(2,3,4,3,2,1)* 在两个端点同步，
// 两次同步之间恰好写 N−1 束，环有 N 格，活下来的那一格正好是另一个端点。循环四轴更直白：
// 每轮 N 束填满全环。
// **无云台的采集照写不误**（单卡测试）：pose 空 → 记一个无效朝向进环。两道防火墙兜着——其一
// 那种任务的同步位恒假、自己触发不了反演；其二 WindProfile::Calc 的伪逆奇异检查会挡下几何
// 退化的组。**第二道只挡退化、不挡"这格是不是真数据"**，主力是第一道加上面那条覆盖不变量。
inline void HfnlWorker::operator()(const std::shared_ptr<const HfnlCollector> &collector,
                                   const std::shared_ptr<const GMBCollector> &pose, const bool save,
                                   const QString &sessionDir, const bool sync)
{
    if (!collector)
        return; // 防御：空份额（判空归消费端）
    const QByteArray frame = collector->frame(); // COW 份额，零深拷
    if (frame.isEmpty())
        return; // 防御：空帧丢弃（风廓线由 Last 帧的 phase 触发，不靠空帧标记）

    // 目录名由编排层给（一组一个会话目录，同步之后换新的）；文件名来自这一帧的产物。
    const QString fileStem = AcqSaver::fileStem(collector->frameTime());

    // 1. HOM 3D 谱 → 推 GUI → 异步落盘（立刻起线程，不等后续计算）
    const auto homSpec = extractHOM(frame, HfnlConfig::homSpecElement, HfnlConfig::homSpecElementIndex);
    QMetaObject::invokeMethod(&hom3D_, [&w = hom3D_, homSpec]
                              { w.updateSpectrum(homSpec); }, Qt::QueuedConnection);
    if (save)
        AcqSaver::saveSpec(sessionDir, fileStem, homSpec, QStringLiteral("HOM"));

    // 2. CDL 3D 谱
    const auto cdlSpec = extractCDL(frame, HfnlConfig::cdlSpecElement, HfnlConfig::cdlSpecElementIndex);
    QMetaObject::invokeMethod(&cdl3D_, [&w = cdl3D_, cdlSpec]
                              { w.updateSpectrum(cdlSpec); }, Qt::QueuedConnection);
    if (save)
        AcqSaver::saveSpec(sessionDir, fileStem, cdlSpec, QStringLiteral("CDL"));

    // 3. HOM 2D 风速 + CNR
    const auto [homWS, homCNR] = RadialWind::Calc(homSpec, HfnlConfig::homSpecDbin, HfnlConfig::homSpecFreq,
                                                 HfnlConfig::homFreq2WsSlope, HfnlConfig::homFreq2WsIntercept);
    QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, homWS]
                              { w.updateWS(homWS); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, homCNR]
                              { w.updateCNR(homCNR); }, Qt::QueuedConnection);

    // 4. CDL 2D 风速 + CNR
    const auto [cdlWS, cdlCNR] = RadialWind::Calc(cdlSpec, HfnlConfig::cdlSpecDbin, HfnlConfig::cdlSpecFreq,
                                                 HfnlConfig::cdlFreq2WsSlope, HfnlConfig::cdlFreq2WsIntercept);
    QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cdlWS]
                              { w.updateWS(cdlWS); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cdlCNR]
                              { w.updateCNR(cdlCNR); }, Qt::QueuedConnection);

    // 5. 落盘径向风
    // 通道顺序 CDL 在前、HOM 在后——沿用改造前的 JSON 字段顺序，下游解析脚本不必改。
    if (save)
        AcqSaver::saveRadialWind(sessionDir, fileStem, AcqSaver::timeStem(collector->frameTime()),
                                 {{QStringLiteral("CDL"), {cdlWS, cdlCNR}},
                                  {QStringLiteral("HOM"), {homWS, homCNR}}});

    // 6. 风廓线：本束进环 → 同步位为真就反演一次（2026-09-06 重接，来路见本函数上方的环注）。
    //    朝向取**云台斗的实测作动量**——那是云台的产物，从前经采集卡的 meta 传是错层。
    const std::vector<double> dir = pose ? pose->measured() : std::vector<double>{};
    homRing_[ringW_] = {dir, homWS};
    cdlRing_[ringW_] = {dir, cdlWS};
    ringW_ = (ringW_ + 1) % WindProfile::kBeams;
    if (!sync)
        return;
    // 环是"最近 N 束"的裸快照，Calc 按值收（move 入）——各 ws 是 COW 份额，拷的是引用计数。
    const auto homProfile = WindProfile::Calc(QVector<WindProfile::Input>(homRing_.cbegin(), homRing_.cend()),
                                              HfnlConfig::homDBinDist);
    const auto cdlProfile = WindProfile::Calc(QVector<WindProfile::Input>(cdlRing_.cbegin(), cdlRing_.cend()),
                                              HfnlConfig::cdlDBinDist);
    const QDateTime now = collector->frameTime(); // 一组以末束的帧时刻为准
    if (homProfile)
    {
        QMetaObject::invokeMethod(&homBarb_, [&w = homBarb_, now, r = *homProfile]
                                  { w.appendColumn(now, r.high, r.hSpeed, r.hDir); }, Qt::QueuedConnection);
        if (save)
            AcqSaver::saveWindProfile(*homProfile, sessionDir, QStringLiteral("HOM"));
    }
    if (cdlProfile)
    {
        QMetaObject::invokeMethod(&cdlBarb_, [&w = cdlBarb_, now, r = *cdlProfile]
                                  { w.appendColumn(now, r.high, r.hSpeed, r.hDir); }, Qt::QueuedConnection);
        if (save)
            AcqSaver::saveWindProfile(*cdlProfile, sessionDir, QStringLiteral("CDL"));
    }
}

inline vtkSmartPointer<vtkUnsignedLongLongArray>
HfnlWorker::extractHOM(const QByteArray &frame, const int &n, const int &offset)
{
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame.constData()) + offset;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i)
    {
        const quint64 raw = qbswap(rawPtr[i]);
        const auto raw1 = static_cast<uint32_t>(raw >> 21 & 0x1FFFFFULL);
        const auto raw2 = static_cast<uint32_t>(raw & 0x1FFFFFULL);
        const qint64 val1 = static_cast<int>(raw1 << 11) >> 11;
        const qint64 val2 = static_cast<int>(raw2 << 11) >> 11;
        out[i] = val1 * val1 + val2 * val2;
    }
    return arr;
}

inline vtkSmartPointer<vtkUnsignedLongLongArray>
HfnlWorker::extractCDL(const QByteArray &frame, const int &n, const int &offset)
{
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame.constData()) + offset;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i)
    {
        out[i] = qbswap(rawPtr[i]) & 0x3FFFFFFFFFFULL;
    }
    return arr;
}
