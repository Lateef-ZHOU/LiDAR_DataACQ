#include "DAQDock.h"
#include <QFormLayout>
#include <QTabWidget>
#include <QWidget>

// ============================================================
// DAQDock — 构造：组装"数采配置"面板 + PMF 接线（按钮 → 具名槽 → 设备）。
// ============================================================
DAQDock::DAQDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent)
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
    // 采集测试（开始 / 停止）：TODO（后续由 RUNManager 实现）
}

// ============================================================
// 槽：按钮 → 设备（经 runManager_.daq().handle()）
// ============================================================
void DAQDock::onConnect()
{
    runManager_.daq().handle().connectToDevice(DAQParams{
        network.networkInterface.value(), network.hostIPv4.value(),
        static_cast<quint16>(network.hostPort.value()), network.deviceIPv4.value(),
        static_cast<quint16>(network.devicePort.value())});
}

void DAQDock::onDisconnect()
{
    runManager_.daq().handle().disconnectFromDevice();
}

void DAQDock::onSendParams()
{
    const auto &h = runManager_.daq().handle();
    h.send(PcapDevice::buildParamsGain(static_cast<quint16>(params.gain.value()))) &&
        h.send(PcapDevice::buildParamsMaxValue(static_cast<quint16>(params.maxValue.value()))) &&
        h.send(PcapDevice::buildParamsDuration(static_cast<quint16>(params.duration.value())));
}

// ============================================================
// buildNetworkTab
// ============================================================
QWidget *DAQDock::buildNetworkTab()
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

// ============================================================
// buildParamsTab
// ============================================================
QWidget *DAQDock::buildParamsTab()
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params.gain.label(), params.gain.edit());
    form->addRow(params.maxValue.label(), params.maxValue.edit());
    form->addRow(params.duration.label(), params.duration.edit());
    form->addRow(params.btnSend);
    return item;
}

// ============================================================
// buildTestTab
// ============================================================
QWidget *DAQDock::buildTestTab()
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(test.duration.label(), test.duration.edit());
    form->addRow(test.save.checkBox());
    form->addRow(test.btnStart);
    form->addRow(test.btnStop);
    return item;
}
