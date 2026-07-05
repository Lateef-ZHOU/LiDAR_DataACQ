#pragma once
#include <QByteArray>
#include <QDockWidget>
#include <QFormLayout>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QTabWidget>
#include <QtGlobal>
#include <QWidget>
#include <functional>
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.daq().handle() 接线
#include "Widgets/AppStatusBar.h"

// ============================================================
// DAQDock — 数采（DAQ）配置面板（QDockWidget 子类，纯头实现，自包含）
//
// AppConfig 读取权收紧：本 Dock **不再直接读 AppConfig**，而是在最前面声明自己的参数契约 Config，由
// 构造函数强制传入；实参由上层 AppWindow 借助 AppConfig 填好。三个 tab / 按钮 PMF 接线不变。
// 跨层调用走 runManager_.daq().handle() / startDAQTest——后端设备对 UI 仍零认知。
// ============================================================
class DAQDock : public QDockWidget {
    Q_OBJECT

public:
    // ── 参数契约（在最前面声明）：所有默认值 / 范围由外部（AppWindow 借 AppConfig）填好后经构造函数传入。──
    struct Config {
        // 网络。IPv4/MAC 用**原生值类型** quint32 / QByteArray（对齐 IPv4ParamForLineEdit=ParamForLineEdit<quint32>、
        // MACParamForLineEdit=ParamForLineEdit<QByteArray>，也与 DAQParams 里的 quint32/字节一致）。可读的点分/冒号
        // 书写形式留在 AppConfig，由 AppWindow 用 Param 的静态 parse 转成原生值填入（书写与类型两全）。
        quint32 hostIPv4;
        int hostPort, hostPortMin, hostPortMax;
        QByteArray deviceMAC;
        quint32 deviceIPv4;
        int devicePort, devicePortMin, devicePortMax;
        // 采集参数（gain/maxValue/duration）是高层协议常量，本 Dock 直读 PcapTask::k*，
        // 不经 AppConfig→AppWindow 下发（原 DAQAcqer namespace 已解散）。
    };

private:
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    // 构造强制要求 Config 实参（无默认）：调用方（AppWindow）必须借 AppConfig 填好再传。
    explicit DAQDock(const Config &cfg, AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
        : QDockWidget("数采配置面板", parent), status_(status), runManager_(runManager),
          network(showMsg_, cfg), params(showMsg_), test(showMsg_)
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
        Network(const std::function<void(const QString &)> &m, const Config &c)
            : networkInterface("网卡", {}, m),
              hostIPv4("本机 IPv4", m, c.hostIPv4),
              hostPort("本机端口", c.hostPort, c.hostPortMin, c.hostPortMax, m),
              deviceMAC("设备 MAC", m, c.deviceMAC),
              deviceIPv4("设备 IPv4", m, c.deviceIPv4),
              devicePort("设备端口", c.devicePort, c.devicePortMin, c.devicePortMax, m) {}
        NetworkInterfaceListForComboBox networkInterface;
        IPv4ParamForLineEdit hostIPv4;
        IntParamForLineEdit hostPort;
        MACParamForLineEdit deviceMAC;
        IPv4ParamForLineEdit deviceIPv4;
        IntParamForLineEdit devicePort;
        QPointer<QPushButton> btnConnect = new QPushButton("连接设备");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开连接");
    } network;

    // ── 采集参数（默认值/范围 = PcapTask 高层协议常量，直读）────
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", PcapTask::kGainDefault, PcapTask::kGainMin, PcapTask::kGainMax, m),
              maxValue("最大值", PcapTask::kMaxValueDefault, PcapTask::kMaxValueMin, PcapTask::kMaxValueMax, m),
              duration("累积时长（s）", PcapTask::kDurationDefault, PcapTask::kDurationMin, PcapTask::kDurationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params;

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", PcapTask::kDurationDefault, PcapTask::kDurationMin, PcapTask::kDurationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test;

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
