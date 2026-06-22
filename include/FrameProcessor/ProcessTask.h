#pragma once
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

// ============================================================
// ProcessTask — 一帧采集的处理任务（纯数据载体，不含处理产物）
//
// 独立成一文件，打破原先 FrameSaver.h ⇄ FrameProcessor.h 的循环。
//
// 字段分两段：
//   · const 输入段：rawFrame / save / sessionTime / frameTime /
//     submitterTag —— 构造时锁定，整个生命周期不可重新指向 / 不可改值。
//   · mutable 输入段：azimuth / elevation —— Processor 或上层填入。
//
// 处理产物（3D 谱 / 2D 风速 / CNR）不再寄存于 ProcessTask，而是由
// FrameWorker::process() 内局部变量持有并随 WindProfFrame 一起推入
// windBuf_ 或传给 FrameSaver——各数据的寿命由 shared_ptr 独立管理。
// ============================================================
class ProcessTask
{
public:
    using RawFramePtr = std::shared_ptr<const QByteArray>;
    using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
    using WindVecPtr = std::shared_ptr<const QVector<double>>;

    ProcessTask(RawFramePtr rawFrame,
                bool save,
                QDateTime sessionTime,
                QString submitterTag,
                QDateTime frameTime = QDateTime::currentDateTime(),
                std::optional<double> azimuth = {},
                std::optional<double> elevation = {})
        : rawFrame(std::move(rawFrame)),
          save(save),
          sessionTime(std::move(sessionTime)),
          frameTime(std::move(frameTime)),
          submitterTag(std::move(submitterTag)),
          azimuth(azimuth),
          elevation(elevation)
    {
    }

    // ── 不可变输入 ────────────────────────────────────────
    const RawFramePtr rawFrame;
    const bool save;
    const QDateTime sessionTime;
    const QDateTime frameTime;
    const QString submitterTag;
    const std::optional<double> azimuth;   ///< 世界系方位角（°，真北顺时针）
    const std::optional<double> elevation; ///< 世界系高度角（°）

    [[nodiscard]] bool hasDir() const noexcept
    {
        return azimuth.has_value() && elevation.has_value();
    }

    // ── 落盘路径辅助（FrameSaver 各 doSave* 共用，避免重复计算）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + submitterTag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};

// ============================================================
// WindProfFrame — 风廓线计算单元：ProcessTask + 处理产物
//
// windBuf_ 的元素类型。每帧在 FrameWorker::process() 里组装——task 提供
// 元数据与方向，各谱/风速智能指针独立延寿。computeWindProfile 直接从本
// 结构取用。
// ============================================================
struct WindProfFrame
{
    std::shared_ptr<const ProcessTask> task;
    ProcessTask::WindVecPtr homWS;   ///< HOM 径向风速（CalcWindProfile 用）
    ProcessTask::WindVecPtr cdlWS;   ///< CDL 径向风速（CalcWindProfile 用）
};
