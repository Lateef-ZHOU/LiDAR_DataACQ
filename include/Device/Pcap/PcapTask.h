#pragma once
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（PcapAcqMeta::world——本帧世界朝向作动量）
#include "Device/TaskBase.h"

// ============================================================
// PcapTask — 数采任务（族级**具体**类：命令 + 采集参数，一次采集的完整描述）
//
// B 方案（继承延伸）的收口点，2026-07-06 再收敛：任务不再按卡派生（原 HfnlTask 消亡）——
// 命令（国实 p0/p1 双包 vs 国耀常发流空表）是官邸工厂填发的构造期数据，收集器由设备
// 虚工厂出（Device<H,T>::makeResult 问设备不问任务），任务本身零型号知识，全族一张具体类。
// 2026-07-07 参数并入任务（用户裁"PcapTask 内包含了参数"）：出处元数据 PcapAcqMeta 成任务
// 成员，创建期一次填齐——协程持任务到投帧处交回 submitFrame，官邸从任务上摘参数下发管线。
// 分层章程：族夹出现 Task + 交付词汇 PcapResult（收集**逻辑**随卡住官邸，**类型**随族——
// 协程/改道口按族收窄）；任务由官邸工厂 makeAcqTask（非虚，住 HfnlDevice）造。
// `Device<PcapHandle, PcapTask>` 只实例化一次，全部卡共用（族根即该实例，别名 PcapDevice）。
// ============================================================

// ProfilePhase — 本帧在「一组风廓线波束」里的位置（决定处理管线的风廓线累积行为）：
//   None   —— 不参与风廓线（单轴采集 / DAQ 测试）：既不入组、也不反演。
//   First  —— 一组的首束：先清空旧累积，再存本帧（开新组）。
//   Middle —— 中间束：直接存。
//   Last   —— 末束：存本帧，随即反演 + 落盘 + 喂风羽图。
enum class ProfilePhase
{
    None,
    First,
    Middle,
    Last
};

// PcapAcqMeta — 一次采集的出处元数据（**任务参数**，2026-07-07 用户裁"合并——PcapTask 内
// 包含参数"：原先作 submitFrame 随帧实参与任务分离，现随任务在创建期一次填齐，协程持任务
// 到投帧处原样交回）。测试任务只填前三项，world/phase 留空即"不参与风廓线"；world 现取
// 计划预算值，接机后可改喂云台实测回传角（经标定换算——见 SerialResult::curAngles）。
// frameTime 创建期留空，由官邸在改道口盖章（帧完成时刻，落盘文件名用）。
struct PcapAcqMeta
{
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None; // 风廓线组相位
    QDateTime frameTime;              // 帧时刻（创建期空；官邸 submitFrame 改道时盖章）

    // ── 落盘路径辅助（HfnlSaver 各 doSave* 共用）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + tag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};

// PcapResult — 族级交付词汇（**空占位，但有消费者**：类型本身就是产品）。判齐**逻辑**随卡
//（HfnlResult 裸累积 / LidarQResult 帧重组，住各官邸文件），**类型**随族——协程的 deliver
// 载荷与 submitFrame 上交口按族收窄：别族的 Result（如 SerialResult）投不进来，编译期挡住。
// 内容无族级共性（peek 无人要），字节取走口是 ResultBase::takeFrame（族无关）。
// （2026-07-07 早前误删——"删得太爽"教训：空类不等于无消费者，交付类型即消费。）
class PcapResult : public ResultBase
{
};

class PcapTask final : public TaskBase<PcapResult>
{
public:
    using ResultType = PcapResult;

    // 命令由官邸工厂造好传入；采集参数（出处元数据）同期填齐——任务即一次采集的完整描述。
    // 看门狗 = 采集时长 + 2s 余量（超时即重发命令/重置等待）。
    // 收集器不在此出（设备虚工厂 makeResult 的事）——本类是纯数据载体，故 final 且具体。
    PcapTask(QList<QByteArray> commands, const int sec, PcapAcqMeta meta)
        : TaskBase(std::move(commands), (sec + 2) * 1000), meta_(std::move(meta)) {}

    // 采集参数只读视图（官邸 submitFrame 改道时摘录进管线，盖 frameTime 后下发）。
    [[nodiscard]] const PcapAcqMeta &meta() const { return meta_; }

private:
    const PcapAcqMeta meta_; // 构造期锁定（与 commands/expectedDurationMs 同为任务数据）
};
