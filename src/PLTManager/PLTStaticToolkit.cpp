#include "PLTStaticToolkit.h"
#include <algorithm>
#include <cmath>

// ────── 内部辅助 ──────

static inline double gauss(const double x, const double A, const double x0, const double w, const double d) {
    const double dx = (x - x0) / w;
    return A * std::exp(-0.5 * dx * dx) + d;
}

// ────── 初始参数估计 ──────

PLTStaticToolkit::GaussParams PLTStaticToolkit::EstimateInitialParams(const quint64 *y, const int n) {
    GaussParams p;
    if (n <= 0) return p;

    p.d = (static_cast<double>(y[0]) + static_cast<double>(y[n - 1])) * 0.5;

    int iMax = 0;
    quint64 yMax = y[0];
    for (int i = 1; i < n; ++i) {
        if (y[i] > yMax) {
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
    const double fwhm = static_cast<double>(right - left);
    p.w = fwhm > 0.0 ? fwhm / 2.3548 : 1.0;

    if (p.A <= 0.0) p.A = 1.0;
    if (p.w <= 0.0) p.w = 1.0;

    return p;
}

// ────── Levenberg-Marquardt 拟合 ──────

PLTStaticToolkit::GaussFitResult PLTStaticToolkit::GaussFitLM(
    const quint64 *y, const int n, const GaussParams &init, const int maxIter, const double tol) {
    constexpr int NP = 4;

    GaussFitResult result;
    result.params = init;
    result.converged = false;

    if (n < NP) return result;

    double A = init.A, x0 = init.x0, w = init.w, d = init.d;

    auto calcSSE = [&](const double a, const double b, const double c, const double e) {
        double sse = 0.0;
        for (int i = 0; i < n; ++i) {
            const double r = static_cast<double>(y[i]) - gauss(static_cast<double>(i), a, b, c, e);
            sse += r * r;
        }
        return sse;
    };

    double lambda = 1e-3;
    double sse = calcSSE(A, x0, w, d);

    for (int iter = 0; iter < maxIter; ++iter) {
        double JtJ[NP][NP] = {};
        double Jtr[NP] = {};

        for (int i = 0; i < n; ++i) {
            const double xi = static_cast<double>(i);
            const double dx = (xi - x0) / w;
            const double expv = std::exp(-0.5 * dx * dx);
            const double ri = static_cast<double>(y[i]) - (A * expv + d);

            double J[NP];
            J[0] = expv;
            J[1] = A * expv * dx / w;
            J[2] = A * expv * dx * dx / w;
            J[3] = 1.0;

            for (int r = 0; r < NP; ++r) {
                Jtr[r] += J[r] * ri;
                for (int c = 0; c < NP; ++c)
                    JtJ[r][c] += J[r] * J[c];
            }
        }

        double H[NP][NP];
        for (int r = 0; r < NP; ++r) {
            for (int c = 0; c < NP; ++c)
                H[r][c] = JtJ[r][c];
            H[r][r] *= 1.0 + lambda;
        }

        double aug[NP][NP + 1];
        for (int r = 0; r < NP; ++r) {
            for (int c = 0; c < NP; ++c)
                aug[r][c] = H[r][c];
            aug[r][NP] = Jtr[r];
        }

        bool singular = false;
        for (int col = 0; col < NP; ++col) {
            int pivotRow = col;
            for (int r = col + 1; r < NP; ++r)
                if (std::abs(aug[r][col]) > std::abs(aug[pivotRow][col]))
                    pivotRow = r;
            if (pivotRow != col)
                for (int c = 0; c <= NP; ++c)
                    std::swap(aug[col][c], aug[pivotRow][c]);
            if (std::abs(aug[col][col]) < 1e-15) {
                singular = true;
                break;
            }
            for (int r = col + 1; r < NP; ++r) {
                const double factor = aug[r][col] / aug[col][col];
                for (int c = col; c <= NP; ++c)
                    aug[r][c] -= factor * aug[col][c];
            }
        }

        if (singular) {
            lambda *= 10.0;
            continue;
        }

        double dp[NP];
        for (int r = NP - 1; r >= 0; --r) {
            dp[r] = aug[r][NP];
            for (int c = r + 1; c < NP; ++c)
                dp[r] -= aug[r][c] * dp[c];
            dp[r] /= aug[r][r];
        }

        double A_new = A + dp[0];
        double x0_new = x0 + dp[1];
        double w_new = w + dp[2];
        double d_new = d + dp[3];

        if (w_new <= 0.0) w_new = std::abs(w_new) + 1e-6;

        const double sse_new = calcSSE(A_new, x0_new, w_new, d_new);

        if (sse_new < sse) {
            A = A_new;
            x0 = x0_new;
            w = w_new;
            d = d_new;

            const double improvement = (sse - sse_new) / (sse + 1e-30);
            sse = sse_new;
            lambda *= 0.1;

            if (improvement < tol) {
                result.iterations = iter + 1;
                result.converged = true;
                break;
            }
        } else {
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
