#pragma once
#include <memory>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QCoroSignal>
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
// TokenBase<ResultT> — 类型化令牌基类
//
// 模板 + QObject（无 Q_OBJECT），派生类声明具体信号。
// ResultType typedef 供 PlanBase 推导。
// ============================================================
template <typename ResultT>
class TokenBase : public QObject
{
public:
    using ResultType = ResultT;
    static std::shared_ptr<TokenBase> make() { return std::shared_ptr<TokenBase>(new TokenBase); }
};

// ============================================================
// PTZPlanToken — 云台令牌
//
// 业务约定：Token 的 shared_ptr 持有者唯一（调度方 + DeviceBase::cachedToken_），
// 第三方不应通过任何途径获得此 shared_ptr——这是数据私有通道的保证。
//
// 协程用法：auto result = co_await token->awaitResult();
// 经典用法：connect(token.get(), &PTZPlanToken::resultReady, ...);
// 两者并存，迁移期不互斥。
// ============================================================
class PTZPlanToken : public TokenBase<PTZResult>
{
    Q_OBJECT
public:
    PTZPlanToken() = default;
    static std::shared_ptr<PTZPlanToken> make() { return std::shared_ptr<PTZPlanToken>(new PTZPlanToken); }

    [[nodiscard]] auto awaitResult() { return qCoro(this, &PTZPlanToken::resultReady); }

signals:
    void resultReady(std::shared_ptr<PTZResult> result);
};

// ============================================================
// DAQPlanToken — 数采令牌（约定同 PTZPlanToken）
// ============================================================
class DAQPlanToken : public TokenBase<DAQResult>
{
    Q_OBJECT
public:
    DAQPlanToken() = default;
    static std::shared_ptr<DAQPlanToken> make() { return std::shared_ptr<DAQPlanToken>(new DAQPlanToken); }

    [[nodiscard]] auto awaitResult() { return qCoro(this, &DAQPlanToken::resultReady); }

signals:
    void resultReady(std::shared_ptr<DAQResult> result);
};

// ============================================================
// PlanBase<TokenT> — 类型化 Plan 基类
//
// 持有 shared_ptr<TokenT>，无需 static_pointer_cast。
// DeviceBase 通过此接口操控 Plan。
// ============================================================
template <typename TokenT>
class PlanBase
{
public:
    using ResultType = typename TokenT::ResultType;

    virtual ~PlanBase() = default;

    virtual QList<QByteArray> buildCommand() const = 0;
    virtual int expectedDurationMs() const = 0;
    virtual void initReceive() = 0;
    virtual void feedData(const QByteArray &data) = 0;
    virtual bool isComplete() const = 0;

    [[nodiscard]] std::shared_ptr<TokenT> getToken() const { return token_; }
    explicit operator bool() const { return token_ != nullptr; }

protected:
    [[nodiscard]] bool shouldEmit() const { return isComplete() && token_ != nullptr; }

    void emitResult(std::shared_ptr<ResultType> result)
    {
        emit token_->resultReady(std::move(result));
    }

    std::shared_ptr<TokenT> token_;
    PlanBase() = default;
    explicit PlanBase(std::shared_ptr<TokenT> t) : token_(std::move(t)) {}
};

// ============================================================
// PTZRunPlan — 云台控制指令
// ============================================================
class PTZRunPlan : public PlanBase<PTZPlanToken>
{
public:
    using TokenType = PTZPlanToken;
    using ResultType = PTZResult;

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

    [[nodiscard]] static std::shared_ptr<PTZResult> stealResult(PTZRunPlan &plan)
    {
        auto r = std::make_shared<PTZResult>();
        r->actualLongitude = std::move(plan.actualLongitude);
        r->actualLatitude = std::move(plan.actualLatitude);
        return r;
    }

    QList<QByteArray> buildCommand() const override
    {
        switch (mode)
        {
        case Mode::Angle:
            return {PTZStaticToolkit::buildAngleRunLongitude(presetLongitude),
                    PTZStaticToolkit::buildAngleRunLatitude(presetLatitude)};
        case Mode::Direc:
            return {PTZStaticToolkit::buildDirecRun(direc, hSpeed, vSpeed)};
        case Mode::Stop:
            return {PTZStaticToolkit::buildStop()};
        }
        return {};
    }
    int expectedDurationMs() const override { return 5000; }
    void initReceive() override {}
    void feedData(const QByteArray &data) override { /* 解析角度，填入 actualLongitude/actualLatitude */ }
    bool isComplete() const override { return actualLongitude != nullptr; }

    ~PTZRunPlan() override
    {
        if (shouldEmit())
            emitResult(stealResult(*this));
    }
};

// ============================================================
// DAQRunPlan — 数采控制指令（move-only，独占指针）
// ============================================================
class DAQRunPlan : public PlanBase<DAQPlanToken>
{
public:
    using TokenType = DAQPlanToken;
    using ResultType = DAQResult;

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

    [[nodiscard]] static std::shared_ptr<DAQResult> stealResult(DAQRunPlan &plan)
    {
        auto r = std::make_shared<DAQResult>();
        r->sessionName = std::move(plan.sessionName);
        r->sessionTime = std::move(plan.sessionTime);
        r->dataTime = QDateTime::currentDateTime();
        r->rawFrame = std::move(plan.rawFrame);
        r->actualLongitude = std::make_unique<double>(plan.actualLongitude);
        r->actualLatitude = std::make_unique<double>(plan.actualLatitude);
        return r;
    }

    QList<QByteArray> buildCommand() const override
    {
        // TODO: DAQ 采集启动包（p0/p1 双包协议）
        return {};
    }
    int expectedDurationMs() const override { return (durationSec + 2) * 1000; }
    void initReceive() override
    {
        if (rawFrame)
            rawFrame->resize(0);
    }
    void feedData(const QByteArray &data) override
    {
        if (isComplete())
            return;
        rawFrame->append(data);
    }
    bool isComplete() const override
    {
        return rawFrame->size() >= rawFrame->capacity();
    }

    ~DAQRunPlan() override
    {
        if (shouldEmit())
            emitResult(stealResult(*this));
    }
};
