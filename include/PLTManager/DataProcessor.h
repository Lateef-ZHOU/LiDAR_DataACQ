#pragma once
#include <QDateTime>
#include <QString>
#include <QThread>
#include <QVector>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

class DAQManager;

Q_DECLARE_METATYPE(vtkSmartPointer<vtkUnsignedLongLongArray>)
Q_DECLARE_METATYPE(std::shared_ptr<const QVector<double>>)

// ============================================================
// DataProcessor — 频谱数据处理
//
// 接收原始 FFT 帧（QByteArray），提取 HOM/CDL 功率谱并做
// 高斯拟合得到风速 / CNR，通过信号推送至图表。
//
// 运行时移到 worker 线程，避免阻塞 UI。
// ============================================================
class DataProcessor : public QThread {
    Q_OBJECT public:
    explicit DataProcessor(QObject *parent = nullptr);

    ~DataProcessor() override;

    void connectToDAQManager(const DAQManager &mgr);

signals:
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

    void processFrame(const std::shared_ptr<const QByteArray> &frame,
                      const bool &saveDataFlag,
                      const QString &sessionName,
                      const QDateTime &sessionTime,
                      const QDateTime &specTime,
                      const double &longitude,
                      const double &latitude);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractHOM(const std::shared_ptr<const QByteArray> &frame);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractCDL(const std::shared_ptr<const QByteArray> &frame);

    void
    computeWindAndCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &hom,
                      const vtkSmartPointer<vtkUnsignedLongLongArray> &cdl,
                      const double &longitude, const double &latitude);
};
