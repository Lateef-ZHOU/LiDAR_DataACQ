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
#include "WindBarbChart.h"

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
                         WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                         QObject *parent = nullptr)
        : QObject(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D),
          homBarb_(homBarb), cdlBarb_(cdlBarb) {}

    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    void process(std::shared_ptr<const ProcessTask> task);

private:
    // [worker] 一组波束齐了（Last 帧触发）：两通道各反演一次（save 取自本组帧，同轮一致）。
    void flushProfiles();

    // [worker] 一个通道的风廓线：通用反演 + invokeMethod 喂风羽图（总是）+ 异步落盘（仅 save）。
    //   wsField 选 WindProfFrame 的 homWS / cdlWS；gateSpacing 须与该通道门距一致（HOM 150 / CDL 60）。
    void tryProfile(const QVector<WindProfFrame> &batch,
                    ProcessTask::WindVecPtr WindProfFrame::*wsField, double gateSpacing,
                    WindBarbChart &chart, const QString &tag, const QString &sessionDir,
                    double timeKey, bool save);

    // 通用风廓线反演：从每个轴取选定通道的径向风速组束，喂 CalcWindProfile。
    [[nodiscard]] static std::unique_ptr<const LidarToolkit::WindProfileResult>
    computeWindProfile(const QVector<WindProfFrame> &axes,
                       ProcessTask::WindVecPtr WindProfFrame::*wsField, double gateSpacing);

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
    WindBarbChart &homBarb_; // HOM 风羽图（80 档 @150m）
    WindBarbChart &cdlBarb_; // CDL 风羽图（400 档 @60m）

    // ── 风廓线累积器（仅 worker 线程访问，无锁；按 ProfilePhase 累积：First 清+起 / Middle 续 /
    //    Last 反演后 move 空）──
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
//   5. 落盘原始帧 + 径向风
//   6. 按 task->profilePhase 累积 windBuf_：None 不入组 / First 清空后入 / Middle 续入 /
//      Last 入组并反演（flushProfiles）。前 1-5 步与 phase 无关，所有帧都做（实时显示 + 落盘）。
inline void FrameWorker::process(std::shared_ptr<const ProcessTask> task)
{
    if (!task || !task->rawFrame)
        return; // 防御：空帧丢弃（风廓线改由 Last 帧的 phase 触发，不再靠 nullptr 标记）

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

    // 5. 落盘原始帧 + 径向风
    FrameSaver::saveRawFrame(task);
    FrameSaver::saveRadialWind(task, homWS, homCNR, cdlWS, cdlCNR);

    // 6. 风廓线累积（按 phase）。None 帧（单轴 / DAQ 测试）到此为止，不入组、不反演。
    switch (task->profilePhase)
    {
    case ProfilePhase::None:
        break;
    case ProfilePhase::First:
        windBuf_.clear(); // 开新组：先清旧累积（含上一轮被取消遗留的半组）
        windBuf_.push_back({task, homWS, cdlWS});
        break;
    case ProfilePhase::Middle:
        windBuf_.push_back({task, homWS, cdlWS});
        break;
    case ProfilePhase::Last:
        windBuf_.push_back({task, homWS, cdlWS});
        flushProfiles(); // 一组齐了 → 两通道反演
        break;
    }
}

// [worker] Last 帧：本组波束齐，两通道各反演一次（仅高度门距不同）。save 取自本组首帧（同轮一致）。
inline void FrameWorker::flushProfiles()
{
    if (windBuf_.isEmpty())
        return;
    const auto batch = std::move(windBuf_); // move 走 → windBuf_ 清空，下组 First 再起
    const ProcessTask &t0 = *batch.front().task;
    const QString sessionDir = t0.sessionDir();
    const auto timeKey = static_cast<double>(t0.sessionTime.toSecsSinceEpoch());
    const bool save = t0.save;
    namespace DC = AppConfig::DataProcessConfig;
    tryProfile(batch, &WindProfFrame::homWS, DC::homDBinDist, homBarb_, QStringLiteral("HOM"), sessionDir, timeKey, save);
    tryProfile(batch, &WindProfFrame::cdlWS, DC::cdlDBinDist, cdlBarb_, QStringLiteral("CDL"), sessionDir, timeKey, save);
}

// [worker] 一个通道：反演 → 喂图（总是，COW 拷贝数组进队列）→ 落盘（仅 save，所有权移交 saver）。
inline void FrameWorker::tryProfile(const QVector<WindProfFrame> &batch,
                                    ProcessTask::WindVecPtr WindProfFrame::*wsField, double gateSpacing,
                                    WindBarbChart &chart, const QString &tag,
                                    const QString &sessionDir, double timeKey, bool save)
{
    auto result = computeWindProfile(batch, wsField, gateSpacing);
    if (!result)
        return;
    // 喂风羽图（不论是否落盘——实时显示）：捕获 high/hSpeed/hDir 的 COW 拷贝（浅拷，只读，安全）。
    QMetaObject::invokeMethod(&chart,
                              [&w = chart, timeKey, h = result->high, s = result->hSpeed, d = result->hDir]
                              { w.appendColumn(timeKey, h, s, d); }, Qt::QueuedConnection);
    if (save) // 落盘仅在采集落盘开启时；测试 / 不落盘采集只看不存
        FrameSaver::saveWindProfile(std::move(result), sessionDir, tag);
}

// 通用反演：每个轴一束（世界系方位角/高度角 + 选定通道径向风速）。N<4 由 CalcWindProfile 判空。
//   gateSpacing 必须与 wsField 选中的通道门距一致（HOM 150 / CDL 60），否则高度刻度全错。
inline std::unique_ptr<const LidarToolkit::WindProfileResult>
FrameWorker::computeWindProfile(const QVector<WindProfFrame> &axes,
                                ProcessTask::WindVecPtr WindProfFrame::*wsField, double gateSpacing)
{
    if (axes.size() < 4)
        return nullptr;

    QList<LidarToolkit::WindProfileInput> beams;
    beams.reserve(static_cast<qsizetype>(axes.size()));
    for (const auto &wf : axes)
    {
        const ProcessTask::WindVecPtr &ws = wf.*wsField;
        if (!wf.task->hasDir() || !ws)
            return nullptr;
        beams.append({*wf.task->azimuth, *wf.task->elevation, ws.get()});
    }
    return LidarToolkit::CalcWindProfile(beams, gateSpacing);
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
                            WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                            QObject *parent = nullptr)
        : QThread(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D),
          homBarb_(homBarb), cdlBarb_(cdlBarb)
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
        const auto worker = std::make_shared<FrameWorker>(hom3D_, cdl3D_, hom2D_, cdl2D_, homBarb_, cdlBarb_);
        const auto connection = connect(this, &FrameProcessor::submit, worker.get(), &FrameWorker::process,
                Qt::QueuedConnection);
        exec();
    }

private:
    // run() 在 ctor 之后异步执行，故 6 个 widget 引用要存成员供其取用。
    VTK3DBase &hom3D_;
    VTK3DBase &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
    WindBarbChart &homBarb_;
    WindBarbChart &cdlBarb_;
};
