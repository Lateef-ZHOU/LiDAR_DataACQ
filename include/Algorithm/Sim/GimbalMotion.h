#pragma once
#include <algorithm>
#include <cmath>

#include "Algorithm/Geometry/GimbalModel.h" // PanTiltModel（位形）

// ============================================================
// GimbalMotion —— 虚拟云台的运动模型：两轴各走梯形速度曲线趋近目标
//
// 它是虚拟云台句柄里的"电机"。只认位形，不认指令报文：句柄把启动命令译成 aim()、把停机译成 halt()，
// 再按自己的节拍 step()，每拍把 pose() 回报出去。
//   · 每根轴都是一圈（位形环面），所以都走圆周上的短程；虚拟云台带滑环，两个方向都走得通。
//   · 每轴限速、共用一个加速度上限：加速段、匀速段、减速段，距离短就是三角形曲线。这是电机的口径
//     （距离决定时长），不是动画的口径（时长固定、按曲线走完）——所以不用 Qt 动画（用户定）。
//   · 停机 = 抱闸：速度清零、目标钉在当前位形。
// 纯值类，不认识线程与设备。
// ============================================================
struct MotionLimits
{
    double panSpeedDps;  // 水平限速（°/s）
    double tiltSpeedDps; // 俯仰限速（°/s）
    double accelDps2;    // 两轴共用的加速度上限（°/s²）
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
    void halt()
    {
        target_ = pose_;
        panVel_ = tiltVel_ = 0.0;
    }

    // 推进 dt 秒。
    void step(const double dtSec)
    {
        double pan = pose_.pan();
        double tilt = pose_.tilt();
        stepAxis(pan, panVel_, shortest(target_.pan() - pan), limits_.panSpeedDps, limits_.accelDps2, dtSec);
        stepAxis(tilt, tiltVel_, shortest(target_.tilt() - tilt), limits_.tiltSpeedDps, limits_.accelDps2, dtSec);
        pose_ = PanTiltModel(pan, tilt); // 构造折进各轴的窗
    }

    [[nodiscard]] const PanTiltModel &pose() const { return pose_; }
    [[nodiscard]] const PanTiltModel &target() const { return target_; }
    [[nodiscard]] double panVelocity() const { return panVel_; }
    [[nodiscard]] double tiltVelocity() const { return tiltVel_; }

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

    // 一根轴走一拍。delta = 到目标的有向距离；vel 是沿轴的有向速度（进出）。
    // 规则：剩余距离装不下刹车距离 v²/(2a) 就减速，否则朝目标加速到限速；反向在跑时先减速再掉头，
    // 这都归"朝目标加速"一条；刹车段末尾不许过头，到点即停。
    static void stepAxis(double &pos, double &vel, const double delta, const double vmax, const double accel,
                         const double dt)
    {
        const double dist = std::abs(delta);
        if (dist == 0.0 && vel == 0.0)
            return;
        const double dir = delta >= 0.0 ? 1.0 : -1.0;
        const double v0 = vel * dir; // 沿目标方向的速度分量，可负（正在远离）
        const bool braking = v0 > 0.0 && v0 * v0 / (2.0 * accel) >= dist;
        double v1 = braking ? std::max(v0 - accel * dt, 0.0) : std::min(v0 + accel * dt, vmax);
        double s = 0.5 * (v0 + v1) * dt;
        if (braking && s >= dist)
        {
            s = dist;
            v1 = 0.0;
        }
        pos += dir * s;
        vel = dir * v1;
    }

    PanTiltModel pose_;
    PanTiltModel target_;
    MotionLimits limits_{0.0, 0.0, 1.0};
    double panVel_ = 0.0;
    double tiltVel_ = 0.0;
};
