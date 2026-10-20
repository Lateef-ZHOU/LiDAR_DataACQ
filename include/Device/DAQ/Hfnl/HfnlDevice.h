#pragma once
#include <memory>
#include <QString>
#include <QUrl>

#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/Handle/PcapHandle.h"      // 连接机制 PcapHandle
#include "Device/Handle/PcapNetworkCard.h" // 设备连接表单
#include "Device/DAQ/Hfnl/HfnlRunSide.h"        // 运行侧：常量 + 收集器
#include "Device/DAQ/Hfnl/HfnlWorker.h"         // 本卡的 [工作线程] 帧处理逻辑 HfnlWorker

// ============================================================
// HfnlDevice.h — 国实采集卡型号夹的**官邸**（收集器连同采集参数住 HfnlRunSide.h，帧处理住
// HfnlWorker.h，分家理由见那边文件头注）。
// 官邸发布双通道的规格与主线程数据；图表对象和显示状态由页面持有。
// ============================================================

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。**本类做三件事**：
//   ① worker 在构造期交给族层 `DAQDevice` 持有、跑在它的线程上；本类将信号
//      转到 GUI 线程，供页面创建的图表订阅，业务计算不依赖页面存在；
//   ② 填族口的可变点 `makeAcqCollector`：照累积时间造一只斗。**累积时间随族口 `acquire(sec)`
//      下单走**——卡累积这么久再吐一张谱；**功能预留**，它本该编进启动命令，目前卡未实现，
//      故眼下只用来算看门狗时限；
//   ③ **设备页**：`chartsQml()` 交绘图区那份 QML；族层要的两块分区
//      （设备连接、设备控制）与显示名 / 副标题交各自的 .qml 与两句话。三项设置与采集测试住族层
//      （DAQDevice），本类只摆属性、信号与一行转发槽。
//      **没有参数下发按钮**：本卡的累积时间按设计编进启动命令（buildStart），不走单独下发；
//      本卡的参数下行协议目前未知（见 prepare 旁的注）。
// 编排层持**族基**引用，型号知识不外泄。
// ============================================================
class HfnlDevice final : public DAQDevice<PcapHandle, HfnlCollector>
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap homPlotConfiguration READ homPlotConfiguration CONSTANT)
    Q_PROPERTY(QVariantMap cdlPlotConfiguration READ cdlPlotConfiguration CONSTANT)
    // ── QML 面：连接参数 / 采集设置 / 六张图交给自己那三份 .qml ──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership。
    // 三项设置（落盘开关 / 落盘目录 / 累积时间）的值与写口在族层（DAQDevice，assign*），本类只摆属性与信号。
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    // 累积时间：普通属性 + 一对 CONSTANT 边界（族口 accumMin / accumMax），界面用 IntField.qml。
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)

public:
    [[nodiscard]] QVariantMap homPlotConfiguration() const
    {
        return chartSpecification(HfnlConfig::homSpecDbin, HfnlConfig::homSpecFreq, HfnlConfig::homDBinDist,
                                  HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax, HfnlConfig::plt3dValMax);
    }

    [[nodiscard]] QVariantMap cdlPlotConfiguration() const
    {
        return chartSpecification(HfnlConfig::cdlSpecDbin, HfnlConfig::cdlSpecFreq, HfnlConfig::cdlDBinDist,
                                  HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax, HfnlConfig::plt3dValMax);
    }

    // 图表规格从 HfnlConfig 取得，QML 据此装配；绘图器不认识设备型号。
    explicit HfnlDevice(QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<HfnlWorker>(), HfnlConfig::accumDefault),
          net_(HfnlConfig::hostIPv4, HfnlConfig::hostPort, HfnlConfig::deviceIPv4, HfnlConfig::devicePort,
               HfnlConfig::deviceMAC,
               kPcapReadTimeout, kPcapKernelBufferBytes)
    {
        connectConsumer(this);
        setObjectName(QStringLiteral("Hfnl")); // ASCII 标识：落盘会话目录名用
        // 连接按钮 → 本设备（**接线归设备不归界面**：界面重建多少次都不必重接）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &HfnlDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &HfnlDevice::close);
        connect(&net_, &PcapNetworkCard::logMessage, &logSource(), &PcapHandle::logMessage);

        // worker 住工作线程，本设备住 GUI 线程，信号转发自动经队列连接。
        // 下行转型恒真——那只 worker 就是上面这一行造出来交给族层的。
        // QML Connections 随页面自动断连，设备不需要持有图表引用。
        auto &w = static_cast<HfnlWorker &>(*worker()); // 族层递原物，解引用归本处
        connect(&w, &HfnlWorker::homSpecReady, this, &HfnlDevice::homSpecReady);
        connect(&w, &HfnlWorker::cdlSpecReady, this, &HfnlDevice::cdlSpecReady);
        connect(&w, &HfnlWorker::homWSReady, this, &HfnlDevice::homWSReady);
        connect(&w, &HfnlWorker::homCNRReady, this, &HfnlDevice::homCNRReady);
        connect(&w, &HfnlWorker::cdlWSReady, this, &HfnlDevice::cdlWSReady);
        connect(&w, &HfnlWorker::cdlCNRReady, this, &HfnlDevice::cdlCNRReady);
        connect(&w, &HfnlWorker::homProfileReady, this,
                [this](const QDateTime &time, const QVector<double> &height,
                       const QVector<double> &speed, const QVector<double> &direction) {
                    Q_EMIT homProfileReady(time.toMSecsSinceEpoch() / 1000.0, height, speed, direction);
                });
        connect(&w, &HfnlWorker::cdlProfileReady, this,
                [this](const QDateTime &time, const QVector<double> &height,
                       const QVector<double> &speed, const QVector<double> &direction) {
                    Q_EMIT cdlProfileReady(time.toMSecsSinceEpoch() / 1000.0, height, speed, direction);
                });

    }

    ~HfnlDevice() override { PreDestruction(); }

    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/HfnlCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] int accumMin() const noexcept override { return HfnlConfig::accumMin; }
    [[nodiscard]] int accumMax() const noexcept override { return HfnlConfig::accumMax; }
    // 三个写口是族层的（assign*，返"变了没"）；信号名归本类，故各一行转发（Q_OBJECT 不能模板化）。
    void setSave(const bool v) { if (assignSave(v)) Q_EMIT saveChanged(); }
    void setSaveDir(const QUrl &folder) { if (assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (assignAccum(v)) Q_EMIT accumChanged(); }

Q_SIGNALS:
    void onConsume(const std::shared_ptr<const HfnlCollector> &frame) const final;
    void homSpecReady(const QVector<double> &values);
    void cdlSpecReady(const QVector<double> &values);
    void homWSReady(const QVector<double> &values);
    void homCNRReady(const QVector<double> &values);
    void cdlWSReady(const QVector<double> &values);
    void cdlCNRReady(const QVector<double> &values);
    void homProfileReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction);
    void cdlProfileReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction);
    void saveChanged();
    void saveDirChanged();
    void accumChanged();

public:
    // 族口 prepare：本卡无事可做——累积时间随 acquire 进斗（按设计编进启动命令，卡尚未实现）。
    [[nodiscard]] bool prepare(int /*accumSec*/, const std::shared_ptr<const DeviceLock> & /*lock*/) override
    {
        return true;
    }

    // **本卡没有参数下发口**：参数下行协议目前未知，真码逆向出来之前不开这口，也不留半截接线
    // （`0xAA + 命令字 + 大端 quint16` 那套是**国耀卡的**报文格式，别抄过来）。
    // **别把两件事混为一谈**：累积时间（accumSec）该走的是**启动命令**而不是参数下发——它是
    // "启动这次采集"的参数，本该编进 buildStart，只是目前卡未实现（见 HfnlRunSide 的 accumSec_ 注）。

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<HfnlDevice, decltype(&HfnlDevice::PreDestruction)>);
        stopForDestruction();
        DAQDevice::PreDestruction();
    }

    // 采集卡族口之一（NVI 可变点）：照累积时间造一只斗。累积时间由调用方给定。
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeAcqCollector(int accumSec, DAQContext context) override
    {
        return std::make_shared<HfnlCollector>(accumSec, std::move(context));
    }

// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public Q_SLOTS:
    // 采集测试的两个按钮：落点在族层（startTest / stopTest），本类只把它们摆上 QML 的台面。
    void onTestStart() { startTest(); }
    void onTestStop() { stopTest(); }

private:
    // ── 本官邸自述：显示名 / 副标题 / 两块分区 ──
    [[nodiscard]] QString displayName() const override { return QStringLiteral("国实采集卡"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("网口 · UDP · HOM|CDL"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/HfnlConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/HfnlControl.qml"));
    }

    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
};
