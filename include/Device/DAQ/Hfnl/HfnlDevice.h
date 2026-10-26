#pragma once
#include <QDateTime>
#include <QtQml/qqmlregistration.h>
#include "UI/Chart/DAQChartSpecification.h"
#include "Acquisition/AcqSaver.h"
#include "Algorithm/Wind/VerticalWindProfile.h"
#include <memory>
#include <QString>
#include <QUrl>
#include <QVariantMap>

#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/PcapForm.h"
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
//   ② 族口 `collectorFor(sec, context)` 直接调用本型号 Collector 的静态原型工厂。
//      当前国实启动命令尚未编码累积时间，暂用于计算看门狗时限；
//   ③ 型号配置按值交给自己的 QML 官邸；页面、分区和图窗由 QML 创建。
//      可编辑设置归 QML，测试协程住 DAQDevice，本类提供启动槽。
//      参数下行协议目前未知，不提供单独的参数下发按钮（见 HfnlRunSide）。
// 编排层持**族基**引用，型号知识不外泄。
// ============================================================
class HfnlDevice final
#ifdef Q_MOC_RUN
    : public DeviceBase // 最近的 Q_OBJECT 基类；模板中间层不声明元对象。
#else
    : public DAQDevice<PcapHandle, HfnlCollector>
#endif
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap connectionParameters READ connectionParameters CONSTANT)
    QML_ELEMENT
    QML_UNCREATABLE("由对应 QML 官邸创建和拥有")
    // ── QML 面：连接、控制与绘图区按官邸模板装配 ──
    // 型号范围与初值交给 QML；可编辑设置由 QML 官邸持有，启动时交入。
    Q_PROPERTY(QVariantMap acquisitionParameters READ acquisitionParameters CONSTANT)

public:
    [[nodiscard]] QVariantMap connectionParameters() const
    {
        return PcapForm::connectionParameters(HfnlConfig::hostIPv4, HfnlConfig::hostPort,
                                                HfnlConfig::deviceIPv4, HfnlConfig::devicePort, HfnlConfig::deviceMAC);
    }

    // 图表规格从 HfnlConfig 取得，QML 据此装配；绘图器不认识设备型号。
    explicit HfnlDevice(QObject *parent)
        : DAQDevice(parent, std::make_unique<HfnlWorker>())
    {
        connect(this, &HfnlDevice::onConsume, worker().get(), &DAQWorker<HfnlCollector>::operator(), Qt::QueuedConnection);
        setObjectName(QStringLiteral("Hfnl")); // ASCII 标识：落盘会话目录名用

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
        connect(&w, &HfnlWorker::homProfileReady, this, &HfnlDevice::homProfileReady);
        connect(&w, &HfnlWorker::cdlProfileReady, this, &HfnlDevice::cdlProfileReady);

    }

    ~HfnlDevice() override { PreDestruction(); }

    [[nodiscard]] QVariantMap acquisitionParameters() const { return {{"accumMin", HfnlConfig::accumMin}, {"accumMax", HfnlConfig::accumMax},
                 {"accumDefault", HfnlConfig::accumDefault}, {"saveDirDefault", QUrl::fromLocalFile(QDir::currentPath())}}; }

    Q_INVOKABLE [[nodiscard]] QVariantMap chartParameters() const
    {
        const auto homPlotConfiguration = DAQChartSpecification::make(
            HfnlConfig::homSpecDbin, HfnlConfig::homSpecFreq, HfnlConfig::homDBinDist,
            HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax, HfnlConfig::plt3dValMax);
        const auto cdlPlotConfiguration = DAQChartSpecification::make(
            HfnlConfig::cdlSpecDbin, HfnlConfig::cdlSpecFreq, HfnlConfig::cdlDBinDist,
            HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax, HfnlConfig::plt3dValMax);
        return {{"homPlotConfiguration", homPlotConfiguration},
                 {"cdlPlotConfiguration", cdlPlotConfiguration}};
    }

Q_SIGNALS:
    void onConsume(const std::shared_ptr<const HfnlCollector> &frame) const final;
    void homSpecReady(const QVector<double> &values);
    void cdlSpecReady(const QVector<double> &values);
    void homWSReady(const QVector<double> &values);
    void homCNRReady(const QVector<double> &values);
    void cdlWSReady(const QVector<double> &values);
    void cdlCNRReady(const QVector<double> &values);
    void homProfileReady(VerticalWindProfilePtr profile);
    void cdlProfileReady(VerticalWindProfilePtr profile);

public:
    // **本卡没有参数下发口**：参数下行协议目前未知，真码逆向出来之前不开这口，也不留半截接线
    // （`0xAA + 命令字 + 大端 quint16` 那套是**国耀卡的**报文格式，别抄过来）。
    // **别把两件事混为一谈**：累积时间（accumSec）该走的是**启动命令**而不是参数下发——它是
    // "启动这次采集"的参数，本该编进 buildStart，只是目前卡未实现（见 HfnlRunSide 的 accumSec_ 注）。

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<HfnlDevice, decltype(&HfnlDevice::PreDestruction)>);
        DAQDevice::PreDestruction();
    }

// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public Q_SLOTS:
    bool open(const int interfaceIndex, const QString &hostIP, const int hostPort,
              const QString &deviceIP, const int devicePort, const QString &deviceMAC)
    {
        const auto params = PcapForm::parseParameters(this->logSource(), interfaceIndex, hostIP, hostPort, deviceIP, devicePort,
            deviceMAC, DAQDevice::kPcapReadTimeout, DAQDevice::kPcapKernelBufferBytes);
        return params && DAQDevice::open(*params);
    }
    void close() { DAQDevice::close(); }
    // 模板族层不能声明元对象；本类仅提供 QML 调用所需的槽入口。
    void startTest(const int accumSec, const bool save, const QUrl &folder)
    {
        DAQDevice::startTest(accumSec, save, folder, AcqSaver::sessionDir(
            QDateTime::currentDateTime(), this->objectName() + QStringLiteral("Test")));
    }
    void cancelTest() noexcept { DAQDevice::cancelTest(); }

private:
    // ── 本官邸自述：显示名 / 副标题 ──
    [[nodiscard]] QString displayName() const override { return QStringLiteral("国实采集卡"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("网口 · UDP · HOM|CDL"); }

};
