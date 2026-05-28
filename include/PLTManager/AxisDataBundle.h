#pragma once
#include <memory>
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

using RawFramePtr = std::shared_ptr<const QByteArray>;
using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
using WindVecPtr = std::shared_ptr<const QVector<double>>;

// ============================================================
// AxisDataBundle — DataProcessor 输出，DataSaver 消费
//
// 一次轴采集的完整数据快照：原始帧 + 谱 + 风矢 + 时间戳。
// 跟 Task / Result 完全无关，纯下游数据流容器。
// ============================================================
class AxisDataBundle
{
public:
    AxisDataBundle() = default;
    AxisDataBundle(const AxisDataBundle &) = default;
    AxisDataBundle(AxisDataBundle &&) = default;
    AxisDataBundle &operator=(const AxisDataBundle &) = default;
    AxisDataBundle &operator=(AxisDataBundle &&) = default;

    QString sessionName;
    QDateTime sessionTime;
    QDateTime dataTime;
    RawFramePtr rawFrame;
    SpecPtr homSpec, cdlSpec;
    WindVecPtr homWS, homCNR, cdlWS, cdlCNR;
    std::optional<double> actualLongitude;
    std::optional<double> actualLatitude;

    [[nodiscard]] bool dataReady() const { return homWS != nullptr && cdlWS != nullptr; }
    [[nodiscard]] QString timeStr() const { return sessionTime.toString("yyyyMMdd_HHmmss"); }
    [[nodiscard]] QString dateStr() const { return sessionTime.toString("yyyyMMdd"); }
    [[nodiscard]] QString fileStem() const { return timeStr() + "_" + sessionName; }
};
