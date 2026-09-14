#pragma once
#include <cmath>
#include <functional>
#include <memory>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QtGlobal>
#include "AppConfig.h"                    // 串口连接默认值
#include "Algorithm/SO3.h"                // PanTiltModel（角度目标即一台摆好的云台位形）
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持云台测试协程）
#include "Device/sqafGMB/SqafConfig.h"    // 型号夹宪法（旋钮范围直读）
#include "Device/sqafGMB/SqafDevice.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Workbench/DevicePage.h"

// ============================================================
// SqafPage — Sqaf 云台的设备页（2026-09-14，由旧 GMBDock 搬来）
//
// 图表：族层的角度时间窗（官邸出借）。右栏四张卡：串口、实时角度、云台指令、云台测试。
// 实时角度走角度图那条通路（每 0.5 s 一点，主线程），不另开信道。
// 消息（含参数控件的校验提示）一律记进本台设备的日志。
// 测试协程自持；与编排的互斥由设备锁天然保证，UI 不做门控。
// ============================================================
class SqafPage final : public DevicePage
{
    Q_OBJECT

public:
    explicit SqafPage(SqafDevice &dev, QWidget *parent = nullptr)
        : DevicePage(dev, parent), dev_(dev), serial(showMsg_), motor(showMsg_), test(showMsg_)
    {
        addChart(dev_.angleChart(), QStringLiteral("角度时间窗"));
        addRailCard(QStringLiteral("串口"), buildSerialCard());
        addRailCard(QStringLiteral("实时角度"), buildAngleCard());
        addRailCard(QStringLiteral("云台指令"), buildMotorCard());
        addRailCard(QStringLiteral("云台测试"), buildTestCard());

        // PMF：receiver = this → 本页析构自动断连。
        connect(serial.btnConnect, &QPushButton::clicked, this, &SqafPage::onSerialConnect);
        connect(serial.btnDisconnect, &QPushButton::clicked, this, &SqafPage::onSerialDisconnect);

        connect(motor.btnSetPreset, &QPushButton::clicked, this, &SqafPage::onSetPreset);
        connect(motor.btnRecallPreset, &QPushButton::clicked, this, &SqafPage::onRecallPreset);
        connect(motor.btnSelfCheckOn, &QPushButton::clicked, this, &SqafPage::onSelfCheckOn);
        connect(motor.btnSelfCheckOff, &QPushButton::clicked, this, &SqafPage::onSelfCheckOff);
        connect(motor.btnAngleRealtime, &QPushButton::clicked, this, &SqafPage::onAngleRealtime);
        connect(motor.btnAngleQuery, &QPushButton::clicked, this, &SqafPage::onAngleQuery);
        connect(motor.btnQueryH, &QPushButton::clicked, this, &SqafPage::onQueryH);
        connect(motor.btnQueryV, &QPushButton::clicked, this, &SqafPage::onQueryV);

        // 云台测试：角度（btnTestStart）/ 方向（九宫格 8 向点动：按下发、松开停）/ 停止（btnTestStop + 中心 ■）
        connect(test.btnTestStart, &QPushButton::clicked, this, &SqafPage::onAngleTestStart);
        connect(test.btnTestStop, &QPushButton::clicked, this, &SqafPage::onTestStop);
        connect(test.btnStop, &QToolButton::clicked, this, &SqafPage::onTestStop);
        connect(test.btnLeftUp, &QToolButton::pressed, this, &SqafPage::onDirLeftUp);
        connect(test.btnUp, &QToolButton::pressed, this, &SqafPage::onDirUp);
        connect(test.btnRightUp, &QToolButton::pressed, this, &SqafPage::onDirRightUp);
        connect(test.btnLeft, &QToolButton::pressed, this, &SqafPage::onDirLeft);
        connect(test.btnRight, &QToolButton::pressed, this, &SqafPage::onDirRight);
        connect(test.btnLeftDown, &QToolButton::pressed, this, &SqafPage::onDirLeftDown);
        connect(test.btnDown, &QToolButton::pressed, this, &SqafPage::onDirDown);
        connect(test.btnRightDown, &QToolButton::pressed, this, &SqafPage::onDirRightDown);
        for (auto *b : {test.btnLeftUp.data(), test.btnUp.data(), test.btnRightUp.data(), test.btnLeft.data(),
                        test.btnRight.data(), test.btnLeftDown.data(), test.btnDown.data(), test.btnRightDown.data()})
            connect(b, &QToolButton::released, this, &SqafPage::onTestStop);

        connect(&dev_.angleChart(), &GMBAngleChart::appended, this, &SqafPage::showAngles);
    }

private:
    // 九宫格大字方向键。
    [[nodiscard]] static QToolButton *makeGridBtn(const QString &text)
    {
        auto *btn = new QToolButton();
        btn->setText(text);
        btn->setAutoRaise(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        auto f = btn->font();
        f.setPointSize(20);
        f.setBold(true);
        btn->setFont(f);
        btn->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
        btn->setMinimumSize(48, 48);
        return btn;
    }

    // dev_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    SqafDevice &dev_;
    const std::function<void(const QString &)> showMsg_ = [&l = dev_.log()](const QString &m) { l.post(m); };

    struct Serial
    {
        explicit Serial(const std::function<void(const QString &)> &m)
            : serialPort("串口", {}, m), baudRate("波特率", {}, m, AppConfig::GMBSerial::baudRate),
              dataBits("数据位", {}, m, AppConfig::GMBSerial::dataBits),
              stopBits("停止位", {}, m, AppConfig::GMBSerial::stopBits),
              parity("校验位", {}, m, AppConfig::GMBSerial::parity) {}
        SerialPortListForComboBox serialPort;
        BaudRateListForComboBox baudRate;
        DataBitsListForComboBox dataBits;
        StopBitsListForComboBox stopBits;
        ParityListForComboBox parity;
        QPointer<QPushButton> btnConnect = new QPushButton("连接");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开");
    } serial;

    struct Motor
    {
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

    struct Test
    {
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
        QPointer<QPushButton> btnTestStart = new QPushButton("前往角度");
        QPointer<QPushButton> btnTestStop = new QPushButton("立即停止");
    } test;

    // 实时角度读数（布局接管所有权）
    QLabel *pan_ = nullptr;
    QLabel *tilt_ = nullptr;
    QLabel *azimuth_ = nullptr;
    QLabel *elevation_ = nullptr;

private slots:
    void onSerialConnect()
    {
        dev_.open(SerialParams{serial.serialPort.value(), serial.baudRate.value(), serial.dataBits.value(),
                               serial.stopBits.value(), serial.parity.value()});
    }
    void onSerialDisconnect() { dev_.close(); }

    // 电机指令：意图经官邸词汇直发口（魔法码归官邸；未连接时发送链自己记日志）。
    void onSetPreset() { dev_.sendPresetting(static_cast<quint8>(motor.preset.value()), true); }
    void onRecallPreset() { dev_.sendPresetting(static_cast<quint8>(motor.preset.value()), false); }
    void onSelfCheckOn() { dev_.sendSelfCheck(true); }
    void onSelfCheckOff() { dev_.sendSelfCheck(false); }
    void onAngleRealtime() { dev_.sendAngleRealtime(true); }
    void onAngleQuery() { dev_.sendAngleRealtime(false); }
    void onQueryH() { dev_.sendQueryLongitude(); }
    void onQueryV() { dev_.sendQueryLatitude(); }

    // 校验器已把两个输入框钉在本云台的作动范围内，故 `at` 恒有值。
    void onAngleTestStart() { startAngleTest(*PanTiltModel::at(test.hAngle.value(), test.vAngle.value())); }
    void onTestStop() { stopTest(); }
    void onDirLeftUp() { startDirecTest(SqafVocab::LeftUp, speedH(), speedV()); }
    void onDirUp() { startDirecTest(SqafVocab::Up, 0, speedV()); }
    void onDirRightUp() { startDirecTest(SqafVocab::RightUp, speedH(), speedV()); }
    void onDirLeft() { startDirecTest(SqafVocab::Left, speedH(), 0); }
    void onDirRight() { startDirecTest(SqafVocab::Right, speedH(), 0); }
    void onDirLeftDown() { startDirecTest(SqafVocab::LeftDown, speedH(), speedV()); }
    void onDirDown() { startDirecTest(SqafVocab::Down, 0, speedV()); }
    void onDirRightDown() { startDirecTest(SqafVocab::RightDown, speedH(), speedV()); }

    // 角度图每写入一点就刷一次读数（NaN = 世界角够不着）。
    void showAngles(double, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        const auto fmt = [](const double v) {
            return std::isnan(v) ? QStringLiteral("—") : QString::number(v, 'f', 2) + QStringLiteral("°");
        };
        pan_->setText(fmt(pan));
        tilt_->setText(fmt(tilt));
        azimuth_->setText(fmt(azimuth));
        elevation_->setText(fmt(elevation));
    }

private:
    // 两轴滑块取值（量程 1..63 = Pelco-D 速度字节上限 0x3F，转 quint8 无截断）。
    [[nodiscard]] quint8 speedH() const { return static_cast<quint8>(test.hSpeed.value()); }
    [[nodiscard]] quint8 speedV() const { return static_cast<quint8>(test.vSpeed.value()); }

    // ── 自持云台测试（角度 / 方向共享一槽——同一时刻只能一种）──
    bool startAngleTest(PanTiltModel target)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("测试正在进行中");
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
            showMsg_("测试正在进行中");
            return false;
        }
        testCoro_.reset(new DeviceCoro(runDirecTestCoro(dir, hSpeed, vSpeed)));
        return true;
    }

    void stopTest()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("测试已停止");
    }

    DeviceCoro runAngleTestCoro(PanTiltModel target)
    {
        if ((co_await TryLock{dev_}).expired())
        {
            showMsg_("设备已被占用或未连接");
            co_return false;
        }
        showMsg_(QString("前往角度 (%1°, %2°)…").arg(target.pan(), 0, 'f', 2).arg(target.tilt(), 0, 'f', 2));
        // 超时不出协程：看门狗在 Device 内换斗重发角度命令，故无重试环。
        if ((co_await RunAwaiter{dev_, dev_.makeCollector(SqafMoveMeta{.target = target})}).empty())
        {
            showMsg_("测试失败 / 设备断开 / 已取消");
            co_return false;
        }
        showMsg_("角度测试到位");
        co_return true;
    }

    // 方向运动靠硬限位自然终止；中途松开按键 → onTestStop → 取消。
    DeviceCoro runDirecTestCoro(SqafVocab::Direction dir, quint8 hSpeed, quint8 vSpeed)
    {
        if ((co_await TryLock{dev_}).expired())
        {
            showMsg_("设备已被占用或未连接");
            co_return false;
        }
        showMsg_(QString("方向运动：水平速度 %1，垂直速度 %2").arg(hSpeed).arg(vSpeed));
        if ((co_await RunAwaiter{dev_, dev_.makeCollector(SqafMoveMeta{
                                            .mode = SqafMoveMeta::Mode::Direc, .dir = dir,
                                            .hSpeed = hSpeed, .vSpeed = vSpeed})})
                .empty())
        {
            showMsg_("测试失败 / 设备断开 / 已取消");
            co_return false;
        }
        showMsg_("到限位停止");
        co_return true;
    }

    QWidget *buildSerialCard()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->setContentsMargins(0, 0, 0, 0);
        form->addRow(serial.serialPort.label(), serial.serialPort.combo());
        form->addRow(serial.baudRate.label(), serial.baudRate.combo());
        form->addRow(serial.dataBits.label(), serial.dataBits.combo());
        form->addRow(serial.stopBits.label(), serial.stopBits.combo());
        form->addRow(serial.parity.label(), serial.parity.combo());
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(serial.btnConnect);
        buttons->addWidget(serial.btnDisconnect);
        form->addRow(buttons);
        return item;
    }

    QWidget *buildAngleCard()
    {
        auto *item = new QWidget;
        auto *grid = new QGridLayout(item);
        grid->setContentsMargins(0, 0, 0, 0);
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        mono.setPointSizeF(mono.pointSizeF() * 1.3);
        const auto value = [&mono] {
            auto *l = new QLabel(QStringLiteral("—"));
            l->setFont(mono);
            return l;
        };
        pan_ = value();
        tilt_ = value();
        azimuth_ = value();
        elevation_ = value();
        grid->addWidget(new QLabel(QStringLiteral("云台水平")), 0, 0);
        grid->addWidget(new QLabel(QStringLiteral("云台俯仰")), 0, 1);
        grid->addWidget(pan_, 1, 0);
        grid->addWidget(tilt_, 1, 1);
        grid->addWidget(new QLabel(QStringLiteral("世界方位")), 2, 0);
        grid->addWidget(new QLabel(QStringLiteral("世界高度")), 2, 1);
        grid->addWidget(azimuth_, 3, 0);
        grid->addWidget(elevation_, 3, 1);
        return item;
    }

    QWidget *buildMotorCard()
    {
        auto *item = new QWidget;
        auto *v = new QVBoxLayout(item);
        v->setContentsMargins(0, 0, 0, 0);
        auto *form = new QFormLayout;
        form->addRow(motor.preset.label(), motor.preset.edit());
        v->addLayout(form);
        auto *grid = new QGridLayout;
        grid->addWidget(motor.btnSetPreset, 0, 0);
        grid->addWidget(motor.btnRecallPreset, 0, 1);
        grid->addWidget(motor.btnSelfCheckOn, 1, 0);
        grid->addWidget(motor.btnSelfCheckOff, 1, 1);
        grid->addWidget(motor.btnAngleRealtime, 2, 0);
        grid->addWidget(motor.btnAngleQuery, 2, 1);
        grid->addWidget(motor.btnQueryH, 3, 0);
        grid->addWidget(motor.btnQueryV, 3, 1);
        v->addLayout(grid);
        return item;
    }

    QWidget *buildTestCard()
    {
        auto *item = new QWidget;
        auto *v = new QVBoxLayout(item);
        v->setContentsMargins(0, 0, 0, 0);

        auto *grid = new QGridLayout;
        grid->setSpacing(4);
        grid->addWidget(test.btnLeftUp, 0, 0);
        grid->addWidget(test.btnUp, 0, 1);
        grid->addWidget(test.btnRightUp, 0, 2);
        grid->addWidget(test.btnLeft, 1, 0);
        grid->addWidget(test.btnStop, 1, 1);
        grid->addWidget(test.btnRight, 1, 2);
        grid->addWidget(test.btnLeftDown, 2, 0);
        grid->addWidget(test.btnDown, 2, 1);
        grid->addWidget(test.btnRightDown, 2, 2);
        v->addLayout(grid);

        auto *form = new QFormLayout;
        form->addRow(test.hSpeed.label(), test.hSpeed.slider());
        form->addRow(test.vSpeed.label(), test.vSpeed.slider());
        form->addRow(test.hAngle.label(), test.hAngle.edit());
        form->addRow(test.vAngle.label(), test.vAngle.edit());
        v->addLayout(form);

        auto *buttons = new QHBoxLayout;
        buttons->addWidget(test.btnTestStart);
        buttons->addWidget(test.btnTestStop);
        v->addLayout(buttons);
        return item;
    }

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return，此时本页其余成员
    // 与设备都还活着（本页先于设备析构，见 WorkbenchWindow 的成员序）。
    std::unique_ptr<DeviceCoro> testCoro_;
};
