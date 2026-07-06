#pragma once

// ============================================================
// StdSleepConfig — std 睡眠伪设备常量店（独立文件 = 型号夹宪法，对齐 HfnlConfig / SqafConfig）
//
// 伪设备的"型号"= 标准库，店里只有一条任务期常量。仪式虽小，三族形制统一：
// 店 = 型号夹宪法，夹内皆可读、夹外不可及（本夹消费点只有官邸工厂）。
// ============================================================
namespace StdSleepConfig {
    // resend 超时须比实际等待长几秒：保证截止表到点（sleep 结束）先于 DeviceBase 的
    // onResendTimeout 触发，否则 resend 重发命令把表重置，永远等不完。
    static constexpr int resendMarginMs = 3000;
} // namespace StdSleepConfig
