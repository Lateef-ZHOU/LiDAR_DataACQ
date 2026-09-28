#pragma once
#include <chrono>
#include <chrono>
#include "Device/mcztGMB/McztVocab.h" // 速度上限（默认值直取它，不另抄数）

// ============================================================
// McztConfig — MCZT46 云台常量店（编译期常量；型号夹宪法，对齐 SqafConfig / HfnlConfig）：
// 夹内皆可读、夹外不可及（UI 型号页直读者除外）。店持**数值事实**，协议事实（帧布局 / 命令
// 位 / 量程 / 分辨率）全在词典 McztVocab，两边不重复。
//
// 与 SqafConfig 的一处差别：**本店不列轴作动范围**。sqaf 要列，是因为 Pelco-D 不编码行程
// 上下限；MCZT 的协议自己就写死了（方位 0~360°、俯仰 -2~+92°），那是协议事实，住
// McztVocab::PanAngleMin/Max、TiltAngleMin/Max。抄一份到这里就是给同一个数开第二本账。
// ============================================================
namespace McztConfig
{
// ── 判到位阈值 ──────────────────────────────────────────────────────────────
// 造斗时交给族级收集器：多近算"进了容差圈"。协议分辨率是 0.01°，取 0.05° 留四个最小刻度的余量。
static constexpr double angleTol = 0.05; // TODO[接机]: 待实测调整

// ── 判到位驻留时长（2026-09-25 随时间判据一起进来）──────────────────────────
// 进圈之后要在圈里稳住多久才算到位（GMBCollector::settled）。**本台尤其要紧**：这只云台会在目标角附近
// 极小幅摆动、始终停不住，从前那条"相邻两次采样彼此够近"的静止判据被它顶得永远不成立。改成计时之后，
// 摆动只要没出容差圈就不打断计时；实机上若仍判早了，**加长这个数**即可，判据本身不动。
static constexpr std::chrono::milliseconds settleHold{500}; // TODO[接机]: 按实测抖动幅度与周期调

// ── 单次尝试时限 ────────────────────────────────────────────────────────────
// **不能照抄 sqaf 的 5000**：本云台俯仰轴上限只有 2°/s（协议 McztVocab::TiltSpeedMax），
// 走完 -2°~+92° 整段行程要 ≈47 s；方位 40°/s 走 360° 约 9 s。取 60 s 给俯仰留够余量——
// 时限短于真实行程，看门狗就会在半路停机重发，云台永远走不到。
static constexpr int expectedDurationMs = 60000; // TODO[接机]: 按实测行程时间收紧

// **扇扫 / 循环不设看门狗**：它们没有停止条件（用户裁定 2026-09-04：协议也报不出"异常退出"，
// 不做过度设计），故本店不为它们备第二个时限数——规格直接返机制层的哨兵 NoWatchdogMs
// （RunBase.h）。从前这里放过一个"24 小时"的魔数来变相关表，那是拿数值假装语义。

// ── UI 旋钮默认值 / 步距（型号页直读）────────────────────────────────────────
// 范围直读 McztVocab 的量程常量，此处只补"默认停在哪"与"一格多大"。
// 速度默认取协议上限（2026-09-15 用户定：水平 40°/s、俯仰 2°/s）。族口 collectorFor（任务里的前往）也用这两个数。
static constexpr double panSpeedDefault = McztVocab::PanSpeedMax;   // °/s
static constexpr double tiltSpeedDefault = McztVocab::TiltSpeedMax; // °/s
static constexpr double speedStep = 0.1;        // 协议分辨率即最小步距
static constexpr double angleStep = 0.01;       // 协议分辨率即最小步距

// ── 网口默认值（型号页直读）──────────────────────────────────────────────────
// 出处：协议文档"伺服 192.168.6.6:2000 ← 控制主机 192.168.6.10:1000"（见 McztVocab 头注）。
// 伺服 MAC 协议未给，型号页传全零，连上后由 ARP 学到。
static constexpr auto deviceIPv4 = "192.168.6.6";
static constexpr int devicePort = 2000;
static constexpr auto hostIPv4 = "192.168.6.10";
static constexpr int hostPort = 1000;

// ── 读取政策（2026-09-28）：云台这一族**要实时，可以丢**──────────────────────────
// 上行 100 Hz、每包约 80 字节（含 bpf 头），即 ~8 KB/s。
//   · 20 ms 唤醒 = **上报周期(10 ms)的两倍**（用户定的经验法则：每次醒来约两个包，
//     既不会频繁空转唤醒，又把等待压在两个采样周期内）。每包在内核里白等的时间从
//     0~113 ms 降到 0~23 ms。**ts 串通后这个数只管新鲜度、不再管精度**——内核在包到达
//     那一刻已经盖过章了，而 20 ms 的陈旧度对"进容差圈后驻留 500 ms"的判据是噪声。
//   · 64 KB ≈ 800 包 ≈ 8 秒：**积压的深度上限**。足够吞下正常的百毫秒级调度抖动，
//     又不至于像默认那 1 MB 一样能把两分钟的陈包捂在里面还装作若无其事。
//     溢出即 ps_drop ⇒ **静默延迟换成可见丢包**，而丢一两格角度对判到位无害
//     （判据是"进容差圈后驻留"，不是逐格连续性）。
static constexpr auto readTimeout = std::chrono::milliseconds{20};
static constexpr int kernelBufferBytes = 64 * 1024;
} // namespace McztConfig
