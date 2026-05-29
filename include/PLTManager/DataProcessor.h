#pragma once
#include <memory>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PLTManager/AxisDataBundle.h"

#include "Device/DeviceBase.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"

Q_DECLARE_METATYPE(vtkSmartPointer<vtkUnsignedLongLongArray>)
Q_DECLARE_METATYPE(std::shared_ptr<const QVector<double>>)

// ============================================================
// DataProcessor — 频谱数据处理（QThread 子类）
//
// 构造时接收图表引用，内部完成信号连接。
// 每帧处理后填充 AxisDataBundle 并发出 axisDataReady。
// ============================================================
class DataProcessor : public QThread
{
Q_OBJECT public : explicit DataProcessor(const PcapDevice &device,
                                         VTK3DBase &hom3D, VTK3DBase &cdl3D,
                                         QCP2DBase &hom2D, QCP2DBase &cdl2D,
                                         QObject *parent = nullptr);
    ~DataProcessor() override;

    void processFrame(const std::shared_ptr<const QByteArray> &frame);

signals:
    void axisDataReady(std::shared_ptr<AxisDataBundle> result);

    void homSpectrumUpdated(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec);
    void cdlSpectrumUpdated(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec);

    void homWSUpdated(const std::shared_ptr<const QVector<double>> &ws);
    void homCNRUpdated(const std::shared_ptr<const QVector<double>> &cnr);
    void cdlWSUpdated(const std::shared_ptr<const QVector<double>> &ws);
    void cdlCNRUpdated(const std::shared_ptr<const QVector<double>> &cnr);

protected:
    void run() override;

private:
    void stop();

    static vtkSmartPointer<vtkUnsignedLongLongArray> extractHOM(const std::shared_ptr<const QByteArray> &frame,
                                                                const int &n, const int &offset);
    static vtkSmartPointer<vtkUnsignedLongLongArray> extractCDL(const std::shared_ptr<const QByteArray> &frame,
                                                                const int &n, const int &offset);

    using VecPtr = std::shared_ptr<QVector<double>>;
    using WindCNR = std::pair<VecPtr, VecPtr>;

    static WindCNR computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, const int &rows,
                                  const int &cols, const double &slope, const double &intercept);

    const PcapDevice &device_;
};
