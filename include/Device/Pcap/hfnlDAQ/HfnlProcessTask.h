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
#include "Algorithm/SO3.h" // Actuation（本帧世界朝向作动量，方向无坐标系含义由本层赋义）
#include "Device/Pcap/PcapTask.h" // ProfilePhase（采集出处词汇已下沉数采族根——设备族运载、本处理层消费）

// ============================================================
// HfnlProcessTask — 一帧采集的处理任务（纯数据载体，不含处理产物）
//
// 独立成一文件，打破原先 HfnlSaver.h ⇄ 处理器头（现 HfnlProcessor.h）的循环。
//
// 字段分两段：
//   · const 输入段：rawFrame / save / sessionTime / frameTime /
//     submitterTag / profilePhase —— 构造时锁定，整个生命周期不可重新指向 / 不可改值。
//   · mutable 输入段：azimuth / elevation —— Processor 或上层填入。
//
// 处理产物（3D 谱 / 2D 风速 / CNR）不再寄存于 HfnlProcessTask，而是由
// HfnlWorker::process() 内局部变量持有，按需推入风廓线累积器或传给
// HfnlSaver——各数据的寿命由 shared_ptr 独立管理。
// ============================================================
class HfnlProcessTask
{
public:
    using RawFramePtr = std::shared_ptr<const QByteArray>;
    using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
    using WindVecPtr = std::shared_ptr<const QVector<double>>;

    HfnlProcessTask(RawFramePtr rawFrame,
                bool save,
                QDateTime sessionTime,
                QString submitterTag,
                QDateTime frameTime = QDateTime::currentDateTime(),
                std::optional<Actuation> dir = {},
                ProfilePhase profilePhase = ProfilePhase::None)
        : rawFrame(std::move(rawFrame)),
          save(save),
          sessionTime(std::move(sessionTime)),
          frameTime(std::move(frameTime)),
          submitterTag(std::move(submitterTag)),
          profilePhase(profilePhase),
          dir(dir)
    {
    }

    // ── 不可变输入 ────────────────────────────────────────
    const RawFramePtr rawFrame;
    const bool save;
    const QDateTime sessionTime;
    const QDateTime frameTime;
    const QString submitterTag;
    const ProfilePhase profilePhase;        ///< 本帧在风廓线波束组里的位置（None 不累积）
    const std::optional<Actuation> dir; ///< 本帧世界朝向作动量（[0]=方位角 / [1]=高度角，°）；非定向帧为空

    [[nodiscard]] bool hasDir() const noexcept { return dir.has_value(); }

    // ── 落盘路径辅助（HfnlSaver 各 doSave* 共用，避免重复计算）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + submitterTag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};
