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
};
