#pragma once

// ============================================================
// StdSleepConfig — std 睡眠伪设备常量店（独立文件 = 型号夹宪法，对齐 HfnlConfig / SqafConfig）
//
// 伪设备的"型号"= 标准库，店里只有一条任务期常量。仪式虽小，三族形制统一：
// 店 = 型号夹宪法，夹内皆可读、夹外不可及（本夹消费点只有官邸工厂）。
// ============================================================
namespace StdSleepConfig {
    // 看门狗须比实际等待长几秒：保证截止表到点（sleep 结束）先于 awaiter 看门狗超时触发
    // （RunAwaiter 自持 QTimer——超时即取消本次等待、交付半填），否则等待永远以超时收场。
    static constexpr int resendMarginMs = 3000;
} // namespace StdSleepConfig
