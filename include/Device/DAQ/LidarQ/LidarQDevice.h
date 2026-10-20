#pragma once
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
    [[nodiscard]] QVariantMap plotConfiguration() const
    {
        return this->chartSpecification(geo_.row, geo_.col, LidarQConfig::DBinDist,
                                  -static_cast<int>(geo_.wsAbsMax()), static_cast<int>(geo_.wsAbsMax()), LidarQConfig::Plt3dValMax);
    }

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
        QObject::connect(&w, &Worker::profileReady, this,
                [this](const QDateTime &time, const QVector<double> &height,
                       const QVector<double> &speed, const QVector<double> &direction) {
                    Q_EMIT profileReady(time.toMSecsSinceEpoch() / 1000.0, height, speed, direction);
                });

    }

    ~LidarQDevice() override = default;

    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] int accumMin() const noexcept override { return LidarQConfig::AccumSecMin; }
    [[nodiscard]] int accumMax() const noexcept override { return LidarQConfig::AccumSecMax; }
    // 三个写口是族层的（assign*，返"变了没"）；信号名归本类，故各一行转发（Q_OBJECT 不能模板化）。
    void setSave(const bool v) { if (this->assignSave(v)) Q_EMIT saveChanged(); }
    void setSaveDir(const QUrl &folder) { if (this->assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (this->assignAccum(v)) Q_EMIT accumChanged(); }

protected:
    void PreDestruction() noexcept override { Base::PreDestruction(); }

    virtual void specReady(const QVector<double> &values) = 0;
    virtual void wsReady(const QVector<double> &values) = 0;
    virtual void cnrReady(const QVector<double> &values) = 0;
    virtual void profileReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction) = 0;
    virtual void saveChanged() = 0;
    virtual void saveDirChanged() = 0;
    virtual void accumChanged() = 0;

public:
    // 族口 prepare：拿到锁之后发一次累积时间（本卡忽略 acquire 带下来的值）。报文只装得下 quint16，越界不发、交 false。
    [[nodiscard]] bool prepare(const int accumSec, const std::shared_ptr<const DeviceLock> &lock) override
    {
        if (accumSec < LidarQConfig::AccumSecMin || accumSec > LidarQConfig::AccumSecMax)
            return false;
        return sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(accumSec), lock);
    }

private:
    // ── 参数配置直发口（唯一一个；不进 buildStart，见类注）─────────────────────────
    // 两个调用者都在本类：族口 prepare（拿到锁之后、进入采集循环之前）与「下发」按钮的槽（空闲时、空令牌）。
    //
    // **本口收裸命令字，而不是按参数名开一串具名口**——因为本卡的命令字表只证实了一个
    // （0x01 累积时间，见 LidarQConfig::CmdAccumulationTime）。参考工程全工程只发那一个包，
    // 增益 / 最大值之类在它那儿根本不存在（本卡文档里的那两个命令字见 LidarQRunSide 的说明）；填上去就是**猜**。
    // 官邸在此提供的是**已证实的报文格式**（0xAA + 命令字 + 大端 quint16），不是编造的命令字
    // 语义。真码接机核出来后，往 LidarQConfig 里加具名常量即可，本口无需改动。
    //
    // **验锁**：发出去的是卡上的**常设值**——一旦被别处改掉，正在跑的 run 就在错的设置下采集，
    // 而且不响。令牌原样交给 `Device::send`，由它验 canEngage（空闲或出示的正是持有者的令牌，
    // 且已连接）。返 false = 被别人锁着没发，或没连上发不出（send 已记日志）。
    [[nodiscard]] bool sendParams(const quint8 cmd, const quint16 value,
                                  const std::shared_ptr<const DeviceLock> &lock) const
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return this->send({QByteArray(p, sizeof p)}, lock);
    }

    // 采集卡族口之一（NVI 可变点）：只接消费上下文（形状由类型确定）。
    // **族口带下来的累积时间本口忽略**：累积时间是卡上的常设值，由 prepare 在拿到锁之后单独发。
    // ⚠ 别在造斗时发参（用户指出过这是严重错误）：造斗口**不验锁**、谁都能调，发出去的却是卡上的
    // 常设值；若再配一份"发过的值"缓存免得按帧率重发，参数直发口在别处一发，缓存就与卡上实际值
    // 脱钩，此后同值不再重发。
    [[nodiscard]] std::shared_ptr<LidarQCollector<Geometry>> makeAcqCollector(int /*accumSec*/, DAQContext context) override
    {
        return std::make_shared<LidarQCollector<Geometry>>(std::move(context));
    }

// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public:
    // 空闲时单独下发累积时间（空令牌：空闲时过，被任务锁着则拒绝）。
    void onSendParams()
    {
        const int sec = this->accum();
        if (sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(sec), {}))
            Q_EMIT this->logSource().logMessage(QString("已下发累积时间 %1 秒").arg(sec));
        else
            Q_EMIT this->logSource().logMessage(QStringLiteral("累积时间未下发：设备正被占用或未连接"));
    }

    // 采集测试的两个按钮：落点在族层（startTest / stopTest），本类只把它们摆上 QML 的台面。
    void onTestStart() { this->startTest(); }
    void onTestStop() { this->stopTest(); }

private:
    // ── 本官邸自述：显示名 / 副标题 / 两块分区 ──
    // 显示名带规格：两张同型卡靠它区分（规格是出生属性 geo_）。
    [[nodiscard]] QString displayName() const override
    {
        return QStringLiteral("国耀采集卡 %1×%2").arg(geo_.row).arg(geo_.col);
    }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("网口 · 常发流"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQControl.qml"));
    }

    static constexpr LidarQGeometry geo_ = Geometry;

    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
};

class LidarQ450x200Device final : public LidarQDevice<LidarQGeometry::Geo450x200>
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap plotConfiguration READ plotConfiguration CONSTANT)
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    using Base = LidarQDevice<LidarQGeometry::Geo450x200>;
public:
    explicit LidarQ450x200Device(QObject *parent = nullptr)
        : Base(std::make_shared<LidarQ450x200Worker>(), parent) { this->connectConsumer(this); }
    ~LidarQ450x200Device() override { PreDestruction(); }
Q_SIGNALS:
    void onConsume(const std::shared_ptr<const LidarQ450x200Collector> &frame) const final;
    void specReady(const QVector<double> &values) final;
    void wsReady(const QVector<double> &values) final;
    void cnrReady(const QVector<double> &values) final;
    void profileReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction) final;
    void saveChanged() final;
    void saveDirChanged() final;
    void accumChanged() final;
public Q_SLOTS:
    void onSendParams() { Base::onSendParams(); }
    void onTestStart() { Base::onTestStart(); }
    void onTestStop() { Base::onTestStop(); }
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<LidarQ450x200Device, decltype(&LidarQ450x200Device::PreDestruction)>);
        this->stopForDestruction();
        Base::PreDestruction();
    }
};

class LidarQ640x128Device final : public LidarQDevice<LidarQGeometry::Geo640x128>
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap plotConfiguration READ plotConfiguration CONSTANT)
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    using Base = LidarQDevice<LidarQGeometry::Geo640x128>;
public:
    explicit LidarQ640x128Device(QObject *parent = nullptr)
        : Base(std::make_shared<LidarQ640x128Worker>(), parent) { this->connectConsumer(this); }
    ~LidarQ640x128Device() override { PreDestruction(); }
Q_SIGNALS:
    void onConsume(const std::shared_ptr<const LidarQ640x128Collector> &frame) const final;
    void specReady(const QVector<double> &values) final;
    void wsReady(const QVector<double> &values) final;
    void cnrReady(const QVector<double> &values) final;
    void profileReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction) final;
    void saveChanged() final;
    void saveDirChanged() final;
    void accumChanged() final;
public Q_SLOTS:
    void onSendParams() { Base::onSendParams(); }
    void onTestStart() { Base::onTestStart(); }
    void onTestStop() { Base::onTestStop(); }
private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<LidarQ640x128Device, decltype(&LidarQ640x128Device::PreDestruction)>);
        this->stopForDestruction();
        Base::PreDestruction();
    }
};
