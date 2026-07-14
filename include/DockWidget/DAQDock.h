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
#include "AppConfig.h" // 应用宪法（网络连接默认值直读——2026-07-06 修正案：Dock::Config 契约解散，同域直读）
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Device/DeviceCoro.h" // DeviceCoro / RunAwaiter（自持采集测试协程）；Locker 随 DeviceBase.h 来
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（型号页旋钮范围直读——UI 直读者；官邸 HfnlDevice 经 RUNManager.h 而来）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：设备族基 daq() + 具体型号出借口 hfnl()
#include "Widgets/AppStatusBar.h"

// ============================================================
// DAQDock — 数采（DAQ）面板（QDockWidget 子类，纯头实现，自包含）
//
// 参数直读两部宪法（2026-07-06 修正案：形参结构体只立在通用边界——本 Dock 是本应用的面板，
// 与 AppConfig 同域，原 Config 契约与 AppWindow 的填发摆渡解散）：网络连接默认值读
// AppConfig::DAQNetwork（IPv4/MAC 就地 parse 成原生值）、型号页旋钮范围读 HfnlConfig；
// 真通用的 Params 控件层照旧经构造实参收数值。
//
// 三页：网络配置（机制层：连/断是 Pcap 链路的事，与卡型号无关）+ 采集参数 / 采集测试
// （型号页：原 HfnlDAQ 模块所有，随模块裁撤迁回本 Dock——旋钮范围直读常量店 HfnlConfig、
// 参数下发经官邸直发口 HfnlDevice::sendParams，数值不经 AppConfig）。型号页构造期就挂上但**隐藏**，
// 本 Dock 自听 connectionChanged 随连接态显隐（连接前用户面前只有网络配置页）。
//
// 采集测试协程**自持**（对仗 RUNDock 的标定指向协程）：锁 / 等待与 co_await（meta 拉模式）
// 走族基 daq()——投帧由机制层摘 meta 派发官邸 consumeData 自动打通，本 Dock 对处理器
// 与投帧一并零认知；hfnl() 只剩参数下发（sendParams）。与采集 RUN 的互斥由设备锁
// 天然保证。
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
        // 型号页：构造期挂上、连接前隐藏（index 恒定；数据/输入值常驻，断线重连都在）。
        modelIdx_ = {tabs_->addTab(buildParamsTab(), "采集参数"),
                     tabs_->addTab(buildTestTab(), "采集测试")};
        for (const int i : modelIdx_)
            tabs_->setTabVisible(i, false);
        setWidget(tabs_);

        // PMF：receiver=this(QObject) → 连接寿命挂在 this 上，~DAQDock 自动断连。
        connect(network.btnConnect, &QPushButton::clicked, this, &DAQDock::onConnect);
        connect(network.btnDisconnect, &QPushButton::clicked, this, &DAQDock::onDisconnect);
        connect(params.btnSend, &QPushButton::clicked, this, &DAQDock::onSendParams);
        connect(test.btnStart, &QPushButton::clicked, this, &DAQDock::onTestStart);
        connect(test.btnStop, &QPushButton::clicked, this, &DAQDock::onTestStop);

        // 连接状态自听（真信号住 Session——三层分离；worker 发，AutoConnection 自动
        // queued 回主线程）：型号页显隐 + 协议层随动启停 + 状态栏装饰全在 onConnectionChanged
        // ——"Session 连接与 Handle 激活的同步由顶层 UI 手动实现"的落点即此槽；
        // 中央六图的显隐由 AppWindow 对同一信号各自接线——各管各的 widget。
        connect(&runManager_.daq().handle().session(), &SessionBase::connectionChanged,
                this, &DAQDock::onConnectionChanged);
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

    // ── 采集参数（默认值/范围直读常量店 HfnlConfig——面板不是 Device 创建的子类，不走结构体分发）──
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
    // 按钮 → 会话连接（三层分离：本槽只启 Session——原始参数存 pending，Handle 激活由
    // connectionChanged(true) 驱动 [session().start 异步起线程，紧跟着同步激活必撞
    // isOpen=false]；机器参数由 PcapHandle::buildSessionParams 静态衍生——UI 摆渡）。
    void onConnect()
    {
        pendingParams_ = PcapHandleParams{
            network.networkInterface.value(), network.hostIPv4.value(),
            static_cast<quint16>(network.hostPort.value()), network.deviceMAC.value(),
            network.deviceIPv4.value(), static_cast<quint16>(network.devicePort.value())};
        runManager_.daq().handle().session().start(PcapHandle::buildSessionParams(pendingParams_));
    }

    void onDisconnect()
    {
        runManager_.daq().handle().stop();
        runManager_.daq().handle().session().stop();
    }

    // [主] 连接态一站槽（"上级连接要求下级连接"的 UI 手动同步落点）：
    //   · 协议层随动——连上（含 Session 内政重连成功）即以 pending 参数激活 Handle，
    //     断开（含断线）即停（数据断流的在飞 run 由看门狗超时兜底，此处不碰 Device）；
    //   · 状态栏装饰（原 Handle 装饰槽迁此——装饰数据 = 自持表单参数，"槽自足"契约）；
    //   · 型号页显隐（宿主 Tab 不删页，index 恒定）。
    void onConnectionChanged(const bool connected)
    {
        if (connected)
        {
            runManager_.daq().handle().start(pendingParams_);
            status_.setDAQNetworkStatus(pendingParams_.ifaceInfo.friendlyName,
                                        pendingParams_.hostIPv4.toString(),
                                        QString::number(pendingParams_.hostPort),
                                        pendingParams_.deviceIPv4.toString(),
                                        QString::number(pendingParams_.devicePort));
        }
        else
        {
            runManager_.daq().handle().stop();
            status_.resetDAQNetworkStatus();
        }
        for (const int i : modelIdx_)
            tabs_->setTabVisible(i, connected);
    }

    // 参数下发：意图与数值在 UI，词汇与发送收口官邸（HfnlDevice::sendParams 成帧 + 直发）——
    // 参数词汇同处理器一样是型号资产，族基给不了，经具体型号出借口 hfnl() 到达。返 bool 就地反馈。
    void onSendParams()
    {
        const bool sent = runManager_.hfnl().sendParams(static_cast<quint16>(params.gain.value()),
                                                        static_cast<quint16>(params.maxValue.value()),
                                                        static_cast<quint16>(params.duration.value()));
        showMsg_(sent ? "采集卡 参数已下发" : "采集卡 参数下发失败");
    }

    // 采集测试：开始/停止 → 自持测试协程（仅占 DAQ 锁；投帧由 consumeData 自动派发）
    void onTestStart() { startTest(test.duration.value(), test.save.value()); }
    void onTestStop() { stopTest(); }

private:
    // ── 自持采集测试（start/stop/协程体三件套，对仗 RUNDock 的标定指向）──
    bool startTest(const int durationSec, const bool save)
    {
        if (!testCoro_.isReady())
        {
            showMsg_("采集卡 测试正在进行中");
            return false;
        }
        testCoro_ = runTestCoro(durationSec, save);
        return true;
    }

    void stopTest()
    {
        testCoro_.cancel();
        showMsg_("采集卡 测试已停止");
    }

    // 采集测试协程（仅占 DAQ 锁）：循环采集，帧的处理/保存由机制层摘 meta 派发官邸
    // consumeData 自动打通（world/phase 留默认即"不参与风廓线"）。
    DeviceCoro runTestCoro(int durationSec, bool save)
    {
        Locker locker(runManager_.daq());
        if (!locker)
        {
            showMsg_("采集卡 已被占用或 设备 未连接");
            co_return false;
        }

        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            showMsg_(QString("开始采集 (%1 秒)%2...")
                         .arg(durationSec)
                         .arg(save ? "（落盘）" : "（不落盘）"));
            // meta 是一次采集的唯一事实源：命令/停机命令/看门狗由 RunAwaiter 构造期从官邸
            // 公开 build 口现场衍生（主动知识住协程层——响应器统一），收集器仍由设备唯一
            // 私有虚衍生；完成时机制层摘出 meta 自动派发数据链路钩子 consumeData（官邸转
            // 自家处理管线），本协程对处理器与投帧一并零认知，只判成败。
            auto daqResult = co_await RunAwaiter<PcapDevice>(
                runManager_.daq(), locker.lock(),
                PcapAcqMeta{.durationSec = durationSec, .save = save,
                            .sessionTime = sessionTime, .tag = QStringLiteral("DAQTest")});
            if (!daqResult) // 空 = 取消/断联/看门狗超时（超时即败——重试权归协程体）
            {
                showMsg_("采集卡 任务超时 / 失败 / 测试取消");
                co_return false;
            }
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

    QPointer<QTabWidget> tabs_;    // 页容器（child，setWidget 归本 Dock 拥有）
    std::array<int, 2> modelIdx_{}; // 型号页（采集参数/测试）在容器里的 index（显隐用）
    // [仅主] 连接表单快照（onConnect 存）：connectionChanged(true) 槽以它激活 Handle 与
    // 装饰状态栏——三层手动同步的参数一致性（Session 用的与 Handle 激活的同源，连接期
    // 用户改表单不串味）。
    PcapHandleParams pendingParams_;

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经设备
    // finishRun 闪 null），此时本 Dock 其余成员都还活着，收尾路径不踩尸体。
    DeviceCoro testCoro_;
};
