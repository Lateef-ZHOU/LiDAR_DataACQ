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
#include "Algorithm/SO3.h" // PanTiltModel（角度目标即一台摆好的云台位形）
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持云台测试协程）
#include "AppConfig.h" // 应用宪法（串口连接默认值直读——同域直读，不走结构体摆渡）
#include "Device/sqafGMB/SqafConfig.h" // 型号夹宪法（型号页旋钮范围直读）
#include "Device/DeviceHub.h" // 装配根：型号级出借口 sqaf()（连断 / 词汇直发 / 造斗全经它）
#include "Widgets/AppStatusBar.h"

// 九宫格大字方向键工厂（云台测试用）。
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
// GMBDock — 云台（GMB）面板（QDockWidget 子类，纯头实现，自包含，对仗 DAQDock）。
// 参数直读两部宪法：串口连接默认值读 AppConfig::GMBSerial、型号页旋钮范围读 SqafConfig；
// 通用 Params 控件层经构造实参收数值。
// 三页：串口配置（机制层，与云台型号无关）+ 云台参数 / 云台测试（型号页，常驻可见）。
// 本 Dock 对连接态零接线——串口配置反馈只剩状态栏消息。
// 云台测试协程自持（对仗 DAQDock 采集测试 / RUNDock 标定指向）：角度/方向共享一槽，
// 锁/等待/电机指令统一经官邸出借口 ptz()（send* 词汇归官邸）；与采集 RUN / 标定指向的互斥由设备锁
// 天然保证。云台暂无绘图——未来若加（如轨迹图），照 DAQ 侧形制挂官邸值持有、AppWindow 挂载。
// ============================================================
class GMBDock : public QDockWidget {
    Q_OBJECT

private:
    // status_ / hub_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    DeviceHub &hub_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit GMBDock(AppStatusBar &status, DeviceHub &hub, QWidget *parent = nullptr)
        : QDockWidget("云台控制面板", parent), status_(status), hub_(hub),
          serial(showMsg_), motor(showMsg_), test(showMsg_)
    {
        tabs_ = new QTabWidget(this);
        tabs_->setUsesScrollButtons(false);
        tabs_->setElideMode(Qt::ElideNone);
        tabs_->addTab(buildSerialTab(), "串口配置");
        tabs_->addTab(buildParamsTab(), "云台参数"); // 型号页常驻可见：输入值常驻，断线重连都在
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
        // 八个方向键 = 点动（jog）：按下发对应方向指令，松开即停。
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

    // ── 电机参数（默认值/范围直读常量店 SqafConfig）──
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
    // 串口连/断：经 Device 连断代理 open/close，连接参数一层聚合直投不留快照。
    void onSerialConnect()
    {
        hub_.sqaf().open(SerialParams{
            serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
            serial.stopBits.value(), serial.parity.value()});
    }
    void onSerialDisconnect() { hub_.sqaf().close(); }

    // 电机指令：意图经官邸词汇直发口（ptz().send*——词与魔法码归官邸，本 Dock 只说意图与
    // 数值；未连接时发送链 [connSend 原语] 已弹状态栏消息）。
    void onSetPreset() { hub_.sqaf().sendPresetting(static_cast<quint8>(motor.preset.value()), true); }
    void onRecallPreset() { hub_.sqaf().sendPresetting(static_cast<quint8>(motor.preset.value()), false); }
    void onSelfCheckOn() { hub_.sqaf().sendSelfCheck(true); }
    void onSelfCheckOff() { hub_.sqaf().sendSelfCheck(false); }
    void onAngleRealtime() { hub_.sqaf().sendAngleRealtime(true); }
    void onAngleQuery() { hub_.sqaf().sendAngleRealtime(false); }
    void onQueryH() { hub_.sqaf().sendQueryLongitude(); }
    void onQueryV() { hub_.sqaf().sendQueryLatitude(); }

    // 云台测试：角度模式（btnTestStart）/ 方向模式（九宫格 8 向点动）/ 停止（btnTestStop + 中心■）
    //   btnTestStop 始终可用——停止对空闲协程是 no-op，UI 不做"启动后才可停"的门控。
    // 校验器已把两个输入框钉在本云台的作动范围内，故 `at` 恒有值。
    void onAngleTestStart()
    {
        startAngleTest(*PanTiltModel::at(test.hAngle.value(), test.vAngle.value()));
    }
    void onTestStop() { stopTest(); }
    // 九宫格 8 向：各槽给出方位/俯仰的符号（±1/0），速度大小由滑块定。
    // 八个方向键：**方向枚举直发**，外加该方向真正用到的那一/两轴速度（用不到的轴给 0——
    // 与改造前"符号 × 滑块速度"下 mag(0)==0 的下发字节完全一致）。逐键写明而不再由符号推导：
    // 每一行自证发的是哪个方向位、哪两个速度字节，没有中间编码。
    void onDirLeftUp() { startDirec(SqafVocab::LeftUp, speedH(), speedV()); }
    void onDirUp() { startDirec(SqafVocab::Up, 0, speedV()); }
    void onDirRightUp() { startDirec(SqafVocab::RightUp, speedH(), speedV()); }
    void onDirLeft() { startDirec(SqafVocab::Left, speedH(), 0); }
    void onDirRight() { startDirec(SqafVocab::Right, speedH(), 0); }
    void onDirLeftDown() { startDirec(SqafVocab::LeftDown, speedH(), speedV()); }
    void onDirDown() { startDirec(SqafVocab::Down, 0, speedV()); }
    void onDirRightDown() { startDirec(SqafVocab::RightDown, speedH(), speedV()); }

private:
    // 两轴滑块取值（量程 SqafConfig::speedMin..speedMax = 1..63，即 Pelco-D 速度字节上限
    // 0x3F，故转 quint8 无截断之虞）。
    [[nodiscard]] quint8 speedH() const { return static_cast<quint8>(test.hSpeed.value()); }
    [[nodiscard]] quint8 speedV() const { return static_cast<quint8>(test.vSpeed.value()); }

    // 八个方向槽共用：原样转交，不做编码。
    void startDirec(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        startDirecTest(dir, hSpeed, vSpeed);
    }

    // ── 自持云台测试（start/stop/协程体三件套；角度/方向共享一槽——同一时刻只能一种）──
    bool startAngleTest(PanTiltModel target)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("云台 角度测试正在进行中");
            return false;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        testCoro_.reset(new DeviceCoro(runAngleTestCoro(std::move(target))));
        return true;
    }

    bool startDirecTest(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("云台 方向测试正在进行中");
            return false;
        }
        testCoro_.reset(new DeviceCoro(runDirecTestCoro(dir, hSpeed, vSpeed)));
        return true;
    }

    void stopTest()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("云台 测试已停止");
    }

    // 角度测试协程（仅占 GMB 锁）。
    DeviceCoro runAngleTestCoro(PanTiltModel target)
    {
        // 锁段 = 剩余整条协程，放锁 = final_suspend 令牌自杀。本协程体内无直呼口，故不留
        // 令牌局部量，就地判空即可（空令牌 = 没锁上）。
        if ((co_await TryLock{hub_.sqaf()}).expired())
        {
            showMsg_("云台 已被占用或 设备 未连接");
            co_return false;
        }

        showMsg_(QString("云台 前往角度 (%1°, %2°)...")
                     .arg(target.pan(), 0, 'f', 2)
                     .arg(target.tilt(), 0, 'f', 2));
        // 超时不出协程：看门狗在 Device 内换斗重发角度命令（重试是设备内政），故无重试环。
        auto &ptz = hub_.sqaf();
        if ((co_await RunAwaiter{ptz, ptz.makeCollector(SqafMoveMeta{.target = target})})
                .empty()) // 空名单 = 没成
        {
            showMsg_("云台 任务失败 / 设备断开 / 测试取消");
            co_return false;
        }
        showMsg_("云台 角度测试到位");
        co_return true;
    }

    // 方向运动靠"硬限位"自然终止；中途松开按键 → onTestStop → testCoro_.reset() 即取消。
    DeviceCoro runDirecTestCoro(SqafVocab::Direction dir, quint8 hSpeed, quint8 vSpeed)
    {
        // 锁段 = 剩余整条协程，放锁 = final_suspend 令牌自杀。本协程体内无直呼口，故不留
        // 令牌局部量，就地判空即可（空令牌 = 没锁上）。
        if ((co_await TryLock{hub_.sqaf()}).expired())
        {
            showMsg_("云台 已被占用或 设备 未连接");
            co_return false;
        }

        showMsg_(QString("云台 方向运动：方位速度 %1\t俯仰速度 %2").arg(hSpeed).arg(vSpeed));
        // 长转不因超时而失败：超时是设备内政（看门狗换斗重发方向命令），不出协程——本协程
        // 的终止只在"到限位速度归零 [判齐]"或"松开按键 [onTestStop → cancel]"两处。
        // 代价（首次接机重点看）：看门狗每重发一次 = 停转 + 重发方向命令，设备若始终不回话
        // 就会看到周期性顿挫——真机上把规格的 timeoutMs 按 mode 放宽即可（Direc 给一个远大
        // 于限位行程的时限，使超时基本不发生）。
        auto &ptz = hub_.sqaf();
        if ((co_await RunAwaiter{ptz, ptz.makeCollector(SqafMoveMeta{
                                           .mode = SqafMoveMeta::Mode::Direc, .dir = dir,
                                           .hSpeed = hSpeed, .vSpeed = vSpeed})})
                .empty()) // 空名单 = 没成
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

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经 rs 交付口
    // 收空帧），此时本 Dock 其余成员都还活着，收尾路径不踩尸体。
    std::unique_ptr<DeviceCoro> testCoro_;
};
