#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>
#include <span>
#include "Algorithm/Wind/VerticalWindProfile.h"

#include "Algorithm/Geometry/Matrix.h" // LinAlg::Vec3（ENU 三维风）

// ============================================================
// WindField —— 虚拟风场：定常、水平均匀，只随高度变化的风廓线
//
// 这是数字样机里的"大气"在某一时刻的定格。按高度分层给定（高度、风速、风向、垂直速度），层与层之间按 ENU 分量
// 线性插值，两端之外取端值。三种常用风场都是它的特例，由具名构造口给出：匀强、线性剪切、分层。
// **水平均匀**（用户定：一周交付，先跑通链路）：windAt 只问高度，不问水平位置，所以同一时刻同一高度上四束看到的是
// 同一个风，反演的真值因此是精确可知的，这正是仿真能给出误差表的根据。时域变化不住这里：WindFieldSource 每拍按时刻出一张。
//
// 口径与反演一致（WindProfile）：ENU，x 东、y 北、z 上；风向是气象"来向"，真北顺时针，于是
//   u = −s·sin(dir)、v = −s·cos(dir)，反演算回来的 hDir = atan2(−u, −v) 恰好还原。
// 高度是离地高度（米），与风廓线的 high（斜距 × sin 高度角）同口径。纯值类，不认识任何设备。
// ============================================================
class WindField
{
public:
    // 一层：高度（m）、水平风速（m/s）、风向（°，来向、真北顺时针）、垂直速度（m/s，向上为正）
    using Layer = WindLayer;

    // 匀强：各高度同一个风。
    [[nodiscard]] static WindField uniform(const double speed, const double dirDeg, const double vertical = 0.0)
    {
        return WindField({{0.0, speed, dirDeg, vertical}});
    }

    // 线性剪切：风速、风向随高度线性变化，从地面到 topM，之外取端值。gain 的单位是每千米。
    [[nodiscard]] static WindField linearShear(const double speedAtGround, const double speedGainPerKm,
                                               const double dirAtGroundDeg, const double dirGainPerKm,
                                               const double topM, const double vertical = 0.0)
    {
        const double km = topM / 1000.0;
        return WindField({{0.0, speedAtGround, dirAtGroundDeg, vertical},
                          {topM, speedAtGround + speedGainPerKm * km, dirAtGroundDeg + dirGainPerKm * km, vertical}});
    }

    // 分层：任意层表（按高度排序，重复高度取后者）。
    [[nodiscard]] static WindField layered(std::vector<Layer> layers) { return WindField(std::move(layers)); }

    // 该高度的风（ENU 三维，m/s）。
    [[nodiscard]] LinAlg::Vec3 windAt(const double heightM) const { return windAt(layers_, heightM); }
    [[nodiscard]] static LinAlg::Vec3 windAt(std::span<const Layer> layers, const double heightM)
    {
        if (heightM <= layers.front().heightM) return toENU(layers.front());
        if (heightM >= layers.back().heightM) return toENU(layers.back());
        const auto upper = std::upper_bound(layers.begin(), layers.end(), heightM,
            [](double h, const Layer &layer) { return h < layer.heightM; });
        const Layer &b = *upper;
        const Layer &a = *(upper - 1);
        const double t = (heightM - a.heightM) / (b.heightM - a.heightM);
        return toENU(a) * (1.0 - t) + toENU(b) * t;
    }

    // 分层描述（给界面回显与文档用）。
    [[nodiscard]] const std::vector<Layer> &layers() const { return layers_; }

    // 该高度的一层描述（风速、风向、垂直速度）：windAt 的逆换算，风向仍是气象来向、[0, 360)。真值图按高度取样用它。
    [[nodiscard]] Layer layerAt(const double heightM) const { return fromENU(heightM, windAt(heightM)); }

private:
    explicit WindField(std::vector<Layer> layers) : layers_(std::move(layers))
    {
        std::stable_sort(layers_.begin(), layers_.end(),
            [](const Layer &a, const Layer &b) { return a.heightM < b.heightM; });
        std::size_t used = 0;
        for (const Layer &layer : layers_) {
            if (used && layers_[used - 1].heightM == layer.heightM) layers_[used - 1] = layer;
            else layers_[used++] = layer;
        }
        layers_.resize(used);
    }

    [[nodiscard]] static LinAlg::Vec3 toENU(const Layer &l)
    {
        const double rad = l.dirDeg * std::numbers::pi / 180.0;
        return {-l.speed * std::sin(rad), -l.speed * std::cos(rad), l.vertical};
    }
    // toENU 的逆：水平风速 = |(u, v)|，来向 = atan2(−u, −v)（与 WindProfile 反演出的 hDir 同一式子）。
    [[nodiscard]] static Layer fromENU(const double heightM, const LinAlg::Vec3 &w)
    {
        double dir = std::atan2(-w.x(), -w.y()) * 180.0 / std::numbers::pi;
        if (dir < 0.0)
            dir += 360.0; // 负零度角加 360 会圆整成 360.0，再折一次才落回 [0, 360)
        if (dir >= 360.0)
            dir -= 360.0;
        return {heightM, std::hypot(w.x(), w.y()), dir, w.z()};
    }

    std::vector<Layer> layers_; // 高度有序的层值；查询时按 ENU 分量插值
};
