#pragma once
#include <QDockWidget>
#include <QFormLayout>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QWidget>
#include <libserialport.h> // sp_parity（Config 串口字段的词汇）
#include <functional>
#include "Params/ListForComboBox.h"
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.ptz().handle() 接线
#include "Widgets/AppStatusBar.h"

// ============================================================
// GMBDock — 云台（GMB）连接面板（QDockWidget 子类，纯头实现，自包含）
//
// AppConfig 读取权收紧：本 Dock **不再直接读 AppConfig**，而是在最前面声明自己的参数契约 Config，由
// 构造函数强制传入；实参由上层 AppWindow 借助 AppConfig 填好。
// 本 Dock 只剩**机制层**的串口配置页（连/断是串口链路的事，与云台型号无关）；云台参数页 /
// 云台测试页是型号知识（字段全来自 SerialProtocol 词典、测试协程驱动 SerialTask），随型号
// 模块（Device/Serial/sqafGMB/SqafGMB.h）在设备连接后经 tabs() 挂入本 Dock 的页容器——
// 连接前用户面前只有串口配置（对仗 DAQDock 之于 HfnlDAQ）。
// 跨层调用走 runManager_.ptz().handle()——后端设备对 UI 仍零认知。
// ============================================================
class GMBDock : public QDockWidget {
    Q_OBJECT

public:
    // ── 参数契约（在最前面声明）：默认值由外部（AppWindow 借 AppConfig）填好后经构造函数传入。──
    struct Config {
        // 串口（libserialport 词汇：裸 int + sp_parity；字段序与 AppWindow 按位聚合初始化对齐）
        int baudRate;
        int dataBits;
        int stopBits;
        sp_parity parity;
    };

private:
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    // 构造强制要求 Config 实参（无默认）：调用方（AppWindow）必须借 AppConfig 填好再传。
    explicit GMBDock(const Config &cfg, AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
        : QDockWidget("云台控制面板", parent), status_(status), runManager_(runManager),
          serial(showMsg_, cfg)
    {
        tabs_ = new QTabWidget(this);
        tabs_->setUsesScrollButtons(false);
        tabs_->setElideMode(Qt::ElideNone);
        tabs_->addTab(buildSerialTab(), "串口配置");
        setWidget(tabs_);

        // PMF：receiver=this(QObject) → ~GMBDock 自动断连。
        connect(serial.btnConnect, &QPushButton::clicked, this, &GMBDock::onSerialConnect);
        connect(serial.btnDisconnect, &QPushButton::clicked, this, &GMBDock::onSerialDisconnect);
    }

    // 页容器出口：型号模块（SqafGMB）连接后把云台参数/测试页挂进来（挂/显隐归模块，容器归本 Dock）。
    [[nodiscard]] QTabWidget &tabs() const { return *tabs_; }

    // ── 串口 ──────────────────────────────────────────────────
    struct Serial {
        Serial(const std::function<void(const QString &)> &m, const Config &c)
            : serialPort("串口", {}, m),
              baudRate("波特率", {}, m, c.baudRate),
              dataBits("数据位", {}, m, c.dataBits),
              stopBits("停止位", {}, m, c.stopBits),
              parity("校验位", {}, m, c.parity) {}
        SerialPortListForComboBox serialPort;
        BaudRateListForComboBox baudRate;
        DataBitsListForComboBox dataBits;
        StopBitsListForComboBox stopBits;
        ParityListForComboBox parity;
        QPointer<QPushButton> btnConnect = new QPushButton("连接串口");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开串口");
    } serial;

private slots:
    // 串口连/断（PMF 具名槽，receiver=this）
    void onSerialConnect()
    {
        runManager_.ptz().handle().connectToDevice(SerialParams{
            serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
            serial.stopBits.value(), serial.parity.value()});
    }
    void onSerialDisconnect() { runManager_.ptz().handle().disconnectFromDevice(); }

private:
    QWidget *buildSerialTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(serial.serialPort.label(), serial.serialPort.combo());
        form->addRow(serial.baudRate.label(), serial.baudRate.combo());
        form->addRow(serial.dataBits.label(), serial.dataBits.combo());
        form->addRow(serial.stopBits.label(), serial.stopBits.combo());
        form->addRow(serial.parity.label(), serial.parity.combo());
        form->addRow(serial.btnConnect);
        form->addRow(serial.btnDisconnect);
        return item;
    }

    QPointer<QTabWidget> tabs_; // 页容器（child，setWidget 归本 Dock 拥有）；tabs() 供型号模块挂页
};
