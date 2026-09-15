#pragma once
#include <algorithm>
#include "Algorithm/SO3.h"            // PanTiltModel 反解值域（俯仰下单范围取交集）
#include "Device/mcztGMB/McztVocab.h" // 速度上限（默认值直取它，不另抄数）

// ============================================================
// McztConfig — MCZT46 云台常量店（编译期常量；型号夹宪法，对齐 SqafConfig / HfnlConfig）：
// 夹内皆可读、夹外不可及（UI 型号页直读者除外）。店持**数值事实**，协议事实（帧布局 / 命令
// 位 / 量程 / 分辨率）全在词典 McztVocab，两边不重复。
//
// 与 SqafConfig 的一处差别：**本店不列轴作动范围**。sqaf 要列，是因为 Pelco-D 不编码行程
// 上下限；MCZT 的协议自己就写死了（方位 0~360°、俯仰 -2~+92°），那是协议事实，住
// McztVocab::PanAngleMin/Max、TiltAngleMin/Max。抄一份到这里就是给同一个数开第二本账。
// 本店只列一对**算出来的**俯仰下单范围（协议量程 ∩ 反解值域），不是抄数。
// ============================================================
namespace McztConfig
{
// ── 俯仰下单范围（°）────────────────────────────────────────────────────────
// 协议量程 −2°~+92° 与 PanTiltModel 反解值域 [−90°, 90°] 的交集 = **−2°~+90°**（2026-09-15 用户裁定：越过 90° 只用于
// 正向——实测上报能到 92°、照样换世界角，但下单不越过 90°，否则 (pan, 92°) 与 (pan+180°, 88°) 指向相同、二义）。
// 消费者：造斗 / 直发的行程检查（McztDevice::withinTravel）与设备页俯仰输入框。
static constexpr double tiltCommandMin = std::max(McztVocab::TiltAngleMin, PanTiltModel::InverseTiltMin);
static constexpr double tiltCommandMax = std::min(McztVocab::TiltAngleMax, PanTiltModel::InverseTiltMax);

// ── 判到位阈值 ──────────────────────────────────────────────────────────────
// 上行帧直报速度（不像 sqaf 要靠相邻两帧角度差反推），故"到位"= 速度码归零 + 角度贴近目标；
// 本常量只管后半条。协议分辨率是 0.01°，取 0.05° 留四个最小刻度的余量。
static constexpr double angleTol = 0.05; // TODO[接机]: 待实测调整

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
// 速度默认取协议上限（2026-09-15 用户定：水平 40°/s、俯仰 2°/s）。族口 moveTo（任务里的前往）也用这两个数。
static constexpr double panSpeedDefault = McztVocab::PanSpeedMax;   // °/s
static constexpr double tiltSpeedDefault = McztVocab::TiltSpeedMax; // °/s
static constexpr double speedStep = 0.1;        // 协议分辨率即最小步距
static constexpr double angleDefault = 0.0;     // 角度输入框默认值（°，两轴共用）
static constexpr double angleStep = 0.01;       // 协议分辨率即最小步距

// ── 网口默认值（型号页直读）──────────────────────────────────────────────────
// 出处：协议文档"伺服 192.168.6.6:2000 ← 控制主机 192.168.6.10:1000"（见 McztVocab 头注）。
// 伺服 MAC 协议未给，型号页传全零，连上后由 ARP 学到。
static constexpr auto deviceIPv4 = "192.168.6.6";
static constexpr int devicePort = 2000;
static constexpr auto hostIPv4 = "192.168.6.10";
static constexpr int hostPort = 1000;
} // namespace McztConfig
