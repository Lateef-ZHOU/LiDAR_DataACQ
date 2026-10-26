#pragma once
#include <QDateTime>
#include <QtQml/qqmlregistration.h>
#include "UI/Chart/DAQChartSpecification.h"
#include "Acquisition/AcqSaver.h"
#include "Algorithm/Wind/VerticalWindProfile.h"
#include <memory>
#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QVariantMap>

#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/PcapForm.h"
#include "Device/DAQ/LidarQ/LidarQRunSide.h"    // 运行侧：帧头布局 + 规格预设 + 收集器
#include "Device/DAQ/LidarQ/LidarQWorker.h"     // 本卡的 [工作线程] 帧处理逻辑 LidarQWorker

// 国耀两种规格共用模板流程；Qt 属性与信号由非模板末端类声明。
// 规格贯穿 Collector、worker 和设备类型，任务侧继续使用 DAQDeviceBase 组合。
template <LidarQGeometry Geometry>
class LidarQDevice : public DAQDevice<PcapHandle, LidarQCollector<Geometry>>
{
    using Base = DAQDevice<PcapHandle, LidarQCollector<Geometry>>;
public:
    [[nodiscard]] QVariantMap connectionParameters() const
    {
        return PcapForm::connectionParameters(LidarQConfig::HostIPv4, LidarQConfig::HostPort,
                                                LidarQConfig::DeviceIPv4, LidarQConfig::DevicePort, LidarQConfig::DeviceMAC);
    }
    bool open(const int interfaceIndex, const QString &hostIP, const int hostPort,
              const QString &deviceIP, const int devicePort, const QString &deviceMAC)
    {
        const auto params = PcapForm::parseParameters(this->logSource(), interfaceIndex, hostIP, hostPort, deviceIP, devicePort,
            deviceMAC, Base::kPcapReadTimeout, Base::kPcapKernelBufferBytes);
        return params && Base::open(*params);
    }

    template <typename Worker>
    LidarQDevice(std::unique_ptr<Worker> worker, QObject *parent)
        : Base(parent, std::move(worker))
    {
        static_assert(DeviceLifecycleLayer<LidarQDevice, decltype(&LidarQDevice::PreDestruction)>);
        this->setObjectName(QStringLiteral("LidarQ%1").arg(geo_.row)); // ASCII 标识（LidarQ450 / LidarQ640）：落盘会话目录名用

        // worker 信号先排队进入本设备的 GUI 线程；QML 仅在这里接收。
        auto &w = static_cast<Worker &>(*this->worker()); // 所有权已交族层，此处只借用接线。
        QObject::connect(&w, &Worker::specReady, this, &LidarQDevice::specReady);
        QObject::connect(&w, &Worker::wsReady, this, &LidarQDevice::wsReady);
        QObject::connect(&w, &Worker::cnrReady, this, &LidarQDevice::cnrReady);
        QObject::connect(&w, &Worker::profileReady, this, &LidarQDevice::profileReady);

    }

    ~LidarQDevice() override = default;

    // 型号模板共用参数生成；两个末端各自提供 Qt 元对象入口。
    [[nodiscard]] QVariantMap chartParameters() const
    {
        const auto plotConfiguration = DAQChartSpecification::make(
            geo_.row, geo_.col, LidarQConfig::DBinDist,
            -static_cast<int>(geo_.wsAbsMax()), static_cast<int>(geo_.wsAbsMax()), LidarQConfig::Plt3dValMax);
        return {{"plotConfiguration", plotConfiguration}};
    }

    [[nodiscard]] QVariantMap acquisitionParameters() const
    { return {{"accumMin", LidarQConfig::AccumSecMin}, {"accumMax", LidarQConfig::AccumSecMax},
              {"accumDefault", LidarQConfig::AccumSecDefault}, {"saveDirDefault", QUrl::fromLocalFile(QDir::currentPath())}}; }

protected:
    void PreDestruction() noexcept override { Base::PreDestruction(); }

    virtual void specReady(const QVector<double> &values) = 0;
    virtual void wsReady(const QVector<double> &values) = 0;
    virtual void cnrReady(const QVector<double> &values) = 0;
    virtual void profileReady(VerticalWindProfilePtr profile) = 0;

// 参数下发共用实现；末端同名槽负责 Qt 元对象接入。
public:
    // 空闲时单独下发累积时间（空令牌：空闲时过，被任务锁着则拒绝）。
    bool sendParams(const int accumSec)
    {
        return this->send({LidarQConfig::accumulationCommand(accumSec)}, {});
    }

private:
    // ── 本官邸自述：显示名 / 副标题 ──
    [[nodiscard]] QString displayName() const override { return QStringLiteral("国耀采集卡"); }
    // 规格放在副标题，顶部标签与任务选卡列表共用。
    [[nodiscard]] QString subtitle() const override
    {
        return QStringLiteral("网口 · UDP · %1×%2").arg(geo_.row).arg(geo_.col);
    }

    static constexpr LidarQGeometry geo_ = Geometry;

};

class LidarQ450x200Device final
#ifdef Q_MOC_RUN
    : public DeviceBase // 最近的 Q_OBJECT 基类；模板中间层不声明元对象。
#else
    : public LidarQDevice<LidarQGeometry::Geo450x200>
#endif
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap connectionParameters READ connectionParameters CONSTANT)
    QML_ELEMENT
    QML_UNCREATABLE("由对应 QML 官邸创建和拥有")
    Q_PROPERTY(QVariantMap acquisitionParameters READ acquisitionParameters CONSTANT)
    using Base = LidarQDevice<LidarQGeometry::Geo450x200>;
public:
    explicit LidarQ450x200Device(QObject *parent)
        : Base(std::make_unique<LidarQ450x200Worker>(), parent)
    {
        QObject::connect(this, &LidarQ450x200Device::onConsume, this->worker().get(),
                         &DAQWorker<LidarQ450x200Collector>::operator(), Qt::QueuedConnection);
    }
    ~LidarQ450x200Device() override { PreDestruction(); }
    Q_INVOKABLE [[nodiscard]] QVariantMap chartParameters() const { return Base::chartParameters(); }
Q_SIGNALS:
    void onConsume(const std::shared_ptr<const LidarQ450x200Collector> &frame) const final;
    void specReady(const QVector<double> &values) final;
    void wsReady(const QVector<double> &values) final;
    void cnrReady(const QVector<double> &values) final;
    void profileReady(VerticalWindProfilePtr profile) final;
public Q_SLOTS:
    bool open(const int interfaceIndex, const QString &hostIP, const int hostPort,
              const QString &deviceIP, const int devicePort, const QString &deviceMAC)
    { return Base::open(interfaceIndex, hostIP, hostPort, deviceIP, devicePort, deviceMAC); }
    void close() { Base::close(); }
    bool sendParams(const int accumSec) { return Base::sendParams(accumSec); }
    void startTest(const int accumSec, const bool save, const QUrl &folder)
    {
        Base::startTest(accumSec, save, folder, AcqSaver::sessionDir(
            QDateTime::currentDateTime(), this->objectName() + QStringLiteral("Test")));
    }
    void cancelTest() noexcept { Base::cancelTest(); }
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<LidarQ450x200Device, decltype(&LidarQ450x200Device::PreDestruction)>);
        Base::PreDestruction();
    }
};

class LidarQ640x128Device final
#ifdef Q_MOC_RUN
    : public DeviceBase // 最近的 Q_OBJECT 基类；模板中间层不声明元对象。
#else
    : public LidarQDevice<LidarQGeometry::Geo640x128>
#endif
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap connectionParameters READ connectionParameters CONSTANT)
    QML_ELEMENT
    QML_UNCREATABLE("由对应 QML 官邸创建和拥有")
    Q_PROPERTY(QVariantMap acquisitionParameters READ acquisitionParameters CONSTANT)
    using Base = LidarQDevice<LidarQGeometry::Geo640x128>;
public:
    explicit LidarQ640x128Device(QObject *parent)
        : Base(std::make_unique<LidarQ640x128Worker>(), parent)
    {
        QObject::connect(this, &LidarQ640x128Device::onConsume, this->worker().get(),
                         &DAQWorker<LidarQ640x128Collector>::operator(), Qt::QueuedConnection);
    }
    ~LidarQ640x128Device() override { PreDestruction(); }
    Q_INVOKABLE [[nodiscard]] QVariantMap chartParameters() const { return Base::chartParameters(); }
Q_SIGNALS:
    void onConsume(const std::shared_ptr<const LidarQ640x128Collector> &frame) const final;
    void specReady(const QVector<double> &values) final;
    void wsReady(const QVector<double> &values) final;
    void cnrReady(const QVector<double> &values) final;
    void profileReady(VerticalWindProfilePtr profile) final;
public Q_SLOTS:
    bool open(const int interfaceIndex, const QString &hostIP, const int hostPort,
              const QString &deviceIP, const int devicePort, const QString &deviceMAC)
    { return Base::open(interfaceIndex, hostIP, hostPort, deviceIP, devicePort, deviceMAC); }
    void close() { Base::close(); }
    bool sendParams(const int accumSec) { return Base::sendParams(accumSec); }
    void startTest(const int accumSec, const bool save, const QUrl &folder)
    {
        Base::startTest(accumSec, save, folder, AcqSaver::sessionDir(
            QDateTime::currentDateTime(), this->objectName() + QStringLiteral("Test")));
    }
    void cancelTest() noexcept { Base::cancelTest(); }
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<LidarQ640x128Device, decltype(&LidarQ640x128Device::PreDestruction)>);
        Base::PreDestruction();
    }
};
