#pragma once
#include <memory>
#include <QDateTime>
#include <QString>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PTZ/PTZStaticToolkit.h"

using RawFramePtr = std::shared_ptr<const QByteArray>;
using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
using WindVecPtr = std::shared_ptr<const QVector<double>>;

// ============================================================
// PlanToken — 令牌，继承 QObject 仅用于禁用拷贝。销毁时 emit QObject::destroyed
// ============================================================
class PlanToken : public QObject {
    Q_OBJECT
    PlanToken() = default;
public:
    static std::shared_ptr<PlanToken> make() { return std::shared_ptr<PlanToken>(new PlanToken); }
    Q_DISABLE_COPY(PlanToken)
};

// ============================================================
// PTZRunPlan — 云台控制指令（move-only，构造时强制传令牌）
// ============================================================
class PTZResult;

class PTZRunPlan {
public:
    enum class Mode { Angle, Direc, Stop };
    PTZRunPlan() : mode(Mode::Stop) {}
    PTZRunPlan(std::shared_ptr<const PlanToken> token, const double lon, const double lat)
        : token(std::move(token)), mode(Mode::Angle), presetLongitude(lon), presetLatitude(lat) {}
    PTZRunPlan(std::shared_ptr<const PlanToken> token, const PTZStaticToolkit::Direction dir,
               const int hSpeed, const int vSpeed)
        : token(std::move(token)), mode(Mode::Direc), direc(dir),
          hSpeed(static_cast<quint8>(hSpeed)), vSpeed(static_cast<quint8>(vSpeed)) {}
    PTZRunPlan(PTZRunPlan &&) = default;
    PTZRunPlan &operator=(PTZRunPlan &&) = default;
    Q_DISABLE_COPY(PTZRunPlan)

    const std::shared_ptr<const PlanToken> token;
    const Mode mode;
    const PTZStaticToolkit::Direction direc = PTZStaticToolkit::Up;
    const quint8 hSpeed = 0;
    const quint8 vSpeed = 0;
    const double presetLongitude = 0.0;
    const double presetLatitude = 0.0;
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;

    [[nodiscard]] PTZResult makeResult() const;
};

// ============================================================
// PTZResult — 云台到达快照（copyable，全常量指针共享数据）
// Device 在 angleReached 时从 PTZRunPlan 构造并拷贝发出
// ============================================================
class PTZResult {
public:
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;
};

inline PTZResult PTZRunPlan::makeResult() const {
    PTZResult r;
    r.actualLongitude = actualLongitude;
    r.actualLatitude = actualLatitude;
    return r;
}

// ============================================================
// DAQRunPlan — 数采控制指令（move-only）
// Device 持有 → 收包 → 构造 DAQResult 发出 → 移动交回
// ============================================================
class DAQResult;

class DAQRunPlan {
public:
    enum class Mode { OneShot, Loop, Stop };

    DAQRunPlan() : mode(Mode::Stop) {}
    explicit DAQRunPlan(std::shared_ptr<const PlanToken> token, const bool isLoop, const bool save = true)
        : token(std::move(token)), mode(isLoop ? Mode::Loop : Mode::OneShot), saveData(save) {}
    DAQRunPlan(DAQRunPlan &&) = default;
    DAQRunPlan &operator=(DAQRunPlan &&) = default;
    Q_DISABLE_COPY(DAQRunPlan)

    const std::shared_ptr<const PlanToken> token;
    const Mode mode;
    QString sessionName;
    QDateTime sessionTime;
    int durationSec = 1;
    const bool saveData = true;
    RawFramePtr rawFrame;
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;

    [[nodiscard]] DAQResult makeResult() const;
};

// ============================================================
// DAQResult — 数采结果快照（copyable，全常量指针共享数据）
// Device 在 oneSpecReceived 时从 DAQRunPlan 构造并拷贝发出
// DataProcessor 消费 → 填入 spec/WS/CNR → 继续传递
// ============================================================
class DAQResult {
public:
    QString sessionName;
    QDateTime sessionTime;
    QDateTime dataTime;
    RawFramePtr rawFrame;
    SpecPtr homSpec, cdlSpec;
    WindVecPtr homWS, homCNR, cdlWS, cdlCNR;
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;

    [[nodiscard]] bool dataReady() const { return homWS != nullptr && cdlWS != nullptr; }
    [[nodiscard]] QString timeStr() const { return sessionTime.toString("yyyyMMdd_HHmmss"); }
    [[nodiscard]] QString dateStr() const { return sessionTime.toString("yyyyMMdd"); }
    [[nodiscard]] QString fileStem() const { return timeStr() + "_" + sessionName; }
};

inline DAQResult DAQRunPlan::makeResult() const {
    DAQResult r;
    r.sessionName = sessionName;
    r.sessionTime = sessionTime;
    r.dataTime = QDateTime::currentDateTime();
    r.rawFrame = rawFrame;
    r.actualLongitude = actualLongitude;
    r.actualLatitude = actualLatitude;
    return r;
}

