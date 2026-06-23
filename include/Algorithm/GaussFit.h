#pragma once
#include <algorithm>
#include <cmath>
#include <QtGlobal>

// ============================================================
// GaussFit — 单峰高斯拟合（谱线 → 峰位/峰宽/幅值/基底）
//
// 在「频点索引空间」工作（x = bin 下标），与世界坐标无关，故不依赖 Geometry。
// 谱图每行一次 EstimateInitialParams → FitLM，由 FrameProcessor::computeWindCNR 调用。
// ============================================================
namespace GaussFit
{
    struct Params
    {
        double A = 1.0;  ///< 峰幅值
        double x0 = 0.0; ///< 峰位（bin）
        double w = 1.0;  ///< 高斯宽（σ，bin）
        double d = 0.0;  ///< 基底
    };

    struct Result
    {
        Params params;
        int iterations = 0;
        double residual = 0.0;
        bool converged = false;
    };

    namespace detail
    {
        [[nodiscard]] inline double gauss(const double x, const double A, const double x0,
                                          const double w, const double d)
        {
            const double dx = (x - x0) / w;
            return A * std::exp(-0.5 * dx * dx) + d;
        }
    } // namespace detail

    // ────── 初始参数估计 ──────
    [[nodiscard]] inline Params EstimateInitialParams(const quint64 *y, const int n)
    {
        Params p;
        if (n <= 0) return p;

        p.d = (static_cast<double>(y[0]) + static_cast<double>(y[n - 1])) * 0.5;

        int iMax = 0;
        quint64 yMax = y[0];
        for (int i = 1; i < n; ++i)
        {
            if (y[i] > yMax)
            {
                yMax = y[i];
                iMax = i;
            }
        }
        p.A = static_cast<double>(yMax) - p.d;
        p.x0 = static_cast<double>(iMax);

        const double halfMax = p.d + p.A * 0.5;
        int left = iMax, right = iMax;
        while (left > 0 && static_cast<double>(y[left]) > halfMax) --left;
        while (right < n - 1 && static_cast<double>(y[right]) > halfMax) ++right;
        const double fwhm = right - left;
        p.w = fwhm > 0.0 ? fwhm / 2.3548 : 1.0;

        if (p.A <= 0.0) p.A = 1.0;
        if (p.w <= 0.0) p.w = 1.0;

        return p;
    }

    // ────── Levenberg-Marquardt 拟合 ──────
    [[nodiscard]] inline Result FitLM(const quint64 *y, const int n, const Params &init,
                                      const int maxIter = 50, const double tol = 1e-6)
    {
        using detail::gauss;
        constexpr int NP = 4;

        Result result;
        result.params = init;
        result.converged = false;

        if (n < NP) return result;

        double A = init.A, x0 = init.x0, w = init.w, d = init.d;

        auto calcSSE = [&](const double a, const double b, const double c, const double e) {
            double sse = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double r = static_cast<double>(y[i]) - gauss(i, a, b, c, e);
                sse += r * r;
            }
            return sse;
        };

        double lambda = 1e-3;
        double sse = calcSSE(A, x0, w, d);

        for (int iter = 0; iter < maxIter; ++iter)
        {
            double JtJ[NP][NP] = {};
            double Jtr[NP] = {};

            for (int i = 0; i < n; ++i)
            {
                const double xi = i;
                const double dx = (xi - x0) / w;
                const double expv = std::exp(-0.5 * dx * dx);
                const double ri = static_cast<double>(y[i]) - (A * expv + d);

                double J[NP];
                J[0] = expv;
                J[1] = A * expv * dx / w;
                J[2] = A * expv * dx * dx / w;
                J[3] = 1.0;

                for (int r = 0; r < NP; ++r)
                {
                    Jtr[r] += J[r] * ri;
                    for (int c = 0; c < NP; ++c)
                        JtJ[r][c] += J[r] * J[c];
                }
            }

            double H[NP][NP];
            for (int r = 0; r < NP; ++r)
            {
                for (int c = 0; c < NP; ++c)
                    H[r][c] = JtJ[r][c];
                H[r][r] *= 1.0 + lambda;
            }

            double aug[NP][NP + 1];
            for (int r = 0; r < NP; ++r)
            {
                for (int c = 0; c < NP; ++c)
                    aug[r][c] = H[r][c];
                aug[r][NP] = Jtr[r];
            }

            bool singular = false;
            for (int col = 0; col < NP; ++col)
            {
                int pivotRow = col;
                for (int r = col + 1; r < NP; ++r)
                    if (std::abs(aug[r][col]) > std::abs(aug[pivotRow][col]))
                        pivotRow = r;
                if (pivotRow != col)
                    for (int c = 0; c <= NP; ++c)
                        std::swap(aug[col][c], aug[pivotRow][c]);
                if (std::abs(aug[col][col]) < 1e-15)
                {
                    singular = true;
                    break;
                }
                for (int r = col + 1; r < NP; ++r)
                {
                    const double factor = aug[r][col] / aug[col][col];
                    for (int c = col; c <= NP; ++c)
                        aug[r][c] -= factor * aug[col][c];
                }
            }

            if (singular)
            {
                lambda *= 10.0;
                continue;
            }

            double dp[NP];
            for (int r = NP - 1; r >= 0; --r)
            {
                dp[r] = aug[r][NP];
                for (int c = r + 1; c < NP; ++c)
                    dp[r] -= aug[r][c] * dp[c];
                dp[r] /= aug[r][r];
            }

            const double A_new = A + dp[0];
            const double x0_new = x0 + dp[1];
            double w_new = w + dp[2];
            const double d_new = d + dp[3];

            if (w_new <= 0.0) w_new = std::abs(w_new) + 1e-6;

            if (const double sse_new = calcSSE(A_new, x0_new, w_new, d_new); sse_new < sse)
            {
                A = A_new;
                x0 = x0_new;
                w = w_new;
                d = d_new;

                const double improvement = (sse - sse_new) / (sse + 1e-30);
                sse = sse_new;
                lambda *= 0.1;

                if (improvement < tol)
                {
                    result.iterations = iter + 1;
                    result.converged = true;
                    break;
                }
            }
            else
            {
                lambda *= 10.0;
            }

            result.iterations = iter + 1;
        }

        result.params = {A, x0, std::abs(w), d};
        result.residual = sse;
        if (result.iterations == maxIter && !result.converged)
            result.converged = false;

        return result;
    }
} // namespace GaussFit
