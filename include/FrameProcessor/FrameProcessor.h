#pragma once
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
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
#include "LidarToolkit.h"
#include "QCP2DBase.h"
#include "VTK3DBase.h"

// ============================================================
// ProcessTask — Processor 填，Saver / windBuf_ 借用
//
// 智能指针选型说明（为什么是 shared 不是 unique）：
//   process() 里每填好一项就 emit-style 推 widget —— widget invoke 进 GUI
//   后异步执行，lambda 持一份；task 本地还要持一份给后续 saver / windBuf
//   消费。这是天生的多 holder 时段。unique 的话要么 invoke 同步阻塞、要么
//   绕"const ref + 本地 move"等丑陋手法。shared_ptr 一把抹平。
//
// vtkSmartPointer 本就 refcount 共享，跟 shared_ptr 模型一致。
//
// 字段分两段：
//   · const 输入段：rawFrame / save / sessionTime / frameTime /
//     submitterTag —— 构造时锁定，整个生命周期不可重新指向 / 不可改值。
//   · mutable 产物段：3D 功率谱 / 2D 风速谱 / 2D CNR 谱 / 经纬度
//     —— 智能指针可重新指向（Processor 写一次），所指数据 pointee const。
// ============================================================
class ProcessTask
{
public:
    using RawFramePtr = std::shared_ptr<const QByteArray>;
    // 注意：SpecPtr 的 pointee 非 const。VTK 的 vtkSmartPointer<const T> 无法
    // 赋值（其 operator= 会把 const T* 喂给 vtkSmartPointerBase 的非 const
    // 形参，编译不过），所以 pointee-const 在 VTK 这条线根本表达不出来。
    // 对下游的只读保证靠 const ProcessTask&（不能 reseat 智能指针）；pointee
    // 本身因 GetPointer 非 const 而无法封死，是 VTK 的固有漏洞，认了。
    using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
    using WindVecPtr = std::shared_ptr<const QVector<double>>; // 这条 shared_ptr 真能锁 pointee

    ProcessTask(RawFramePtr rawFrame,
                bool save,
                QDateTime sessionTime,
                QString submitterTag,
                QDateTime frameTime = QDateTime::currentDateTime())
        : rawFrame(std::move(rawFrame)),
          save(save),
          sessionTime(std::move(sessionTime)),
          frameTime(std::move(frameTime)),
          submitterTag(std::move(submitterTag))
    {
    }

    // ── 不可变输入 ────────────────────────────────────────
    const RawFramePtr rawFrame;
    const bool save;
    const QDateTime sessionTime;
    const QDateTime frameTime;
    const QString submitterTag; // 任务下达方指纹，分文件保存用

    // ── Processor 填一次的产物，Saver / widget 只读 ──────
    SpecPtr homSpec;
    SpecPtr cdlSpec;
    WindVecPtr homWS;
    WindVecPtr cdlWS;
    WindVecPtr homCNR;
    WindVecPtr cdlCNR;
    std::optional<double> azimuth;   ///< 世界系方位角（°，真北顺时针）
    std::optional<double> elevation; ///< 世界系高度角（°）

    [[nodiscard]] bool hasDir() const noexcept
    {
        return azimuth.has_value() && elevation.has_value();
    }
};

// ============================================================
// FrameProcessor — 频谱处理 + 风廓线累积 + 下游分发（header-only）
//
// 线程模型：QObject + 自家 QThread + Qt 事件循环。
//   · 本体是 QObject（无 parent —— moveToThread 要求对象无父）；ctor 在主
//     线程跑，把自己 moveToThread(&thread_) 到内部那条 worker 线程，再
//     thread_.start() 拉起默认事件循环。
//   · submit() 任意线程入，invokeMethod(this, …, QueuedConnection) 把活儿
//     投进 worker 的事件循环。事件循环天生 FIFO，process() 一个接一个串行
//     执行 —— windBuf_ 这类状态变量只被 worker 线程摸，无需任何锁。
//   · 析构在主线程：thread_.quit() + wait() 收尾。
//
// 为什么是事件循环而不是手搓 producer-consumer 队列？
//   风廓线移位寄存器是 Processor 自己的状态。事件循环本来就是一个经过千锤
//   百炼的 FIFO 队列 + 串行执行器，拿来即用、语义清楚；手搓 QMutex +
//   QWaitCondition 是在重新发明它，还多一份出错面。
//
// 为什么不是 moveToThread(this)（QThread 子类自移）？
//   那个反模式里 this 既是被移动对象又是目标线程，构造期线程归属拧巴。这里
//   thread_ 是独立的成员线程，主线程构造、主线程发起 move —— 标准且干净。
//
// 跨线程约定（项目级）：
//   主线程的类（VTK3DBase / QCP2DBase）是纯同步 API，不感知线程。Worker
//   模块自己负责跨线程：
//     · 自家提供异步接口给主线程（submit）
//     · 自家 invokeMethod 把绘图调用排到 widget 那一头（这边主动 hop 过去）
//
// FrameSaver 是 Processor 的成员（parent=this，随 move 一起迁到 worker
// 线程），同步借用 task；不跨线程，不需要 hop。
//
// 所有权树：RUNManager → FrameProcessor → FrameSaver。
// ============================================================
class FrameProcessor : public QObject
{
    Q_OBJECT
public:
    explicit FrameProcessor(VTK3DBase &hom3D, VTK3DBase &cdl3D,
                            QCP2DBase &hom2D, QCP2DBase &cdl2D)
        : hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D)
    {
        // 本对象（含子对象 saver_）迁到 worker 线程，再拉起事件循环。
        moveToThread(&thread_);
        thread_.start();
    }

    ~FrameProcessor() override
    {
        thread_.quit();
        thread_.wait();
    }

    // [任意线程入口] 把任务投进 worker 事件循环就返；不阻塞调用方。
    // 传 nullptr = 轮末标记：worker 把本轮已缓存的帧整批 move 出去试算风廓线
    // （tryCalcWindProfile）。采集协程一轮目标走完投一个 nullptr 即可触发计算。
    void submit(std::shared_ptr<ProcessTask> task)
    {
        QMetaObject::invokeMethod(
            this,
            [this, task = std::move(task)]() mutable
            { process(std::move(task)); },
            Qt::QueuedConnection);
    }

private:
    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    void process(std::shared_ptr<ProcessTask> task);

    // [worker 线程] 轮末 flush：本轮缓存帧整批算风廓线并落盘。实现见类外。
    void tryCalcWindProfile();

    [[nodiscard]] static std::unique_ptr<LidarToolkit::WindProfileResult>
    computeWindProfile(const QVector<std::shared_ptr<const ProcessTask>> &axes);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractHOM(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractCDL(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset);

    using WindCNR = std::pair<std::shared_ptr<const QVector<double>>,
                              std::shared_ptr<const QVector<double>>>;

    static WindCNR computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
                                  const int &rows, const int &cols,
                                  const double &slope, const double &intercept);

    // ── worker 线程（本对象 moveToThread 的目标，事件循环跑在其上）──
    // 声明在最前 → 析构序最后；dtor 体已先 quit()+wait()，这里只是兜底。
    QThread thread_;

    // ── 下游 ──────────────────────────────────────────────
    VTK3DBase &hom3D_;
    VTK3DBase &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
    // FrameSaver 全静态，不再持实例——process() 里直接 FrameSaver::save(...)。

    // ── 风廓线累积器（仅 worker 线程访问，无锁；按轮累积，submit(nullptr) flush）──
    QVector<std::shared_ptr<const ProcessTask>> windBuf_;
};

// ============================================================
// FrameProcessor — inline 实现
// ============================================================

// [worker 线程] 真正的处理逻辑。
//
// 边算边推：每算出一项就 invokeMethod 排到 GUI，task 本地也存一份
// —— shared_ptr 的 refcount 让 lambda 和 task 互不干扰。
//
// 顺序：
//   1. extractHOM   → 3D HOM     → task->homSpec
//   2. extractCDL   → 3D CDL     → task->cdlSpec
//   3. WindCNR(HOM) → 2D HOM ×2  → task->homWS / homCNR
//   4. WindCNR(CDL) → 2D CDL ×2  → task->cdlWS / cdlCNR
//   5. 经纬度填充（来源待定）
//   6. 落盘 + 累积风廓线（const 视图）
inline void FrameProcessor::process(std::shared_ptr<ProcessTask> task)
{
    if (!task || !task->rawFrame)
    {
        QMetaObject::invokeMethod(this, [this]
                                  { tryCalcWindProfile(); }, Qt::QueuedConnection);
        return;
    }

    namespace DC = AppConfig::DataProcessConfig;

    // 1. HOM 3D 谱
    {
        ProcessTask::SpecPtr spec = extractHOM(task->rawFrame,
                                               DC::homSpecElement,
                                               DC::homSpecElementIndex);
        QMetaObject::invokeMethod(&hom3D_, [&w = hom3D_, spec]
                                  { w.updateSpectrum(spec); }, Qt::QueuedConnection);
        task->homSpec = std::move(spec);
    }

    // 2. CDL 3D 谱
    {
        ProcessTask::SpecPtr spec = extractCDL(task->rawFrame,
                                               DC::cdlSpecElement,
                                               DC::cdlSpecElementIndex);
        QMetaObject::invokeMethod(&cdl3D_, [&w = cdl3D_, spec]
                                  { w.updateSpectrum(spec); }, Qt::QueuedConnection);
        task->cdlSpec = std::move(spec);
    }

    // 3. HOM 2D 风速 + CNR
    {
        auto [ws, cnr] = computeWindCNR(task->homSpec,
                                        DC::homSpecDbin, DC::homSpecFreq,
                                        DC::homFreq2WsSlope,
                                        DC::homFreq2WsIntercept);
        QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, ws]
                                  { w.updateWS(ws); }, Qt::QueuedConnection);
        QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, cnr]
                                  { w.updateCNR(cnr); }, Qt::QueuedConnection);
        task->homWS = std::move(ws);
        task->homCNR = std::move(cnr);
    }

    // 4. CDL 2D 风速 + CNR
    {
        auto [ws, cnr] = computeWindCNR(task->cdlSpec,
                                        DC::cdlSpecDbin, DC::cdlSpecFreq,
                                        DC::cdlFreq2WsSlope,
                                        DC::cdlFreq2WsIntercept);
        QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, ws]
                                  { w.updateWS(ws); }, Qt::QueuedConnection);
        QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cnr]
                                  { w.updateCNR(cnr); }, Qt::QueuedConnection);
        task->cdlWS = std::move(ws);
        task->cdlCNR = std::move(cnr);
    }

    // 5. TODO: azimuth / elevation —— 从 rawFrame 解析 PTZ 反馈 or
    //         上层在 submit 时已填好；具体来源待定。

    // 6. 异步落盘 + 入本轮缓存。风廓线不在这里触发——由 submit(nullptr) 轮末显式 flush
    //    （见 tryCalcWindProfile）。落盘：FrameSaver 自起线程跑 IO，立即返回不阻塞本 worker。
    auto frozen = std::const_pointer_cast<const ProcessTask>(task);
    FrameSaver::save(frozen);
    windBuf_.append(std::move(frozen));
}

// [worker 线程] 轮末 flush：本轮缓存的帧整批 move 出去算风廓线，move 后 windBuf_ 即空、
// 下一轮从零累积。不足以成廓线（computeWindProfile 内 N<4）→ 返回 nullptr 自然丢弃。
// 采集协程在每轮 start 也投一个 nullptr，顺带清掉上一次取消可能残留的半轮缓存。
inline void FrameProcessor::tryCalcWindProfile()
{
    if (windBuf_.isEmpty())
        return;
    const auto batch = std::move(windBuf_);
    windBuf_.clear();
    auto result = computeWindProfile(batch);
    if (!result)
        return;
    const QString fileStem = batch.front()->sessionTime.toString("yyyyMMdd_HHmmss") + "_" + batch.front()->submitterTag;
    FrameSaver::saveWindProfile(std::move(result), fileStem);
}

inline std::unique_ptr<LidarToolkit::WindProfileResult>
FrameProcessor::computeWindProfile(const QVector<std::shared_ptr<const ProcessTask>> &axes)
{
    Q_UNUSED(axes);
    // TODO: 真实计算 ——
    //   QList<LidarToolkit::WindProfileInput> beams;
    //   for (const auto &t : axes) {
    //       if (!t->hasDir() || !t->cdlWS || !t->cdlCNR) return nullptr;
    //       beams.append({*t->azimuth, *t->elevation,
    //                     t->cdlWS.get(), t->cdlCNR.get()});  // raw view
    //   }
    //   return LidarToolkit::CalcWindProfile(beams, /*gateSpacingMeters=*/...);
    return nullptr;
}

inline vtkSmartPointer<vtkUnsignedLongLongArray>
FrameProcessor::extractHOM(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset)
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
FrameProcessor::extractCDL(const ProcessTask::RawFramePtr &frame, const int &n, const int &offset)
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
inline FrameProcessor::WindCNR
FrameProcessor::computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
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
// FrameSaver::save / doSave 的 inline 实现
//
// 放在此处（FrameProcessor.h 末尾）而非 FrameSaver.h，是因为这两个函数依赖
// ProcessTask 的完整定义（访问 task->save 成员），而 FrameSaver.h 与本头互为前向
// （本头 include FrameSaver.h 持其声明、FrameSaver.h 仅前向声明 ProcessTask）。
// 此处 ProcessTask 已完整定义，inline 实现安全。其余 FrameSaver 函数的 inline
// 实现在 FrameSaver.h 内（不依赖 ProcessTask 完整定义）。
// ============================================================

inline void FrameSaver::save(std::shared_ptr<const ProcessTask> task)
{
    if (!task || !task->save)
        return;
    std::thread([task = std::move(task)] { doSave(*task); }).detach();
}

inline void FrameSaver::doSave(const ProcessTask &task)
{
    // TODO: 按 task.submitterTag / sessionTime / frameTime 编排目录与文件名，
    //       写 *task.rawFrame / *task.homSpec / *task.cdlSpec /
    //       *task.homWS / *task.cdlWS / *task.homCNR / *task.cdlCNR /
    //       task.azimuth / task.elevation。
    (void)task;
}
