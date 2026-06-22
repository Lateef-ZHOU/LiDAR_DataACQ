#pragma once
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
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

#include "AppConfig.h"
#include "FrameProcessor/FrameSaver.h"
#include "FrameProcessor/ProcessTask.h"
#include "LidarToolkit.h"
#include "QCP2DBase.h"
#include "VTK3DBase.h"

// ============================================================
// FrameWorker — worker 线程承载者：状态 + 处理逻辑（对齐 Session 模式）
//
// 在 worker 线程内创建（FrameProcessor::run() 体内 new），亲和性天然是 worker
// 线程，**无 moveToThread**。以自身为 invokeMethod 锚点投递事件——与 SerialSession
// 以 QSerialPort 自身为锚点同构。
//
// 持 widget 引用（主线程对象，worker 通过引用读指针调 invokeMethod 投事件到 GUI，
// 合法——只读指针、不访问 widget 内部状态）。windBuf_ 是 worker 私有状态，无锁。
// ============================================================
class FrameWorker : public QObject
{
    Q_OBJECT
public:
    explicit FrameWorker(VTK3DBase &hom3D, VTK3DBase &cdl3D,
                         QCP2DBase &hom2D, QCP2DBase &cdl2D,
                         QObject *parent = nullptr)
        : QObject(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D) {}

    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    void process(std::shared_ptr<const ProcessTask> task);

private:
    [[nodiscard]] static std::unique_ptr<const LidarToolkit::WindProfileResult>
    computeWindProfile(QVector<WindProfFrame> axes);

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
    VTK3DBase &hom3D_;
    VTK3DBase &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;

    // ── 风廓线累积器（仅 worker 线程访问，无锁；按轮累积，submit(nullptr) flush）──
    QVector<WindProfFrame> windBuf_;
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
//   5. 经纬度填充（来源待定）
//   6. 三类产物各自起线程落盘 + 入 windBuf_（组装为 WindProfFrame）
inline void FrameWorker::process(std::shared_ptr<const ProcessTask> task)
{
    if (!task || !task->rawFrame)
    {
        if (windBuf_.isEmpty())
            return;
        auto batch = std::move(windBuf_);
        const QString sessionDir = batch.front().task->sessionDir();
        auto result = computeWindProfile(std::move(batch));
        if (result)
            FrameSaver::saveWindProfile(std::move(result), sessionDir);
        return;
    }

    namespace DC = AppConfig::DataProcessConfig;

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

    // 5. 落盘原始帧 + 径向风 + 入 windBuf_
    FrameSaver::saveRawFrame(task);
    FrameSaver::saveRadialWind(task, homWS, homCNR, cdlWS, cdlCNR);

    windBuf_.push_back({task, homWS, cdlWS});
}

inline std::unique_ptr<const LidarToolkit::WindProfileResult>
FrameWorker::computeWindProfile(QVector<WindProfFrame> axes)
{
    if (axes.size() < 4)
        return nullptr;

    // 取 **CDL 通道**反演（远距）。每个轴一束：世界系方位角/高度角（上层 RUNManager 在
    // submit 前按 RunPlan 反推填进 task）+ 该轴的 CDL 径向风速廓线。N<4 由 CalcWindProfile 内部判空。
    QList<LidarToolkit::WindProfileInput> beams;
    beams.reserve(static_cast<qsizetype>(axes.size()));
    for (const auto &wf : axes)
    {
        if (!wf.task->hasDir() || !wf.cdlWS)
            return nullptr;
        beams.append({*wf.task->azimuth, *wf.task->elevation, wf.cdlWS.get()});
    }
    return LidarToolkit::CalcWindProfile(beams, AppConfig::DataProcessConfig::cdlDBinDist);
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
        const auto init = LidarToolkit::EstimateInitialParams(rowBuf, cols);
        const auto result = LidarToolkit::GaussFitLM(rowBuf, cols, init);
        const double signal = std::sqrt(2.0 * kPi) * std::abs(result.params.A * result.params.w);
        const double noise = std::abs(result.params.d) * cols;
        (*ws)[row] = result.params.x0 * slope + intercept;
        (*cnr)[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
    }
    return {ws, cnr}; // 隐式 shared<QVector> → shared<const QVector>
}

// ============================================================
// FrameProcessor — 频谱处理 + 风廓线累积 + 下游分发（header-only）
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
//   · process 串行执行，windBuf_ 是 worker 私有状态，无锁。
//
// 所有权树：RUNManager → FrameProcessor →（run() 局部 shared_ptr）→ FrameWorker。
// ============================================================
class FrameProcessor : public QThread
{
    Q_OBJECT
public:
    explicit FrameProcessor(VTK3DBase &hom3D, VTK3DBase &cdl3D,
                            QCP2DBase &hom2D, QCP2DBase &cdl2D,
                            QObject *parent = nullptr)
        : QThread(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D)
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

signals:
    // [任意线程入口] 投递信号即对外 API——信号是 public，外部 processor_.submit(task) 直接
    // 触发发射，无需再包一层转发方法。不阻塞调用方。
    // 传 nullptr = 轮末标记：worker 把本轮已缓存的帧整批 move 出去试算风廓线
    // （tryCalcWindProfile）。采集协程一轮目标走完投一个 nullptr 即可触发计算。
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
        const auto worker = std::make_shared<FrameWorker>(hom3D_, cdl3D_, hom2D_, cdl2D_);
        const auto connection = connect(this, &FrameProcessor::submit, worker.get(), &FrameWorker::process,
                Qt::QueuedConnection);
        exec();
    }

private:
    // run() 在 ctor 之后异步执行，故 4 个 widget 引用要存成员供其取用。
    VTK3DBase &hom3D_;
    VTK3DBase &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
};
