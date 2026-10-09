#pragma once
#include <algorithm>
#include <cmath>

#include "Algorithm/Geometry/GimbalModel.h" // PanTiltModel（位形）

// ============================================================
// GimbalMotion —— 虚拟云台的运动模型：两轴各按限速匀速趋近目标
//
// 它是虚拟云台句柄里的"电机"。只认位形，不认指令报文：句柄把启动命令译成 aim()、把停机译成 halt()，
// 再按自己的节拍 step()，每拍把 pose() 回报出去。
//   · 每根轴都是一圈（位形环面），所以都走圆周上的短程；虚拟云台带滑环，两个方向都走得通。
//   · 每轴一个限速，匀速走、到点即停，没有加减速段（用户定：底层从简）。这是电机的口径（距离决定时长），
//     不是动画的口径（时长固定、按曲线走完）——所以不用 Qt 动画（用户定）。
//   · 停机 = 目标钉在当前位形。
// 纯值类，不认识线程与设备。
// ============================================================
struct MotionLimits
{
    double panSpeedDps;  // 水平限速（°/s）
    double tiltSpeedDps; // 俯仰限速（°/s）
};

class GimbalMotion
{
public:
    explicit GimbalMotion(const PanTiltModel &start) : pose_(start), target_(start) {}

    void aim(const PanTiltModel &target, const MotionLimits &limits)
    {
        target_ = target;
        limits_ = limits;
    }
    void halt() { target_ = pose_; }

    // 推进 dt 秒：每轴朝目标走 min(限速·dt, 剩余距离)。
    void step(const double dtSec)
    {
        pose_ = PanTiltModel(stepAxis(pose_.pan(), target_.pan(), limits_.panSpeedDps * dtSec),
                             stepAxis(pose_.tilt(), target_.tilt(), limits_.tiltSpeedDps * dtSec)); // 构造折进各轴的窗
    }

    [[nodiscard]] const PanTiltModel &pose() const { return pose_; }
    [[nodiscard]] const PanTiltModel &target() const { return target_; }

private:
    // 圆周上的短程：把差折到 (−180°, 180°]。
    [[nodiscard]] static double shortest(double deltaDeg)
    {
        deltaDeg = std::fmod(deltaDeg, 360.0);
        if (deltaDeg > 180.0)
            deltaDeg -= 360.0;
        else if (deltaDeg <= -180.0)
            deltaDeg += 360.0;
        return deltaDeg;
    }
    // 一根轴走一拍：沿短程方向走 stride，不过头。
    [[nodiscard]] static double stepAxis(const double pos, const double target, const double stride)
    {
        const double delta = shortest(target - pos);
        return pos + std::clamp(delta, -stride, stride);
    }

    PanTiltModel pose_;
    PanTiltModel target_;
    MotionLimits limits_{0.0, 0.0};
};
