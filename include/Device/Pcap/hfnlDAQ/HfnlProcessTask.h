#pragma once
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（本帧世界朝向作动量，方向无坐标系含义由消费层赋义）
#include "Device/Pcap/PcapTask.h" // ProfilePhase（采集出处词汇——官邸从 PcapAcqMeta 摘录拼进本载体）

// ============================================================
// HfnlProcessTask — 一帧采集的处理任务（国实卡**官邸↔管线**的纯数据载体，不含处理产物）
//
// 归属裁定（2026-07-07，"归族"一日即再纠）：本载体由官邸 HfnlDevice::consumeFrame 拼装、
// 交自家 HfnlProcessor 消费——是官邸与自家管线之间的词汇，别的卡的管线想要什么形状是
// 它们自己的事。族基 submitFrame 皮只做真正族不变的一步（takeFrame 杀鸡取卵），把食材
//（帧 + PcapAcqMeta）经私有虚 consumeFrame 交官邸。命名沿革：ProcessTask（住
// FrameProcessor/）→ HfnlProcessTask → PcapProcessTask（误判"全族同形"，一日即纠）→ 现名。
//
// 字段全 const：构造时锁定，整个生命周期不可重新指向 / 不可改值。
// 处理产物（3D 谱 / 2D 风速 / CNR）不寄存于此，由 HfnlWorker::process() 内局部变量持有，
// 按需推入风廓线累积器或传给 HfnlSaver——各数据的寿命由 shared_ptr 独立管理
//（谱/风速列的指针词汇 SpecPtr / WindVecPtr 是 HOM/CDL 管线自己的，随 HfnlSaver 走）。
// ============================================================
class HfnlProcessTask
{
public:
    using RawFramePtr = std::shared_ptr<const QByteArray>;

    // 唯一构造点是官邸 consumeFrame（从食材 frame + meta 摘录）；frameTime 缺省即"拼装
    // 此刻"——帧完成与拼装同栈同刻，缺省值即语义。
    HfnlProcessTask(RawFramePtr rawFrame,
                    bool save,
                    QDateTime sessionTime,
                    QString submitterTag,
                    std::optional<Actuation> dir = {},
                    ProfilePhase profilePhase = ProfilePhase::None,
                    QDateTime frameTime = QDateTime::currentDateTime())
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
