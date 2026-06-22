#pragma once
#include <QDockWidget>
#include <QFormLayout>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QWidget>
#include <functional>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.daq().handle() 接线
#include "Widgets/AppStatusBar.h"

// ============================================================
// DAQDock — 数采（DAQ）配置面板（QDockWidget 子类，纯头实现，自包含）
//
// 原 AppParamUIStore::DAQModule 的成员（网络 / 采集参数 / 采集测试 三 sub-struct）直接
// 并入本 Dock。Dock 自己 build 三个 tab，并把按钮用 **PMF 接到自己的具名槽**
// （receiver = this，QDockWidget 是 QObject → ~QObject 自动断连，天然不悬空）。
// 跨层调用走 runManager_.daq().handle() / startDAQTest——后端设备对 UI 仍零认知。
// 小工程编译代价忽略不计，方法全部 inline 在头里，不再拆 .cpp。
// ============================================================
class DAQDock : public QDockWidget {
    Q_OBJECT
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit DAQDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
        : QDockWidget("数采配置面板", parent), status_(status), runManager_(runManager)
    {
        auto *tab = new QTabWidget(this);
        tab->setUsesScrollButtons(false);
        tab->setElideMode(Qt::ElideNone);
        tab->addTab(buildNetworkTab(), "网络配置");
        tab->addTab(buildParamsTab(), "采集参数");
        tab->addTab(buildTestTab(), "采集测试");
        setWidget(tab);

        // PMF：receiver=this(QObject) → 连接寿命挂在 this 上，~DAQDock 自动断连。
        connect(network.btnConnect, &QPushButton::clicked, this, &DAQDock::onConnect);
        connect(network.btnDisconnect, &QPushButton::clicked, this, &DAQDock::onDisconnect);
        connect(params.btnSend, &QPushButton::clicked, this, &DAQDock::onSendParams);
        connect(test.btnStart, &QPushButton::clicked, this, &DAQDock::onTestStart);
        connect(test.btnStop, &QPushButton::clicked, this, &DAQDock::onTestStop);
    }

    // ── 网络 ──────────────────────────────────────────────────
    struct Network {
        explicit Network(const std::function<void(const QString &)> &m)
            : networkInterface("网卡", {}, m),
              hostIPv4("本机 IPv4", m, AppConfig::DAQNetwork::hostIPv4),
              hostPort("本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin,
                       AppConfig::DAQNetwork::hostPortMax, m),
              deviceMAC("设备 MAC", m, AppConfig::DAQNetwork::deviceMAC),
              deviceIPv4("设备 IPv4", m, AppConfig::DAQNetwork::deviceIPv4),
              devicePort("设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
                         AppConfig::DAQNetwork::devicePortMax, m) {}
        NetworkInterfaceListForComboBox networkInterface;
        IPv4ParamForLineEdit hostIPv4;
        IntParamForLineEdit hostPort;
        MACParamForLineEdit deviceMAC;
        IPv4ParamForLineEdit deviceIPv4;
        IntParamForLineEdit devicePort;
        QPointer<QPushButton> btnConnect = new QPushButton("连接设备");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开连接");
    } network{showMsg_};

    // ── 采集参数 ──────────────────────────────────────────────
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax, m),
              maxValue("最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin,
                       AppConfig::DAQAcqer::maxValueMax, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params{showMsg_};

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test{showMsg_};

private slots:
    // 按钮 → 设备（PMF 具名槽，receiver=this）
    void onConnect()
    {
        runManager_.daq().handle().connectToDevice(DAQParams{
            network.networkInterface.value(), network.hostIPv4.value(),
            static_cast<quint16>(network.hostPort.value()), network.deviceIPv4.value(),
            static_cast<quint16>(network.devicePort.value())});
    }

    void onDisconnect() { runManager_.daq().handle().disconnectFromDevice(); }

    void onSendParams()
    {
        const auto &h = runManager_.daq().handle();
        h.send(PcapDevice::buildParamsGain(static_cast<quint16>(params.gain.value()))) &&
            h.send(PcapDevice::buildParamsMaxValue(static_cast<quint16>(params.maxValue.value()))) &&
            h.send(PcapDevice::buildParamsDuration(static_cast<quint16>(params.duration.value())));
    }

    // 采集测试：开始/停止 → runManager_ 的 DAQ 测试协程（仅占 DAQ 锁）
    void onTestStart() { runManager_.startDAQTest(test.duration.value(), test.save.value()); }
    void onTestStop() { runManager_.stopDAQTest(); }

private:
    QWidget *buildNetworkTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        network.networkInterface.label()->setVisible(false);
        network.networkInterface.label()->setParent(network.networkInterface.combo());
        form->addRow(network.networkInterface.combo());
        form->addRow(network.hostIPv4.label(), network.hostIPv4.edit());
        form->addRow(network.hostPort.label(), network.hostPort.edit());
        form->addRow(network.deviceMAC.label(), network.deviceMAC.edit());
        form->addRow(network.deviceIPv4.label(), network.deviceIPv4.edit());
        form->addRow(network.devicePort.label(), network.devicePort.edit());
        form->addRow(network.btnConnect);
        form->addRow(network.btnDisconnect);
        return item;
    }

    QWidget *buildParamsTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(params.gain.label(), params.gain.edit());
        form->addRow(params.maxValue.label(), params.maxValue.edit());
        form->addRow(params.duration.label(), params.duration.edit());
        form->addRow(params.btnSend);
        return item;
    }

    QWidget *buildTestTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(test.duration.label(), test.duration.edit());
        form->addRow(test.save.checkBox());
        form->addRow(test.btnStart);
        form->addRow(test.btnStop);
        return item;
    }
};
