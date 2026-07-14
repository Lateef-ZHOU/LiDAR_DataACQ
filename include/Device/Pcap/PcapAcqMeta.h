#pragma once
#include <optional>
#include <QDateTime>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（PcapAcqMeta::world——本帧世界朝向作动量）

// ============================================================
// PcapAcqMeta.h — 数采族级词汇：采集出处元数据（本文件曾名 PcapCollector.h / PcapTask.h）
//
// 2026-07-14 删减令：收集器家族处决（CollectorBase/PcapCollector/HfnlCollector 皆亡——
// 收集/判齐是官邸虚函数 onSink 的职责，缓冲做官邸成员），本文件只剩 meta 词汇，随之
// 改名。管线词汇 = (FramePtr, PcapAcqMeta) 二元组（FramePtr 住 SessionBase.h 底座）。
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
// RunAwaiter 上抬 shared<const>——设备 weak 观测兼状态位 [meta 即状态]，命令/看门狗由
// Device::start 经公开 build 口就地衍生 [四十续回迁]、判齐由官邸 onSink 以它为参照；
// 完成时机制层摘出 meta 派发官邸 consumeData 投帧）。测试采集只填时长与前三项，world/phase 留空即"不参与风廓线"；
// world 现取计划预算值。frameTime 创建期留空，由官邸在 consumeData 盖章（帧完成时刻，
// 落盘文件名用）。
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
