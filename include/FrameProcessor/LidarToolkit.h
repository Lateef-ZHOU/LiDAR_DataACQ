#pragma once
#include <memory>
#include <QList>
#include <QVector>
#include <QtGlobal>

// ============================================================
// LidarToolkit — 静态算法工具集
// ============================================================
class LidarToolkit {
public:
    LidarToolkit() = delete;
    ~LidarToolkit() = delete;

    struct GaussParams {
        double A = 1.0;
        double x0 = 0.0;
        double w = 1.0;
        double d = 0.0;
    };

    struct GaussFitResult {
        GaussParams params;
        int iterations = 0;
        double residual = 0.0;
        bool converged = false;
    };

    static GaussParams EstimateInitialParams(const quint64 *y, int n);
    static GaussFitResult GaussFitLM(const quint64 *y, int n,
                                     const GaussParams &init,
                                     int maxIter = 50, double tol = 1e-6);

    // ── 风廓线反演 ──────────────────────────────────────────

    // ws / cnr 是 view，调用方持有所有权（通常是 ProcessTask 的 unique_ptr 字段），
    // 只需活到 CalcWindProfile 返回。
    struct WindProfileInput {
        double longitude;  ///< 方位角 (°)
        double latitude;   ///< 仰角 (°)
        const QVector<double> *ws;
        const QVector<double> *cnr;
    };

    struct WindProfileResult {
        QVector<double> hSpeed;
        QVector<double> hDir;
        QVector<double> vSpeed;
        QVector<double> high;
    };

    static std::unique_ptr<WindProfileResult> CalcWindProfile(const QList<WindProfileInput> &beams,
                                                              double gateSpacingMeters);

    // ── 站点标定 ────────────────────────────────────────────
    //
    // 把"激光指向随 pan 旋转扫出的倾斜圆"反求成三个安装参数。每个测量点在
    // 已知 pan 指令角下、由手机水平仪读出激光指向的航向(罗盘)+ 俯仰(倾角)。
    // tilt 恒为 0：四点都落在安装面内、绕 pan 轴 90° 等分，过定 3 个未知量
    // (α₀, β, γ)，最小二乘抑噪。约定与 CalcWindProfile 一致：方位真北顺时针，
    // ENU(东,北,天)；pan 顺时针(俯视)增。
    struct SiteCalibSample {
        double pan;     ///< 已知云台 pan 指令角 (°)，如 0/90/180/270
        double heading; ///< 激光指向方位角 (°，真北顺时针)
        double pitch;   ///< 垂直倾斜/俯仰 (°，前高后低为正 = 指向仰角)
    };

    struct SiteCalibResult {
        double zeroHeading = 0.0;   ///< α₀：pan=0 时的世界航向 (°)
        double tiltAzimuth = 0.0;   ///< β：安装面法向倾向方位 (°，高边方向)
        double tiltMagnitude = 0.0; ///< γ：安装面与水平面夹角 (°)
        double residualDeg = 0.0;   ///< 拟合 RMS 残差 (°)，越小越可信
        bool ok = false;            ///< 四点近似共线 / 样本不足时为 false
    };

    static SiteCalibResult EstimateSiteCalib(const QList<SiteCalibSample> &samples);
};
