#pragma once
#include <memory>
#include <QByteArray>
#include <QThread>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PLTManager/AxisDataBundle.h"

#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"

Q_DECLARE_METATYPE(vtkSmartPointer<vtkUnsignedLongLongArray>)
Q_DECLARE_METATYPE(std::shared_ptr<const QVector<double>>)

// ============================================================
// ProcessTask — 一次数据处理任务的输入
//
// 上层（RUNManager 协程）拿到 DAQ 字节后，构造 ProcessTask 把字节 + 元
// 数据（save 标志等）封一起，通过 DataProcessor::submit 递交独占指针。
// "处理 + 保存 + 绘图分发"统一在 PLTManager 这一层做。
// ============================================================
struct ProcessTask
{
    QByteArray bytes;
    bool save = false;

    ProcessTask() = default;
    ProcessTask(QByteArray b, bool s) : bytes(std::move(b)), save(s) {}
};

// ============================================================
// DataProcessor — 频谱数据处理（QThread 子类）
//
// 构造时接收图表引用，内部完成信号连接。
// 每帧处理后填充 AxisDataBundle 并发出 axisDataReady。
//
// 公开 API 只一个 submit(unique_ptr<ProcessTask>)：调用方递交独占所有权，
// 处理器自己负责跨线程投递（QMetaObject::invokeMethod 进 own event loop）。
// 上层不用关心 invokeMethod / 跨线程细节。
// ============================================================
class DataProcessor : public QThread
{
Q_OBJECT public : explicit DataProcessor(VTK3DBase &hom3D, VTK3DBase &cdl3D,
                                         QCP2DBase &hom2D, QCP2DBase &cdl2D,
                                         QObject *parent = nullptr);
    ~DataProcessor() override;

    // 线程安全：任何线程都可调；内部 hop 到 DataProcessor 的事件循环线程
    // 后由 process() 实际处理。task 为 null 时静默忽略。
    void submit(std::unique_ptr<ProcessTask> task);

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

    // [DataProcessor 自己的事件循环线程] 实际处理逻辑。submit 经 invokeMethod
    // 把这个调用 hop 过来。参数用 shared_ptr 是为了 lambda 跨线程捕获兼容
    // （unique_ptr 的 lambda 不是 Copyable，QMetaObject 的 functor 接口会拒）。
    void process(std::shared_ptr<ProcessTask> task);

    static vtkSmartPointer<vtkUnsignedLongLongArray> extractHOM(const std::shared_ptr<const QByteArray> &frame,
                                                                const int &n, const int &offset);
    static vtkSmartPointer<vtkUnsignedLongLongArray> extractCDL(const std::shared_ptr<const QByteArray> &frame,
                                                                const int &n, const int &offset);

    using VecPtr = std::shared_ptr<QVector<double>>;
    using WindCNR = std::pair<VecPtr, VecPtr>;

    static WindCNR computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, const int &rows,
                                  const int &cols, const double &slope, const double &intercept);
};
