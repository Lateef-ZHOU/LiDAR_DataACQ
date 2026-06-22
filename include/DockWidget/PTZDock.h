#pragma once
#include <QDockWidget>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <functional>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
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
// PTZDock — 云台（PTZ）控制面板（QDockWidget 子类，自包含）
//
// 原 AppParamUIStore::PTZModule 的成员（串口 / 电机参数 / 云台测试 三 sub-struct）直接
// 并入本 Dock。串口连/断、电机指令按钮用 **PMF 接到自己的具名槽**（receiver=this）。
// 跨层调用走 runManager_.ptz().handle()。
// ============================================================
class PTZDock : public QDockWidget {
    Q_OBJECT
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit PTZDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr);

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
    void onSerialConnect();
    void onSerialDisconnect();
    void onSetPreset();
    void onRecallPreset();
    void onSelfCheckOn();
    void onSelfCheckOff();
    void onAngleRealtime();
    void onAngleQuery();
    void onQueryH();
    void onQueryV();

private:
    [[nodiscard]] QWidget *buildSerialTab();
    [[nodiscard]] QWidget *buildParamsTab();
    [[nodiscard]] QWidget *buildTestTab();
};
