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
// 在 worker 线程内创建（HfnlProcessor::run() 体内），亲和性天然是 worker 线程，无
// moveToThread。持 widget 引用（主线程对象）：worker 只读指针调 invokeMethod 投事件到
// GUI，不访问 widget 内部状态。风廓线累积器是 worker 私有状态，无锁。
// ============================================================
class HfnlWorker : public QObject
{
    Q_OBJECT
public:
    // 算法常量（抽谱偏移 / 谱维度 / 物理换算）直读宪法 HfnlConfig——本类是型号夹居民。
    explicit HfnlWorker(VTK3DController &hom3D, VTK3DController &cdl3D,
                        QCP2DBase &hom2D, QCP2DBase &cdl2D,
                        WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                        QObject *parent = nullptr)
        : QObject(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D),
          homBarb_(homBarb), cdlBarb_(cdlBarb) {}

    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    // **收本卡的斗 + 同一束的云台斗 + 三样消费侧参数**（2026-09-06 起，取代原先"一只斗走天下"）：
    //   · collector —— 本卡这一帧（判空与取材归本槽自解，代客解引用禁令）；
    //   · pose —— 同一束的云台斗，**可空**（单卡测试没有云台）。空 = 朝向未知，该束照常出图
    //     落盘，只是进环时记一个无效朝向，反演那步自会因几何退化而拒绝；
    //   · save / sessionDir —— 落盘开关与本组会话目录（编排层算好，斗里不再背）；
    //   · sync —— 风廓线同步位：本束写进环之后，若为真就用环里 N 束反演一次。
    // 份额跨线程保活；斗上此时已无写者（判齐后 Handle worker 不再触斗），指示区自出生即 const。
    void process(std::shared_ptr<const HfnlCollector> collector,
                 std::shared_ptr<const GMBCollector> pose, bool save, QString sessionDir, bool sync);

private:
    // [仅 worker] 风廓线环：两通道各一份"最近 N 束"，共用一个写指针（两路同束同时写）。
    // 定长数组不是 vector：长度是常量，且"不必清空"那条不变量正建立在定长回绕上。
    std::array<WindProfile::Input, 4> homRing_{};
    std::array<WindProfile::Input, 4> cdlRing_{};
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
namespace
{
inline constexpr int kProfileBeams = 4; // 一组风廓线要几束（= 环长）
} // namespace

inline void HfnlWorker::process(const std::shared_ptr<const HfnlCollector> collector,
                                const std::shared_ptr<const GMBCollector> pose, const bool save,
                                const QString sessionDir, const bool sync)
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
    const Actuation dir = pose ? pose->measured() : Actuation{};
    homRing_[ringW_] = {dir, homWS};
    cdlRing_[ringW_] = {dir, cdlWS};
    ringW_ = (ringW_ + 1) % kProfileBeams;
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


// ============================================================
// HfnlProcessor — 频谱处理 + 风廓线累积 + 数据汇（六图）拥有者（header-only）。
//
// 线程模型（零 moveToThread）：
//   · 继承 QThread 重写 run()：worker 在 run() 体内由局部 shared_ptr 持有 → 亲和性天然
//     正确；随后 exec() 起事件循环；析构 quit() 令 exec() 返回，run() 退出时局部
//     shared_ptr 在 worker 线程内 RAII 析构 worker——生与灭都在同一个 run() 栈帧；
//   · 投递走纯信号与槽：submit 直接就是信号，run() 建好 worker 后 PMF + QueuedConnection
//     接到 HfnlWorker::process（receiver=worker）——跨线程派发由连接负责，寿命由"receiver
//     析构即自动断连"兜底，worker 未建 / 已亡时发射即 no-op；
//   · process 串行执行，风廓线累积器是 worker 私有状态，无锁。
//
// 所有权树：官邸 HfnlDevice（值持有本类，与设备同生）→ HfnlProcessor →（run() 局部
// shared_ptr）→ HfnlWorker。挂载归上层（AppWindow 经 processor() 取六个 widget addTab）；
// 投帧从官邸 onRX 判齐当场进来（submit 是 [任意线程入口] 信号，官邸在 [worker] 直发）。
// 本类随卡走，是型号知识，故住 hfnlDAQ/。
// ============================================================
class HfnlProcessor : public QThread
{
    Q_OBJECT
public:
    // 拥有全部六路数据汇（谱的消费端一体：算 + 汇 + 图）：3D 控制器 ×2 + 2D 风速|CNR ×2 +
    // 风羽图 ×2。量程/维度自读宪法 HfnlConfig 装配；跨通用边界处照旧结构体（VTK3DConfig 等
    // 由本类现填，ChartWidget 层对型号零认知、只见数值）。本类 GUI 线程构造 → 图表天然 GUI
    // 亲和；worker 只经引用 invokeMethod 喂。
    // 状态栏直收（本类是型号件，有资格依赖应用件）：std::function 的类型消除不发生在官邸→
    // 本类这道型号内边界，下沉到 ChartWidget 那道真正通用的边界（见 showMsgOf）。
    explicit HfnlProcessor(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QThread(parent),
          hom3D_(VTK3DConfig{0, HfnlConfig::homSpecDbin, 0, HfnlConfig::homSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, showMsgOf(statusBar)),
          cdl3D_(VTK3DConfig{0, HfnlConfig::cdlSpecDbin, 0, HfnlConfig::cdlSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, showMsgOf(statusBar)),
          hom2D_{{HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist},
                 HfnlConfig::plt2dDistMin, HfnlConfig::plt2dHomDistMax,
                 HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax,
                 HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax, showMsgOf(statusBar)},
          cdl2D_{{HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist},
                 HfnlConfig::plt2dDistMin, HfnlConfig::plt2dCdlDistMax,
                 HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax,
                 HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax, showMsgOf(statusBar)},
          homBarb_{{HfnlConfig::homSpecDbin, HfnlConfig::barbMaxColumns},
                   HfnlConfig::plt2dHomDistMax, HfnlConfig::homSpecDbin,
                   HfnlConfig::homSpecDbin, showMsgOf(statusBar)},
          cdlBarb_{{HfnlConfig::cdlSpecDbin, HfnlConfig::barbMaxColumns},
                   HfnlConfig::plt2dCdlDistMax, 100, HfnlConfig::cdlSpecDbin, showMsgOf(statusBar)},
          hom3DTab_(hom3D_), cdl3DTab_(cdl3D_)
    {
        // 队列连接要 marshal 自定义参数类型——注册一次（Qt6 PMF connect 多半已自动注册，
        // 这里显式兜底，避免"Cannot queue arguments of type"运行期告警）。QByteArray 是
        // Qt 内建 metatype，免注册。
        qRegisterMetaType<std::shared_ptr<const HfnlCollector>>();
        qRegisterMetaType<std::shared_ptr<const GMBCollector>>();
        start(); // → run()：worker 线程内建 worker 并 exec()
    }

    ~HfnlProcessor() override
    {
        quit(); // 令 run() 的 exec() 返回 → 局部 shared_ptr 析构 worker（连带自动断连）、线程收尾
        wait();
    }

    // 数据汇访问器：六个可挂载 widget（3D 上壳 VTKTab ×2 + 2D ×2 + 风羽 ×2）按引用出借给
    // 上层（AppWindow）addTab——图归本类拥有（与 worker 喂图引用同源，寿命由本类声明序统一
    // 保证；addTab reparent 不夺所有权，析构时自动从宿主摘除，无双删）。
    [[nodiscard]] VTKTab &hom3DTab() { return hom3DTab_; }
    [[nodiscard]] VTKTab &cdl3DTab() { return cdl3DTab_; }
    [[nodiscard]] QCP2DBase &hom2D() { return hom2D_; }
    [[nodiscard]] QCP2DBase &cdl2D() { return cdl2D_; }
    [[nodiscard]] WindBarbChart &homBarb() { return homBarb_; }
    [[nodiscard]] WindBarbChart &cdlBarb() { return cdlBarb_; }

signals:
    // [任意线程入口] 投递信号即对外 API——官邸的 onCollected 直接 submit(斗份额)，不阻塞
    // 调用方。**管线词汇即一只斗的份额**：参数与产物同住其中，官邸不拆包，取材归本层。
    // （协程那一侧收的正是同一份斗，两侧遂对称。）
    // 跨线程路由 + 寿命兜底全交给 run() 里那条 QueuedConnection：receiver=worker →
    // ~HfnlWorker 自动断连，worker 已亡 / 未建时发射即 no-op。
    void submit(std::shared_ptr<const HfnlCollector> collector,
                std::shared_ptr<const GMBCollector> pose, bool save, QString sessionDir, bool sync);

protected:
    // [worker 线程] worker 由局部 shared_ptr 唯一持有，活过整个 exec()；建好即把 submit
    // 信号 PMF + QueuedConnection 接到 HfnlWorker::process。exec() 退出后局部 shared_ptr
    // 在本 worker 线程内 RAII 析构 worker。全程无裸 new/delete、无悬空捕获之忧。
    void run() override
    {
        const auto worker = std::make_shared<HfnlWorker>(hom3D_, cdl3D_, hom2D_, cdl2D_,
                                                         homBarb_, cdlBarb_);
        const auto connection = connect(this, &HfnlProcessor::submit, worker.get(), &HfnlWorker::process,
                Qt::QueuedConnection);
        exec();
    }

private:
    // 状态栏 → 通用图表层回调的成形点：ChartWidget / Params 层对 AppStatusBar 零认知（通用
    // 件不许反向依赖应用件），std::function 的类型消除只发生在这道通用边界。捕获的是
    // statusBar 引用的对象（AppWindow 首成员），寿命盖过本类连同全部图表。
    [[nodiscard]] static std::function<void(const QString &)> showMsgOf(const AppStatusBar &statusBar)
    {
        return [&s = statusBar](const QString &m) { s.showMessage(m); };
    }

    // run() 在 ctor 之后异步执行，故下游要存成员供 worker 取用。
    // 六路数据汇全部本类拥有（值成员，GUI 线程内构造 → GUI 亲和；worker 经引用 invokeMethod
    // 投事件）。析构序：~HfnlProcessor 先 quit+wait 停 worker，成员图表随后才亡——喂图引用
    // 与图同主，寿命结构性成立。
    VTK3DController hom3D_;
    VTK3DController cdl3D_;
    QCP2DBase hom2D_;
    QCP2DBase cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;

    // 3D 上壳（按引用装配上面的控制器，声明在后 → 析构先亡）。
    VTKTab hom3DTab_;
    VTKTab cdl3DTab_;
};
