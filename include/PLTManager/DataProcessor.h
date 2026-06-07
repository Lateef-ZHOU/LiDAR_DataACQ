#pragma once
#include <memory>
#include <QThread>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PLTManager/AxisDataBundle.h"

#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"

Q_DECLARE_METATYPE(vtkSmartPointer<vtkUnsignedLongLongArray>)
Q_DECLARE_METATYPE(std::shared_ptr<const QVector<double>>)

// ============================================================
// DataProcessor — 频谱数据处理（QThread 子类）
//
// 构造时接收图表引用，内部完成信号连接。
// 每帧处理后填充 AxisDataBundle 并发出 axisDataReady。
//
// 不再持 PcapDevice 引用——旧 oneSPECReceived 信号已废，
// 现在 frame 由 RUNManager 的协程通过 processFrame 显式投递。
// ============================================================
class DataProcessor : public QThread
{
Q_OBJECT public : explicit DataProcessor(VTK3DBase &hom3D, VTK3DBase &cdl3D,
                                         QCP2DBase &hom2D, QCP2DBase &cdl2D,
                                         QObject *parent = nullptr);
    ~DataProcessor() override;

    // save = true → 处理后落盘（DataSaver 那条线据此决定）；
    // save = false → 仅处理 / 显示，不写文件。DAQ 测试由 UI 复选框 daqTestSave 决定。
    void processFrame(const std::shared_ptr<const QByteArray> &frame, bool save);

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
};
