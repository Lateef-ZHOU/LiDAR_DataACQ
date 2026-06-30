#pragma once
#include <QDockWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Algorithm/Geometry.h"    // Angles（方向模式带符号速度向量）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.ptz().handle() 接线
#include "Widgets/AppStatusBar.h"

// 九宫格大字方向键工厂（仅 PTZ 云台测试用）
inline QToolButton *makeGridBtn(const QString &text) {
    auto *btn = new QToolButton();
    btn->setContentsMargins(0, 0, 0, 0);
    btn->setText(text);
    btn->setAutoRaise(true);
    btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto f = btn->font();
    f.setPointSize(24);
    f.setBold(true);
    btn->setFont(f);
    btn->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
    btn->setMinimumSize(56, 56);
    btn->setIconSize(QSize(0, 0));
    return btn;
}

// ============================================================
// PTZDock — 云台（PTZ）控制面板（QDockWidget 子类，纯头实现，自包含）
//
// 原 AppParamUIStore::PTZModule 的成员（串口 / 电机参数 / 云台测试 三 sub-struct）直接
// 并入本 Dock。串口连/断、电机指令按钮用 **PMF 接到自己的具名槽**（receiver=this）。
// 云台测试：角度模式（btnTestStart）/ 方向模式（九宫格 8 向点动）/ 停止。跨层走
// runManager_.ptz().handle() / startPTZ*Test。小工程方法全部 inline 在头里。
// ============================================================
class PTZDock : public QDockWidget {
    Q_OBJECT
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit PTZDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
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

        // ── 云台测试：角度（btnTestStart）/ 方向（九宫格 8 向）/ 停止（btnTestStop + 中心■）──
        connect(test.btnTestStart, &QPushButton::clicked, this, &PTZDock::onAngleTestStart);
        connect(test.btnTestStop, &QPushButton::clicked, this, &PTZDock::onTestStop);
        connect(test.btnStop, &QToolButton::clicked, this, &PTZDock::onTestStop); // 九宫格中心键：点击即停
        // 八个方向键 = 点动（jog）：按下发对应方向指令，松开即停（与 RUNManager 方向测试"松开→cancel"对仗）。
        connect(test.btnLeftUp, &QToolButton::pressed, this, &PTZDock::onDirLeftUp);
        connect(test.btnUp, &QToolButton::pressed, this, &PTZDock::onDirUp);
        connect(test.btnRightUp, &QToolButton::pressed, this, &PTZDock::onDirRightUp);
        connect(test.btnLeft, &QToolButton::pressed, this, &PTZDock::onDirLeft);
        connect(test.btnRight, &QToolButton::pressed, this, &PTZDock::onDirRight);
        connect(test.btnLeftDown, &QToolButton::pressed, this, &PTZDock::onDirLeftDown);
        connect(test.btnDown, &QToolButton::pressed, this, &PTZDock::onDirDown);
        connect(test.btnRightDown, &QToolButton::pressed, this, &PTZDock::onDirRightDown);
        for (auto *b : {test.btnLeftUp.data(), test.btnUp.data(), test.btnRightUp.data(),
                        test.btnLeft.data(), test.btnRight.data(),
                        test.btnLeftDown.data(), test.btnDown.data(), test.btnRightDown.data()})
            connect(b, &QToolButton::released, this, &PTZDock::onTestStop);
    }

    // ── 串口 ──────────────────────────────────────────────────
    struct Serial {
        explicit Serial(const std::function<void(const QString &)> &m)
            : serialPort("串口", {}, m),
              baudRate("波特率", {}, m, AppConfig::PTZSerial::baudRate),
              dataBits("数据位", {}, m, AppConfig::PTZSerial::dataBits),
              stopBits("停止位", {}, m, AppConfig::PTZSerial::stopBits),
              parity("校验位", {}, m, AppConfig::PTZSerial::parity) {}
        SerialPortListForComboBox serialPort;
        BaudRateListForComboBox baudRate;
        DataBitsListForComboBox dataBits;
        StopBitsListForComboBox stopBits;
        ParityListForComboBox parity;
        QPointer<QPushButton> btnConnect = new QPushButton("连接串口");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开串口");
    } serial{showMsg_};

    // ── 电机参数 ──────────────────────────────────────────────
    struct Motor {
        explicit Motor(const std::function<void(const QString &)> &m)
            : preset("预置位", AppConfig::PTZMotor::preset, AppConfig::PTZMotor::presetMin,
                     AppConfig::PTZMotor::presetMax, m) {}
        IntParamForLineEdit preset;
        QPointer<QPushButton> btnSetPreset = new QPushButton("设置预置位");
        QPointer<QPushButton> btnRecallPreset = new QPushButton("取消预置位");
        QPointer<QPushButton> btnSelfCheckOn = new QPushButton("开启自检");
        QPointer<QPushButton> btnSelfCheckOff = new QPushButton("关闭自检");
        QPointer<QPushButton> btnAngleRealtime = new QPushButton("角度实时回传");
        QPointer<QPushButton> btnAngleQuery = new QPushButton("角度手动查询");
        QPointer<QPushButton> btnQueryH = new QPushButton("查询水平角");
        QPointer<QPushButton> btnQueryV = new QPushButton("查询俯仰角");
    } motor{showMsg_};

    // ── 云台测试（九宫格方向 + 速度滑块 + 角度输入）────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : hSpeed("水平速度", AppConfig::PTZTest::hSpeed, AppConfig::PTZTest::hSpeedMin,
                     AppConfig::PTZTest::hSpeedMax, m, AppConfig::PTZTest::hSpeedStep),
              vSpeed("垂直速度", AppConfig::PTZTest::vSpeed, AppConfig::PTZTest::vSpeedMin,
                     AppConfig::PTZTest::vSpeedMax, m, AppConfig::PTZTest::vSpeedStep),
              hAngle("水平角", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin,
                     AppConfig::PTZMotor::hAngleMax, m),
              vAngle("俯仰角", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin,
                     AppConfig::PTZMotor::vAngleMax, m) {}
        IntParamForSlider hSpeed;
        IntParamForSlider vSpeed;
        DoubleParamForLineEdit hAngle;
        DoubleParamForLineEdit vAngle;
        QPointer<QToolButton> btnLeftUp = makeGridBtn(QStringLiteral("↖"));
        QPointer<QToolButton> btnUp = makeGridBtn(QStringLiteral("↑"));
        QPointer<QToolButton> btnRightUp = makeGridBtn(QStringLiteral("↗"));
        QPointer<QToolButton> btnLeft = makeGridBtn(QStringLiteral("←"));
        QPointer<QToolButton> btnStop = makeGridBtn(QStringLiteral("■"));
        QPointer<QToolButton> btnRight = makeGridBtn(QStringLiteral("→"));
        QPointer<QToolButton> btnLeftDown = makeGridBtn(QStringLiteral("↙"));
        QPointer<QToolButton> btnDown = makeGridBtn(QStringLiteral("↓"));
        QPointer<QToolButton> btnRightDown = makeGridBtn(QStringLiteral("↘"));
        QPointer<QPushButton> btnTestStart = new QPushButton("开始测试");
        QPointer<QPushButton> btnTestStop = new QPushButton("立即停止");
    } test{showMsg_};

private slots:
    // 串口连/断 + 电机指令（PMF 具名槽，receiver=this）
    void onSerialConnect()
    {
        runManager_.ptz().handle().connectToDevice(PTZParams{
            serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
            serial.stopBits.value(), serial.parity.value()});
    }
    void onSerialDisconnect() { runManager_.ptz().handle().disconnectFromDevice(); }
    void onSetPreset()
    {
        runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(motor.preset.value()), true));
    }
    void onRecallPreset()
    {
        runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(motor.preset.value()), false));
    }
    void onSelfCheckOn() { runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, true)); }
    void onSelfCheckOff() { runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, false)); }
    void onAngleRealtime() { runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, true)); }
    void onAngleQuery() { runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, false)); }
    void onQueryH() { runManager_.ptz().handle().send(SerialDevice::buildQueryLongitude()); }
    void onQueryV() { runManager_.ptz().handle().send(SerialDevice::buildQueryLatitude()); }

    // 云台测试：角度模式（btnTestStart）/ 方向模式（九宫格 8 向点动）/ 停止（btnTestStop + 中心■）
    //   start* 占 PTZ 锁的测试协程；btnTestStop 随启停切换可用性，中心■ 始终可停。
    void onAngleTestStart()
    {
        if (runManager_.startPTZAngleTest({test.hAngle.value(), test.vAngle.value()}))
            test.btnTestStop->setEnabled(true);
    }
    void onTestStop()
    {
        runManager_.stopPTZ();
        test.btnTestStop->setEnabled(false);
    }
    // 九宫格 8 向：各槽给出方位/俯仰的符号（±1/0），速度大小由滑块定。
    void onDirLeftUp() { startDirec(-1, +1); }
    void onDirUp() { startDirec(0, +1); }
    void onDirRightUp() { startDirec(+1, +1); }
    void onDirLeft() { startDirec(-1, 0); }
    void onDirRight() { startDirec(+1, 0); }
    void onDirLeftDown() { startDirec(-1, -1); }
    void onDirDown() { startDirec(0, -1); }
    void onDirRightDown() { startDirec(+1, -1); }

private:
    // 八个方向槽共用：符号 × 滑块速度 → 带符号速度向量 → runManager_.startPTZDirecTest(velocity)。
    void startDirec(const int signH, const int signV)
    {
        const Geometry::Angles velocity{static_cast<double>(signH * test.hSpeed.value()),
                                        static_cast<double>(signV * test.vSpeed.value()), 0.0};
        if (runManager_.startPTZDirecTest(velocity))
            test.btnTestStop->setEnabled(true);
    }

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

    QWidget *buildParamsTab()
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

    QWidget *buildTestTab()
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
};
