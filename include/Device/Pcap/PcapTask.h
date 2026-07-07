#pragma once
#include <QByteArray>
#include <QList>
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
// `Device<PcapHandle, PcapTask>` 只实例化一次，全部卡共用（族根即该实例，别名 PcapDevice）；
// 任务由官邸工厂 makeAcqTask（非虚，住 HfnlDevice）造——无族基造任务点，空契约不立。
// ============================================================

// （采集出处词汇 ProfilePhase / AcqMeta 已随成果改道口 submitFrame 上移机制层——住
//   TaskBase.h：词汇跟消费口走，本夹只剩任务本身。）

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
