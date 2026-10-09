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
// 族层管一切（状态、锁、判到位、角度图、前往 / 标定 / 停止），本类只填型号可变点：连接是起一台虚拟电机
// （起始位形 + 节拍），造斗与前往把目标位形和当前限速打成 SimGimbalWire 命令，解析口把回报译成位形。
// 速度与加速度住本官邸（任务下单取当前值，写口验锁并发 taskSettingChanged，与铭辰同形）。
// ============================================================
class SimGimbalDevice final : public GMBDevice<SimGimbalHandle>
{
    Q_OBJECT
    Q_PROPERTY(QObject *angleChart READ angleChartObj CONSTANT)
    Q_PROPERTY(double panSpeed READ panSpeed WRITE setPanSpeed NOTIFY panSpeedChanged)
    Q_PROPERTY(double tiltSpeed READ tiltSpeed WRITE setTiltSpeed NOTIFY tiltSpeedChanged)
    Q_PROPERTY(double accel READ accel WRITE setAccel NOTIFY accelChanged)
    Q_PROPERTY(double speedStep READ speedStep CONSTANT)
    Q_PROPERTY(double speedMax READ speedMax CONSTANT)
    Q_PROPERTY(double accelStep READ accelStep CONSTANT)
    Q_PROPERTY(double accelMax READ accelMax CONSTANT)
    Q_PROPERTY(double mountAzimuth READ mountAzimuth CONSTANT)
    Q_PROPERTY(double mountElevation READ mountElevation CONSTANT)
    Q_PROPERTY(double mountRoll READ mountRoll CONSTANT)
    Q_PROPERTY(double panMin READ panMin CONSTANT)
    Q_PROPERTY(double panMax READ panMax CONSTANT)
    Q_PROPERTY(double tiltMin READ tiltMin CONSTANT)
    Q_PROPERTY(double tiltMax READ tiltMax CONSTANT)
public:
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
    [[nodiscard]] double accel() const noexcept { return accel_; }
    [[nodiscard]] static double speedStep() { return SimGimbalConfig::speedStep; }
    [[nodiscard]] static double speedMax() { return SimGimbalConfig::speedMax; }
    [[nodiscard]] static double accelStep() { return SimGimbalConfig::accelStep; }
    [[nodiscard]] static double accelMax() { return SimGimbalConfig::accelMax; }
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
    void setAccel(const double v)
    {
        if (setLimit(accel_, v, accelStep(), accelMax(), QStringLiteral("加速度"), QStringLiteral("°/s²")))
            Q_EMIT accelChanged();
    }

Q_SIGNALS:
    void panSpeedChanged();
    void tiltSpeedChanged();
    void accelChanged();

public Q_SLOTS:
    // 连接 = 起一台虚拟电机。已在跑则 open 返假（Handle::start 的门卫），记一条。
    void onConnect()
    {
        if (!open(SimGimbalParams{.startPan = 0.0, .startTilt = 0.0, .tick = SimGimbalConfig::uplinkInterval}))
            log().post(QStringLiteral("虚拟云台已在运行"));
    }
    void onDisconnect() { close(); }
    void onGoGimbal(const double pan, const double tilt) { goGimbal(pan, tilt); }
    void onGoWorld(const double azimuth, const double elevation) { goWorld(azimuth, elevation); }
    void onApplyMounting(const double azimuth, const double elevation, const double roll)
    {
        applyMounting(azimuth, elevation, roll);
    }
    void onStopMotion() { stopMotion(); }

private:
    // 速度 / 加速度写口：按步距取整、钳到上限、验锁、记一条、发 taskSettingChanged（任务下单用当前值）。
    bool setLimit(double &slot, const double v, const double step, const double max, const QString &what,
                  const QString &unit)
    {
        const double snapped = std::clamp(std::round(v / step) * step, step, max);
        if (qFuzzyCompare(snapped, slot))
            return false;
        if (!lockMatches({}))
        {
            log().post(QStringLiteral("设备正被占用，") + what + QStringLiteral("未改"));
            return false;
        }
        slot = snapped;
        Q_EMIT taskSettingChanged();
        log().post(what + QStringLiteral("：%1 ").arg(snapped, 0, 'f', 1) + unit);
        return true;
    }
    [[nodiscard]] MotionLimits limits() const noexcept { return {panSpeed_, tiltSpeed_, accel_}; }

    [[nodiscard]] std::shared_ptr<GMBCollector> makeMoveCollector(const PanTiltModel &target) const override
    {
        if (!SimGimbalVocab::withinTravel(target)) // 与设备页直发同一道检查
            return nullptr;
        return std::make_shared<GMBCollector>(target, SimGimbalConfig::angleTol, SimGimbalConfig::settleHold,
                                              SimGimbalVocab::startOf(target, limits()), SimGimbalVocab::stopOf(),
                                              SimGimbalConfig::expectedDurationMs);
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
            log().post(what + QStringLiteral("：超出行程，未下发"));
            return;
        }
        if (send(SimGimbalVocab::startOf(target, limits()), {})) // 空令牌 = 我不持锁
            log().post(QStringLiteral("已下发：") + what);
    }
    void issueStop() override
    {
        if (send(SimGimbalVocab::stopOf(), {}))
            log().post(QStringLiteral("已下发：停止"));
    }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("虚拟云台"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("仿真 · 梯形速度曲线"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbalConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimGimbalControl.qml"));
    }

    double panSpeed_ = SimGimbalConfig::panSpeedDefault;
    double tiltSpeed_ = SimGimbalConfig::tiltSpeedDefault;
    double accel_ = SimGimbalConfig::accelDefault;
};
