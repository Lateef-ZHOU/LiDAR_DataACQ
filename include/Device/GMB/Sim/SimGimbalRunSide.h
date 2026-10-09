#pragma once
#include <chrono>
#include <QByteArray>
#include <QList>

#include "Algorithm/Geometry/GimbalModel.h" // PanTiltModel（目标位形）
#include "Device/Handle/SimGimbalHandle.h"  // 线协议 SimGimbalWire（官邸与句柄共用）+ MotionLimits

// ============================================================
// 虚拟云台的宪法常量店 + 运行侧词汇（意图 → 指令）
//
// 行程照铭辰（水平整圈带滑环、俯仰 −2°～92°），好让任务计划在真机与虚拟机之间原样互换；速度、加速度、
// 判到位的容差与驻留都是本型号自己的常量，与真机互不抄数。指令就是 SimGimbalWire 的 POD：
// 启动命令携带目标位形与限速，停机命令抱闸。
// ============================================================
namespace SimGimbalConfig
{
inline constexpr double panMin = 0.0;
inline constexpr double panMax = 360.0;
inline constexpr double tiltMin = -2.0;
inline constexpr double tiltMax = 92.0;
inline constexpr double panSpeedDefault = 30.0;  // °/s
inline constexpr double tiltSpeedDefault = 20.0; // °/s
inline constexpr double speedMax = 120.0;
inline constexpr double speedStep = 0.1;
inline constexpr double accelDefault = 40.0; // °/s²
inline constexpr double accelMax = 400.0;
inline constexpr double accelStep = 1.0;
inline constexpr double angleTol = 0.05;
inline constexpr std::chrono::milliseconds settleHold{500};
inline constexpr int expectedDurationMs = 60000;
inline constexpr auto uplinkInterval = std::chrono::milliseconds{20};
inline constexpr auto angleChartWindow = std::chrono::minutes{2};
} // namespace SimGimbalConfig

namespace SimGimbalVocab
{
[[nodiscard]] inline bool withinTravel(const PanTiltModel &p)
{
    return p.pan() >= SimGimbalConfig::panMin && p.pan() <= SimGimbalConfig::panMax &&
           p.tilt() >= SimGimbalConfig::tiltMin && p.tilt() <= SimGimbalConfig::tiltMax;
}
[[nodiscard]] inline QList<QByteArray> startOf(const PanTiltModel &target, const MotionLimits &limits)
{
    return {SimGimbalWire::encode(
        SimGimbalWire::Command{SimGimbalWire::Command::GoTo, target.pan(), target.tilt(), limits})};
}
[[nodiscard]] inline QList<QByteArray> stopOf()
{
    return {SimGimbalWire::encode(SimGimbalWire::Command{SimGimbalWire::Command::Stop, 0.0, 0.0, {}})};
}
} // namespace SimGimbalVocab
