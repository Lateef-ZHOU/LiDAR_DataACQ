#pragma once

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
    // （**消费者**：PanTiltModel 的范围是图册的基本域、不冒充设备行程（见其类注）。这四个数今天的去处是
    //  UI 的角度输入校验器，与官邸 makeCollector 的行程检查（2026-09-15 起：超出即不造斗）。基本域已放宽到
    //  俯仰 ±90°，本卡俯仰只到 0°~90°——两者本就不是一回事。）
    // 俯仰 0°~90° **有实测依据**（2026-09-15 用户用方向键连动试过）：转到 0° 与 90° 都会自己停下，像是硬限位。
    // 本卡没有协议文档，编码能表示整圈，行程以这次实测为准。
    static constexpr double panMin = 0.0;   // 水平轴——UI 角度输入框的上下限
    static constexpr double panMax = 360.0;
    static constexpr double tiltMin = 0.0;  // 俯仰轴
    static constexpr double tiltMax = 90.0;
    static constexpr double angleDefault = 0.0; // 云台角输入框默认值（°，两轴共用）

    // ── 任务期常量（官邸工厂实参填发）──────────────────────────
    static constexpr double angleTol = 0.05;        // 角度到位判差阈值（°）。TODO: 待调（接机）
    // Direc（方向键连动）判到位前至少要收到几格窗（2026-09-13 用户裁定）。判静止分不清"停下了"
    // 与"还没起转"，两者读数一样，只能加保险：新斗先攒够这几格再判。经、纬应答交替到达时，
    // 4 格恰好让两轴各有两个出生后的采样。Angle 模式不设门槛（有目标判据兜着）。TODO: 待调（接机）
    static constexpr int direcMinWindows = 4;
    static constexpr int expectedDurationMs = 5000; // 超时时限：单次云台动作预期时长上限
} // namespace SqafConfig
