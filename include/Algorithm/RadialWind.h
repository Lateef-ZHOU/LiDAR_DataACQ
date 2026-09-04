#pragma once
#include <cmath>
#include <utility>
#include <QVector>
#include <QtGlobal>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "Algorithm/GaussFit.h"

// ============================================================
// RadialWind — 功率谱 → 逐距离门的径向风速 + CNR
//
// 一帧谱是 rows × cols 的行主序矩阵（**row = 距离门、col = 频率 bin**）：每一行是该门上的
// 一条频谱，高斯拟合出峰位 x0（bin）即多普勒频移，线性换算成径向风速；峰的能量与基线之比
// 即 CNR。
//   信号功率 = sqrt(2π)·|A·w|；噪声 = |d|·cols；CNR = 10·log10(signal/noise)。
//
// **为什么住 Algorithm/**：本例程原是 HfnlWorker 的私有静态，但它一个型号字节都没碰——
// 谱的行列数与频率→风速的斜率截距全部由调用方传入，与哪张卡、几个通道无关。国耀卡
// （LidarQWorker）要的是同一份，遂与 GaussFit / WindProfile 并列归位算法层，而不是复制一份
// 数值代码到第二个型号夹。**这不是"抽处理器基类"**（那件事被 moc 不支持模板信号、
// quit/wait 搬不进基类析构两条挡下了，见五十二裁）——这只是算法归算法层。
//
// 谱的元素类型是 quint64（vtkUnsignedLongLongArray）：那是**显示口径**——VTK3DController 硬
// 绑此类型，故各卡的谱在进图之前都已加宽到它，本例程遂与它同型，免去第二次转换。
// ============================================================
namespace RadialWind
{
// 一帧的两列产物（裸值对：QVector 是 COW 值类，指针壳一层不留）。
struct Result
{
    QVector<double> ws;  ///< 每门径向风速（长度 = rows）
    QVector<double> cnr; ///< 每门 CNR（dB，长度 = rows）
};

// spec 行主序 rows × cols；slope/intercept 为频率 bin → 风速（m/s）的线性换算。
[[nodiscard]] inline Result
Calc(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
     const int rows, const int cols, const double slope, const double intercept)
{
    constexpr double kPi = 3.14159265358979323846; // 原 M_PI，换 constexpr 避免宏污染
    const quint64 *buf = spec->GetPointer(0);
    QVector<double> ws(rows);
    QVector<double> cnr(rows);
    double *const wsOut = ws.data();   // 循环前取写指针：detach 检查一次在此，omp 体内零 COW 判
    double *const cnrOut = cnr.data(); // （对仗各卡 extract* 的 GetPointer(0) 范式）
#pragma omp parallel for
    for (int row = 0; row < rows; ++row)
    {
        const quint64 *rowBuf = buf + row * cols;
        const GaussFit::Params p = GaussFit(rowBuf, cols).params; // 构造即拟合，取参数
        const double signal = std::sqrt(2.0 * kPi) * std::abs(p.A * p.w);
        const double noise = std::abs(p.d) * cols;
        wsOut[row] = p.x0 * slope + intercept;
        cnrOut[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
    }
    return {std::move(ws), std::move(cnr)}; // 拥有型交付：move 归对（非 const 局部，move 合法）
}
} // namespace RadialWind
