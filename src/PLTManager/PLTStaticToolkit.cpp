#include "PLTStaticToolkit.h"

#define M_PI (3.14159265358979323846)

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
    const double fwhm = right - left;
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
            const double r = static_cast<double>(y[i]) - gauss(i, a, b, c, e);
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
            const double xi = i;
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

        const double A_new = A + dp[0];
        const double x0_new = x0 + dp[1];
        double w_new = w + dp[2];
        const double d_new = d + dp[3];

        if (w_new <= 0.0) w_new = std::abs(w_new) + 1e-6;

        if (const double sse_new = calcSSE(A_new, x0_new, w_new, d_new); sse_new < sse) {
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

// ────── 风廓线反演 ──────

namespace {
bool mat3Inv(const double M[3][3], double inv[3][3]) {
    double C[3][3];
    C[0][0] =  M[1][1]*M[2][2] - M[1][2]*M[2][1];
    C[0][1] = -(M[1][0]*M[2][2] - M[1][2]*M[2][0]);
    C[0][2] =  M[1][0]*M[2][1] - M[1][1]*M[2][0];
    C[1][0] = -(M[0][1]*M[2][2] - M[0][2]*M[2][1]);
    C[1][1] =  M[0][0]*M[2][2] - M[0][2]*M[2][0];
    C[1][2] = -(M[0][0]*M[2][1] - M[0][1]*M[2][0]);
    C[2][0] =  M[0][1]*M[1][2] - M[0][2]*M[1][1];
    C[2][1] = -(M[0][0]*M[1][2] - M[0][2]*M[1][0]);
    C[2][2] =  M[0][0]*M[1][1] - M[0][1]*M[1][0];
    const double det = M[0][0]*C[0][0] + M[0][1]*C[0][1] + M[0][2]*C[0][2];
    if (std::abs(det) < 1e-15) return false;
    const double invDet = 1.0 / det;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            inv[r][c] = C[c][r] * invDet;
    return true;
}
} // namespace

std::shared_ptr<PLTStaticToolkit::WindProfileResult>
PLTStaticToolkit::CalcWindProfile(const QList<WindProfileInput> &beams, const double gateSpacingMeters) {
    const int N = beams.size();
    if (N < 4) return nullptr;

    constexpr double DEG_TO_RAD = M_PI / 180.0;

    QVector<double> A(N * 3);
    for (int i = 0; i < N; ++i) {
        const double az    = beams[i].longitude * DEG_TO_RAD;
        const double el    = beams[i].latitude  * DEG_TO_RAD;
        const double cosEl = std::cos(el);
        A[i*3 + 0] = cosEl * std::sin(az);
        A[i*3 + 1] = cosEl * std::cos(az);
        A[i*3 + 2] = std::sin(el);
    }

    double AtA[3][3] = {};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            for (int i = 0; i < N; ++i)
                AtA[r][c] += A[i*3 + r] * A[i*3 + c];

    double AtA_inv[3][3];
    if (!mat3Inv(AtA, AtA_inv)) return nullptr;

    QVector<double> Pinv(3 * N, 0.0);
    for (int r = 0; r < 3; ++r)
        for (int i = 0; i < N; ++i) {
            double val = 0.0;
            for (int c = 0; c < 3; ++c)
                val += AtA_inv[r][c] * A[i*3 + c];
            Pinv[r*N + i] = val;
        }

    const int nGates = beams[0].ws ? beams[0].ws->size() : 0;
    if (nGates == 0) return nullptr;
    for (int i = 1; i < N; ++i) {
        if (!beams[i].ws || beams[i].ws->size() != nGates) return nullptr;
    }

    auto result = std::make_shared<WindProfileResult>();
    result->hSpeed.resize(nGates);
    result->hDir.resize(nGates);
    result->vSpeed.resize(nGates);
    result->high.resize(nGates);

    double meanEl = 0.0;
    for (int i = 0; i < N; ++i) meanEl += beams[i].latitude * DEG_TO_RAD;
    meanEl /= N;
    const double cosEl = std::cos(meanEl);
    const double *pinvU = Pinv.constData() + 0 * N;
    const double *pinvV = Pinv.constData() + 1 * N;
    const double *pinvW = Pinv.constData() + 2 * N;

#pragma omp parallel for
    for (int k = 0; k < nGates; ++k) {
        result->high[k] = (k + 1) * gateSpacingMeters * cosEl;
        double uk = 0.0, vk = 0.0, wk = 0.0;
        bool valid = true;
        for (int i = 0; i < N; ++i) {
            const double vr = (*beams[i].ws)[k];
            if (std::isnan(vr)) { valid = false; break; }
            uk += pinvU[i] * vr;
            vk += pinvV[i] * vr;
            wk += pinvW[i] * vr;
        }
        if (valid) {
            result->hSpeed[k] = std::sqrt(uk * uk + vk * vk);
            const double dir = std::atan2(-uk, -vk) * (180.0 / M_PI);
            result->hDir[k] = dir < 0.0 ? dir + 360.0 : dir;
            result->vSpeed[k] = wk;
        } else {
            result->hSpeed[k] = std::numeric_limits<double>::quiet_NaN();
            result->hDir[k]   = std::numeric_limits<double>::quiet_NaN();
            result->vSpeed[k] = std::numeric_limits<double>::quiet_NaN();
        }
    }
    return result;
}
