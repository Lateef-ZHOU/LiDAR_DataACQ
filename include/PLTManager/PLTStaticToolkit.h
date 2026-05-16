#pragma once
#include <memory>
#include <QList>
#include <QVector>
#include <QtGlobal>

// ============================================================
// PLTStaticToolkit — 静态算法工具集
// ============================================================
class PLTStaticToolkit {
public:
    PLTStaticToolkit() = delete;
    ~PLTStaticToolkit() = delete;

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

    struct WindProfileInput {
        double longitude;  ///< 方位角 (°)
        double latitude;   ///< 仰角 (°)
        std::shared_ptr<const QVector<double>> ws;
        std::shared_ptr<const QVector<double>> cnr;
    };

    struct WindProfileResult {
        QVector<double> hSpeed;
        QVector<double> hDir;
        QVector<double> vSpeed;
        QVector<double> high;
    };

    static std::shared_ptr<WindProfileResult> CalcWindProfile(const QList<WindProfileInput> &beams,
                                                               double gateSpacingMeters);
};
