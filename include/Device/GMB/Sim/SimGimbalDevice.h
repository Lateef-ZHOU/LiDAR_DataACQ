#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QString>
#include <QUrl>

#include "Algorithm/Geometry/GimbalModel.h"  // PanTiltModel
#include "Device/GMB/GMBDevice.h"            // 云台族两层
#include "Device/GMB/Sim/SimGimbalRunSide.h" // 宪法 + 词汇
#include "Device/Handle/SimGimbalHandle.h"   // 连接机制：虚拟电机

// ============================================================
// SimGimbalDevice —— 虚拟云台的官邸：和真云台一样薄
//
// 族层组织公共流水线与分区顺序，本类提供型号判据、图表和业务模板：连接 = 给虚拟电机上电
// （起始位形 + 节拍 + 出生限速；没有外部对象，连接分区只有连接 / 断开两个按钮）。**主线上不出生即起**（2026-10-15 用户定：
// 虚拟设备不一定用，默认起会白占资源）；精简分支由装配根出生时调 onConnect、连接分区交空不装。
// 造斗与前往只打目标位形，解析口把回报译成位形。
// 两轴限速住本官邸（写口验锁，分别发 panSpeedChanged/tiltSpeedChanged）；**限速是电机的状态**：连着就单独下发速度命令
// （Pelco-D 式，定位命令不带速度），任务下单不再携带。
// ============================================================
class SimGimbalDevice final : public GMBDevice<SimGimbalHandle, SimGimbalCollector>
{
    Q_OBJECT
    Q_PROPERTY(double panSpeed READ panSpeed WRITE setPanSpeed NOTIFY panSpeedChanged)
    Q_PROPERTY(double tiltSpeed READ tiltSpeed WRITE setTiltSpeed NOTIFY tiltSpeedChanged)
    Q_PROPERTY(double speedStep READ speedStep CONSTANT)
    Q_PROPERTY(double speedMax READ speedMax CONSTANT)
    Q_PROPERTY(WorldModel mounting READ mounting NOTIFY mountingChanged)
    Q_PROPERTY(AngleChartItem *angleHistory READ angleHistory WRITE setAngleHistory)
    Q_PROPERTY(bool slipRing READ hasSlipRing CONSTANT)
public:
    [[nodiscard]] QmlTemplate chartTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/GimbalCharts.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))},
                 {"configuration", QVariantMap{
                     {"windowSeconds", std::chrono::duration<double>(SimGimbalConfig::angleChartWindow).count()},
                     {"historySeconds", std::chrono::duration<double>(SimGimbalConfig::angleHistoryWindow).count()},
                     {"intervalSeconds", std::chrono::duration<double>(SimGimbalConfig::uplinkInterval).count()}}}}};
    }

    ~SimGimbalDevice() override { PreDestruction(); }

    explicit SimGimbalDevice(QObject *parent = nullptr) : GMBDevice(parent)
    {
        setObjectName(QStringLiteral("SimGimbal")); // ASCII 标识：落盘会话目录名用
    }
    [[nodiscard]] bool hasSlipRing() const noexcept final { return true; }

    // 预览只查询型号判据，不造 Collector、不发令、不记录操作日志。
    Q_INVOKABLE bool withinTravel(const double pan, const double tilt) const
    {
        return SimGimbalVocab::withinTravel(pan, tilt);
    }

    [[nodiscard]] double panSpeed() const noexcept { return panSpeed_; }
    [[nodiscard]] double tiltSpeed() const noexcept { return tiltSpeed_; }
    [[nodiscard]] static double speedStep() { return SimGimbalConfig::speedStep; }
    [[nodiscard]] static double speedMax() { return SimGimbalConfig::speedMax; }
    void setPanSpeed(const double v)
    {
        if (setLimit(panSpeed_, v, speedStep(), speedMax(), QStringLiteral("水平速度"), QStringLiteral("°/s")))
            Q_EMIT panSpeedChanged();
    }
    void setTiltSpeed(const double v)
    {
        if (setLimit(tiltSpeed_, v, speedStep(), speedMax(), QStringLiteral("俯仰速度"), QStringLiteral("°/s")))
            Q_EMIT tiltSpeedChanged();
    }

Q_SIGNALS:
    void mountingChanged(const WorldModel &mounting) override;
    void anglesReady(RxTime at, double pan, double tilt, double azimuth, double elevation) override;
    void panSpeedChanged();
    void tiltSpeedChanged();

public:
    using GMBDevice::setMounting;
public Q_SLOTS:
    // 连接 = 起一台虚拟电机。已在跑则 open 返假（Handle::start 的门卫），记一条。
    void onConnect()
    {
        if (!open(SimGimbalParams{.startPan = 0.0, .startTilt = 0.0, .tick = SimGimbalConfig::uplinkInterval, .limits = limits()}))
            Q_EMIT logSource().logMessage(QStringLiteral("虚拟云台已在运行"));
    }
    void onDisconnect() { close(); }
    bool issueGoTo(const double pan, const double tilt) { return issueGoTo(PanTiltModel(pan, tilt)); }
    bool setMounting(const double azimuth, const double elevation, const double roll)
    {
        return GMBDeviceBase::setMounting(WorldModel(azimuth, elevation, roll), {});
    }
    bool issueStop() override { return send(SimGimbalVocab::stopOf(), {}); }

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<SimGimbalDevice, decltype(&SimGimbalDevice::PreDestruction)>);
        stopForDestruction();
        GMBDevice::PreDestruction();
    }

    // 限速写口：按步距取整、钳到上限、验锁、记一条，调用者发对应速度通知；连着就下发速度命令（电机状态）。
    bool setLimit(double &slot, const double v, const double step, const double max, const QString &what,
                  const QString &unit)
    {
        const double snapped = std::clamp(std::round(v / step) * step, step, max);
        if (qFuzzyCompare(snapped, slot))
            return false;
        if (!lockMatches({}))
        {
            Q_EMIT logSource().logMessage(QStringLiteral("设备正被占用，") + what + QStringLiteral("未改"));
            return false;
        }
        slot = snapped;
        if (isOpen())
            send(SimGimbalVocab::speedOf(limits()), {}); // 空令牌：上面已验过空闲
        Q_EMIT logSource().logMessage(what + QStringLiteral("：%1 ").arg(snapped, 0, 'f', 1) + unit);
        return true;
    }
    [[nodiscard]] MotionLimits limits() const noexcept { return {panSpeed_, tiltSpeed_}; }

    [[nodiscard]] std::shared_ptr<SimGimbalCollector> makeMoveCollector(const PanTiltModel &target,
                                                                  const std::chrono::milliseconds hold) const override
    {
        if (!SimGimbalVocab::withinTravel(target.pan(), target.tilt())) // 与预览和设备页直发同一道检查
            return nullptr;
        return std::make_shared<SimGimbalCollector>(target, SimGimbalConfig::angleTol, hold, SimGimbalVocab::startOf(target),
                                              SimGimbalVocab::stopOf(), SimGimbalConfig::expectedDurationMs);
    }
    // [worker] 一张回报 → 实测位形。不是本线协议的字节：不回显、不喂斗。
    [[nodiscard]] std::optional<PanTiltModel> decodeStream(const QByteArray &raw) override
    {
        const auto r = SimGimbalWire::decode<SimGimbalWire::Report>(raw);
        if (!r)
            return std::nullopt;
        return PanTiltModel(r->pan, r->tilt);
    }
    bool issueGoTo(const PanTiltModel &target) override
    {
        if (!SimGimbalVocab::withinTravel(target.pan(), target.tilt()))
        {
            Q_EMIT logSource().logMessage(QStringLiteral("目标云台角（水平 %1°，俯仰 %2°）超出行程，未下发")
                                            .arg(target.pan(), 0, 'f', 2).arg(target.tilt(), 0, 'f', 2));
            return false;
        }
        return send(SimGimbalVocab::startOf(target), {}); // 空令牌 = 我不持锁
    }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("虚拟云台"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("仿真 · 匀速电机"); }
    [[nodiscard]] QmlTemplate connectionTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbalConnection.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))}}};
    }
    [[nodiscard]] QmlTemplate controlTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbalControl.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))}}};
    }
    [[nodiscard]] QmlTemplate positioningTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/GimbalSection.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))},
                 {"panMin", SimGimbalConfig::panMin}, {"panMax", SimGimbalConfig::panMax},
                 {"tiltMin", SimGimbalConfig::tiltMin}, {"tiltMax", SimGimbalConfig::tiltMax}}};
    }

    double panSpeed_ = SimGimbalConfig::panSpeedDefault;
    double tiltSpeed_ = SimGimbalConfig::tiltSpeedDefault;
};
