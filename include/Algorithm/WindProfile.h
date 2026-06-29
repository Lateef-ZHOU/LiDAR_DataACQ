#pragma once
#include <cmath>
#include <limits>
#include <memory>
#include <QVector>

#include "Algorithm/Geometry.h"

// ============================================================
// WindProfile — 多波束径向风反演风廓线
//
// 一轮 ≥4 个不同方位的波束（各自世界系方位角/高度角 + 一列径向风速），最小二乘解出
// 每个高度门的 (u,v,w)，给出水平风速/风向/垂直速度/高度。
//
// Input.ws 自持 shared_ptr：调用方（FrameProcessor worker）按帧累积 QVector<Input>，
// 各 ws 寿命随 vector 元素延续，Last 帧整体 move 进 Calc——无需平行数组兜寿命、无手搓 zip。
// ============================================================
namespace WindProfile
{
    struct Input
    {
        Geometry::Angles dir; ///< 该波束世界朝向（horizontal=方位角 / vertical=高度角，°）
        std::shared_ptr<const QVector<double>> ws; ///< 该波束径向风速（每门一个）
    };

    struct Result
    {
        QVector<double> hSpeed; ///< 水平风速
        QVector<double> hDir;   ///< 水平风向 (°)
        QVector<double> vSpeed; ///< 垂直速度
        QVector<double> high;   ///< 高度 (m)
    };

    // 反演：beams 按值收（move 入）。N<4 / 伪逆奇异 / ws 空或长度不一 → 返回 nullptr。
    //   gateSpacingMeters 必须与 ws 所属通道门距一致（HOM 150 / CDL 60），否则高度刻度全错。
    [[nodiscard]] inline std::unique_ptr<const Result>
    Calc(const QVector<Input> beams, const double gateSpacingMeters)
    {
        constexpr double kPi = Geometry::kPi;
        const int N = beams.size();
        if (N < 4) return nullptr;

        constexpr double DEG_TO_RAD = kPi / 180.0;

        // 设计矩阵每行 = 波束世界指向的单位矢量（ENU 球面→笛卡尔，方位/高度，本就是风反演的内核）。
        QVector<double> A(N * 3);
        for (int i = 0; i < N; ++i)
        {
            const double h = beams[i].dir.horizontal * DEG_TO_RAD;
            const double v = beams[i].dir.vertical * DEG_TO_RAD;
            const double cv = std::cos(v);
            A[i * 3 + 0] = std::sin(h) * cv;
            A[i * 3 + 1] = std::cos(h) * cv;
            A[i * 3 + 2] = std::sin(v);
        }

        LinAlg::Mat3 AtA = LinAlg::Mat3::Zeros();
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                for (int i = 0; i < N; ++i)
                    AtA(r, c) += A[i * 3 + r] * A[i * 3 + c];

        const LinAlg::Mat3 AtA_inv = AtA.inverse();
        if (!AtA_inv) return nullptr; // 伪逆 (AᵀA)⁻¹ 奇异 → 几何退化

        QVector<double> Pinv(3 * N, 0.0);
        for (int r = 0; r < 3; ++r)
            for (int i = 0; i < N; ++i)
            {
                double val = 0.0;
                for (int c = 0; c < 3; ++c)
                    val += AtA_inv(r, c) * A[i * 3 + c];
                Pinv[r * N + i] = val;
            }

        const int nGates = beams[0].ws ? beams[0].ws->size() : 0;
        if (nGates == 0) return nullptr;
        for (int i = 1; i < N; ++i)
        {
            if (!beams[i].ws || beams[i].ws->size() != nGates) return nullptr;
        }

        auto result = std::make_unique<Result>();
        result->hSpeed.resize(nGates);
        result->hDir.resize(nGates);
        result->vSpeed.resize(nGates);
        result->high.resize(nGates);

        double meanEl = 0.0;
        for (int i = 0; i < N; ++i) meanEl += beams[i].dir.vertical * DEG_TO_RAD;
        meanEl /= N;
        const double cosEl = std::cos(meanEl);
        const double *pinvU = Pinv.constData() + 0 * N;
        const double *pinvV = Pinv.constData() + 1 * N;
        const double *pinvW = Pinv.constData() + 2 * N;

#pragma omp parallel for
        for (int k = 0; k < nGates; ++k)
        {
            result->high[k] = (k + 1) * gateSpacingMeters * cosEl;
            double uk = 0.0, vk = 0.0, wk = 0.0;
            bool valid = true;
            for (int i = 0; i < N; ++i)
            {
                const double vr = (*beams[i].ws)[k];
                if (std::isnan(vr)) { valid = false; break; }
                uk += pinvU[i] * vr;
                vk += pinvV[i] * vr;
                wk += pinvW[i] * vr;
            }
            if (valid)
            {
                result->hSpeed[k] = std::sqrt(uk * uk + vk * vk);
                const double dir = std::atan2(-uk, -vk) * (180.0 / kPi);
                result->hDir[k] = dir < 0.0 ? dir + 360.0 : dir;
                result->vSpeed[k] = wk;
            }
            else
            {
                result->hSpeed[k] = std::numeric_limits<double>::quiet_NaN();
                result->hDir[k]   = std::numeric_limits<double>::quiet_NaN();
                result->vSpeed[k] = std::numeric_limits<double>::quiet_NaN();
            }
        }
        return result;
    }
} // namespace WindProfile
