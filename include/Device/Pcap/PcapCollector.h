#pragma once
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（PcapAcqMeta::world——本帧世界朝向作动量）
#include "Device/CollectorBase.h"

// ============================================================
// PcapCollector.h — 数采族级词汇：交付类型 + 采集出处元数据
//
// 本文件曾名 PcapTask.h。2026-07-07 用户裁"删除 Task"+"参数拉模式"：PcapTask 类消亡——
// 唯一事实源 PcapAcqMeta 经 RunAwaiter 上抬 shared<const>：设备 weak 观测（命令 / 看门狗 /
// 收集器由官邸 HfnlDevice 三私有虚从它现场衍生，无衍生物快照），完成时机制层摘出 meta
// 自动派发数据链路钩子 consumeData（官邸投帧）。族夹只剩交付词汇 PcapCollector 与运行参数。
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

// PcapAcqMeta — 一次采集的运行参数 + 出处元数据（**唯一事实源**：协程创建期填齐经
// RunAwaiter 上抬 shared<const>——设备 weak 观测，命令/看门狗/收集器由官邸三私有虚从它
// 现场衍生（拉模式，无衍生物快照）；完成时机制层摘出 meta 派发官邸 consumeData 投帧）。
// 测试采集只填时长与前三项，world/phase 留空即"不参与风廓线"；world 现取计划预算值，
// 接机后可改喂云台实测回传角（经标定换算——见 SerialCollector::curAngles）。frameTime
// 创建期留空，由官邸在 consumeData 盖章（帧完成时刻，落盘文件名用）。
struct PcapAcqMeta
{
    int durationSec = 0;              // 采集时长（s）——看门狗时长是它的衍生物（官邸 expectedDurationMs 算）
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None; // 风廓线组相位
    QDateTime frameTime;              // 帧时刻（创建期空；官邸 consumeData 盖章）

    // ── 落盘路径辅助（HfnlSaver 各 doSave* 共用）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + tag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};

// PcapCollector — 族级交付词汇（**空占位，但有消费者**：类型本身就是产品）。收集**逻辑**
// 随卡（HfnlCollector 裸累积 / 国耀重组容器，住各官邸文件），**类型**随族——协程的交付
// 载荷与官邸 consumeData 钩子按族收窄：别族的收集器（如 SerialCollector）投不进来，
// 编译期挡住。内容无族级共性（peek 无人要），帧视图口是 CollectorBase::frameOf（族无关）。
// （2026-07-07 早前误删——"删得太爽"教训：空类不等于无消费者，交付类型即消费。）
class PcapCollector : public CollectorBase
{
};
