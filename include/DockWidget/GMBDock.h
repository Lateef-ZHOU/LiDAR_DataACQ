#pragma once
#include <array>
#include <functional>
#include <QDockWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QtGlobal>
#include "Algorithm/SO3.h" // Actuation（角度目标 / 带符号速度向量，按轴对位的作动量）
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Device/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持云台测试协程）
#include "AppConfig.h" // 应用宪法（串口连接默认值直读——2026-07-06 修正案：Dock::Config 契约解散，同域直读）
#include "Device/Serial/sqafGMB/SqafConfig.h" // 型号夹宪法（型号页旋钮范围直读——UI 直读者；任务经 sqaf() 官邸工厂来，本 Dock 不名任务类）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：设备族基出借口 ptz()
#include "Widgets/AppStatusBar.h"

// 九宫格大字方向键工厂（云台测试用；曾随测试页迁往 SqafGMB 模块，随模块裁撤回迁）。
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
// GMBDock — 云台（GMB）面板（QDockWidget 子类，纯头实现，自包含）
//
// 参数直读两部宪法（2026-07-06 修正案：形参结构体只立在通用边界——本 Dock 是本应用的面板，
// 与 AppConfig 同域，原 Config 契约与 AppWindow 的填发摆渡解散）：串口连接默认值读 AppConfig::GMBSerial、
// 型号页旋钮范围读 SqafConfig；真通用的 Params 控件层照旧经构造实参收数值。
//
// 三页：串口配置（机制层：连/断是串口链路的事，与云台型号无关）+ 云台参数 / 云台测试
// （型号页：原 SqafGMB 模块所有，随模块裁撤迁回本 Dock，对仗 DAQDock——旋钮范围直读常量店
// SqafConfig、电机指令经官邸词汇直发口 sqaf().send*，数值不经 AppConfig）。型号页构造期就挂上但
// **隐藏**，本 Dock 自听 connectionChanged 随连接态显隐（连接前用户面前只有串口配置页）。
// 云台暂无绘图——未来若加（如轨迹图），照 DAQ 侧形制挂官邸 SqafDevice 值持有、AppWindow 挂载。
//
// 云台测试协程**自持**（对仗 DAQDock 采集测试 / RUNDock 标定指向）：角度/方向共享一槽，
// 锁 / 等待走族基 ptz()，任务经 sqaf() 官邸工厂造；与采集 RUN / 标定指向的互斥由设备锁天然保证。
// ============================================================
class GMBDock : public QDockWidget {
    Q_OBJECT

private:
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit GMBDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
        : QDockWidget("云台控制面板", parent), status_(status), runManager_(runManager),
          serial(showMsg_), motor(showMsg_), test(showMsg_)
    {
        tabs_ = new QTabWidget(this);
        tabs_->setUsesScrollButtons(false);
        tabs_->setElideMode(Qt::ElideNone);
        tabs_->addTab(buildSerialTab(), "串口配置");
        // 型号页：构造期挂上即**常驻可见**（原"连接前隐藏、自听 connectionChanged 显隐"已随
        // 下方接线一并处决）。输入值常驻，断线重连都在。
        tabs_->addTab(buildParamsTab(), "云台参数");
        tabs_->addTab(buildTestTab(), "云台测试");
        setWidget(tabs_);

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
        // 八个方向键 = 点动（jog）：按下发对应方向指令，松开即停（方向测试"松开→cancel"对仗）。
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

        // （原"连接状态自听"接线与 onConnectionChanged 槽已删——2026-07-17 用户裁"整个槽 +
        //   connect 全删"：对仗 DAQDock，见其构造期处决注。本 Dock 对连接态零接线——型号页
        //   常驻可见，串口配置反馈只剩状态栏消息。）
    }

    // ── 串口（连接默认值直读应用宪法 AppConfig::GMBSerial）────
    struct Serial {
        explicit Serial(const std::function<void(const QString &)> &m)
            : serialPort("串口", {}, m),
              baudRate("波特率", {}, m, AppConfig::GMBSerial::baudRate),
              dataBits("数据位", {}, m, AppConfig::GMBSerial::dataBits),
              stopBits("停止位", {}, m, AppConfig::GMBSerial::stopBits),
              parity("校验位", {}, m, AppConfig::GMBSerial::parity) {}
        SerialPortListForComboBox serialPort;
        BaudRateListForComboBox baudRate;
        DataBitsListForComboBox dataBits;
        StopBitsListForComboBox stopBits;
        ParityListForComboBox parity;
        QPointer<QPushButton> btnConnect = new QPushButton("连接串口");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开串口");
    } serial;

    // ── 电机参数（默认值/范围直读常量店 SqafConfig——面板不是 Device 创建的子类，不走结构体分发）──
    struct Motor {
        explicit Motor(const std::function<void(const QString &)> &m)
            : preset("预置位", SqafConfig::presetDefault, SqafConfig::presetMin, SqafConfig::presetMax, m) {}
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

    // ── 云台测试（九宫格方向 + 速度滑块 + 角度输入；默认值/范围直读常量店 SqafConfig）──
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : hSpeed("水平速度", SqafConfig::speedDefault, SqafConfig::speedMin, SqafConfig::speedMax, m, SqafConfig::speedStep),
              vSpeed("垂直速度", SqafConfig::speedDefault, SqafConfig::speedMin, SqafConfig::speedMax, m, SqafConfig::speedStep),
              hAngle("水平角", SqafConfig::angleDefault, SqafConfig::panMin, SqafConfig::panMax, m),
              vAngle("俯仰角", SqafConfig::angleDefault, SqafConfig::tiltMin, SqafConfig::tiltMax, m) {}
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
    // 串口连/断——联合启动（联动内迁 [三十四续]：同型族联合即原型直投不留快照；激活随
    // 携参信号由 Handle<> 联动槽自动完成，原"两级 start + 槽随动"样板出栈；四十续经
    // Device 连断代理 open/close——非 const handle() 出借已删）。
    void onSerialConnect()
    {
        runManager_.ptz().open(SerialParams{
            serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
            serial.stopBits.value(), serial.parity.value()});
    }
    void onSerialDisconnect() { runManager_.ptz().close(); }

    // （原 [主] 连接态装饰槽 onConnectionChanged 已删——对仗 DAQDock，见其同名注：型号页显隐
    //   撞门控判例、串口配置状态栏装饰是多设备下的单数概念，两者一并等 UI 重做时重立。）

    // 电机指令：意图经官邸词汇直发口（runManager_.sqaf().send*——词与魔法码归官邸，本 Dock
    // 只说意图与数值，对仗 DAQDock 之于 sendParams；未连接时发送链 [connSend 原语] 已弹状态栏消息）
    void onSetPreset() { runManager_.sqaf().sendPresetting(static_cast<quint8>(motor.preset.value()), true); }
    void onRecallPreset() { runManager_.sqaf().sendPresetting(static_cast<quint8>(motor.preset.value()), false); }
    void onSelfCheckOn() { runManager_.sqaf().sendSelfCheck(true); }
    void onSelfCheckOff() { runManager_.sqaf().sendSelfCheck(false); }
    void onAngleRealtime() { runManager_.sqaf().sendAngleRealtime(true); }
    void onAngleQuery() { runManager_.sqaf().sendAngleRealtime(false); }
    void onQueryH() { runManager_.sqaf().sendQueryLongitude(); }
    void onQueryV() { runManager_.sqaf().sendQueryLatitude(); }

    // 云台测试：角度模式（btnTestStart）/ 方向模式（九宫格 8 向点动）/ 停止（btnTestStop + 中心■）
    //   btnTestStop 始终可用——停止对空闲协程是 no-op，UI 不做"启动后才可停"的门控。
    void onAngleTestStart() { startAngleTest({test.hAngle.value(), test.vAngle.value()}); }
    void onTestStop() { stopTest(); }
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
    // 八个方向槽共用：符号 × 滑块速度 → 带符号速度向量。
    void startDirec(const int signH, const int signV)
    {
        startDirecTest({static_cast<double>(signH * test.hSpeed.value()),
                        static_cast<double>(signV * test.vSpeed.value())});
    }

    // ── 自持云台测试（start/stop/协程体三件套；角度/方向共享一槽——同一时刻只能一种）──
    bool startAngleTest(Actuation target)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("云台 角度测试正在进行中");
            return false;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略（二十八裁）。
        testCoro_.reset(new DeviceCoro(runAngleTestCoro(std::move(target))));
        return true;
    }

    bool startDirecTest(Actuation velocity)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("云台 方向测试正在进行中");
            return false;
        }
        testCoro_.reset(new DeviceCoro(runDirecTestCoro(std::move(velocity))));
        return true;
    }

    void stopTest()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op，二十八裁）
        showMsg_("云台 测试已停止");
    }

    // 角度测试协程（仅占 GMB 锁；规格经 sqaf() 官邸工厂来，本 Dock 不名收集器类）
    DeviceCoro runAngleTestCoro(Actuation target)
    {
        if (!co_await TryLock{runManager_.ptz()}) // 锁段 = 剩余整条协程，final_suspend 早放 + ~promise 幕僚兜底（三十/三十一裁）
        {
            showMsg_("云台 已被占用或 设备 未连接");
            co_return false;
        }

        showMsg_(QString("云台 前往角度 (%1°, %2°)...")
                     .arg(target[0], 0, 'f', 2)
                     .arg(target[1], 0, 'f', 2));
        auto result = co_await RunAwaiter<SerialDevice>(
            runManager_.ptz(), SerialMoveMeta{.value = std::move(target)});
        if (result.isEmpty()) // 空帧 = 取消 / 设备断开 / 命令没发出去（看门狗改重发后，超时不再产出空）
        {
            showMsg_("云台 任务失败 / 设备断开 / 测试取消");
            co_return false;
        }
        showMsg_("云台 角度测试到位");
        co_return true;
    }

    // 方向运动靠"硬限位"自然终止；中途松开按键 → onTestStop → testCoro_.reset() → cancel_ 闪 null。
    DeviceCoro runDirecTestCoro(Actuation velocity)
    {
        if (!co_await TryLock{runManager_.ptz()}) // 锁段 = 剩余整条协程，final_suspend 早放 + ~promise 幕僚兜底（三十/三十一裁）
        {
            showMsg_("云台 已被占用或 设备 未连接");
            co_return false;
        }

        showMsg_(QString("云台 方向运动：方位速度 %1\t俯仰速度 %2")
                     .arg(velocity[0], 0, 'f', 0)
                     .arg(velocity[1], 0, 'f', 0));
        auto result = co_await RunAwaiter<SerialDevice>(
            runManager_.ptz(),
            SerialMoveMeta{.value = std::move(velocity), .mode = SerialMoveMeta::Mode::Direc});
        // **长转已不再被看门狗掐断**（看门狗改作"到点重发同一条命令"后，转到限位之前永远
        // 不会超时收场）——本协程只在"到限位速度归零 [官邸 onRX 判到位]"或"松开按键
        // [onTestStop → cancel]"两处终止，正是本测试想要的语义。
        // **代价（首次接机重点看）**：设备若始终不回话，本协程就一直挂着、云台按重发节拍
        // 反复收到同一条移动命令——真机若发现重发扰动了运动，官邸 expectedDurationMs 按
        // mode 放宽即可（Direc 给一个远大于限位行程的节拍）。
        if (!result)
        {
            showMsg_("云台 任务失败 / 设备断开 / 测试取消");
            co_return false;
        }
        showMsg_("云台 到限位停止");
        co_return true;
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

    QPointer<QTabWidget> tabs_; // 页容器（child，setWidget 归本 Dock 拥有）
    // （modelIdx_ 已随型号页显隐处决——页常驻可见，无需再留 index。）

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经 rs 交付口
    // 收空帧 [三十八裁]），此时本 Dock 其余成员都还活着，收尾路径不踩尸体。
    std::unique_ptr<DeviceCoro> testCoro_;
};
