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

    // 标定输出统一用"云台零位(水平角=俯仰角=0)时的世界系姿态"三元组表示：
    // boresight 指向 (方位角, 高度角) + 绕 boresight 的翻滚角。它与 (α₀,β,γ) 是同一个
    // SO(3) 的两种参数化，互为无损双射；选它是因为雷达罩顶与激光平行时，用户在零位
    // 用手机一次就能(粗略)读出这三个数，提供更便捷的录入方式。
    struct SiteCalibResult {
        double zeroAzimuth = 0.0;   ///< 零位方位角 (°，真北顺时针)
        double zeroElevation = 0.0; ///< 零位高度角 (°，抬头为正)
        double zeroRoll = 0.0;      ///< 零位翻滚角 (°，绕 boresight；右高左低为正)
        double residualDeg = 0.0;   ///< 拟合 RMS 残差 (°)，越小越可信
        bool ok = false;            ///< 四点近似共线 / 样本不足时为 false
    };

    static SiteCalibResult EstimateSiteCalib(const QList<SiteCalibSample> &samples);

    // ── 几何原语（球面角 ↔ 单位矢量；ENU，水平角真北顺时针、垂直角抬头为正）──
    // 世界系 (方位角,高度角) 与云台系 (水平角 pan,俯仰角 tilt) 公式同构，共用同一对原语：
    //   d = [sin(h)cos(v), cos(h)cos(v), sin(v)]；h = atan2(d.x,d.y)、v = asin(d.z)。
    // 风廓线反演 / 站点标定 / 各坐标变换都从这里取，约定只在此定义一次。
    struct Vec3 {
        double x, y, z;
    };
    static Vec3 UnitDir(double horizDeg, double vertDeg); ///< 球面角 → 单位矢量
    static double DirHoriz(const Vec3 &d);                ///< 单位矢量 → 水平角 [0,360)（°）
    static double DirVert(const Vec3 &d);                 ///< 单位矢量 → 垂直角 [-90,90]（°）

    // ── 世界系 ↔ 云台系 坐标变换 ────────────────────────────
    //
    // 消费站点标定（零位方位角/高度角/翻滚角，即云台零位时 boresight 的世界姿态）建出
    // 基座→世界旋转 R，把"真实想指的世界系方位角/高度角"与"云台水平角/俯仰角指令"互相
    // 换算。约定与 EstimateSiteCalib / CalcWindProfile 完全一致：ENU(东,北,天)；方位角
    // (真北顺时针,°)、高度角(°)；水平角 pan 顺时针(俯视)增、俯仰角 tilt 抬头为正；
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

    // 由"云台零位姿态三元组"(零位方位角/高度角/翻滚角，°) 建 base→world 旋转 R：
    // R 第二列 = boresight 世界指向(方位角,高度角)，再绕 boresight 翻滚。三者全 0 → R=I。
    static Mat3 BaseToWorldRotation(double zeroAzimuth, double zeroElevation, double zeroRoll);

    // 世界系 → 云台系：把"真实想指的方位角/高度角"换算成云台水平角/俯仰角指令（d_B = Rᵀ·d_W）。
    static GimbalAngles WorldToGimbal(const Mat3 &R, double azimuth, double elevation);

    // 云台系 → 世界系：把云台水平角/俯仰角反算成真实方位角/高度角（d_W = R·d_B）。
    static WorldDir GimbalToWorld(const Mat3 &R, double pan, double tilt);

    // 角度回绕到 [0, 360)（通用工具，UI 联动 / 各换算共用，避免各处重抄）。
    static double Wrap360(double deg);
};
