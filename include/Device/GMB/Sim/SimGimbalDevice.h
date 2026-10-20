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
// 族层管一切（状态、锁、判到位、角度图、前往 / 标定 / 停止），本类只填型号可变点：连接 = 给虚拟电机上电
// （起始位形 + 节拍 + 出生限速；没有外部对象，连接分区只有连接 / 断开两个按钮）。**主线上不出生即起**（2026-10-15 用户定：
// 虚拟设备不一定用，默认起会白占资源）；精简分支由装配根出生时调 onConnect、连接分区交空不装。
// 造斗与前往只打目标位形，解析口把回报译成位形。
// 两轴限速住本官邸（写口验锁并发 taskSettingChanged，与铭辰同形）；**限速是电机的状态**：连着就单独下发速度命令
// （Pelco-D 式，定位命令不带速度），任务下单不再携带。
// ============================================================
class SimGimbalDevice final : public GMBDevice<SimGimbalHandle, SimGimbalCollector>
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap angleConfiguration READ angleConfiguration CONSTANT)
    Q_PROPERTY(double panSpeed READ panSpeed WRITE setPanSpeed NOTIFY panSpeedChanged)
    Q_PROPERTY(double tiltSpeed READ tiltSpeed WRITE setTiltSpeed NOTIFY tiltSpeedChanged)
    Q_PROPERTY(double speedStep READ speedStep CONSTANT)
    Q_PROPERTY(double speedMax READ speedMax CONSTANT)
    Q_PROPERTY(double mountAzimuth READ mountAzimuth CONSTANT)
    Q_PROPERTY(double mountElevation READ mountElevation CONSTANT)
    Q_PROPERTY(double mountRoll READ mountRoll CONSTANT)
    Q_PROPERTY(double panMin READ panMin CONSTANT)
    Q_PROPERTY(double panMax READ panMax CONSTANT)
    Q_PROPERTY(double tiltMin READ tiltMin CONSTANT)
    Q_PROPERTY(double tiltMax READ tiltMax CONSTANT)
    Q_PROPERTY(bool slipRing READ hasSlipRing CONSTANT)
public:
    ~SimGimbalDevice() override { PreDestruction(); }

    explicit SimGimbalDevice(QObject *parent = nullptr)
        : GMBDevice(SimGimbalConfig::panMin, SimGimbalConfig::panMax, SimGimbalConfig::tiltMin,
                    SimGimbalConfig::tiltMax, SimGimbalConfig::angleChartWindow, SimGimbalConfig::uplinkInterval,
                    parent)
    {
        setObjectName(QStringLiteral("SimGimbal")); // ASCII 标识：落盘会话目录名用
    }
    [[nodiscard]] bool hasSlipRing() const noexcept final { return true; }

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
    void anglesReady(double time, double pan, double tilt, double azimuth, double elevation) override;
    void panSpeedChanged();
    void tiltSpeedChanged();

public:
    using GMBDevice::setMounting;
    Q_INVOKABLE QVariantMap worldAngles(double azimuth, double elevation) const
    {
        return GMBDevice::worldAngles(azimuth, elevation);
    }

public Q_SLOTS:
    // 连接 = 起一台虚拟电机。已在跑则 open 返假（Handle::start 的门卫），记一条。
    void onConnect()
    {
        if (!open(SimGimbalParams{.startPan = 0.0, .startTilt = 0.0, .tick = SimGimbalConfig::uplinkInterval, .limits = limits()}))
            Q_EMIT logSource().logMessage(QStringLiteral("虚拟云台已在运行"));
    }
    void onDisconnect() { close(); }
    void onGoGimbal(const double pan, const double tilt) { goGimbal(pan, tilt); }
    void onGoWorld(const double azimuth, const double elevation) { goWorld(azimuth, elevation); }
    bool setMounting(const double azimuth, const double elevation, const double roll)
    {
        return GMBDeviceBase::setMounting(WorldModel(azimuth, elevation, roll), {});
    }
    void onStopMotion() { stopMotion(); }

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<SimGimbalDevice, decltype(&SimGimbalDevice::PreDestruction)>);
        stopForDestruction();
        GMBDevice::PreDestruction();
    }

    // 限速写口：按步距取整、钳到上限、验锁、记一条、发 taskSettingChanged；连着就立刻下发速度命令（电机状态）。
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
        Q_EMIT taskSettingChanged();
        Q_EMIT logSource().logMessage(what + QStringLiteral("：%1 ").arg(snapped, 0, 'f', 1) + unit);
        return true;
    }
    [[nodiscard]] MotionLimits limits() const noexcept { return {panSpeed_, tiltSpeed_}; }

    [[nodiscard]] std::shared_ptr<SimGimbalCollector> makeMoveCollector(const PanTiltModel &target,
                                                                  const std::chrono::milliseconds hold) const override
    {
        if (!SimGimbalVocab::withinTravel(target)) // 与设备页直发同一道检查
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
    void issueGoTo(const PanTiltModel &target, const QString &what) override
    {
        if (!SimGimbalVocab::withinTravel(target))
        {
            Q_EMIT logSource().logMessage(what + QStringLiteral("：超出行程，未下发"));
            return;
        }
        if (send(SimGimbalVocab::startOf(target), {})) // 空令牌 = 我不持锁
            Q_EMIT logSource().logMessage(QStringLiteral("已下发：") + what);
    }
    void issueStop() override
    {
        if (send(SimGimbalVocab::stopOf(), {}))
            Q_EMIT logSource().logMessage(QStringLiteral("已下发：停止"));
    }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("虚拟云台"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("仿真 · 匀速电机"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbalConnection.qml")); // 只有连接 / 断开；精简分支交空不装
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbalControl.qml"));
    }

    double panSpeed_ = SimGimbalConfig::panSpeedDefault;
    double tiltSpeed_ = SimGimbalConfig::tiltSpeedDefault;
};
