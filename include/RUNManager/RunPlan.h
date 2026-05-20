#pragma once
#include <memory>
#include <QByteArray>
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
// PlanBase — Plan 虚基类，DeviceBase 通过此接口操控 Plan
// ============================================================
class PlanBase {
public:
    virtual ~PlanBase() = default;

    virtual QByteArray buildCommand() const = 0;
    virtual int expectedDurationMs() const = 0;
    virtual void initReceive() = 0;
    virtual void feedData(QByteArray data) = 0;
    virtual bool isComplete() const = 0;
    virtual bool isStop() const = 0;

    [[nodiscard]] const std::shared_ptr<const PlanToken> &getToken() const { return token_; }
    explicit operator bool() const { return token_ != nullptr; }

protected:
    std::shared_ptr<const PlanToken> token_;
    PlanBase() = default;
    PlanBase(std::shared_ptr<const PlanToken> t) : token_(std::move(t)) {}
};

// ============================================================
// PTZResult — 云台到达快照（copyable，全常量指针共享数据）
// ============================================================
class PTZResult {
public:
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;
};

// ============================================================
// PTZRunPlan — 云台控制指令
// ============================================================
class PTZRunPlan : public PlanBase {
public:
    enum class Mode { Angle, Direc, Stop };
    PTZRunPlan() : mode(Mode::Stop) {}
    PTZRunPlan(std::shared_ptr<const PlanToken> token, const double lon, const double lat)
        : PlanBase(std::move(token)), mode(Mode::Angle), presetLongitude(lon), presetLatitude(lat) {}
    PTZRunPlan(std::shared_ptr<const PlanToken> token, const PTZStaticToolkit::Direction dir,
               const int hSpeed, const int vSpeed)
        : PlanBase(std::move(token)), mode(Mode::Direc), direc(dir),
          hSpeed(static_cast<quint8>(hSpeed)), vSpeed(static_cast<quint8>(vSpeed)) {}
    PTZRunPlan(const PTZRunPlan &) = default;
    PTZRunPlan(PTZRunPlan &&) = default;
    PTZRunPlan &operator=(PTZRunPlan &&) = default;

    const Mode mode;
    const PTZStaticToolkit::Direction direc = PTZStaticToolkit::Up;
    const quint8 hSpeed = 0;
    const quint8 vSpeed = 0;
    const double presetLongitude = 0.0;
    const double presetLatitude = 0.0;
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;

    [[nodiscard]] PTZResult makeResult() const;

    QByteArray buildCommand() const override { /* TODO */ return {}; }
    int expectedDurationMs() const override { return 5000; }
    void initReceive() override {}
    void feedData(QByteArray data) override { /* 解析角度，填入 actualLongitude/actualLatitude */ }
    bool isComplete() const override { return actualLongitude != nullptr; }
    bool isStop() const override { return mode == Mode::Stop; }
};

inline PTZResult PTZRunPlan::makeResult() const {
    PTZResult r;
    r.actualLongitude = actualLongitude;
    r.actualLatitude = actualLatitude;
    return r;
}

// ============================================================
// DAQResult — 数采结果快照（copyable，全常量指针共享数据）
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

// ============================================================
// DAQRunPlan — 数采控制指令
// ============================================================
class DAQRunPlan : public PlanBase {
public:
    enum class Mode { OneShot, Loop, Stop };

    DAQRunPlan() : mode(Mode::Stop) {}
    explicit DAQRunPlan(std::shared_ptr<const PlanToken> token, const bool isLoop, const bool save = true)
        : PlanBase(std::move(token)), mode(isLoop ? Mode::Loop : Mode::OneShot), saveData(save) {}
    DAQRunPlan(const DAQRunPlan &) = default;
    DAQRunPlan(DAQRunPlan &&) = default;
    DAQRunPlan &operator=(DAQRunPlan &&) = default;

    const Mode mode;
    QString sessionName;
    QDateTime sessionTime;
    int durationSec = 1;
    const bool saveData = true;
    RawFramePtr rawFrame;
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;

    [[nodiscard]] DAQResult makeResult() const;

    QByteArray buildCommand() const override { /* TODO */ return {}; }
    int expectedDurationMs() const override { return (durationSec + 2) * 1000; }
    void initReceive() override { rawFrame.reset(); }
    void feedData(QByteArray data) override { /* 累积数据包，填满后构造 rawFrame */ }
    bool isComplete() const override { return rawFrame != nullptr; }
    bool isStop() const override { return mode == Mode::Stop; }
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
