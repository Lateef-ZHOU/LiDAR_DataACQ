#pragma once
#include <memory>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PTZ/PTZStaticToolkit.h"
#include "AppConfig.h"

using RawFramePtr = std::shared_ptr<const QByteArray>;
using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
using WindVecPtr = std::shared_ptr<const QVector<double>>;

// ============================================================
// PTZResult — 云台到达快照
// ============================================================
class PTZResult
{
public:
    std::shared_ptr<const double> actualLongitude;
    std::shared_ptr<const double> actualLatitude;
};

// ============================================================
// DAQResult — 数采结果快照（move-only，独占指针）
// ============================================================
class DAQResult
{
public:
    DAQResult() = default;
    DAQResult(const DAQResult &) = delete;
    DAQResult(DAQResult &&) = default;
    DAQResult &operator=(const DAQResult &) = delete;
    DAQResult &operator=(DAQResult &&) = default;

    QString sessionName;
    QDateTime sessionTime;
    QDateTime dataTime;
    std::unique_ptr<QByteArray> rawFrame;
    SpecPtr homSpec, cdlSpec;
    WindVecPtr homWS, homCNR, cdlWS, cdlCNR;
    std::unique_ptr<double> actualLongitude;
    std::unique_ptr<double> actualLatitude;

    [[nodiscard]] bool dataReady() const { return homWS != nullptr && cdlWS != nullptr; }
    [[nodiscard]] QString timeStr() const { return sessionTime.toString("yyyyMMdd_HHmmss"); }
    [[nodiscard]] QString dateStr() const { return sessionTime.toString("yyyyMMdd"); }
    [[nodiscard]] QString fileStem() const { return timeStr() + "_" + sessionName; }
};

// ============================================================
// TokenBase — 令牌基类（纯鉴权身份，无业务信号）
// ============================================================
class TokenBase : public QObject
{
    Q_OBJECT
public:
    TokenBase() = default;
    static std::shared_ptr<TokenBase> make() { return std::shared_ptr<TokenBase>(new TokenBase); }
};

// ============================================================
// PTZPlanToken — 云台令牌
// ============================================================
class PTZPlanToken : public TokenBase
{
    Q_OBJECT
public:
    PTZPlanToken() = default;
    static std::shared_ptr<PTZPlanToken> make() { return std::shared_ptr<PTZPlanToken>(new PTZPlanToken); }

signals:
    void resultReady(std::shared_ptr<PTZResult> result);
};

// ============================================================
// DAQPlanToken — 数采令牌
// ============================================================
class DAQPlanToken : public TokenBase
{
    Q_OBJECT
public:
    DAQPlanToken() = default;
    static std::shared_ptr<DAQPlanToken> make() { return std::shared_ptr<DAQPlanToken>(new DAQPlanToken); }

signals:
    void resultReady(std::shared_ptr<DAQResult> result);
};

// ============================================================
// PlanBase — Plan 虚基类，DeviceBase 通过此接口操控 Plan
// ============================================================
class PlanBase
{
public:
    virtual ~PlanBase() = default;

    virtual QByteArray buildCommand() const = 0;
    virtual int expectedDurationMs() const = 0;
    virtual void initReceive() = 0;
    virtual void feedData(QByteArray data) = 0;
    virtual bool isComplete() const = 0;

    [[nodiscard]] std::shared_ptr<TokenBase> getToken() const { return token_; }
    explicit operator bool() const { return token_ != nullptr; }

    virtual void emitResult() = 0;

protected:
    std::shared_ptr<TokenBase> token_;
    PlanBase() = default;
    PlanBase(std::shared_ptr<TokenBase> t) : token_(std::move(t)) {}
};

// ============================================================
// PTZRunPlan — 云台控制指令
// ============================================================
class PTZRunPlan : public PlanBase
{
public:
    enum class Mode
    {
        Angle,
        Direc,
        Stop
    };
    PTZRunPlan() : mode(Mode::Stop) {}
    PTZRunPlan(std::shared_ptr<PTZPlanToken> token, const double lon, const double lat)
        : PlanBase(std::move(token)), mode(Mode::Angle), presetLongitude(lon), presetLatitude(lat) {}
    PTZRunPlan(std::shared_ptr<PTZPlanToken> token, const PTZStaticToolkit::Direction dir,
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

    [[nodiscard]] std::shared_ptr<PTZResult> makeResult() const;

    QByteArray buildCommand() const override { /* TODO */ return {}; }
    int expectedDurationMs() const override { return 5000; }
    void initReceive() override {}
    void feedData(QByteArray data) override { /* 解析角度，填入 actualLongitude/actualLatitude */ }
    bool isComplete() const override { return actualLongitude != nullptr; }
    void emitResult() override
    {
        if (token_)
            emit std::static_pointer_cast<PTZPlanToken>(token_)->resultReady(makeResult());
    }
};

inline std::shared_ptr<PTZResult> PTZRunPlan::makeResult() const
{
    auto r = std::make_shared<PTZResult>();
    r->actualLongitude = actualLongitude;
    r->actualLatitude = actualLatitude;
    return r;
}

// ============================================================
// DAQRunPlan — 数采控制指令（move-only，独占指针）
// ============================================================
class DAQRunPlan : public PlanBase
{
public:
    DAQRunPlan() = default;
    explicit DAQRunPlan(std::shared_ptr<DAQPlanToken> token, const bool save = true)
        : PlanBase(std::move(token)), saveData(save)
    {
        rawFrame->reserve(AppConfig::UDPPacketConfig::allSpecByte);
    }
    DAQRunPlan(const DAQRunPlan &) = delete;
    DAQRunPlan(DAQRunPlan &&) = default;
    DAQRunPlan &operator=(const DAQRunPlan &) = delete;
    DAQRunPlan &operator=(DAQRunPlan &&) = default;

    QString sessionName;
    QDateTime sessionTime;
    int durationSec = 1;
    bool saveData = true;
    std::unique_ptr<QByteArray> rawFrame = std::make_unique<QByteArray>();
    const double actualLongitude{};
    const double actualLatitude{};

    [[nodiscard]] std::shared_ptr<DAQResult> makeResult() const;

    QByteArray buildCommand() const override { /* TODO */ return {}; }
    int expectedDurationMs() const override { return (durationSec + 2) * 1000; }
    void initReceive() override
    {
        if (rawFrame)
            rawFrame->resize(0);
    }
    void feedData(QByteArray data) override
    {
        if (isComplete())
            return;
        rawFrame->append(data);
    }
    bool isComplete() const override
    {
        return rawFrame->size() == rawFrame->capacity();
    }
    void emitResult() override
    {
        if (token_)
            emit std::static_pointer_cast<DAQPlanToken>(token_)->resultReady(makeResult());
    }
};

inline std::shared_ptr<DAQResult> DAQRunPlan::makeResult() const
{
    auto r = std::make_shared<DAQResult>();
    r->sessionName = sessionName;
    r->sessionTime = sessionTime;
    r->dataTime = QDateTime::currentDateTime();
    if (rawFrame)
        r->rawFrame = std::make_unique<QByteArray>(*rawFrame);
    r->actualLongitude = std::make_unique<double>(actualLongitude);
    r->actualLatitude = std::make_unique<double>(actualLatitude);
    return r;
}
