#include "LidarToolkit.h"
#include <algorithm>
#include <array>
#include <cmath>

#define M_PI (3.14159265358979323846)

// ────── 内部辅助 ──────

static inline double gauss(const double x, const double A, const double x0, const double w, const double d) {
    const double dx = (x - x0) / w;
    return A * std::exp(-0.5 * dx * dx) + d;
}

// ────── 初始参数估计 ──────

LidarToolkit::GaussParams LidarToolkit::EstimateInitialParams(const quint64 *y, const int n) {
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

LidarToolkit::GaussFitResult LidarToolkit::GaussFitLM(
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

double clamp1(const double x) { return x < -1.0 ? -1.0 : (x > 1.0 ? 1.0 : x); }

// no-roll 基：给定 boresight b（单位向量），取与世界上方最接近的"无翻滚"右(X0)/上(Z0)基，
// 满足 (X0, b, Z0) 右手系。供"零位姿态三元组 ↔ R"的正反换算共用，确保两侧翻滚定义一致。
// boresight 近竖直时（gimbal-lock）退化为以世界北做参考。
void noRollBasis(const double b[3], double X0[3], double Z0[3]) {
    const double dotUp = b[2]; // up·b, up=[0,0,1]
    double z[3] = {-dotUp * b[0], -dotUp * b[1], 1.0 - dotUp * b[2]};
    double zn = std::sqrt(z[0]*z[0] + z[1]*z[1] + z[2]*z[2]);
    if (zn < 1e-9) {
        const double dotN = b[1]; // north·b, north=[0,1,0]
        z[0] = -dotN * b[0]; z[1] = 1.0 - dotN * b[1]; z[2] = -dotN * b[2];
        zn = std::sqrt(z[0]*z[0] + z[1]*z[1] + z[2]*z[2]);
    }
    Z0[0] = z[0]/zn; Z0[1] = z[1]/zn; Z0[2] = z[2]/zn;
    X0[0] = b[1]*Z0[2] - b[2]*Z0[1]; // X0 = b × Z0
    X0[1] = b[2]*Z0[0] - b[0]*Z0[2];
    X0[2] = b[0]*Z0[1] - b[1]*Z0[0];
}
} // namespace

std::unique_ptr<LidarToolkit::WindProfileResult>
LidarToolkit::CalcWindProfile(const QList<WindProfileInput> &beams, const double gateSpacingMeters) {
    const int N = beams.size();
    if (N < 4) return nullptr;

    constexpr double DEG_TO_RAD = M_PI / 180.0;

    QVector<double> A(N * 3);
    for (int i = 0; i < N; ++i) {
        const Vec3 a = UnitDir(beams[i].azimuth, beams[i].elevation);
        A[i*3 + 0] = a.x;
        A[i*3 + 1] = a.y;
        A[i*3 + 2] = a.z;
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

    auto result = std::make_unique<WindProfileResult>();
    result->hSpeed.resize(nGates);
    result->hDir.resize(nGates);
    result->vSpeed.resize(nGates);
    result->high.resize(nGates);

    double meanEl = 0.0;
    for (int i = 0; i < N; ++i) meanEl += beams[i].elevation * DEG_TO_RAD;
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

// ────── 站点标定 ──────
//
// 几何：tilt=0 时激光指向 d_W(p) = R_tilt(β,γ)·R_yaw(α₀)·[sin p, cos p, 0]，
//   即"基座平面内方位 (α₀+p) 的水平矢量再被 R_tilt 抬起"。四个测量点都垂直于
//   pan 轴 u(=安装面法向)。于是：
//     ① u = 归一化的相邻叉积之和（强制 u_z>0 取物理朝上法向）→ γ=acos(u_z)、
//        β=atan2(u_x,u_y)。此步对 pan 旋向/瞄准恒定偏差天然鲁棒。
//     ② α₀ = circmean( baseAzimuth(R_tilt^T d_k) − pan_k )——把每点旋回基座平面
//        读方位再减去已知 pan，四点求圆均值。
//     ③ 残差 = 实测方向与模型方向夹角的 RMS，供 UI 判可信度 / 坏点。
LidarToolkit::SiteCalibResult
LidarToolkit::EstimateSiteCalib(const QList<SiteCalibSample> &samples) {
    SiteCalibResult res;
    const int N = samples.size();
    if (N < 3) return res;

    constexpr double D2R = M_PI / 180.0;
    constexpr double R2D = 180.0 / M_PI;

    // 按 pan 排序，保证叉积的环序一致
    QList<SiteCalibSample> s = samples;
    std::sort(s.begin(), s.end(),
              [](const SiteCalibSample &a, const SiteCalibSample &b) { return a.pan < b.pan; });

    // 实测世界系指向单位矢量（ENU，方位真北顺时针）
    QVector<std::array<double, 3>> d(N);
    for (int i = 0; i < N; ++i) {
        const Vec3 v = UnitDir(s[i].azimuth, s[i].elevation);
        d[i] = {v.x, v.y, v.z};
    }

    // ① pan 轴 u = 相邻叉积之和（环绕），归一并取朝上
    double ux = 0.0, uy = 0.0, uz = 0.0;
    for (int i = 0; i < N; ++i) {
        const auto &a = d[i];
        const auto &b = d[(i + 1) % N];
        ux += a[1] * b[2] - a[2] * b[1];
        uy += a[2] * b[0] - a[0] * b[2];
        uz += a[0] * b[1] - a[1] * b[0];
    }
    const double un = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (un < 1e-9) return res; // 四点近似共线 → 无法定平面
    ux /= un; uy /= un; uz /= un;
    if (uz < 0.0) { ux = -ux; uy = -uy; uz = -uz; } // 物理法向朝上

    const double gamma = std::acos(std::clamp(uz, -1.0, 1.0));
    const double beta = std::atan2(ux, uy);

    // R_tilt(β,γ)：Rodrigues，轴 [-cosβ, sinβ, 0]、角 γ（第三列即 u，可自检）
    const double sb = std::sin(beta), cb = std::cos(beta);
    const double sg = std::sin(gamma), cg = std::cos(gamma), omc = 1.0 - cg;
    const double Rt[3][3] = {
        {1.0 - omc * sb * sb, -omc * sb * cb,      sg * sb},
        {-omc * sb * cb,       1.0 - omc * cb * cb, sg * cb},
        {-sg * sb,            -sg * cb,             cg}};

    // ② α₀ = circmean( atan2(v_x, v_y) − pan )，v = R_tilt^T · d（旋回基座平面）
    double sumSin = 0.0, sumCos = 0.0;
    for (int i = 0; i < N; ++i) {
        const double vx = Rt[0][0] * d[i][0] + Rt[1][0] * d[i][1] + Rt[2][0] * d[i][2];
        const double vy = Rt[0][1] * d[i][0] + Rt[1][1] * d[i][1] + Rt[2][1] * d[i][2];
        const double a0 = std::atan2(vx, vy) - s[i].pan * D2R;
        sumSin += std::sin(a0);
        sumCos += std::cos(a0);
    }
    const double alpha0 = std::atan2(sumSin, sumCos);

    // ③ 残差：实测方向 vs 模型方向 d_model = R_tilt·[sin(α₀+p), cos(α₀+p), 0]
    double sse = 0.0;
    for (int i = 0; i < N; ++i) {
        const double psi = alpha0 + s[i].pan * D2R;
        const double hx = std::sin(psi), hy = std::cos(psi);
        const double mx = Rt[0][0] * hx + Rt[0][1] * hy;
        const double my = Rt[1][0] * hx + Rt[1][1] * hy;
        const double mz = Rt[2][0] * hx + Rt[2][1] * hy;
        const double dot = mx * d[i][0] + my * d[i][1] + mz * d[i][2];
        const double ang = std::acos(std::clamp(dot, -1.0, 1.0));
        sse += ang * ang;
    }

    // 内部用 (α₀,β,γ) 建出完整 R = R_tilt·R_yaw(α₀)，再换算成零位姿态三元组输出。
    const double caz = std::cos(alpha0), saz = std::sin(alpha0);
    const double Ry[3][3] = {{caz, saz, 0.0}, {-saz, caz, 0.0}, {0.0, 0.0, 1.0}};
    double R[3][3];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            R[r][c] = Rt[r][0]*Ry[0][c] + Rt[r][1]*Ry[1][c] + Rt[r][2]*Ry[2][c];
    const double bdir[3] = {R[0][1], R[1][1], R[2][1]}; // boresight = 第二列（云台零位指向）
    const double Xb[3]   = {R[0][0], R[1][0], R[2][0]}; // 第一列
    double X0[3], Z0[3];
    noRollBasis(bdir, X0, Z0);
    res.zeroAzimuth = DirHoriz({bdir[0], bdir[1], bdir[2]});
    res.zeroElevation = DirVert({bdir[0], bdir[1], bdir[2]});
    res.zeroRoll = std::atan2(Xb[0]*Z0[0] + Xb[1]*Z0[1] + Xb[2]*Z0[2],
                              Xb[0]*X0[0] + Xb[1]*X0[1] + Xb[2]*X0[2]) * R2D;
    res.residualDeg = std::sqrt(sse / N) * R2D;
    res.ok = true;
    return res;
}

// ────── 通用工具 + 几何原语（球面角 ↔ 单位矢量）──────

double LidarToolkit::Wrap360(double deg) {
    deg = std::fmod(deg, 360.0);
    return deg < 0.0 ? deg + 360.0 : deg;
}

// ────── 几何原语：球面角 ↔ 单位矢量（水平角真北顺时针、垂直角抬头为正）──────

LidarToolkit::Vec3 LidarToolkit::UnitDir(const double horizDeg, const double vertDeg) {
    constexpr double D2R = M_PI / 180.0;
    const double h = horizDeg * D2R, v = vertDeg * D2R, cv = std::cos(v);
    return {std::sin(h) * cv, std::cos(h) * cv, std::sin(v)};
}

double LidarToolkit::DirHoriz(const Vec3 &d) {
    return Wrap360(std::atan2(d.x, d.y) * (180.0 / M_PI));
}

double LidarToolkit::DirVert(const Vec3 &d) {
    return std::asin(clamp1(d.z)) * (180.0 / M_PI);
}

// ────── 世界系 ↔ 云台系 坐标变换 ──────

LidarToolkit::Mat3
LidarToolkit::BaseToWorldRotation(const double zeroAzimuth, const double zeroElevation, const double zeroRoll) {
    const double phi = zeroRoll * (M_PI / 180.0);

    // boresight 世界指向（方位角 A、高度角 E）——即 R 的第二列、云台零位 d_B=[0,1,0] 的像
    const Vec3 bv = UnitDir(zeroAzimuth, zeroElevation);
    const double b[3] = {bv.x, bv.y, bv.z};

    // 无翻滚右(X0)/上(Z0)基，再绕 boresight 翻滚 φ：Xb=cosφ·X0+sinφ·Z0、Zb=−sinφ·X0+cosφ·Z0
    // 翻滚符号约定：φ>0 → 右轴 Xb(=pan 90° 方向)抬起 = boresight 右高左低。手填零位翻滚角
    // 务必按此符号(否则倾斜安装下整套世界↔云台变换会系统性出错)；标定拟合走同一 noRollBasis，
    // 正反自洽，无此风险。
    double X0[3], Z0[3];
    noRollBasis(b, X0, Z0);
    const double c = std::cos(phi), s = std::sin(phi);

    // R 的三列分别是基座 X/Y/Z 轴的世界坐标：[Xb | boresight | Zb]
    Mat3 R{};
    for (int r = 0; r < 3; ++r) {
        R.m[r][0] = c * X0[r] + s * Z0[r];
        R.m[r][1] = b[r];
        R.m[r][2] = -s * X0[r] + c * Z0[r];
    }
    return R;
}

LidarToolkit::GimbalAngles
LidarToolkit::WorldToGimbal(const Mat3 &R, const double azimuth, const double elevation) {
    const Vec3 d = UnitDir(azimuth, elevation);
    // d_B = Rᵀ·d_W —— R 的各列点 d
    const Vec3 b{R.m[0][0] * d.x + R.m[1][0] * d.y + R.m[2][0] * d.z,
                 R.m[0][1] * d.x + R.m[1][1] * d.y + R.m[2][1] * d.z,
                 R.m[0][2] * d.x + R.m[1][2] * d.y + R.m[2][2] * d.z};
    return {DirHoriz(b), DirVert(b)};
}

LidarToolkit::WorldDir
LidarToolkit::GimbalToWorld(const Mat3 &R, const double pan, const double tilt) {
    const Vec3 d = UnitDir(pan, tilt);
    // d_W = R·d_B —— R 的各行点 d
    const Vec3 w{R.m[0][0] * d.x + R.m[0][1] * d.y + R.m[0][2] * d.z,
                 R.m[1][0] * d.x + R.m[1][1] * d.y + R.m[1][2] * d.z,
                 R.m[2][0] * d.x + R.m[2][1] * d.y + R.m[2][2] * d.z};
    return {DirHoriz(w), DirVert(w)};
}
