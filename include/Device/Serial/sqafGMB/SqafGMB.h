#pragma once
#include <array>
#include <functional>
#include <memory>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QObject>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QtGlobal>
#include "Algorithm/SO3.h" // Actuation（角度目标 / 带符号速度向量，按轴对位的作动量）
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Device/DeviceCoro.h" // DeviceCoro / TaskAwaiter（自持测试协程）；Locker 随 DeviceBase.h 来
#include "Device/Serial/sqafGMB/SerialProtocol.h" // 同夹词典（预置位/自检/查询取 4B 词——意图经 pacSend 由会话上信封）
#include "Device/Serial/sqafGMB/SerialTask.h" // 同夹任务（角度/方向测试的 SerialAngleTask / SerialDirecTask）
#include "RUNManager/RUNManager.h" // 设备引用出借口 ptz()（设备实体归编排层拥有）

// 九宫格大字方向键工厂（云台测试用；原住 GMBDock，随测试页迁此）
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
// SqafGMB — sqaf 云台的型号 UI 模块（连接后装配：云台参数页 + 云台测试页 + 自持测试协程）
//
// 对仗 HfnlDAQ（Pcap 侧型号模块）：AppWindow 在 SerialDevice **首次连接**时惰性创建本类
// （此前 GMBDock 只有串口配置页），构造期把两页挂进 GMBDock 的 TabWidget；此后随连接态
// setPanelsVisible 显隐。云台无图窗/处理器要装配——本模块只有页 + 协程，故不碰中央图表 Tab。
//
// 页里的一切都是型号知识：参数页按钮全是 SerialProtocol（Pelco-D）词汇的意图方（预置位/
// 自检/查询/实时回传），测试页驱动同夹的 SerialAngleTask / SerialDirecTask。测试协程
// **自持**（testCoro_ 槽 + Locker(ptz)，角度/方向共享一槽）——设备自测试是型号内政，不经
// RUNManager（那里只留采集编排）；与采集 RUN / RUNDock 标定指向的互斥由设备锁天然保证。
//
// 所有权：本类值持有 params/test 的参数对象；页（heap QWidget）经 addTab 归宿主 GMBDock
// 拥有。AppWindow 把本类声明为最末成员（unique_ptr），先于宿主析构——参数对象析构时自动
// 从页里摘除控件，无双删。testCoro_ 声明最末：析构先把在跑的测试 cancel 到 co_return。
// ============================================================
class SqafGMB final : public QObject
{
    Q_OBJECT

public:
    SqafGMB(const std::function<void(const QString &)> &showMsg, RUNManager &runManager,
            QTabWidget &dockTabs)
        : motor(showMsg), test(showMsg), // motor/test 声明在 public 段（先于私有数据），初始化列表按声明序
          runManager_(runManager), dockTabs_(&dockTabs), showMsg_(showMsg)
    {
        dockIdx_ = {dockTabs.addTab(buildParamsTab(), "云台参数"),
                    dockTabs.addTab(buildTestTab(), "云台测试")};

        // PMF：receiver=this → 连接寿命挂在 this 上，析构自动断连。
        connect(motor.btnSetPreset, &QPushButton::clicked, this, &SqafGMB::onSetPreset);
        connect(motor.btnRecallPreset, &QPushButton::clicked, this, &SqafGMB::onRecallPreset);
        connect(motor.btnSelfCheckOn, &QPushButton::clicked, this, &SqafGMB::onSelfCheckOn);
        connect(motor.btnSelfCheckOff, &QPushButton::clicked, this, &SqafGMB::onSelfCheckOff);
        connect(motor.btnAngleRealtime, &QPushButton::clicked, this, &SqafGMB::onAngleRealtime);
        connect(motor.btnAngleQuery, &QPushButton::clicked, this, &SqafGMB::onAngleQuery);
        connect(motor.btnQueryH, &QPushButton::clicked, this, &SqafGMB::onQueryH);
        connect(motor.btnQueryV, &QPushButton::clicked, this, &SqafGMB::onQueryV);

        // ── 云台测试：角度（btnTestStart）/ 方向（九宫格 8 向）/ 停止（btnTestStop + 中心■）──
        connect(test.btnTestStart, &QPushButton::clicked, this, &SqafGMB::onAngleTestStart);
        connect(test.btnTestStop, &QPushButton::clicked, this, &SqafGMB::onTestStop);
        connect(test.btnStop, &QToolButton::clicked, this, &SqafGMB::onTestStop); // 九宫格中心键：点击即停
        // 八个方向键 = 点动（jog）：按下发对应方向指令，松开即停（方向测试"松开→cancel"对仗）。
        connect(test.btnLeftUp, &QToolButton::pressed, this, &SqafGMB::onDirLeftUp);
        connect(test.btnUp, &QToolButton::pressed, this, &SqafGMB::onDirUp);
        connect(test.btnRightUp, &QToolButton::pressed, this, &SqafGMB::onDirRightUp);
        connect(test.btnLeft, &QToolButton::pressed, this, &SqafGMB::onDirLeft);
        connect(test.btnRight, &QToolButton::pressed, this, &SqafGMB::onDirRight);
        connect(test.btnLeftDown, &QToolButton::pressed, this, &SqafGMB::onDirLeftDown);
        connect(test.btnDown, &QToolButton::pressed, this, &SqafGMB::onDirDown);
        connect(test.btnRightDown, &QToolButton::pressed, this, &SqafGMB::onDirRightDown);
        for (auto *b : {test.btnLeftUp.data(), test.btnUp.data(), test.btnRightUp.data(),
                        test.btnLeft.data(), test.btnRight.data(),
                        test.btnLeftDown.data(), test.btnDown.data(), test.btnRightDown.data()})
            connect(b, &QToolButton::released, this, &SqafGMB::onTestStop);
    }

    // [主] 连接态 → 页的显隐（宿主 Tab 不删页，index 恒定；QPointer 防宿主先亡的窗口期）。
    void setPanelsVisible(const bool on) const
    {
        if (dockTabs_)
            for (const int i : dockIdx_)
                dockTabs_->setTabVisible(i, on);
    }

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
    // 电机指令：词典取词（SerialProtocol::build*）→ pacSend 上信封（意图在 UI，词在规范类）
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
        if (!testCoro_.isReady())
        {
            showMsg_("云台 角度测试正在进行中");
            return false;
        }
        testCoro_ = runAngleTestCoro(std::move(target));
        return true;
    }

    bool startDirecTest(Actuation velocity)
    {
        if (!testCoro_.isReady())
        {
            showMsg_("云台 方向测试正在进行中");
            return false;
        }
        testCoro_ = runDirecTestCoro(std::move(velocity));
        return true;
    }

    void stopTest()
    {
        testCoro_.cancel();
        showMsg_("云台 测试已停止");
    }

    // 角度测试协程（仅占 GMB 锁）
    DeviceCoro runAngleTestCoro(Actuation target)
    {
        Locker locker(runManager_.ptz());
        if (!locker)
        {
            showMsg_("云台 已被占用或 设备 未连接");
            co_return false;
        }

        showMsg_(QString("云台 前往角度 (%1°, %2°)...")
                     .arg(target[0], 0, 'f', 2)
                     .arg(target[1], 0, 'f', 2));
        auto result = co_await TaskAwaiter<SerialDevice>(
            runManager_.ptz(), locker.lock(), std::make_shared<SerialAngleTask>(std::move(target)));
        if (!result)
        {
            showMsg_("云台 任务失败 / 测试取消");
            co_return false;
        }
        showMsg_("云台 角度测试到位");
        co_return true;
    }

    // 方向运动靠"硬限位"自然终止；中途松开按键 → onTestStop → testCoro_.cancel → null。
    DeviceCoro runDirecTestCoro(Actuation velocity)
    {
        Locker locker(runManager_.ptz());
        if (!locker)
        {
            showMsg_("云台 已被占用或 设备 未连接");
            co_return false;
        }

        showMsg_(QString("云台 方向运动：方位速度 %1\t俯仰速度 %2")
                     .arg(velocity[0], 0, 'f', 0)
                     .arg(velocity[1], 0, 'f', 0));
        auto result = co_await TaskAwaiter<SerialDevice>(
            runManager_.ptz(), locker.lock(), std::make_shared<SerialDirecTask>(std::move(velocity)));
        if (!result)
        {
            showMsg_("云台 任务失败 / 测试取消");
            co_return false;
        }
        showMsg_("云台 到限位停止");
        co_return true;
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

    RUNManager &runManager_;
    QPointer<QTabWidget> dockTabs_; // 宿主：GMBDock 的页容器（本类只挂/显隐，不拥有）
    const std::function<void(const QString &)> showMsg_; // 状态栏消息口（测试协程/守卫用）

    std::array<int, 2> dockIdx_{}; // 参数/测试页在宿主里的 index

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经设备
    // finishRun 闪 null），此时本模块其余成员都还活着，收尾路径不踩尸体。
    DeviceCoro testCoro_;
};
