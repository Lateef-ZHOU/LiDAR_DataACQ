#pragma once
#include <cmath>

#include "Algorithm/Geometry/GimbalModel.h" // PanTiltModel（位形）

// ============================================================
// GimbalMotion —— 虚拟云台的运动模型：两轴各按设定速度匀速趋近目标
//
// 它是虚拟云台句柄里的"电机"。只认位形，不认指令报文：句柄把启动命令译成 aim()、把停机译成 halt()，
// 再按自己的节拍 step()，每拍把 pose() 回报出去。
//   · 每根轴都是一圈（位形环面），所以都走圆周上的短程；虚拟云台带滑环，两个方向都走得通。
//   · 速度每轴各一个（°/s），由官邸从页面交来；到位即停，不做加减速。判到位靠的是"进容差圈后驻留"，
//     匀速趋近足够把那套逻辑跑出来（用户定：先跑通，不追求伺服细节）。
// 纯值类，不认识线程与设备。
// ============================================================
class GimbalMotion
{
public:
    GimbalMotion(const PanTiltModel &start, const double panSpeedDps, const double tiltSpeedDps)
        : pose_(start), target_(start), panSpeed_(panSpeedDps), tiltSpeed_(tiltSpeedDps)
    {
    }

    void aim(const PanTiltModel &target) { target_ = target; }
    void halt() { target_ = pose_; }

    // 推进 dt 秒。
    void step(const double dtSec)
    {
        const double pan = approach(pose_.pan(), shortest(target_.pan() - pose_.pan()), panSpeed_ * dtSec);
        const double tilt = approach(pose_.tilt(), shortest(target_.tilt() - pose_.tilt()), tiltSpeed_ * dtSec);
        pose_ = PanTiltModel(pan, tilt); // 构造折进各轴的窗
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

    // 从 from 朝 delta 的方向走至多 maxStep；走得到就落在终点上。
    [[nodiscard]] static double approach(const double from, const double delta, const double maxStep)
    {
        if (std::abs(delta) <= maxStep)
            return from + delta;
        return from + std::copysign(maxStep, delta);
    }

    PanTiltModel pose_;
    PanTiltModel target_;
    double panSpeed_;
    double tiltSpeed_;
};
