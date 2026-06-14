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
        double azimuth;    ///< 世界系方位角 (°，真北顺时针)
        double elevation;  ///< 世界系高度角 (°)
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
    // 把"激光指向随水平角旋转扫出的倾斜圆"反求成三个安装参数。每个测量点在
    // 已知水平角下、由手机水平仪读出激光指向的方位角(罗盘)+ 高度角(倾角)。
    // 俯仰角恒为 0：四点都落在安装面内、绕水平轴 90° 等分，过定 3 个未知量
    // (α₀, β, γ)，最小二乘抑噪。约定与 CalcWindProfile 一致：方位真北顺时针，
    // ENU(东,北,天)；水平角顺时针(俯视)增。
    struct SiteCalibSample {
        double pan;       ///< 已知云台水平角 (°)，如 0/90/180/270
        double azimuth;   ///< 激光指向的世界系方位角 (°，真北顺时针)
        double elevation; ///< 激光指向的世界系高度角 (°，抬头为正)
    };

    struct SiteCalibResult {
        double zeroHeading = 0.0;   ///< α₀：水平角=0 时的世界系方位角 (°)
        double tiltAzimuth = 0.0;   ///< β：安装面法向倾向方位 (°，高边方向)
        double tiltMagnitude = 0.0; ///< γ：安装面与水平面夹角 (°)
        double residualDeg = 0.0;   ///< 拟合 RMS 残差 (°)，越小越可信
        bool ok = false;            ///< 四点近似共线 / 样本不足时为 false
    };

    static SiteCalibResult EstimateSiteCalib(const QList<SiteCalibSample> &samples);

    // ── 世界系 ↔ 云台系 坐标变换 ────────────────────────────
    //
    // 消费站点标定（α₀ 零位方位角、β 倾斜方位[高边]、γ 倾斜角）得到的基座→世界旋转
    // R = R_tilt(β,γ)·R_yaw(α₀)，把"真实想指的世界系方位角/高度角"与"云台水平角/俯仰角
    // 指令"互相换算。约定与 EstimateSiteCalib / CalcWindProfile 完全一致：ENU(东,北,天)；
    // 方位角(真北顺时针,°)、高度角(°)；水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正；
    // d_B=[sin pan·cos tilt, cos pan·cos tilt, sin tilt]，d_W=R·d_B、d_B=Rᵀ·d_W。
    //
    // 单次换算自带一次 BaseToWorldRotation 没必要；调用方（如 RunPlan）应先建一次 R，
    // 再对多个目标复用 WorldToGimbal / GimbalToWorld。
    struct Mat3 {
        double m[3][3];
    };
    struct GimbalAngles {
        double pan;  ///< 云台系水平角（°）
        double tilt; ///< 云台系俯仰角（°）
    };
    struct WorldDir {
        double azimuth;   ///< 世界系方位角（°，真北顺时针）
        double elevation; ///< 世界系高度角（°）
    };

    // R = R_tilt(β,γ)·R_yaw(α₀)，base→world（第三列即安装面法向 u）。入参均为度。
    static Mat3 BaseToWorldRotation(double zeroHeading, double tiltAzimuth, double tiltMagnitude);

    // 世界系 → 云台系：把"真实想指的方位角/高度角"换算成云台水平角/俯仰角指令（d_B = Rᵀ·d_W）。
    static GimbalAngles WorldToGimbal(const Mat3 &R, double azimuth, double elevation);

    // 云台系 → 世界系：把云台水平角/俯仰角反算成真实方位角/高度角（d_W = R·d_B）。
    static WorldDir GimbalToWorld(const Mat3 &R, double pan, double tilt);
};
