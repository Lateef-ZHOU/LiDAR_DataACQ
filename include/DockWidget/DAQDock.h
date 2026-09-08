#pragma once
#include <array>
#include <functional>
#include <memory>
#include <QDateTime>
#include <QDockWidget>
#include <QFormLayout>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QTabWidget>
#include <QtGlobal>
#include <QWidget>
#include "AppConfig.h" // 应用宪法（网络连接默认值直读——同域直读，不走结构体摆渡）
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持采集测试协程）
#include "Device/hfnlDAQ/HfnlRunSide.h" // 型号夹宪法（型号页旋钮范围直读）
#include "Device/Acq/AcqSaver.h" // sessionDir（落盘目录由编排侧算好交 consume）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：官邸出借口 daq()（锁/连断/参数直发/造规格全经它）
#include "Widgets/AppStatusBar.h"

// ============================================================
// DAQDock — 数采（DAQ）面板（QDockWidget 子类，纯头实现，自包含）。
// 参数直读两部宪法：网络连接默认值读 AppConfig::DAQNetwork（IPv4/MAC 就地 parse 成原生
// 值）、型号页旋钮范围读 HfnlConfig；通用 Params 控件层经构造实参收数值。
// 三页：网络配置（机制层：连/断与卡型号无关）+ 采集参数 / 采集测试（型号页，常驻可见）。
// 本 Dock 对连接态零接线——连接成败的反馈只剩状态栏消息（多设备 UI 重做之前的正确形态：
// 不猜、不装饰、不门控）。
// 采集测试协程自持（对仗 RUNDock 的标定指向协程）：锁/等待走族基 daq()，投帧由官邸 onRX
// 判齐当场就地打通，本 Dock 对处理器零认知；与采集 RUN 的互斥由设备锁天然保证。
// ============================================================
class DAQDock : public QDockWidget {
    Q_OBJECT

private:
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit DAQDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
        : QDockWidget("数采配置面板", parent), status_(status), runManager_(runManager),
          network(showMsg_), params(showMsg_), test(showMsg_)
    {
        tabs_ = new QTabWidget(this);
        tabs_->setUsesScrollButtons(false);
        tabs_->setElideMode(Qt::ElideNone);
        tabs_->addTab(buildNetworkTab(), "网络配置");
        tabs_->addTab(buildParamsTab(), "采集参数"); // 型号页常驻可见：输入值常驻，断线重连都在
        tabs_->addTab(buildTestTab(), "采集测试");
        setWidget(tabs_);

        // PMF：receiver=this(QObject) → 连接寿命挂在 this 上，~DAQDock 自动断连。
        connect(network.btnConnect, &QPushButton::clicked, this, &DAQDock::onConnect);
        connect(network.btnDisconnect, &QPushButton::clicked, this, &DAQDock::onDisconnect);
        connect(params.btnSend, &QPushButton::clicked, this, &DAQDock::onSendParams);
        connect(test.btnStart, &QPushButton::clicked, this, &DAQDock::onTestStart);
        connect(test.btnStop, &QPushButton::clicked, this, &DAQDock::onTestStop);
    }

    // ── 网络（连接默认值直读应用宪法 AppConfig::DAQNetwork）────
    struct Network {
        // IPv4/MAC：AppConfig 存可读书写形式（点分/冒号），就地用 Param 静态 parse 转成
        // 原生值（quint32 / QByteArray）——书写与类型两全，parse 点随消费点走。
        explicit Network(const std::function<void(const QString &)> &m)
            : networkInterface("网卡", {}, m),
              hostIPv4("本机 IPv4", m, IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4)),
              hostPort("本机端口", AppConfig::DAQNetwork::hostPort,
                       AppConfig::DAQNetwork::hostPortMin, AppConfig::DAQNetwork::hostPortMax, m),
              deviceMAC("设备 MAC", m, MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC)),
              deviceIPv4("设备 IPv4", m, IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4)),
              devicePort("设备端口", AppConfig::DAQNetwork::devicePort,
                         AppConfig::DAQNetwork::devicePortMin, AppConfig::DAQNetwork::devicePortMax, m) {}
        NetworkInterfaceListForComboBox networkInterface;
        IPv4ParamForLineEdit hostIPv4;
        IntParamForLineEdit hostPort;
        MACParamForLineEdit deviceMAC;
        IPv4ParamForLineEdit deviceIPv4;
        IntParamForLineEdit devicePort;
        QPointer<QPushButton> btnConnect = new QPushButton("连接设备");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开连接");
    } network;

    // ── 采集参数（默认值/范围直读常量店 HfnlConfig）──
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", HfnlConfig::gainDefault, HfnlConfig::gainMin, HfnlConfig::gainMax, m),
              maxValue("最大值", HfnlConfig::maxValueDefault, HfnlConfig::maxValueMin, HfnlConfig::maxValueMax, m),
              duration("累积时长（s）", HfnlConfig::durationDefault, HfnlConfig::durationMin, HfnlConfig::durationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params;

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", HfnlConfig::durationDefault, HfnlConfig::durationMin, HfnlConfig::durationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test;

private slots:
    // 按钮 → 经 Device 连断代理 open/close；连接参数 UI 一层聚合，直投不留快照。
    void onConnect()
    {
        const NetworkInterfaceInfo iface = network.networkInterface.value();
        runManager_.daq().open(PcapParams{iface, // host 一体（pcapDeviceName + macAddress，网卡框直接给出）
                                          network.hostIPv4.value(),
                                          network.deviceIPv4.value(),
                                          network.deviceMAC.value(),
                                          static_cast<quint16>(network.hostPort.value()),
                                          static_cast<quint16>(network.devicePort.value())});
    }

    void onDisconnect() { runManager_.daq().close(); }

    // 参数下发：意图与数值在 UI，词汇与发送收口官邸（HfnlDevice::sendParams）——参数词汇是
    // 型号资产，经官邸出借口 daq() 到达。返 bool 就地反馈。
    void onSendParams()
    {
        const bool sent = runManager_.daq().sendParams(static_cast<quint16>(params.gain.value()),
                                                        static_cast<quint16>(params.maxValue.value()),
                                                        static_cast<quint16>(params.duration.value()));
        showMsg_(sent ? "采集卡 参数已下发" : "采集卡 参数下发失败");
    }

    // 采集测试：开始/停止 → 自持测试协程（仅占 DAQ 锁；投帧由官邸 onRX 就地打通）
    void onTestStart() { startTest(test.duration.value(), test.save.value()); }
    void onTestStop() { stopTest(); }

private:
    // ── 自持采集测试（start/stop/协程体三件套，对仗 RUNDock 的标定指向）──
    bool startTest(const int durationSec, const bool save)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("采集卡 测试正在进行中");
            return false;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        testCoro_.reset(new DeviceCoro(runTestCoro(durationSec, save)));
        return true;
    }

    void stopTest()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("采集卡 测试已停止");
    }

    // 采集测试协程（仅占 DAQ 锁）：循环采集，帧的处理/保存由 HfnlCollector 判齐当场就地
    // 打通（world/phase 留默认即"不参与风廓线"）。
    DeviceCoro runTestCoro(int durationSec, bool save)
    {
        if (!co_await TryLock{runManager_.daq()}) // 锁段 = 剩余整条协程，放锁 = final_suspend 令牌自杀
        {
            showMsg_("采集卡 已被占用或 设备 未连接");
            co_return false;
        }

        const QDateTime sessionTime = QDateTime::currentDateTime();
        const auto lock = co_await CurrentLock{}; // consume 是直呼，要出示本帧令牌
        while (true)
        {
            showMsg_(QString("开始采集 (%1 秒)%2...")
                         .arg(durationSec)
                         .arg(save ? "（落盘）" : "（不落盘）"));
            // 采集参数在斗里（本卡的积分时长），落盘参数在 consume 上——超时不出协程（看门狗
            // 在 Device 内换斗重发），故本层的 while 纯粹是"循环采集"。
            auto &daq = runManager_.daq();
            daq.setDurationSec(durationSec);
            const auto framed = co_await RunAwaiter{daq, daq.acquire()};
            if (!framed)
            {
                showMsg_("采集卡 任务失败 / 设备断开 / 测试取消");
                co_return false;
            }
            // **测试采集没有云台**：pose 传空 = 朝向未知，该束照常出图落盘，只是进环时记一个
            // 无效朝向；同步位恒假，故它自己触发不了风廓线反演（第一道防火墙）。
            daq.consume(lock, framed[0], nullptr, save,
                        AcqSaver::sessionDir(sessionTime, QStringLiteral("DAQTest")),
                        /*sync=*/false);
        }
    }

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

    QWidget *buildParamsTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(params.gain.label(), params.gain.edit());
        form->addRow(params.maxValue.label(), params.maxValue.edit());
        form->addRow(params.duration.label(), params.duration.edit());
        form->addRow(params.btnSend);
        return item;
    }

    QWidget *buildTestTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(test.duration.label(), test.duration.edit());
        form->addRow(test.save.checkBox());
        form->addRow(test.btnStart);
        form->addRow(test.btnStop);
        return item;
    }

    QPointer<QTabWidget> tabs_; // 页容器（child，setWidget 归本 Dock 拥有）

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经 rs 交付口
    // 收空帧），此时本 Dock 其余成员都还活着，收尾路径不踩尸体。
    std::unique_ptr<DeviceCoro> testCoro_;
};
