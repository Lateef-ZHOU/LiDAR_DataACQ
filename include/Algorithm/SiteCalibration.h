#pragma once
#include <cmath>
#include <QList>
#include <QVector>

#include "Algorithm/Geometry.h"

// ============================================================
// SiteCalibration — 站点标定（手眼标定 AX=XB，分离地基与手机偏差）
//
// 物理模型（全程旋转、roll 全在场）：手机贴云台顶，第 i 点已知云台姿态 gimbal_i、手机实测世界系
// 全朝向 measured_i，满足
//     R_meas_i = R_base · R_gimbal_i · R_offset
//   R_base  ：地基安装姿态（= 零位三元组，待求）
//   R_offset：手机相对云台顶的固定偏差（待求）
//
// 解法（两步，皆为旋转，不假设 pan 等分、不丢 roll）：
//   ① 手眼：相邻对的相对运动 A=R_meas_iᵀR_meas_j、B=R_gimbal_iᵀR_gimbal_j 满足 B=R_off·A·R_offᵀ，
//      即旋转向量 log(B)=R_off·log(A)。累加 Wahba 阵 M=Σ log(B)·log(A)ᵀ，最近旋转即 R_offset。
//      **需 ≥2 个不平行的相对转轴** → 标定时云台除 pan 还须 tilt（俯仰激励）；否则转轴共线、
//      R_offset 与 R_base 绕 pan 轴的分量不可分（规范自由度），此时**退化为 R_offset=I**、只解 R_base。
//   ② 回代：R_base = 平均_i( R_meas_i · (R_gimbal_i·R_offset)ᵀ )，求和后投影回 SO(3)。
//
// 约定：ENU(东,北,天)；方位真北顺时针(°)、高度抬头为正(°)、翻滚(°)。样本按运动顺序传入（相邻相对
// 旋转避免接近 180°，否则旋转向量轴向不可靠）。声明/定义分开，inline 类外（header-only，单文件）。
// ============================================================
class SiteCalibration
{
public:
    struct Sample
    {
        Geometry::Angles gimbal;   ///< 已知云台姿态（horizontal=pan / vertical=tilt / roll，°）
        Geometry::Angles measured; ///< 手机实测世界系全朝向（方位 / 高度 / 翻滚，°）
    };

    struct Estimate
    {
        Geometry::Angles base;     ///< 地基零位姿态 R_base（方位 / 高度 / 翻滚，°）
        Geometry::Angles offset;   ///< 手机相对云台顶偏差 R_offset（°）；数据仅 pan 时退化为 0
        bool offsetResolved = false; ///< true=俯仰激励足够、R_offset 被显式解出；false=退化为 I
        double residualDeg = 0.0;  ///< 拟合 RMS 残差 (°)，越小越可信
        bool ok = false;
    };

    // N<3 / 旋转求解退化 → ok=false。
    [[nodiscard]] static Estimate estimateFromSamples(const QList<Sample> &samples);
};

// ============================================================
// SiteCalibration — inline 实现（类外，header-only）
// ============================================================

inline SiteCalibration::Estimate SiteCalibration::estimateFromSamples(const QList<Sample> &samples)
{
    using namespace Geometry;
    Estimate res;
    const int N = samples.size();
    if (N < 3) return res;

    QVector<Mat3> Rm(N), Rg(N); // 各点：手机实测旋转 / 云台已知旋转
    for (int i = 0; i < N; ++i)
    {
        Rm[i] = rotationFromAngles(samples[i].measured);
        Rg[i] = rotationFromAngles(samples[i].gimbal);
    }

    // ① 手眼解 R_offset：相邻对的相对旋转向量 b = R_off·a，累加 Wahba 阵 M = Σ b·aᵀ。
    Mat3 M{};
    for (int i = 0; i + 1 < N; ++i)
    {
        const Vec3 a = logRotation(transpose(Rm[i]) * Rm[i + 1]);
        const Vec3 b = logRotation(transpose(Rg[i]) * Rg[i + 1]);
        const double pairs[3] = {b.x, b.y, b.z};
        const double cols[3] = {a.x, a.y, a.z};
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                M.m[r][c] += pairs[r] * cols[c];
    }
    Mat3 Roff = identity();
    const Mat3 cand = nearestRotation(M);
    if (determinant(cand) > 0.5) // 两轴激励充分 → 采纳；否则（转轴共线/退化）退回 I
    {
        Roff = cand;
        res.offsetResolved = true;
    }

    // ② 回代旋转平均求 R_base：S = Σ R_meas_i·(R_gimbal_i·R_off)ᵀ，投影回 SO(3)。
    Mat3 S{};
    for (int i = 0; i < N; ++i)
    {
        const Mat3 Rbi = Rm[i] * transpose(Rg[i] * Roff);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                S.m[r][c] += Rbi.m[r][c];
    }
    const Mat3 Rbase = nearestRotation(S);
    if (determinant(Rbase) < 0.5) return res; // 求和退化（朝向自相矛盾）→ 失败

    // ③ 残差：predicted = R_base·R_gimbal_i·R_off，与实测的失配旋转取角，RMS。
    double sse = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const Mat3 err = transpose(Rbase * Rg[i] * Roff) * Rm[i];
        const double ang = norm(logRotation(err)); // 失配角（弧度）
        sse += ang * ang;
    }

    res.base = anglesFromRotation(Rbase);
    res.offset = anglesFromRotation(Roff);
    res.residualDeg = std::sqrt(sse / N) * (180.0 / kPi);
    res.ok = true;
    return res;
}
