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
#include <QVector>
#include <Qt>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "Device/Pcap/hfnlDAQ/HfnlTask.h" // 谱维度 / 频率↔风速 / 门↔距离（同夹型号件：帧常量并在 HfnlTask 类内）
#include "Algorithm/GaussFit.h"
#include "Algorithm/WindProfile.h"
#include "FrameProcessor/FrameSaver.h"
#include "FrameProcessor/ProcessTask.h"
#include "QCP2DBase.h"
#include "VTK3DController.h"
#include "WindBarbChart.h"

// ============================================================
// FrameWorker — worker 线程承载者：状态 + 处理逻辑（对齐 Session 模式）
//
// 在 worker 线程内创建（FrameProcessor::run() 体内 new），亲和性天然是 worker
// 线程，**无 moveToThread**。以自身为 invokeMethod 锚点投递事件——「run() 体内建的
// 对象天然 worker 亲和」与 Handle 层 Session 由 run() 建同构。
//
// 持 widget 引用（主线程对象，worker 通过引用读指针调 invokeMethod 投事件到 GUI，
// 合法——只读指针、不访问 widget 内部状态）。风廓线累积器是 worker 私有状态，无锁。
// ============================================================
class FrameWorker : public QObject
{
    Q_OBJECT
public:
    explicit FrameWorker(VTK3DController &hom3D, VTK3DController &cdl3D,
                         QCP2DBase &hom2D, QCP2DBase &cdl2D,
                         WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                         QObject *parent = nullptr)
        : QObject(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D),
          homBarb_(homBarb), cdlBarb_(cdlBarb) {}

    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    void process(std::shared_ptr<const ProcessTask> task);

private:
    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractHOM(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractCDL(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset);

    using WindCNR = std::pair<std::shared_ptr<const QVector<double>>,
                              std::shared_ptr<const QVector<double>>>;

    static WindCNR computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
                                  const int &rows, const int &cols,
                                  const double &slope, const double &intercept);

    // ── 下游（主线程对象，worker 经引用读指针投事件）──
    VTK3DController &hom3D_;
    VTK3DController &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
    WindBarbChart &homBarb_; // HOM 风羽图（80 档 @150m）
    WindBarbChart &cdlBarb_; // CDL 风羽图（400 档 @60m）

    // ── 风廓线累积器（仅 worker 线程访问，无锁；每路一个 beam 列，按 ProfilePhase 累积：
    //    First 清+起 / Middle 续 / Last 反演后整体 move 空）。Input 自持 ws → 无需平行数组兜寿命。
    QVector<WindProfile::Input> homBeams_; // HOM 各波束（方位/高度/径向风速）
    QVector<WindProfile::Input> cdlBeams_; // CDL 各波束
};

// ============================================================
// FrameWorker — inline 实现
// ============================================================

// [worker 线程] 真正的处理逻辑。
//
// 边算边推：每算出一项就 invokeMethod 排到 GUI，task 本地也存一份
// —— shared_ptr 的 refcount 让 lambda 和 task 互不干扰。
//
// 顺序：
//   1. extractHOM   → 3D HOM     → homSpec
//   2. extractCDL   → 3D CDL     → cdlSpec
//   3. WindCNR(HOM) → 2D HOM ×2  → homWS / homCNR
//   4. WindCNR(CDL) → 2D CDL ×2  → cdlWS / cdlCNR
//   5. 落盘原始帧 + 径向风
//   6. 按 task->profilePhase 累积三条平行数组：None 不入组 / First 清空后入 / Middle 续入 /
//      Last 入组并就地反演两通道（move 出 batch → 喂图 + 按 task->save 落盘）。前 1-5 步与
//      phase 无关，所有帧都做（实时显示 + 落盘）。
inline void FrameWorker::process(std::shared_ptr<const ProcessTask> task)
{
    if (!task || !task->rawFrame)
        return; // 防御：空帧丢弃（风廓线改由 Last 帧的 phase 触发，不再靠 nullptr 标记）

    using DC = HfnlTask; // 帧常量已并入 HfnlTask 类（namespace 别名随之换 using）
    // 0. 落盘原始帧
    FrameSaver::saveRawFrame(task);

    // 1. HOM 3D 谱 → 推 GUI → 异步落盘（立刻起线程，不等后续计算）
    const auto homSpec = extractHOM(task->rawFrame, DC::homSpecElement, DC::homSpecElementIndex);
    QMetaObject::invokeMethod(&hom3D_, [&w = hom3D_, homSpec]
                              { w.updateSpectrum(homSpec); }, Qt::QueuedConnection);
    FrameSaver::saveSpec(task, homSpec, QStringLiteral("HOM"));

    // 2. CDL 3D 谱
    const auto cdlSpec = extractCDL(task->rawFrame, DC::cdlSpecElement, DC::cdlSpecElementIndex);
    QMetaObject::invokeMethod(&cdl3D_, [&w = cdl3D_, cdlSpec]
                              { w.updateSpectrum(cdlSpec); }, Qt::QueuedConnection);
    FrameSaver::saveSpec(task, cdlSpec, QStringLiteral("CDL"));

    // 3. HOM 2D 风速 + CNR
    const auto [homWS, homCNR] = computeWindCNR(homSpec, DC::homSpecDbin, DC::homSpecFreq,
                                                DC::homFreq2WsSlope, DC::homFreq2WsIntercept);
    QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, homWS]
                              { w.updateWS(homWS); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, homCNR]
                              { w.updateCNR(homCNR); }, Qt::QueuedConnection);

    // 4. CDL 2D 风速 + CNR
    const auto [cdlWS, cdlCNR] = computeWindCNR(cdlSpec, DC::cdlSpecDbin, DC::cdlSpecFreq,
                                                DC::cdlFreq2WsSlope, DC::cdlFreq2WsIntercept);
    QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cdlWS]
                              { w.updateWS(cdlWS); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cdlCNR]
                              { w.updateCNR(cdlCNR); }, Qt::QueuedConnection);

    // 5. 落盘径向风
    FrameSaver::saveRadialWind(task, homWS, homCNR, cdlWS, cdlCNR);

    // 6. 风廓线累积（按 phase）。None 帧（单轴 / DAQ 测试）到此为止，不入组、不反演。
    //    profile 相位下 task->dir 必有值（None 才无方向，已被 RUNManager 隔离），故直接解引用。
    switch (task->profilePhase)
    {
    case ProfilePhase::None:
        break;
    case ProfilePhase::First:
        homBeams_.clear(); // 开新组：先清旧累积（含上一轮被取消遗留的半组）
        cdlBeams_.clear();
        homBeams_.push_back({*task->dir, homWS});
        cdlBeams_.push_back({*task->dir, cdlWS});
        break;
    case ProfilePhase::Middle:
        homBeams_.push_back({*task->dir, homWS});
        cdlBeams_.push_back({*task->dir, cdlWS});
        break;
    case ProfilePhase::Last:
        homBeams_.push_back({*task->dir, homWS});
        cdlBeams_.push_back({*task->dir, cdlWS});

        // 一组齐 → 两通道各自把自己的 beam 列 move 进 WindProfile::Calc（用完即弃）。时间键传
        // sessionTime 整个对象（本轮共用，与落盘 sessionDir 一致），由 chart 自己转 secs。
        if (auto result = WindProfile::Calc(std::move(homBeams_), DC::homDBinDist))
        {
            QMetaObject::invokeMethod(&homBarb_,
                                      [&w = homBarb_, t = task->sessionTime, h = result->high, s = result->hSpeed, d = result->hDir]
                                      { w.appendColumn(t, h, s, d); }, Qt::QueuedConnection);
            if (task->save) // 落盘仅在采集落盘开启时；测试 / 不落盘采集只看不存
                FrameSaver::saveWindProfile(std::move(result), task->sessionDir(), QStringLiteral("HOM"));
        }
        if (auto result = WindProfile::Calc(std::move(cdlBeams_), DC::cdlDBinDist))
        {
            QMetaObject::invokeMethod(&cdlBarb_,
                                      [&w = cdlBarb_, t = task->sessionTime, h = result->high, s = result->hSpeed, d = result->hDir]
                                      { w.appendColumn(t, h, s, d); }, Qt::QueuedConnection);
            if (task->save)
                FrameSaver::saveWindProfile(std::move(result), task->sessionDir(), QStringLiteral("CDL"));
        }
        break;
    }
}

inline vtkSmartPointer<vtkUnsignedLongLongArray>
FrameWorker::extractHOM(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset)
{
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame->constData()) + offset;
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
FrameWorker::extractCDL(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset)
{
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame->constData()) + offset;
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

// 信号功率 = sqrt(2π)·|A·w|；噪声 = |d|·cols；CNR = 10·log10(signal/noise)。
inline FrameWorker::WindCNR
FrameWorker::computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
                               const int &rows, const int &cols,
                               const double &slope, const double &intercept)
{
    constexpr double kPi = 3.14159265358979323846; // 原 M_PI，换 constexpr 避免宏污染
    const quint64 *buf = spec->GetPointer(0);
    auto ws = std::make_shared<QVector<double>>(rows);
    auto cnr = std::make_shared<QVector<double>>(rows);
#pragma omp parallel for
    for (int row = 0; row < rows; ++row)
    {
        const quint64 *rowBuf = buf + row * cols;
        const GaussFit::Params p = GaussFit(rowBuf, cols).params; // 构造即拟合，取参数
        const double signal = std::sqrt(2.0 * kPi) * std::abs(p.A * p.w);
        const double noise = std::abs(p.d) * cols;
        (*ws)[row] = p.x0 * slope + intercept;
        (*cnr)[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
    }
    return {ws, cnr}; // 隐式 shared<QVector> → shared<const QVector>
}

// ============================================================
// FrameProcessor — 频谱处理 + 风廓线累积 + 数据汇（六图）拥有者（header-only）
//
// 线程模型（对齐 Session 模式，零 moveToThread）：
//   · FrameProcessor 继承 QThread 并**重写 run()**：worker 在 run() 体内（即 worker
//     线程内）由局部 shared_ptr 持有 → 亲和性天然正确，零 moveToThread、零裸 new/delete；
//     随后 exec() 起事件循环；析构 quit() 令 exec() 返回，run() 退出时局部 shared_ptr
//     RAII 析构 worker（在 worker 线程内）。生与灭都在同一个 run() 栈帧，干净对称。
//   · 投递走**纯信号与槽**：FrameProcessor 的 submit 直接就是信号（不再有转发方法），run()
//     建好 worker 后用 **PMF + QueuedConnection** 把它接到 FrameWorker::process（receiver=
//     worker）。外部 processor_.submit(task) 即触发发射；跨线程派发由连接负责，寿命由
//     "receiver 析构即自动断连"兜底——既无 invokeMethod/lambda、也无 worker_ 观测成员，更不必
//     操心捕获引用悬空。worker 未建 / 已亡时发射即 no-op。能这么写的前提：receiver 现在是真正
//     的 QObject 槽载体（FrameWorker），不再是当初"锚点是裸 QObject、必须 lambda 包一层"的局面。
//   · process 串行执行，风廓线累积器是 worker 私有状态，无锁。
//
// 所有权树：HfnlDAQ（型号模块）→ FrameProcessor →（run() 局部 shared_ptr）→ FrameWorker；
// RUNManager 只经 installProcessor 的指针观测口投帧（本类随卡走，是型号知识，故住 hfnlDAQ/）。
// ============================================================
class FrameProcessor : public QThread
{
    Q_OBJECT
public:
    // 拥有全部六路数据汇（谱的消费端一体：算 + 汇 + 图）：3D 控制器 ×2 + 2D 风速|CNR ×2 +
    // 风羽图 ×2，量程/维度全部由同夹 HfnlTask 常量装配注入（基类 + 传参创建实例——ChartWidget
    // 层对型号零认知，AppConfig 不再插手型号内参数）。型号模块（HfnlDAQ）只经访问器把 widget
    // 挂上宿主 Tab，不拥有图。本类 GUI 线程构造 → 图表天然 GUI 亲和；worker 只经引用 invokeMethod 喂。
    explicit FrameProcessor(const std::function<void(const QString &)> &showMsg, QObject *parent = nullptr)
        : QThread(parent),
          hom3D_(VTK3DConfig{0, HfnlTask::homSpecDbin, 0, HfnlTask::homSpecFreq,
                             HfnlTask::kPlt3dValMin, HfnlTask::kPlt3dValMax}, showMsg),
          cdl3D_(VTK3DConfig{0, HfnlTask::cdlSpecDbin, 0, HfnlTask::cdlSpecFreq,
                             HfnlTask::kPlt3dValMin, HfnlTask::kPlt3dValMax}, showMsg),
          hom2D_{{HfnlTask::homSpecDbin, HfnlTask::homDBinDist},
                 HfnlTask::kPlt2dDistMin, HfnlTask::kPlt2dHomDistMax,
                 HfnlTask::kPlt2dWsMin, HfnlTask::kPlt2dWsMax,
                 HfnlTask::kPlt2dCnrMin, HfnlTask::kPlt2dCnrMax, showMsg},
          cdl2D_{{HfnlTask::cdlSpecDbin, HfnlTask::cdlDBinDist},
                 HfnlTask::kPlt2dDistMin, HfnlTask::kPlt2dCdlDistMax,
                 HfnlTask::kPlt2dWsMin, HfnlTask::kPlt2dWsMax,
                 HfnlTask::kPlt2dCnrMin, HfnlTask::kPlt2dCnrMax, showMsg},
          homBarb_{{HfnlTask::homSpecDbin, HfnlTask::kBarbMaxColumns},
                   HfnlTask::kPlt2dHomDistMax, HfnlTask::homSpecDbin,
                   HfnlTask::homSpecDbin, showMsg},
          cdlBarb_{{HfnlTask::cdlSpecDbin, HfnlTask::kBarbMaxColumns},
                   HfnlTask::kPlt2dCdlDistMax, 100, HfnlTask::cdlSpecDbin, showMsg}
    {
        // 队列连接要 marshal 自定义参数类型——注册一次（Qt6 PMF connect 多半已自动注册，
        // 这里显式兜底，避免"Cannot queue arguments of type"运行期告警）。
        qRegisterMetaType<std::shared_ptr<ProcessTask>>();
        start(); // → run()：worker 线程内建 worker 并 exec()
    }

    ~FrameProcessor() override
    {
        quit(); // 令 run() 的 exec() 返回 → 局部 shared_ptr 析构 worker（连带自动断连）、线程收尾
        wait();
    }

    // 数据汇访问器：3D 控制器给 VTKTab 接渲染，2D/风羽 widget 给型号模块挂上宿主 Tab。
    // 全部按引用出借——图归本类拥有（与 worker 喂图引用同源，寿命由本类声明序统一保证）。
    [[nodiscard]] VTK3DController &hom3DController() { return hom3D_; }
    [[nodiscard]] VTK3DController &cdl3DController() { return cdl3D_; }
    [[nodiscard]] QCP2DBase &hom2D() { return hom2D_; }
    [[nodiscard]] QCP2DBase &cdl2D() { return cdl2D_; }
    [[nodiscard]] WindBarbChart &homBarb() { return homBarb_; }
    [[nodiscard]] WindBarbChart &cdlBarb() { return cdlBarb_; }

signals:
    // [任意线程入口] 投递信号即对外 API——信号是 public，外部 processor_.submit(task) 直接
    // 触发发射，无需再包一层转发方法。不阻塞调用方。
    // 风廓线触发不再靠 nullptr 标记：每个 task 自带 ProfilePhase，worker 在 Last 帧就地
    // move 出本组累积反演两通道（见 process()）。
    //
    // 跨线程路由 + 寿命兜底全交给 run() 里那条 QueuedConnection：本信号经它派发到 worker
    // 线程的 process；receiver=worker → ~FrameWorker 自动断连，worker 已亡 / 未建时发射即
    // no-op。纯信号与槽，无 invokeMethod / lambda / weak.lock。
    void submit(std::shared_ptr<const ProcessTask> task);

protected:
    // [worker 线程] worker 由局部 shared_ptr 唯一持有，活过整个 exec()；建好即把本对象的
    //   submitTask 信号用 **PMF + QueuedConnection** 接到 FrameWorker::process（receiver=
    //   worker → 跨线程投递，且 ~worker 自动断连）。exec() 退出后局部 shared_ptr 在本 worker
    //   线程内 RAII 析构 worker。全程无裸 new/delete、无 lambda、无悬空捕获之忧。
    void run() override
    {
        const auto worker = std::make_shared<FrameWorker>(hom3D_, cdl3D_, hom2D_, cdl2D_, homBarb_, cdlBarb_);
        const auto connection = connect(this, &FrameProcessor::submit, worker.get(), &FrameWorker::process,
                Qt::QueuedConnection);
        exec();
    }

private:
    // run() 在 ctor 之后异步执行，故下游要存成员供 worker 取用。
    // 六路数据汇全部**本类拥有**（值成员，GUI 线程内构造 → GUI 亲和；worker 经引用 invokeMethod
    // 投事件）。析构序：~FrameProcessor 先 quit+wait 停 worker，成员图表随后才亡——喂图引用
    // 与图同主，寿命结构性成立，不再依赖外部持有者的声明序契约。
    VTK3DController hom3D_;
    VTK3DController cdl3D_;
    QCP2DBase hom2D_;
    QCP2DBase cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;
};
