#pragma once
#include <optional>
#include <QDateTime>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（AcqMeta::world——本帧世界朝向作动量）

// ============================================================
// AcqMeta.h — **采集卡的共同语言**：一次采集的出处元数据 + 风廓线相位词汇。
//
// **住 Device/Acq/ 而非 Device/Pcap/**（2026-09-04 迁）：`Device/Pcap/` 与 `Device/Serial/` 分的
// 是**连接机制**，而"采集卡 / 云台"是**另一根正交的轴**。二者一度重合（pcap 下只有两张采集卡、
// serial 下只有一台云台），采集词汇挂在 pcap 族根上遂看不出毛病；**mcztGMB 就是那个反例**
// ——它是走同一套 pcap/UDP 的云台，若采集上下文还挂在 pcap 族根，等于要求一台云台认识"落盘
// 会话标签"和"风廓线相位"。判例：**目录按连接机制分、词汇按用途分；两者撞上时以用途为准，
// 另开一层，不要把用途塞进机制。**
//
// **它为什么回到族根**（2026-09-04；同日五十一裁刚把它下放型号夹，此为有据反转）：
//   下放的判据是"数数族里第二个成员用不用它"——当时 LidarQ 一个字节都没碰它，故判"族级
//   身份是族根别名强加的"。现在 LidarQ 要做同一件事（谱 → 风速 → 风廓线 → 风羽），判据的
//   答案随之翻面。**反转的是事实，不是标准**：标准仍是那条数数，只是数出来的数变了。
//
// **但不是整块搬回**：原 HfnlAcqMeta 七个字段里，`durationSec` 没跟上来——它在 meta 内的
// 唯一消费者是 HfnlSpec::timeoutMs()，而 LidarQ 是常发流、时限取常量 WatchdogMs，压根没有
// "采集时长"这个概念。它遂下沉成 HfnlSpec 自己的构造参数。留下的六个字段按**出处**是齐的：
//   · sessionTime / tag / world / phase / save —— 编排层产（RUNManager 填；同一次 RUN 驱动
//     族里每张卡，本就该是同一份上下文）；
//   · frameTime —— 收集器在判齐那一拍盖章。
// 即：**族根这份里没有一个字段是某张卡填不出来的**。这正是当初 PcapAcqMeta 的病——族根
// 别名逼着每台设备共用 run 参数，"族级"是身份强加的。这次是各卡都真用，不是被迫同型。
//
// 当初为何不并进 PcapDevice.h：那份是**纯连接机制**（PcapHandle 四原语 + RX/TX
// 裁决），运行侧/官邸分家后它一身轻；采集上下文塞回去会让"连接层"重新兼职词汇店。
// 本文件对下只依赖 SO3.h / Qt，是叶子——UI 与编排层直取它不必拖设备栈。
// ============================================================

// ProfilePhase — 本帧在「一组风廓线波束」里的位置（决定处理管线的风廓线累积行为）：
//   None   —— 不参与风廓线（单轴采集 / DAQ 测试）：既不入组、也不反演。
//   First  —— 一组的首束：先清空旧累积，再存本帧（开新组）。
//   Middle —— 中间束：直接存。
//   Last   —— 末束：存本帧，随即反演 + 落盘 + 喂风羽图。
// 定相在 RunPlan（它知道波束几何：够 4 束才反演，首末各成一相），消费在各卡的处理器
// （风廓线累积）。**风廓线不再是某一张卡的私产**，故词汇住族根，编排层与型号夹平等取用
// ——从前它住 hfnlDAQ，编排层 RunPlan 为一个词反向 include 进型号夹，那条倒置随本次归位消解。
enum class ProfilePhase
{
    None,
    First,
    Middle,
    Last
};

// AcqMeta — 一次采集的出处元数据（唯一事实源：调用点造 meta → 官邸 makeSpec 收进规格 →
// 规格造斗时值拷一份给收集器）。测试采集只填前三项，world/phase 留空即"不参与风廓线"；
// world 现取计划预算值。frameTime 创建期留空，由收集器在判齐那一拍盖章（帧完成时刻，落盘
// 文件名用）。**每张卡的"运行参数"不进这里**（那是各自 Spec 的事，见 HfnlSpec::durationSec_）
// ——本结构只装"这一帧从哪来"。
struct AcqMeta
{
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None; // 风廓线组相位
    QDateTime frameTime;              // 帧时刻（创建期空；收集器判齐处盖章）

    // ── 落盘路径辅助（各卡 Saver 的 doSave* 共用）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + tag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};
