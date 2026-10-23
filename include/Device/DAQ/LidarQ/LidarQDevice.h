#pragma once
#include "Algorithm/Wind/VerticalWindProfile.h"
#include <memory>
#include <QByteArray>
#include <QString>
#include <QUrl>

#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/Handle/PcapHandle.h"      // 连接机制 PcapHandle
#include "Device/Handle/PcapNetworkCard.h" // 设备连接表单
#include "Device/DAQ/LidarQ/LidarQRunSide.h"    // 运行侧：帧头布局 + 规格预设 + 收集器
#include "Device/DAQ/LidarQ/LidarQWorker.h"     // 本卡的 [工作线程] 帧处理逻辑 LidarQWorker

// 国耀两种规格共用模板流程；Qt 属性与信号由非模板末端类声明。
// 规格贯穿 Collector、worker 和设备类型，任务侧继续使用 DAQDeviceBase 组合。
template <LidarQGeometry Geometry>
class LidarQDevice : public DAQDevice<PcapHandle, LidarQCollector<Geometry>>
{
    using Base = DAQDevice<PcapHandle, LidarQCollector<Geometry>>;
public:
    [[nodiscard]] PcapNetworkCard *network() noexcept { return &net_; }

    template <typename Worker>
    LidarQDevice(std::shared_ptr<Worker> worker, QObject *parent)
        : Base(parent, worker, LidarQConfig::AccumSecDefault),
          net_(LidarQConfig::HostIPv4, LidarQConfig::HostPort, LidarQConfig::DeviceIPv4, LidarQConfig::DevicePort,
               LidarQConfig::DeviceMAC, // 占位值，待接机核实（见常量店）
               Base::kPcapReadTimeout, Base::kPcapKernelBufferBytes)
    {
        static_assert(DeviceLifecycleLayer<LidarQDevice, decltype(&LidarQDevice::PreDestruction)>);
        this->setObjectName(QStringLiteral("LidarQ%1").arg(geo_.row)); // ASCII 标识（LidarQ450 / LidarQ640）：落盘会话目录名用
        // 连接按钮 → 本设备（**接线归设备不归界面**：界面重建多少次都不必重接）。
        QObject::connect(&net_, &PcapNetworkCard::connectRequested, this, &LidarQDevice::open);
        QObject::connect(&net_, &PcapNetworkCard::disconnectRequested, this, &LidarQDevice::close);
        QObject::connect(&net_, &PcapNetworkCard::logMessage, &this->logSource(), &PcapHandle::logMessage);

        // worker 信号先排队进入本设备的 GUI 线程；QML 仅在这里接收。
        auto &w = *worker;
        QObject::connect(&w, &Worker::specReady, this, &LidarQDevice::specReady);
        QObject::connect(&w, &Worker::wsReady, this, &LidarQDevice::wsReady);
        QObject::connect(&w, &Worker::cnrReady, this, &LidarQDevice::cnrReady);
        QObject::connect(&w, &Worker::profileReady, this, &LidarQDevice::profileReady);

    }

    ~LidarQDevice() override = default;

    [[nodiscard]] QVariantMap chartParameters() const override
    {
        const auto plotConfiguration = this->chartSpecification(
            geo_.row, geo_.col, LidarQConfig::DBinDist,
            -static_cast<int>(geo_.wsAbsMax()), static_cast<int>(geo_.wsAbsMax()), LidarQConfig::Plt3dValMax);
        return {{"plotConfiguration", plotConfiguration}};
    }

    [[nodiscard]] QVariantMap acquisitionParameters() const
    { return {{"accumMin", LidarQConfig::AccumSecMin}, {"accumMax", LidarQConfig::AccumSecMax}}; }
    void setSaveDir(const QUrl &folder) { if (this->assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (this->assignAccum(v)) Q_EMIT accumChanged(); }

protected:
    void PreDestruction() noexcept override { Base::PreDestruction(); }

    virtual void specReady(const QVector<double> &values) = 0;
    virtual void wsReady(const QVector<double> &values) = 0;
    virtual void cnrReady(const QVector<double> &values) = 0;
    virtual void profileReady(VerticalWindProfilePtr profile) = 0;
    virtual void saveDirChanged() = 0;
    virtual void accumChanged() = 0;

private:
    // Collector 保留本次累积秒数，begin 验锁后才发送其启动命令。
    [[nodiscard]] std::shared_ptr<LidarQCollector<Geometry>> makeAcqCollector(int accumSec, DAQContext context) override
    {
        return std::make_shared<LidarQCollector<Geometry>>(accumSec, std::move(context));
    }

// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public:
    // 空闲时单独下发累积时间（空令牌：空闲时过，被任务锁着则拒绝）。
    bool onSendParams()
    {
        return this->send({LidarQConfig::accumulationCommand(this->accum())}, {});
    }

    // 采集测试的两个按钮：落点在族层（startTest / stopTest），本类只把它们摆上 QML 的台面。
    void onTestStart(const bool save) { this->startTest(save); }
    void onTestStop() { this->stopTest(); }

private:
    // ── 本官邸自述：显示名 / 副标题 ──
    [[nodiscard]] QString displayName() const override { return QStringLiteral("国耀采集卡"); }
    // 规格放在副标题，顶部标签与任务选卡列表共用。
    [[nodiscard]] QString subtitle() const override
    {
        return QStringLiteral("网口 · UDP · %1×%2").arg(geo_.row).arg(geo_.col);
    }

    static constexpr LidarQGeometry geo_ = Geometry;

    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
};

class LidarQ450x200Device final
#ifdef Q_MOC_RUN
    : public DeviceBase // 最近的 Q_OBJECT 基类；模板中间层不声明元对象。
#else
    : public LidarQDevice<LidarQGeometry::Geo450x200>
#endif
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("由对应 QML 官邸创建和拥有")
    Q_PROPERTY(PcapNetworkCard *network READ network CONSTANT)
    Q_PROPERTY(QVariantMap acquisitionParameters READ acquisitionParameters CONSTANT)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    using Base = LidarQDevice<LidarQGeometry::Geo450x200>;
public:
    explicit LidarQ450x200Device(QObject *parent)
        : Base(std::make_shared<LidarQ450x200Worker>(), parent)
    {
        QObject::connect(this, &LidarQ450x200Device::onConsume, this->worker().get(),
                         &DAQWorker<LidarQ450x200Collector>::operator(), Qt::QueuedConnection);
    }
    ~LidarQ450x200Device() override { PreDestruction(); }
Q_SIGNALS:
    void onConsume(const std::shared_ptr<const LidarQ450x200Collector> &frame) const final;
    void specReady(const QVector<double> &values) final;
    void wsReady(const QVector<double> &values) final;
    void cnrReady(const QVector<double> &values) final;
    void profileReady(VerticalWindProfilePtr profile) final;
    void saveDirChanged() final;
    void accumChanged() final;
public Q_SLOTS:
    bool onSendParams() { return Base::onSendParams(); }
    void onTestStart(const bool save) { Base::onTestStart(save); }
    void onTestStop() { Base::onTestStop(); }
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<LidarQ450x200Device, decltype(&LidarQ450x200Device::PreDestruction)>);
        this->stopReceiving();
        this->stopWorker();
        Q_EMIT this->retiring();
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
    QML_ELEMENT
    QML_UNCREATABLE("由对应 QML 官邸创建和拥有")
    Q_PROPERTY(PcapNetworkCard *network READ network CONSTANT)
    Q_PROPERTY(QVariantMap acquisitionParameters READ acquisitionParameters CONSTANT)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    using Base = LidarQDevice<LidarQGeometry::Geo640x128>;
public:
    explicit LidarQ640x128Device(QObject *parent)
        : Base(std::make_shared<LidarQ640x128Worker>(), parent)
    {
        QObject::connect(this, &LidarQ640x128Device::onConsume, this->worker().get(),
                         &DAQWorker<LidarQ640x128Collector>::operator(), Qt::QueuedConnection);
    }
    ~LidarQ640x128Device() override { PreDestruction(); }
Q_SIGNALS:
    void onConsume(const std::shared_ptr<const LidarQ640x128Collector> &frame) const final;
    void specReady(const QVector<double> &values) final;
    void wsReady(const QVector<double> &values) final;
    void cnrReady(const QVector<double> &values) final;
    void profileReady(VerticalWindProfilePtr profile) final;
    void saveDirChanged() final;
    void accumChanged() final;
public Q_SLOTS:
    bool onSendParams() { return Base::onSendParams(); }
    void onTestStart(const bool save) { Base::onTestStart(save); }
    void onTestStop() { Base::onTestStop(); }
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<LidarQ640x128Device, decltype(&LidarQ640x128Device::PreDestruction)>);
        this->stopReceiving();
        this->stopWorker();
        Q_EMIT this->retiring();
        Base::PreDestruction();
    }
};
