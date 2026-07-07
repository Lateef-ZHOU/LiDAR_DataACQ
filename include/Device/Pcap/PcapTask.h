#pragma once
#include <memory>
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（出处元数据里的世界朝向作动量）
#include "Device/TaskBase.h"

// ============================================================
// PcapTask — 数采任务（族级**具体**类：全部卡共有的运行参数）
//
// B 方案（继承延伸）的收口点，2026-07-06 再收敛：任务不再按卡派生（原 HfnlTask 消亡）——
// 命令（国实 p0/p1 双包 vs 国耀常发流空表）是官邸工厂填发的构造期数据，收集器由设备
// 虚工厂出（Device<H,T>::makeResult 问设备不问任务），任务本身零型号知识，全族一张具体类。
// 分层章程（2026-07-07）：族夹只出现 Task——**Result（收集器）不设族级**，数据怎么收集
// 是各卡自己的事（HfnlResult 裸累积 / LidarQResult 帧重组——判完成是逻辑，住各官邸文件），
// 基类直上机制层 ResultBase（原族级空占位 PcapResult 随之消亡，无人 peek）。
// `Device<PcapHandle, PcapTask>` 只实例化一次，全部卡共用；RUNManager 经
// PcapDevice::makeAcqTask 虚工厂拿任务，对具体型号零认知。
// ============================================================

// ============================================================
// ProfilePhase / PcapAcqMeta — 采集出处词汇（设备族**运载不解读**）
//
// 一帧的出处（哪次会话、什么标签、哪个世界方向、风廓线组里的哪一段）出生在编排/测试协程，
// 消费在各卡处理管线（官邸 consumeFrame 收食材后摘录进自家载体，如 HfnlProcessTask）——
// 中间隔着族基帧汇点 PcapDevice::submitFrame，
// 故词汇定义落族根（2026-07-06 用户裁"帧改道"：换来采集协程完全族基化，多卡直接复用）。
// ============================================================

// ProfilePhase — 本帧在「一组风廓线波束」里的位置（决定处理管线的风廓线累积行为）：
//   None   —— 不参与风廓线（单轴采集 / DAQ 测试）：既不入组、也不反演。
//   First  —— 一组的首束：先清空旧累积，再存本帧（开新组）。
//   Middle —— 中间束：直接存。
//   Last   —— 末束：存本帧，随即反演 + 落盘 + 喂风羽图。
// 取代原先「轮末 submit(nullptr)」标记——nullptr 不携带 save 等信息，改由 Last 帧自带。
enum class ProfilePhase
{
    None,
    First,
    Middle,
    Last
};

// PcapAcqMeta — 一帧采集的出处元数据（submitFrame 的随帧实参，皮原样转交 consumeFrame，
// 官邸摘录进自家载体）。尾两字段带默认：测试投帧只填前三项，world/phase 留空即"不参与风廓线"。
// 住本文件而非 PcapDevice.h：本类与 PcapTask 无涉，但载体/处理层（各卡载体及其消费者）
// 要这套词汇——不该为一枚枚举把设备栈根头（pcap.h 等重依赖）拖进处理头，故词汇
// 住族基任务文件这间轻屋。
struct PcapAcqMeta
{
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None; // 风廓线组相位
};

class PcapTask final : public TaskBase<ResultBase>
{
public:
    // 收集器（Result）不设族级：数据怎么收集是各卡自己的事，直上机制层 ResultBase——
    // 字节的取走口 ResultBase::takeFrame 本就族无关。
    using ResultType = ResultBase;

    // 命令由官邸工厂造好传入；看门狗 = 采集时长 + 2s 余量（超时即重发命令/重置等待）。
    // 收集器不在此出（设备虚工厂 makeResult 的事）——本类是纯命令载体，故 final 且具体。
    PcapTask(QList<QByteArray> commands, const int sec)
        : TaskBase(std::move(commands), (sec + 2) * 1000) {}
};
