#pragma once
#include <QtGlobal>

// ============================================================
// PLTStaticToolkit — 静态算法工具集
//
// 提供高斯拟合相关算法（初始化参数估计、Levenberg-Marquardt 拟合），
// 全部为静态方法，无状态，无依赖。
// ============================================================
class PLTStaticToolkit {
public:
    PLTStaticToolkit() = delete;
    ~PLTStaticToolkit() = delete;

    struct GaussParams {
        double A = 1.0;  // 振幅
        double x0 = 0.0; // 中心 (索引)
        double w = 1.0;  // 宽度 (σ)
        double d = 0.0;  // 基线偏移
    };

    struct GaussFitResult {
        GaussParams params;
        int iterations = 0;
        double residual = 0.0;
        bool converged = false;
    };

    /// 从功率谱自动估计高斯初始参数
    static GaussParams EstimateInitialParams(const quint64 *y, int n);

    /// 单高斯 + 常数 Levenberg-Marquardt 拟合
    static GaussFitResult GaussFitLM(const quint64 *y, int n,
                                     const GaussParams &init,
                                     int maxIter = 50, double tol = 1e-6);
};
