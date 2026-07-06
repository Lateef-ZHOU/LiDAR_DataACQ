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
#include "Params/ParamForLineEdit.h"
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.daq().handle() 接线
#include "Widgets/AppStatusBar.h"

// ============================================================
// DAQDock — 数采（DAQ）连接面板（QDockWidget 子类，纯头实现，自包含）
//
// AppConfig 读取权收紧：本 Dock **不再直接读 AppConfig**，而是在最前面声明自己的参数契约 Config，由
// 构造函数强制传入；实参由上层 AppWindow 借助 AppConfig 填好。
// 本 Dock 只剩**机制层**的网络配置页（连/断是 Pcap 链路的事，与卡型号无关）；采集参数页 /
// 采集测试页是型号知识，随型号模块（Device/Pcap/hfnlDAQ/HfnlDAQ.h）在设备连接后经 tabs()
// 挂入本 Dock 的页容器——连接前用户面前只有网络配置。
// 跨层调用走 runManager_.daq().handle()——后端设备对 UI 仍零认知。
// ============================================================
class DAQDock : public QDockWidget {
    Q_OBJECT

public:
    // ── 参数契约（在最前面声明）：所有默认值 / 范围由外部（AppWindow 借 AppConfig）填好后经构造函数传入。──
    struct Config {
        // 网络。IPv4/MAC 用**原生值类型** quint32 / QByteArray（对齐 IPv4ParamForLineEdit=ParamForLineEdit<quint32>、
        // MACParamForLineEdit=ParamForLineEdit<QByteArray>，也与 PcapParams 里的 quint32/字节一致）。可读的点分/冒号
        // 书写形式留在 AppConfig，由 AppWindow 用 Param 的静态 parse 转成原生值填入（书写与类型两全）。
        quint32 hostIPv4;
        int hostPort, hostPortMin, hostPortMax;
        QByteArray deviceMAC;
        quint32 deviceIPv4;
        int devicePort, devicePortMin, devicePortMax;
        // 采集参数（gain/maxValue/duration）随型号模块走（HfnlDAQ::Params 直读 PcapTask::k*），
        // 不在本 Dock、也不经 AppConfig→AppWindow 下发。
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
          network(showMsg_, cfg)
    {
        tabs_ = new QTabWidget(this);
        tabs_->setUsesScrollButtons(false);
        tabs_->setElideMode(Qt::ElideNone);
        tabs_->addTab(buildNetworkTab(), "网络配置");
        setWidget(tabs_);

        // PMF：receiver=this(QObject) → 连接寿命挂在 this 上，~DAQDock 自动断连。
        connect(network.btnConnect, &QPushButton::clicked, this, &DAQDock::onConnect);
        connect(network.btnDisconnect, &QPushButton::clicked, this, &DAQDock::onDisconnect);
    }

    // 页容器出口：型号模块（HfnlDAQ）连接后把采集参数/测试页挂进来（挂/显隐归模块，容器归本 Dock）。
    [[nodiscard]] QTabWidget &tabs() const { return *tabs_; }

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

private slots:
    // 按钮 → 设备（PMF 具名槽，receiver=this）
    void onConnect()
    {
        runManager_.daq().handle().connectToDevice(PcapParams{
            network.networkInterface.value(), network.hostIPv4.value(),
            static_cast<quint16>(network.hostPort.value()), network.deviceIPv4.value(),
            static_cast<quint16>(network.devicePort.value())});
    }

    void onDisconnect() { runManager_.daq().handle().disconnectFromDevice(); }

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

    QPointer<QTabWidget> tabs_; // 页容器（child，setWidget 归本 Dock 拥有）；tabs() 供型号模块挂页
};
