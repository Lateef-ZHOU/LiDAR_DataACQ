#pragma once
#include <chrono>

// ============================================================
// SqafConfig — sqaf 云台常量店（编译期常量；型号夹宪法，对齐 HfnlConfig）：夹内皆可读、
// 夹外不可及（UI 型号页直读者除外：Sqaf 设备页旋钮范围）。店持数值事实，词典（SerialProtocol）
// 只留词汇与成帧内核；协议定死的字节事实就地注明出处。
// ============================================================
namespace SqafConfig {
    // ── 预置位 / 速度（范围是 Pelco-D 数据字节的协议事实）──────
    static constexpr int presetDefault = 1; // 预置位编号默认
    static constexpr int presetMin = 1;
    static constexpr int presetMax = 255;   // data 字节上限 0xFF（协议定死）
    static constexpr int speedDefault = 63; // 速度默认 = 协议上限（全速）
    static constexpr int speedMin = 1;
    static constexpr int speedMax = 63;     // Pelco-D 速度字节上限 0x3F（协议定死，无需"待确认"）
    static constexpr int speedStep = 1;

    // ── 轴作动范围（°）：限位真身在电机，此处是"这台云台"的数值事实──
    // （**消费者**：UI 的角度输入校验器，与官邸 makeCollector 的行程检查（2026-09-15 起：超出即不造斗）。
    //  PanTiltModel 的范围是双轴云台的全部位形（水平一周 × 俯仰 ±180°），不冒充设备行程——两者本就不是一回事。）
    // 俯仰 0°~90° **有实测依据**（2026-09-15 用户用方向键连动试过）：转到 0° 与 90° 都会自己停下，像是硬限位。
    // 本卡没有协议文档，编码能表示整圈，行程以这次实测为准。
    static constexpr double panMin = 0.0;   // 水平轴——UI 角度输入框的上下限
    static constexpr double panMax = 360.0;
    static constexpr double tiltMin = 0.0;  // 俯仰轴
    static constexpr double tiltMax = 90.0;

    // ── 任务期常量（官邸工厂实参填发）──────────────────────────
    // 角度判差阈值（°）：造斗时交给族级收集器，"多近算进了容差圈"。TODO: 待调（接机）
    // （Direc 模式"攒够几格才判"的保险 direcMinWindows 于 2026-09-16 删除：方向键连动不再造斗，族级收集器有到位判据兜底。）
    static constexpr double angleTol = 0.05;
    // 进圈后要稳住多久才算到位（2026-09-25 随时间判据一起进来；理由与形制见 GMBCollector 类注）。
    // 本台没有铭辰那种抖动，取与之相同的 500 ms 作起点。TODO: 待调（接机）
    static constexpr std::chrono::milliseconds settleHold{500};
    static constexpr int expectedDurationMs = 5000; // 超时时限：单次云台动作预期时长上限

    // 上行回显间隔：**协议事实**。本卡约每秒两次（用户记）。角度图的环长由它定。
    // 物理上限也支持这个量级：9600 baud 8N1 = 960 B/s，Pelco-D 帧定长 7 B ⇒ 一帧最快 7.3 ms，
    // 本卡远没跑到那儿——500 ms 是设备自己的回传节奏，不是链路限制。
    static constexpr auto uplinkInterval = std::chrono::milliseconds{500};
    // 角度图环长 = **显示窗 ÷ 回显间隔**（口径同铭辰）。= 120000 / 500 = 240 点/线。
    static constexpr int angleChartPoints = 120000 / static_cast<int>(uplinkInterval.count());
} // namespace SqafConfig
