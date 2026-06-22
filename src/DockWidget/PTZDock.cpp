#include "PTZDock.h"
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

// ============================================================
// PTZDock — 构造：组装"云台控制"面板 + PMF 接线（按钮 → 具名槽 → 设备）。
// ============================================================
PTZDock::PTZDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent)
    : QDockWidget("云台控制面板", parent), status_(status), runManager_(runManager)
{
    auto *tab = new QTabWidget(this);
    tab->setUsesScrollButtons(false);
    tab->setElideMode(Qt::ElideNone);
    tab->addTab(buildSerialTab(), "串口配置");
    tab->addTab(buildParamsTab(), "云台参数");
    tab->addTab(buildTestTab(), "云台测试");
    setWidget(tab);

    // PMF：receiver=this(QObject) → ~PTZDock 自动断连。
    connect(serial.btnConnect, &QPushButton::clicked, this, &PTZDock::onSerialConnect);
    connect(serial.btnDisconnect, &QPushButton::clicked, this, &PTZDock::onSerialDisconnect);
    connect(motor.btnSetPreset, &QPushButton::clicked, this, &PTZDock::onSetPreset);
    connect(motor.btnRecallPreset, &QPushButton::clicked, this, &PTZDock::onRecallPreset);
    connect(motor.btnSelfCheckOn, &QPushButton::clicked, this, &PTZDock::onSelfCheckOn);
    connect(motor.btnSelfCheckOff, &QPushButton::clicked, this, &PTZDock::onSelfCheckOff);
    connect(motor.btnAngleRealtime, &QPushButton::clicked, this, &PTZDock::onAngleRealtime);
    connect(motor.btnAngleQuery, &QPushButton::clicked, this, &PTZDock::onAngleQuery);
    connect(motor.btnQueryH, &QPushButton::clicked, this, &PTZDock::onQueryH);
    connect(motor.btnQueryV, &QPushButton::clicked, this, &PTZDock::onQueryV);
    // 云台测试（方向 / 角度 / 停止）：TODO（后续由 RUNManager 实现）
}

// ============================================================
// 槽：串口连/断 + 电机指令（经 runManager_.ptz().handle()）
// ============================================================
void PTZDock::onSerialConnect()
{
    runManager_.ptz().handle().connectToDevice(PTZParams{
        serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
        serial.stopBits.value(), serial.parity.value()});
}

void PTZDock::onSerialDisconnect()
{
    runManager_.ptz().handle().disconnectFromDevice();
}

void PTZDock::onSetPreset()
{
    runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(motor.preset.value()), true));
}

void PTZDock::onRecallPreset()
{
    runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(motor.preset.value()), false));
}

void PTZDock::onSelfCheckOn()
{
    runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, true));
}

void PTZDock::onSelfCheckOff()
{
    runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, false));
}

void PTZDock::onAngleRealtime()
{
    runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, true));
}

void PTZDock::onAngleQuery()
{
    runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, false));
}

void PTZDock::onQueryH()
{
    runManager_.ptz().handle().send(SerialDevice::buildQueryLongitude());
}

void PTZDock::onQueryV()
{
    runManager_.ptz().handle().send(SerialDevice::buildQueryLatitude());
}

// ============================================================
// buildSerialTab
// ============================================================
QWidget *PTZDock::buildSerialTab()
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

// ============================================================
// buildParamsTab
// ============================================================
QWidget *PTZDock::buildParamsTab()
{
    auto *item = new QWidget;
    auto *form = new QFormLayout();
    form->addRow(motor.preset.label(), motor.preset.edit());
    auto *vbox1 = new QVBoxLayout();
    vbox1->addWidget(motor.btnSetPreset);
    vbox1->addSpacing(20);
    vbox1->addWidget(motor.btnSelfCheckOn);
    vbox1->addWidget(motor.btnAngleRealtime);
    vbox1->addWidget(motor.btnQueryH);
    auto *vbox2 = new QVBoxLayout();
    vbox2->addWidget(motor.btnRecallPreset);
    vbox2->addSpacing(20);
    vbox2->addWidget(motor.btnSelfCheckOff);
    vbox2->addWidget(motor.btnAngleQuery);
    vbox2->addWidget(motor.btnQueryV);
    auto *hbox = new QHBoxLayout();
    hbox->addLayout(vbox1);
    hbox->addLayout(vbox2);
    auto *vbox0 = new QVBoxLayout(item);
    vbox0->addLayout(form);
    vbox0->addLayout(hbox);
    vbox0->addStretch();
    return item;
}

// ============================================================
// buildTestTab — 保持 QVBoxLayout（含九宫格）
// ============================================================
QWidget *PTZDock::buildTestTab()
{
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);

    // ── 九宫格 ────────────────────────────────────────────────────
    auto *gridWidget = new QWidget(item);
    auto *gridLayout = new QGridLayout(gridWidget);
    gridLayout->setSpacing(4);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->addWidget(test.btnLeftUp, 0, 0);
    gridLayout->addWidget(test.btnUp, 0, 1);
    gridLayout->addWidget(test.btnRightUp, 0, 2);
    gridLayout->addWidget(test.btnLeft, 1, 0);
    gridLayout->addWidget(test.btnStop, 1, 1);
    gridLayout->addWidget(test.btnRight, 1, 2);
    gridLayout->addWidget(test.btnLeftDown, 2, 0);
    gridLayout->addWidget(test.btnDown, 2, 1);
    gridLayout->addWidget(test.btnRightDown, 2, 2);
    vLayout->addWidget(gridWidget, 0, Qt::AlignCenter);

    // ── 速度滑块 + 角度输入 ──────────────────────────────────────
    auto *form = new QFormLayout;
    form->addRow(test.hSpeed.label(), test.hSpeed.slider());
    form->addRow(test.vSpeed.label(), test.vSpeed.slider());
    form->addRow(test.hAngle.label(), test.hAngle.edit());
    form->addRow(test.vAngle.label(), test.vAngle.edit());
    vLayout->addLayout(form);

    // ── 测试控制 ──────────────────────────────────────────────────
    test.btnTestStop->setEnabled(false);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(test.btnTestStart);
    btnRow->addWidget(test.btnTestStop);
    vLayout->addLayout(btnRow);
    vLayout->addStretch();

    return item;
}
