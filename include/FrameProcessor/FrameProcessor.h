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
#include <QList>
#include <QMetaObject>
#include <QMutex>
#include <QString>
#include <QThread>
#include <QVector>
#include <QWaitCondition>
#include <Qt>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "AppConfig.h"
#include "FrameProcessor/FrameSaver.h"
#include "LidarToolkit.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"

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
    using SpecPtr    = vtkSmartPointer<const vtkUnsignedLongLongArray>;
    using WindVecPtr = std::shared_ptr<const QVector<double>>;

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
    const QString submitterTag;  // 任务下达方指纹，分文件保存用

    // ── Processor 填一次的产物，Saver / widget 只读 ──────
    SpecPtr homSpec;
    SpecPtr cdlSpec;
    WindVecPtr homWS;
    WindVecPtr cdlWS;
    WindVecPtr homCNR;
    WindVecPtr cdlCNR;
    std::optional<double> longitude;
    std::optional<double> latitude;

    [[nodiscard]] bool hasGeo() const noexcept
    {
        return longitude.has_value() && latitude.has_value();
    }
};

// ============================================================
// FrameProcessor — 频谱处理 + 风廓线累积 + 下游分发（header-only）
//
// 线程模型：QThread 子类 + 自家 producer-consumer 队列（不用 Qt event loop）。
//   · ctor 直接 start()，run() 进入自家循环
//   · submit() 任意线程入，QMutex 保护 push、QWaitCondition 唤醒 worker
//   · run() 单线程串行 pop → process()，windBuf_ 不需要锁
//   · 析构 set stopping_ → wake → wait
//
// 为什么不走 Qt 事件循环 + invokeMethod 路径？
//   QThread 子类的 QObject 亲缘性默认在构造它的线程上（通常是 GUI），要让
//   invokeMethod(this) 真的排到 worker 必须 moveToThread(this) —— 这一步
//   语义模糊（"把还没起的线程当目标"），析构期间也有 corner case。
//   producer-consumer 队列把所有跨线程语义摆在明面上，没什么可绕的。
//
// 跨线程约定（项目级）：
//   主线程的类（VTK3DBase / QCP2DBase）是纯同步 API，不感知线程。Worker
//   模块自己负责跨线程：
//     · 自家提供异步接口给主线程（submit）
//     · 自家 invokeMethod 把绘图调用排到 widget 那一头（这边主动 hop 过去）
//
// FrameSaver 是 Processor 的成员，同步借用 task；不跨线程，不需要 hop。
//
// 所有权树：RUNManager → FrameProcessor → FrameSaver。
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
        start();
    }

    ~FrameProcessor() override
    {
        {
            QMutexLocker lk(&mtx_);
            stopping_ = true;
        }
        cv_.wakeAll();
        wait();
    }

    // [任意线程入口] 推队列就返。
    void submit(std::shared_ptr<ProcessTask> task)
    {
        if (!task)
            return;
        {
            QMutexLocker lk(&mtx_);
            queue_.append(std::move(task));
        }
        cv_.wakeOne();
    }

protected:
    void run() override
    {
        while (true)
        {
            std::shared_ptr<ProcessTask> task;
            {
                QMutexLocker lk(&mtx_);
                while (queue_.isEmpty() && !stopping_)
                    cv_.wait(&mtx_);
                if (stopping_ && queue_.isEmpty())
                    return;
                task = std::move(queue_.front());
                queue_.removeFirst();
            }
            process(std::move(task));
        }
    }

private:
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
    void process(std::shared_ptr<ProcessTask> task)
    {
        if (!task || !task->rawFrame)
            return;
        const QByteArray &frame = *task->rawFrame;

        namespace DC = AppConfig::DataProcessConfig;

        // 1. HOM 3D 谱
        {
            ProcessTask::SpecPtr spec = extractHOM(frame,
                                                  DC::homSpecElement,
                                                  DC::homSpecElementIndex);
            QMetaObject::invokeMethod(&hom3D_,
                                      [&w = hom3D_, spec] { w.updateSpectrum(spec); },
                                      Qt::QueuedConnection);
            task->homSpec = std::move(spec);
        }

        // 2. CDL 3D 谱
        {
            ProcessTask::SpecPtr spec = extractCDL(frame,
                                                  DC::cdlSpecElement,
                                                  DC::cdlSpecElementIndex);
            QMetaObject::invokeMethod(&cdl3D_,
                                      [&w = cdl3D_, spec] { w.updateSpectrum(spec); },
                                      Qt::QueuedConnection);
            task->cdlSpec = std::move(spec);
        }

        // 3. HOM 2D 风速 + CNR
        {
            auto [ws, cnr] = computeWindCNR(task->homSpec,
                                            DC::homSpecDbin, DC::homSpecFreq,
                                            DC::homFreq2WsSlope,
                                            DC::homFreq2WsIntercept);
            QMetaObject::invokeMethod(&hom2D_,
                                      [&w = hom2D_, ws] { w.updateWS(ws); },
                                      Qt::QueuedConnection);
            QMetaObject::invokeMethod(&hom2D_,
                                      [&w = hom2D_, cnr] { w.updateCNR(cnr); },
                                      Qt::QueuedConnection);
            task->homWS = std::move(ws);
            task->homCNR = std::move(cnr);
        }

        // 4. CDL 2D 风速 + CNR
        {
            auto [ws, cnr] = computeWindCNR(task->cdlSpec,
                                            DC::cdlSpecDbin, DC::cdlSpecFreq,
                                            DC::cdlFreq2WsSlope,
                                            DC::cdlFreq2WsIntercept);
            QMetaObject::invokeMethod(&cdl2D_,
                                      [&w = cdl2D_, ws] { w.updateWS(ws); },
                                      Qt::QueuedConnection);
            QMetaObject::invokeMethod(&cdl2D_,
                                      [&w = cdl2D_, cnr] { w.updateCNR(cnr); },
                                      Qt::QueuedConnection);
            task->cdlWS = std::move(ws);
            task->cdlCNR = std::move(cnr);
        }

        // 5. TODO: longitude / latitude —— 从 rawFrame 解析 PTZ 反馈 or
        //         上层在 submit 时已填好；具体来源待定。

        // 6. 落盘 + 累积（const 视图）
        auto frozen = std::const_pointer_cast<const ProcessTask>(task);
        saver_.save(frozen);
        accumulateWindProfile(std::move(frozen));
    }

    // [worker 线程] 4 长度移位存储器，单线程串行 → 无锁。
    void accumulateWindProfile(std::shared_ptr<const ProcessTask> task)
    {
        if (!task)
            return;

        windBuf_.append(std::move(task));  // 放右边
        if (windBuf_.size() < kWindAxes)
            return;

        const QDateTime &s0 = windBuf_.front()->sessionTime;
        const bool sessionMatch = std::all_of(
            windBuf_.cbegin(), windBuf_.cend(),
            [&](const auto &t) { return t->sessionTime == s0; });

        if (!sessionMatch)
        {
            windBuf_.removeFirst();  // 丢最旧的，腾位置
            return;
        }

        auto result = computeWindProfile(windBuf_);
        const QString fileStem = s0.toString("yyyyMMdd_HHmmss") + "_"
                                 + windBuf_.front()->submitterTag;
        windBuf_.clear();  // 整批 shared_ptr 释放

        if (result)
        {
            std::unique_ptr<const LidarToolkit::WindProfileResult> frozen(std::move(result));
            saver_.onWindProfile(frozen, fileStem);
        }
    }

    [[nodiscard]] static std::unique_ptr<LidarToolkit::WindProfileResult>
    computeWindProfile(const QVector<std::shared_ptr<const ProcessTask>> &axes)
    {
        Q_UNUSED(axes);
        // TODO: 真实计算 ——
        //   QList<LidarToolkit::WindProfileInput> beams;
        //   for (const auto &t : axes) {
        //       if (!t->hasGeo() || !t->cdlWS || !t->cdlCNR) return nullptr;
        //       beams.append({*t->longitude, *t->latitude,
        //                     t->cdlWS.get(), t->cdlCNR.get()});  // raw view
        //   }
        //   return LidarToolkit::CalcWindProfile(beams, /*gateSpacingMeters=*/...);
        return nullptr;
    }

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractHOM(const QByteArray &frame, const int &n, const int &offset)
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

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractCDL(const QByteArray &frame, const int &n, const int &offset)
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

    using WindCNR = std::pair<std::shared_ptr<const QVector<double>>,
                              std::shared_ptr<const QVector<double>>>;

    static WindCNR computeWindCNR(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec,
                                  const int &rows, const int &cols,
                                  const double &slope, const double &intercept)
    {
        const quint64 *buf = spec->GetPointer(0);
        auto ws = std::make_shared<QVector<double>>(rows);
        auto cnr = std::make_shared<QVector<double>>(rows);
#pragma omp parallel for
        for (int row = 0; row < rows; ++row)
        {
            const quint64 *rowBuf = buf + row * cols;
            const auto init = LidarToolkit::EstimateInitialParams(rowBuf, cols);
            const auto result = LidarToolkit::GaussFitLM(rowBuf, cols, init);
            const double signal = std::sqrt(2.0 * M_PI) * std::abs(result.params.A * result.params.w);
            const double noise = std::abs(result.params.d) * cols;
            (*ws)[row] = result.params.x0 * slope + intercept;
            (*cnr)[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
        }
        return {ws, cnr};  // 隐式 shared<QVector> → shared<const QVector>
    }

    // ── 下游 ──────────────────────────────────────────────
    VTK3DBase &hom3D_;
    VTK3DBase &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
    FrameSaver saver_;

    // ── 收件队列（cross-thread 唯一 sync 点）─────────────
    QMutex mtx_;
    QWaitCondition cv_;
    QList<std::shared_ptr<ProcessTask>> queue_;
    bool stopping_ = false;

    // ── 风廓线累积器（仅 worker 线程访问，无锁）──────────
    static constexpr int kWindAxes = 4;
    QVector<std::shared_ptr<const ProcessTask>> windBuf_;
};
