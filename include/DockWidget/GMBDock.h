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
#include <libserialport.h> // sp_parity（Config 串口字段的词汇）
#include <functional>
#include "Device/Serial/SerialProtocol.h" // Pelco-D 词典（预置位/查询取 4B 词——UI 的意图经 pacSend 由会话上信封）
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Algorithm/SO3.h"    // Actuation（方向模式带符号速度向量）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.ptz().handle() 接线
#include "Widgets/AppStatusBar.h"

// 九宫格大字方向键工厂（仅 GMB 云台测试用）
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
// GMBDock — 云台（GMB）控制面板（QDockWidget 子类，纯头实现，自包含）
//
// 原 AppParamUIStore::GMBModule 的成员（串口 / 电机参数 / 云台测试 三 sub-struct）直接
// 并入本 Dock。串口连/断、电机指令按钮用 **PMF 接到自己的具名槽**（receiver=this）。
// 云台测试：角度模式（btnTestStart）/ 方向模式（九宫格 8 向点动）/ 停止。跨层走
// runManager_.ptz().handle() / startGMB*Test。小工程方法全部 inline 在头里。
// ============================================================
class GMBDock : public QDockWidget {
    Q_OBJECT

public:
    // ── 参数契约（在最前面声明）：默认值由外部（AppWindow 借 AppConfig）填好后经构造函数传入。──
    // 只剩串口——电机/云台测试的默认值与范围是协议期常量（预置位/速度/角度限位），本 Dock 直读
    // SerialProtocol 词典，不经 AppConfig→AppWindow 下发（原 GMBMotor/GMBTest 两 namespace 已解散）。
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
          serial(showMsg_, cfg), motor(showMsg_), test(showMsg_)
    {
        auto *tab = new QTabWidget(this);
        tab->setUsesScrollButtons(false);
        tab->setElideMode(Qt::ElideNone);
        tab->addTab(buildSerialTab(), "串口配置");
        tab->addTab(buildParamsTab(), "云台参数");
        tab->addTab(buildTestTab(), "云台测试");
        setWidget(tab);

        // PMF：receiver=this(QObject) → ~GMBDock 自动断连。
        connect(serial.btnConnect, &QPushButton::clicked, this, &GMBDock::onSerialConnect);
        connect(serial.btnDisconnect, &QPushButton::clicked, this, &GMBDock::onSerialDisconnect);
        connect(motor.btnSetPreset, &QPushButton::clicked, this, &GMBDock::onSetPreset);
        connect(motor.btnRecallPreset, &QPushButton::clicked, this, &GMBDock::onRecallPreset);
        connect(motor.btnSelfCheckOn, &QPushButton::clicked, this, &GMBDock::onSelfCheckOn);
        connect(motor.btnSelfCheckOff, &QPushButton::clicked, this, &GMBDock::onSelfCheckOff);
        connect(motor.btnAngleRealtime, &QPushButton::clicked, this, &GMBDock::onAngleRealtime);
        connect(motor.btnAngleQuery, &QPushButton::clicked, this, &GMBDock::onAngleQuery);
        connect(motor.btnQueryH, &QPushButton::clicked, this, &GMBDock::onQueryH);
        connect(motor.btnQueryV, &QPushButton::clicked, this, &GMBDock::onQueryV);

        // ── 云台测试：角度（btnTestStart）/ 方向（九宫格 8 向）/ 停止（btnTestStop + 中心■）──
        connect(test.btnTestStart, &QPushButton::clicked, this, &GMBDock::onAngleTestStart);
        connect(test.btnTestStop, &QPushButton::clicked, this, &GMBDock::onTestStop);
        connect(test.btnStop, &QToolButton::clicked, this, &GMBDock::onTestStop); // 九宫格中心键：点击即停
        // 八个方向键 = 点动（jog）：按下发对应方向指令，松开即停（与 RUNManager 方向测试"松开→cancel"对仗）。
        connect(test.btnLeftUp, &QToolButton::pressed, this, &GMBDock::onDirLeftUp);
        connect(test.btnUp, &QToolButton::pressed, this, &GMBDock::onDirUp);
        connect(test.btnRightUp, &QToolButton::pressed, this, &GMBDock::onDirRightUp);
        connect(test.btnLeft, &QToolButton::pressed, this, &GMBDock::onDirLeft);
        connect(test.btnRight, &QToolButton::pressed, this, &GMBDock::onDirRight);
        connect(test.btnLeftDown, &QToolButton::pressed, this, &GMBDock::onDirLeftDown);
        connect(test.btnDown, &QToolButton::pressed, this, &GMBDock::onDirDown);
        connect(test.btnRightDown, &QToolButton::pressed, this, &GMBDock::onDirRightDown);
        for (auto *b : {test.btnLeftUp.data(), test.btnUp.data(), test.btnRightUp.data(),
                        test.btnLeft.data(), test.btnRight.data(),
                        test.btnLeftDown.data(), test.btnDown.data(), test.btnRightDown.data()})
            connect(b, &QToolButton::released, this, &GMBDock::onTestStop);
    }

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

    // ── 电机参数（默认值/范围 = SerialProtocol 协议期常量，直读词典）────
    struct Motor {
        explicit Motor(const std::function<void(const QString &)> &m)
            : preset("预置位", SerialProtocol::kPresetDefault, SerialProtocol::kPresetMin, SerialProtocol::kPresetMax, m) {}
        IntParamForLineEdit preset;
        QPointer<QPushButton> btnSetPreset = new QPushButton("设置预置位");
        QPointer<QPushButton> btnRecallPreset = new QPushButton("取消预置位");
        QPointer<QPushButton> btnSelfCheckOn = new QPushButton("开启自检");
        QPointer<QPushButton> btnSelfCheckOff = new QPushButton("关闭自检");
        QPointer<QPushButton> btnAngleRealtime = new QPushButton("角度实时回传");
        QPointer<QPushButton> btnAngleQuery = new QPushButton("角度手动查询");
        QPointer<QPushButton> btnQueryH = new QPushButton("查询水平角");
        QPointer<QPushButton> btnQueryV = new QPushButton("查询俯仰角");
    } motor;

    // ── 云台测试（九宫格方向 + 速度滑块 + 角度输入；默认值/范围 = SerialProtocol 协议期常量，直读词典）──
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : hSpeed("水平速度", SerialProtocol::kSpeedDefault, SerialProtocol::kSpeedMin, SerialProtocol::kSpeedMax, m, SerialProtocol::kSpeedStep),
              vSpeed("垂直速度", SerialProtocol::kSpeedDefault, SerialProtocol::kSpeedMin, SerialProtocol::kSpeedMax, m, SerialProtocol::kSpeedStep),
              hAngle("水平角", SerialProtocol::kAngleDefault, SerialProtocol::kPanMin, SerialProtocol::kPanMax, m),
              vAngle("俯仰角", SerialProtocol::kAngleDefault, SerialProtocol::kTiltMin, SerialProtocol::kTiltMax, m) {}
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
    } test;

private slots:
    // 串口连/断 + 电机指令（PMF 具名槽，receiver=this）
    void onSerialConnect()
    {
        runManager_.ptz().handle().connectToDevice(SerialParams{
            serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
            serial.stopBits.value(), serial.parity.value()});
    }
    void onSerialDisconnect() { runManager_.ptz().handle().disconnectFromDevice(); }
    void onSetPreset()
    {
        runManager_.ptz().handle().send(SerialProtocol::buildPresetting(static_cast<quint8>(motor.preset.value()), true));
    }
    void onRecallPreset()
    {
        runManager_.ptz().handle().send(SerialProtocol::buildPresetting(static_cast<quint8>(motor.preset.value()), false));
    }
    void onSelfCheckOn() { runManager_.ptz().handle().send(SerialProtocol::buildPresetting(0xd3, true)); }
    void onSelfCheckOff() { runManager_.ptz().handle().send(SerialProtocol::buildPresetting(0xd3, false)); }
    void onAngleRealtime() { runManager_.ptz().handle().send(SerialProtocol::buildPresetting(0xc8, true)); }
    void onAngleQuery() { runManager_.ptz().handle().send(SerialProtocol::buildPresetting(0xc8, false)); }
    void onQueryH() { runManager_.ptz().handle().send(SerialProtocol::buildQueryLongitude()); }
    void onQueryV() { runManager_.ptz().handle().send(SerialProtocol::buildQueryLatitude()); }

    // 云台测试：角度模式（btnTestStart）/ 方向模式（九宫格 8 向点动）/ 停止（btnTestStop + 中心■）
    //   start* 占 GMB 锁的测试协程；btnTestStop 始终可用——停止对空闲设备是 no-op，设备锁机制自动兜底，
    //   UI 不做"启动后才可停"的门控（那反而与锁状态脱节、易出 Bug）。
    void onAngleTestStart()
    {
        runManager_.startGMBAngleTest({test.hAngle.value(), test.vAngle.value()});
    }
    void onTestStop() { runManager_.stopGMB(); }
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
    // 八个方向槽共用：符号 × 滑块速度 → 带符号速度向量 → runManager_.startGMBDirecTest(velocity)。
    void startDirec(const int signH, const int signV)
    {
        const Actuation velocity{static_cast<double>(signH * test.hSpeed.value()),
                                 static_cast<double>(signV * test.vSpeed.value())};
        runManager_.startGMBDirecTest(velocity);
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
        auto *btnRow = new QHBoxLayout;
        btnRow->addWidget(test.btnTestStart);
        btnRow->addWidget(test.btnTestStop);
        vLayout->addLayout(btnRow);
        vLayout->addStretch();

        return item;
    }
};
