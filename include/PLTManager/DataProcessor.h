#pragma once
#include <QDateTime>
#include <QString>
#include <QThread>
#include <QVector>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

class DAQNPCapture;

Q_DECLARE_METATYPE(vtkSmartPointer<vtkUnsignedLongLongArray>)

Q_DECLARE_METATYPE(std::shared_ptr<const QVector<double>>)

// ============================================================
// DataProcessor — 频谱数据处理（QThread 子类）
//
// 构造时接收 DAQNPCapture 的 const 引用，run() 内 connect。
// ============================================================
class DataProcessor : public QThread {
    Q_OBJECT public:
    explicit DataProcessor(const DAQNPCapture &capture, QObject *parent = nullptr);

    ~DataProcessor() override;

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

    static vtkSmartPointer<vtkUnsignedLongLongArray> extractHOM(const std::shared_ptr<const QByteArray> &frame,
                                                                const int &n, const int &offset);

    static vtkSmartPointer<vtkUnsignedLongLongArray> extractCDL(const std::shared_ptr<const QByteArray> &frame,
                                                                const int &n, const int &offset);

    using VecPtr = std::shared_ptr<QVector<double> >;
    using WindCNR = std::pair<VecPtr, VecPtr>;

    static WindCNR computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, const int &rows,
                                  const int &cols, const double &slope, const double &intercept);

    const DAQNPCapture &capture_;
};
