#pragma once
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <QVector>

#include "Algorithm/Wind/RangeGate.h"
#include "Algorithm/Geometry/GimbalModel.h"

// ============================================================
// WindProfile — 多波束径向风反演风廓线
//
// 一轮 ≥4 个不同方位的波束（各自世界系方位角/高度角 + 一列径向风速），最小二乘解出
// 每个高度门的 (u,v,w)，给出水平风速/风向/垂直速度/高度。
//
// Input.ws 裸值自持（QVector 是 COW 值类，不套指针壳）。调用方（两只 worker）把最近 kBeams 束
// 存在定长环里，Calc 以 span **只看不拷**——每束带着一份 optional<WorldModel>（内含堆向量），
// 先拷成一份 QVector<Input> 再算就是白搬。
// ============================================================
namespace WindProfile
{
    // **一组反演用几束**——全栈唯一事实源。这个数同时被三处使用，三处必须一致，否则风廓线
    // 要么永远凑不齐、要么拿半组去反演：
    //   · 本文件 Calc 的下限（少于它，方位矩阵解不出三个风分量）；
    //   · worker 的风廓线**环长**（HfnlWorker / LidarQWorker）；
    //   · 四轴计划的**束数**（CycleTask / SnakeTask 的固定束数），协程的同步位间隔正建立在两者相等上。
    // 它既是算法的下限，也是系统的选择（正好取下限）。要改成 6 束扫描，只改这一行。
    inline constexpr int kBeams = 4;

    struct Input
    {
        /// 该波束的**世界朝向**（只读方位与高度；翻滚与光束无关）。**空 = 朝向未知**。
        /// **参考系由类型钉住**：只收 `WorldModel`，由编排层经云台族口 `worldOf` 换好再交——
        /// 收一袋裸数的话，喂进来的若是云台角，基座一歪就指错且不响。
        std::optional<WorldModel> dir;
        QVector<double> ws; ///< 该波束径向风速（每门一个；COW 值类，裸值自持）
    };

    struct Result
    {
        QVector<double> hSpeed; ///< 水平风速
        QVector<double> hDir;   ///< 水平风向 (°)
        QVector<double> vSpeed; ///< 垂直速度
        QVector<double> high;   ///< 高度 (m)
    };

    // 反演：beams 以 span 只读借看（调用方的环，零拷贝）。束数不足 kBeams / 任一束朝向未知 / 伪逆奇异 /
    // ws 空或长度不一 → 返回空 optional（Result 四列皆 COW 值类，optional 即"有无"信号，不另套指针壳）。
    //   gateSpacingMeters 必须与 ws 所属通道门距一致（HOM 150 / CDL 60），否则高度刻度全错。
    [[nodiscard]] inline std::optional<Result>
    Calc(const std::span<const Input> beams, const double gateSpacingMeters)
    {
        const int N = static_cast<int>(beams.size());
        if (N < kBeams) return std::nullopt;
        for (const auto &b : beams)
            if (!b.dir) return std::nullopt; // 任一束朝向未知（无云台 / 到位斗上还没有实测位形）→ 整组不反演

        constexpr double DEG_TO_RAD = std::numbers::pi / 180.0;

        // 设计矩阵每行 = 波束世界指向的单位矢量（ENU 球面→笛卡尔，方位/高度，本就是风反演的内核）。
        QVector<double> A(N * 3);
        for (int i = 0; i < N; ++i)
        {
            const double h = beams[i].dir->azimuth() * DEG_TO_RAD;
            const double v = beams[i].dir->elevation() * DEG_TO_RAD;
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
        if (!AtA_inv) return std::nullopt; // 伪逆 (AᵀA)⁻¹ 奇异 → 几何退化

        QVector<double> Pinv(3 * N, 0.0);
        for (int r = 0; r < 3; ++r)
            for (int i = 0; i < N; ++i)
            {
                double val = 0.0;
                for (int c = 0; c < 3; ++c)
                    val += AtA_inv(r, c) * A[i * 3 + c];
                Pinv[r * N + i] = val;
            }

        const int nGates = beams[0].ws.size(); // ws 是裸值、必在；空列即 0 门
        if (nGates == 0) return std::nullopt;
        for (int i = 1; i < N; ++i)
        {
            if (beams[i].ws.size() != nGates) return std::nullopt;
        }

        Result result; // 栈上直构；return 处隐式 move 交 optional
        result.hSpeed.resize(nGates);
        result.hDir.resize(nGates);
        result.vSpeed.resize(nGates);
        result.high.resize(nGates);

        // 高度 = 斜距 × **sin**(高度角)。高度角自水平面起、抬头为正（WorldModel 的 el），
        // 与上面设计矩阵的竖直分量 sin(v) 是同一个口径。
        // ⚠ 别写成 cos：高度 = 斜距 × cos 是**天顶角**口径的式子，而喂进来的是高度角。写反了不会
        // 报错——60° 高度角下算出的高度只有正确值的 58%（cos60° / sin60°），还随风廓线一起落盘；
        // 只有 45° 时两者碰巧相等。
        double meanEl = 0.0;
        for (int i = 0; i < N; ++i) meanEl += beams[i].dir->elevation() * DEG_TO_RAD;
        meanEl /= N;
        const double sinEl = std::sin(meanEl);
        const double *pinvU = Pinv.constData() + 0 * N;
        const double *pinvV = Pinv.constData() + 1 * N;
        const double *pinvW = Pinv.constData() + 2 * N;

#pragma omp parallel for
        for (int k = 0; k < nGates; ++k)
        {
            result.high[k] = RangeGate::rangeOf(k, gateSpacingMeters) * sinEl; // 门 → 斜距只此一处
            double uk = 0.0, vk = 0.0, wk = 0.0;
            bool valid = true;
            for (int i = 0; i < N; ++i)
            {
                const double vr = beams[i].ws[k]; // const 元素直读
                if (std::isnan(vr)) { valid = false; break; }
                uk += pinvU[i] * vr;
                vk += pinvV[i] * vr;
                wk += pinvW[i] * vr;
            }
            if (valid)
            {
                result.hSpeed[k] = std::sqrt(uk * uk + vk * vk);
                const double dir = std::atan2(-uk, -vk) * (180.0 / std::numbers::pi);
                result.hDir[k] = dir < 0.0 ? dir + 360.0 : dir;
                result.vSpeed[k] = wk;
            }
            else
            {
                result.hSpeed[k] = std::numeric_limits<double>::quiet_NaN();
                result.hDir[k]   = std::numeric_limits<double>::quiet_NaN();
                result.vSpeed[k] = std::numeric_limits<double>::quiet_NaN();
            }
        }
        return result;
    }
} // namespace WindProfile
