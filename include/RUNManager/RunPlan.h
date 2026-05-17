#pragma once
#include <QDateTime>
#include <QString>
#include <QVector>
#include <memory>
#include "PTZ/PTZStaticToolkit.h"
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

using VtkUInt64ArrayPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
using DoubleVecPtr = std::shared_ptr<const QVector<double>>;

// ============================================================
// PTZRunPlan — 云台单轴数据
// ============================================================
struct PTZRunPlan {
    double presetLongitude = 0.0;
    double presetLatitude = 0.0;
    double actualLongitude = 0.0;
    double actualLatitude = 0.0;
};

// ============================================================
// DAQRunPlan — 数采单轴数据
// ============================================================
struct DAQRunPlan {
    std::shared_ptr<const QByteArray> rawFrame;
    VtkUInt64ArrayPtr homSpec, cdlSpec;
    DoubleVecPtr homWS, homCNR, cdlWS, cdlCNR;
    QDateTime dataTime;
    bool isLoop = false;
    bool saveData = true;
    [[nodiscard]] bool dataReady() const { return homWS != nullptr && cdlWS != nullptr; }
};

// ============================================================
// AxisRunPlan — 单轴完整计划 (PTZ + DAQ)
// ============================================================
struct AxisRunPlan {
    PTZRunPlan ptz;
    DAQRunPlan daq;
};

// ============================================================
// RunPlan — 多轴运行计划（纯数据，踢皮球用）
//
// 不做 QObject，无信号。信号由 DataProcessor / RUNManager 发出。
// Manager 不接受 RunPlan 做鉴权 — 鉴权由各自的 State 枚举独立完成。
// ============================================================
struct RunPlan {
    enum class PTZMode { Angle, Direc };
    QString sessionName;
    QDateTime sessionTime;
    int durationSec = 1;
    PTZMode ptzMode = PTZMode::Angle;
    PTZStaticToolkit::Direction ptzDirec = PTZStaticToolkit::Up;
    int ptzHSpeed = 0, ptzVSpeed = 0;
    QVector<AxisRunPlan> axes;
    int currentAxis = 0;

    [[nodiscard]] bool Count() { return ++currentAxis >= axes.size(); }
    [[nodiscard]] bool isComplete() const { return currentAxis >= axes.size(); }
    [[nodiscard]] AxisRunPlan &current() { return axes[currentAxis]; }
    [[nodiscard]] const AxisRunPlan &current() const { return axes[currentAxis]; }
    [[nodiscard]] QString timeStr() const { return sessionTime.toString("yyyyMMdd_HHmmss"); }
    [[nodiscard]] QString dateStr() const { return sessionTime.toString("yyyyMMdd"); }
    [[nodiscard]] QString fileStem() const { return timeStr() + "_" + sessionName; }

    // 工厂
    static std::shared_ptr<RunPlan> makeDAQTest(bool saveData, int durSec, double lon, double lat);
    static std::shared_ptr<RunPlan> makePTZAngleTest(double lon, double lat);
    static std::shared_ptr<RunPlan> makePTZDirecTest(PTZStaticToolkit::Direction dir, int hSpeed, int vSpeed);
    static std::shared_ptr<RunPlan> makeFixedAxis(double hAngle, double vAngle, int durSec);
    static std::shared_ptr<RunPlan> makeManualFourAxis(double h1, double h2, double h3, double h4,
                                                        double vAngle, int durSec);
    static std::shared_ptr<RunPlan> makeOffsetFourAxis(double offset, double vAngle, int durSec);
};

Q_DECLARE_METATYPE(std::shared_ptr<RunPlan>)
