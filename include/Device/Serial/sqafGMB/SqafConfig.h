#pragma once

// ============================================================
// SqafConfig — sqaf 云台常量店（编译期常量；独立文件 = 型号夹宪法，对齐 HfnlConfig）
//
// 纪律（2026-07-06 修正案）：店 = 型号夹宪法，**夹内皆可读、夹外不可及**（UI 型号页直读者
// 除外：GMBDock 旋钮范围）。形参结构体只立在真正的通用边界上；夹内消费点（官邸工厂 /
// kModel 装配）直读本宪法。原 SerialProtocol::k*（"协议期常量随词典走"的旧裁决）整体归店：
// 店持数值事实，词典只留词汇与成帧内核；哪些上限是协议定死的字节事实，就地注明出处。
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
    static constexpr double panMin = 0.0;   // 水平轴——SqafDevice::kModel 构造即取此
    static constexpr double panMax = 360.0;
    static constexpr double tiltMin = 0.0;  // 俯仰轴
    static constexpr double tiltMax = 90.0;
    static constexpr double angleDefault = 0.0; // 云台角输入框默认值（°，两轴共用）

    // ── 任务期常量（官邸工厂实参填发）──────────────────────────
    static constexpr double angleTol = 0.05;        // 角度到位判差阈值（°）。TODO: 待调（接机）
    static constexpr int expectedDurationMs = 5000; // 完成看门狗：单次云台动作预期时长上限
} // namespace SqafConfig
