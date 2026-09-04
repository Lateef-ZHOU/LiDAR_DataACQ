#pragma once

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
// 上行帧直报速度（不像 sqaf 要靠相邻两帧角度差反推），故"到位"= 速度码归零 + 角度贴近目标；
// 本常量只管后半条。协议分辨率是 0.01°，取 0.05° 留四个最小刻度的余量。
static constexpr double angleTol = 0.05; // TODO[接机]: 待实测调整

// ── 单次尝试时限 ────────────────────────────────────────────────────────────
// **不能照抄 sqaf 的 5000**：本云台俯仰轴上限只有 2°/s（协议 McztVocab::TiltSpeedMax），
// 走完 -2°~+92° 整段行程要 ≈47 s；方位 40°/s 走 360° 约 9 s。取 60 s 给俯仰留够余量——
// 时限短于真实行程，看门狗就会在半路停机重发，云台永远走不到。
static constexpr int expectedDurationMs = 60000; // TODO[接机]: 按实测行程时间收紧

// **扇扫 / 循环没有停止条件**（用户裁定 2026-09-04：协议也报不出"异常退出"，不做过度设计）。
// 这类 run 只能被取消，看门狗对它无事可做——而它一旦触发就是"停机 + 重发启动命令"，对连续
// 运动就是周期性顿挫。故给一个远超任何一次会话的时限，等价于关掉看门狗。
// 不用 0 或负数：Device 拿它直喂 QTimer::start，0 会立刻触发。
static constexpr int endlessTimeoutMs = 24 * 60 * 60 * 1000; // 24 h

// ── UI 旋钮默认值 / 步距（型号页直读）────────────────────────────────────────
// 范围直读 McztVocab 的量程常量，此处只补"默认停在哪"与"一格多大"。
static constexpr double panSpeedDefault = 10.0; // °/s
static constexpr double tiltSpeedDefault = 1.0; // °/s
static constexpr double speedStep = 0.1;        // 协议分辨率即最小步距
static constexpr double angleDefault = 0.0;     // 角度输入框默认值（°，两轴共用）
static constexpr double angleStep = 0.01;       // 协议分辨率即最小步距
} // namespace McztConfig
