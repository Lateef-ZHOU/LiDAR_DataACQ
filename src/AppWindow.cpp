#include "AppWindow.h"
#include <QCheckBox>
#include <QPushButton>
#include <QSlider>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolButton>

#include "Params/ListForComboBox.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"
#include "FrameProcessor/LidarToolkit.h"

// ============================================================
// 构造函数
// ============================================================
AppWindow::AppWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("LiDAR 数据采集系统 V7");
    {
        // ── 中央图表 Tab ─────────────────────────────────────────────────────
        const auto chartTab_ = new QTabWidget();
        chartTab_->setUsesScrollButtons(false);
        chartTab_->setElideMode(Qt::ElideNone);
        chartTab_->addTab(store_.plt.hom3D.chart, "HOM 功率谱 3D");
        chartTab_->addTab(store_.plt.cdl3D.chart, "CDL 功率谱 3D");
        chartTab_->addTab(store_.plt.hom2D.chart, "HOM 风速 | CNR");
        chartTab_->addTab(store_.plt.cdl2D.chart, "CDL 风速 | CNR");
        setCentralWidget(chartTab_);
    }
    {
        // ── 左侧 Dock：DAQ（上）────────────────────────────────────────────────────
        const auto daqConfigTab_ = new QTabWidget();
        daqConfigTab_->setUsesScrollButtons(false);
        daqConfigTab_->setElideMode(Qt::ElideNone);
        daqConfigTab_->addTab(buildDAQNetworkTab(), "网络配置");
        daqConfigTab_->addTab(buildDAQParamsTab(), "采集参数");
        daqConfigTab_->addTab(buildDAQTestTab(), "采集测试");
        const auto daqDock_ = new QDockWidget("数采配置面板");
        daqDock_->setWidget(daqConfigTab_);
        addDockWidget(Qt::LeftDockWidgetArea, daqDock_);
        // 信号连接：DAQ 按钮 → 设备（经 runManager_.daq().handle()）
        connectDAQ();

        // ── 左侧 Dock：PTZ（下）────────────────────────────────────────────────────
        const auto ptzControlTab_ = new QTabWidget();
        ptzControlTab_->setUsesScrollButtons(false);
        ptzControlTab_->setElideMode(Qt::ElideNone);
        ptzControlTab_->addTab(buildPTZSerialTab(), "串口配置");
        ptzControlTab_->addTab(buildPTZParamsTab(), "云台参数");
        ptzControlTab_->addTab(buildPTZTestTab(), "云台测试");
        const auto ptzDock_ = new QDockWidget("云台控制面板");
        ptzDock_->setWidget(ptzControlTab_);
        addDockWidget(Qt::LeftDockWidgetArea, ptzDock_);
        // 信号连接：PTZ 按钮 → 设备（经 runManager_.ptz().handle()）
        connectPTZ();

        // ── 初始化UI排列────────────────────────────────────────────────────────────
        splitDockWidget(daqDock_, ptzDock_, Qt::Vertical);
    }
    {
        // ── 右侧 Dock：RUN（上）────────────────────────────────────────────────────
        const auto runTab_ = new QTabWidget();
        runTab_->setUsesScrollButtons(false);
        runTab_->setElideMode(Qt::ElideNone);
        runTab_->addTab(buildRUNFixedAxisTab(), "定轴采集");
        runTab_->addTab(buildRUNFourAxisTab(), "四轴采集");
        runTab_->addTab(buildRUNSiteCalibTab(), "站点标定");
        const auto runDock_ = new QDockWidget("采集运行面板");
        runDock_->setWidget(runTab_);
        addDockWidget(Qt::RightDockWidgetArea, runDock_);
        // 信号连接：RUN 开始/停止 → runManager_（导入/计算是纯 UI，在 RUNModule ctor）
        connectRUN();

        // ── 右侧 Dock：PLT 图表设置（下）——功率谱(3D) + 风速|CNR(2D) 合并一个 TabWidget ─
        const auto pltTab_ = new QTabWidget();
        pltTab_->setUsesScrollButtons(false);
        pltTab_->setElideMode(Qt::ElideNone);
        pltTab_->addTab(buildPLT3DHOMTab(), "HOM 3D");
        pltTab_->addTab(buildPLT3DCDLTab(), "CDL 3D");
        pltTab_->addTab(buildPLT2DHOMTab(), "HOM 2D");
        pltTab_->addTab(buildPLT2DCDLTab(), "CDL 2D");
        const auto pltDock_ = new QDockWidget("图表设置");
        pltDock_->setWidget(pltTab_);
        addDockWidget(Qt::RightDockWidgetArea, pltDock_);

        // ── 初始化UI排列────────────────────────────────────────────────────────────
        splitDockWidget(runDock_, pltDock_, Qt::Vertical);
    }
    {
        // ── 状态栏 ────────────────────────────────────────────────────────────────
        auto *statusContainer = new QWidget();
        const auto statusHBox_ = new QHBoxLayout(statusContainer);
        statusHBox_->setContentsMargins(4, 0, 4, 0);
        statusHBox_->setSpacing(4);
        statusHBox_->addWidget(store_.statusBar.daqNetworkLabel());
        statusHBox_->addWidget(store_.statusBar.ptzSerialLabel());
        statusHBox_->addWidget(store_.statusBar.daqReceiveBar());
        statusHBox_->addWidget(store_.statusBar.ptzReceiveBar());
        statusHBox_->addWidget(store_.statusBar.messageBar(), 1);
        statusContainer->setFixedHeight(statusContainer->sizeHint().height());

        const auto statusDock_ = new QDockWidget("状态栏");
        statusDock_->setWidget(statusContainer);
        statusDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);
        addDockWidget(Qt::BottomDockWidgetArea, statusDock_);
    }

    // ════════════════════════════════════════════════════════════
    // 信号连接（按所属 Tab 分类）
    // ════════════════════════════════════════════════════════════
    // Frame 通路（FrameProcessor → FrameSaver / widgets）全在 RUNManager
    // 拥有的子树里直接函数调用走完，AppWindow 不参与。
}

// ============================================================
// buildDAQNetworkTab
// ============================================================
QWidget *AppWindow::buildDAQNetworkTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    store_.daq.network.networkInterface.label()->setVisible(false);
    store_.daq.network.networkInterface.label()->setParent(store_.daq.network.networkInterface.combo());
    form->addRow(store_.daq.network.networkInterface.combo());
    form->addRow(store_.daq.network.hostIPv4.label(), store_.daq.network.hostIPv4.edit());
    form->addRow(store_.daq.network.hostPort.label(), store_.daq.network.hostPort.edit());
    form->addRow(store_.daq.network.deviceMAC.label(), store_.daq.network.deviceMAC.edit());
    form->addRow(store_.daq.network.deviceIPv4.label(), store_.daq.network.deviceIPv4.edit());
    form->addRow(store_.daq.network.devicePort.label(), store_.daq.network.devicePort.edit());
    form->addRow(store_.daq.network.btnConnect);
    form->addRow(store_.daq.network.btnDisconnect);
    return item;
}

// ============================================================
// buildDAQParamsTab
// ============================================================
QWidget *AppWindow::buildDAQParamsTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.daq.params.gain.label(), store_.daq.params.gain.edit());
    form->addRow(store_.daq.params.maxValue.label(), store_.daq.params.maxValue.edit());
    form->addRow(store_.daq.params.duration.label(), store_.daq.params.duration.edit());
    form->addRow(store_.daq.params.btnSend);
    return item;
}

// ============================================================
// buildDAQTestTab
// ============================================================
QWidget *AppWindow::buildDAQTestTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.daq.test.duration.label(), store_.daq.test.duration.edit());
    form->addRow(store_.daq.test.save.checkBox());
    form->addRow(store_.daq.test.btnStart);
    form->addRow(store_.daq.test.btnStop);
    return item;
}

// ============================================================
// connectDAQ — DAQ 按钮 → 设备（上层接线，经 runManager_.daq().handle()）
//   接收方=this(AppWindow)；store_/runManager_ 同随 AppWindow 析构，teardown 无事件。
// ============================================================
void AppWindow::connectDAQ()
{
    connect(store_.daq.network.btnConnect, &QPushButton::clicked, this, [this] {
        runManager_.daq().handle().connectToDevice(DAQParams{
            store_.daq.network.networkInterface.value(), store_.daq.network.hostIPv4.value(),
            static_cast<quint16>(store_.daq.network.hostPort.value()), store_.daq.network.deviceIPv4.value(),
            static_cast<quint16>(store_.daq.network.devicePort.value())});
    });
    connect(store_.daq.network.btnDisconnect, &QPushButton::clicked, this, [this] {
        runManager_.daq().handle().disconnectFromDevice();
    });
    connect(store_.daq.params.btnSend, &QPushButton::clicked, this, [this] {
        return runManager_.daq().handle().send(PcapDevice::buildParamsGain(static_cast<quint16>(store_.daq.params.gain.value()))) &&
               runManager_.daq().handle().send(PcapDevice::buildParamsMaxValue(static_cast<quint16>(store_.daq.params.maxValue.value()))) &&
               runManager_.daq().handle().send(PcapDevice::buildParamsDuration(static_cast<quint16>(store_.daq.params.duration.value())));
    });
    // 采集测试：TODO（后续由 RUNManager 实现）
}

// ============================================================
// buildPTZSerialTab
// ============================================================
QWidget *AppWindow::buildPTZSerialTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.ptz.serial.serialPort.label(), store_.ptz.serial.serialPort.combo());
    form->addRow(store_.ptz.serial.baudRate.label(), store_.ptz.serial.baudRate.combo());
    form->addRow(store_.ptz.serial.dataBits.label(), store_.ptz.serial.dataBits.combo());
    form->addRow(store_.ptz.serial.stopBits.label(), store_.ptz.serial.stopBits.combo());
    form->addRow(store_.ptz.serial.parity.label(), store_.ptz.serial.parity.combo());
    form->addRow(store_.ptz.serial.btnConnect);
    form->addRow(store_.ptz.serial.btnDisconnect);
    return item;
}

// ============================================================
// buildPTZParamsTab
// ============================================================
QWidget *AppWindow::buildPTZParamsTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout();
    form->addRow(store_.ptz.motor.preset.label(), store_.ptz.motor.preset.edit());
    auto *vbox1 = new QVBoxLayout();
    vbox1->addWidget(store_.ptz.motor.btnSetPreset);
    vbox1->addSpacing(20);
    vbox1->addWidget(store_.ptz.motor.btnSelfCheckOn);
    vbox1->addWidget(store_.ptz.motor.btnAngleRealtime);
    vbox1->addWidget(store_.ptz.motor.btnQueryH);
    auto *vbox2 = new QVBoxLayout();
    vbox2->addWidget(store_.ptz.motor.btnRecallPreset);
    vbox2->addSpacing(20);
    vbox2->addWidget(store_.ptz.motor.btnSelfCheckOff);
    vbox2->addWidget(store_.ptz.motor.btnAngleQuery);
    vbox2->addWidget(store_.ptz.motor.btnQueryV);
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
// buildPTZTestTab — 保持 QVBoxLayout（含九宫格）
// ============================================================
QWidget *AppWindow::buildPTZTestTab() const
{
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);

    // ── 九宫格 ────────────────────────────────────────────────────
    auto *gridWidget = new QWidget(item);
    auto *gridLayout = new QGridLayout(gridWidget);
    gridLayout->setSpacing(4);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->addWidget(store_.ptz.test.btnLeftUp, 0, 0);
    gridLayout->addWidget(store_.ptz.test.btnUp, 0, 1);
    gridLayout->addWidget(store_.ptz.test.btnRightUp, 0, 2);
    gridLayout->addWidget(store_.ptz.test.btnLeft, 1, 0);
    gridLayout->addWidget(store_.ptz.test.btnStop, 1, 1);
    gridLayout->addWidget(store_.ptz.test.btnRight, 1, 2);
    gridLayout->addWidget(store_.ptz.test.btnLeftDown, 2, 0);
    gridLayout->addWidget(store_.ptz.test.btnDown, 2, 1);
    gridLayout->addWidget(store_.ptz.test.btnRightDown, 2, 2);
    vLayout->addWidget(gridWidget, 0, Qt::AlignCenter);

    // ── 速度滑块 + 角度输入 ──────────────────────────────────────
    auto *form = new QFormLayout;
    form->addRow(store_.ptz.test.hSpeed.label(), store_.ptz.test.hSpeed.slider());
    form->addRow(store_.ptz.test.vSpeed.label(), store_.ptz.test.vSpeed.slider());
    form->addRow(store_.ptz.test.hAngle.label(), store_.ptz.test.hAngle.edit());
    form->addRow(store_.ptz.test.vAngle.label(), store_.ptz.test.vAngle.edit());
    vLayout->addLayout(form);

    // ── 测试控制 ──────────────────────────────────────────────────
    store_.ptz.test.btnTestStop->setEnabled(false);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(store_.ptz.test.btnTestStart);
    btnRow->addWidget(store_.ptz.test.btnTestStop);
    vLayout->addLayout(btnRow);
    vLayout->addStretch();

    return item;
}

// ============================================================
// PTZModule::wire — PTZ 自连接（串口连/断 · 电机参数指令 · 云台测试TODO）
//   两段式：runManager_ 就绪后由 AppWindow 调；接收方=本模块 → ~QObject 自动断连。
// ============================================================
// ============================================================
// connectPTZ — PTZ 按钮 → 设备（上层接线，经 runManager_.ptz().handle()）
// ============================================================
void AppWindow::connectPTZ()
{
    connect(store_.ptz.serial.btnConnect, &QPushButton::clicked, this, [this] {
        runManager_.ptz().handle().connectToDevice(PTZParams{
            store_.ptz.serial.serialPort.value(), store_.ptz.serial.baudRate.value(),
            store_.ptz.serial.dataBits.value(), store_.ptz.serial.stopBits.value(),
            store_.ptz.serial.parity.value()});
    });
    connect(store_.ptz.serial.btnDisconnect, &QPushButton::clicked, this, [this] {
        runManager_.ptz().handle().disconnectFromDevice();
    });
    connect(store_.ptz.motor.btnSetPreset, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(store_.ptz.motor.preset.value()), true));
    });
    connect(store_.ptz.motor.btnRecallPreset, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(store_.ptz.motor.preset.value()), false));
    });
    connect(store_.ptz.motor.btnSelfCheckOn, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, true));
    });
    connect(store_.ptz.motor.btnSelfCheckOff, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, false));
    });
    connect(store_.ptz.motor.btnAngleRealtime, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, true));
    });
    connect(store_.ptz.motor.btnAngleQuery, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, false));
    });
    connect(store_.ptz.motor.btnQueryH, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildQueryLongitude());
    });
    connect(store_.ptz.motor.btnQueryV, &QPushButton::clicked, this, [this] {
        return runManager_.ptz().handle().send(SerialDevice::buildQueryLatitude());
    });
    // 云台测试（方向 / 角度 / 停止）：TODO（后续由 RUNManager 实现）
}

// ============================================================
// addCalibSection — 采集页顶部"站点标定参数"区段（三页共用）
//   α₀/β/γ 三行可手填，简单地形直接输入；复杂地形点"导入"从工具页粘数。
// ============================================================
static void addCalibSection(QFormLayout *form, const DoubleParamForLineEdit &zeroAzimuth,
                            const DoubleParamForLineEdit &zeroElevation, const DoubleParamForLineEdit &zeroRoll,
                            QPushButton *pasteBtn)
{
    auto *sec = new QLabel(QStringLiteral("站点标定参数"));
    auto f = sec->font();
    f.setBold(true);
    sec->setFont(f);
    form->addRow(sec);
    form->addRow(zeroAzimuth.label(), zeroAzimuth.edit());
    form->addRow(zeroElevation.label(), zeroElevation.edit());
    form->addRow(zeroRoll.label(), zeroRoll.edit());
    form->addRow(pasteBtn);
}

// ============================================================
// buildRUNFixedAxisTab
// ============================================================
QWidget *AppWindow::buildRUNFixedAxisTab() const
{
    store_.run.fixed.btnStop->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.run.fixed.zeroAzimuth, store_.run.fixed.zeroElevation, store_.run.fixed.zeroRoll,
                    store_.run.fixed.btnPaste);
    form->addRow(store_.run.fixed.hAngle.label(), store_.run.fixed.hAngle.edit());
    form->addRow(store_.run.fixed.vAngle.label(), store_.run.fixed.vAngle.edit());
    form->addRow(store_.run.fixed.duration.label(), store_.run.fixed.duration.edit());
    form->addRow(store_.run.fixed.btnStart);
    form->addRow(store_.run.fixed.btnStop);
    return item;
}

// ============================================================
// buildRUNFourAxisTab — 四轴采集（等距/自定合并，"等距约束"勾选框切换）
// ============================================================
QWidget *AppWindow::buildRUNFourAxisTab() const
{
    store_.run.four.btnStop->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.run.four.zeroAzimuth, store_.run.four.zeroElevation, store_.run.four.zeroRoll,
                    store_.run.four.btnPaste);
    form->addRow(store_.run.four.equidistant.checkBox());
    form->addRow(store_.run.four.h1.label(), store_.run.four.h1.edit());
    form->addRow(store_.run.four.h2.label(), store_.run.four.h2.edit());
    form->addRow(store_.run.four.h3.label(), store_.run.four.h3.edit());
    form->addRow(store_.run.four.h4.label(), store_.run.four.h4.edit());
    form->addRow(store_.run.four.vAngle.label(), store_.run.four.vAngle.edit());
    form->addRow(store_.run.four.duration.label(), store_.run.four.duration.edit());
    form->addRow(store_.run.four.btnStart);
    form->addRow(store_.run.four.btnStop);
    return item;
}

// ============================================================
// buildRUNSiteCalibTab — 站点标定（四点方位角/高度角 → α₀/β/γ）
// ============================================================
QWidget *AppWindow::buildRUNSiteCalibTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);

    const auto bold = [](QLabel *l) {
        auto f = l->font();
        f.setBold(true);
        l->setFont(f);
        return l;
    };
    // 每个测量点一行：行标签 + [方位角][高度角] 并排（DualParamForLineEdit）。
    const auto addDualRow = [&](const DualDoubleParamForLineEdit &dp) {
        auto *hb = new QHBoxLayout;
        hb->setContentsMargins(0, 0, 0, 0);
        hb->addWidget(dp.firstEdit());
        hb->addWidget(dp.secondEdit());
        form->addRow(dp.label(), hb);
    };

    form->addRow(bold(new QLabel(QStringLiteral("测量点（俯仰角置 0° 测；方位角 | 高度角）"))));
    addDualRow(store_.run.siteCalib.point1);
    addDualRow(store_.run.siteCalib.point2);
    addDualRow(store_.run.siteCalib.point3);
    addDualRow(store_.run.siteCalib.point4);

    form->addRow(store_.run.siteCalib.btnCompute);

    form->addRow(bold(new QLabel(QStringLiteral("计算结果（只读，供采集页导入）"))));
    form->addRow(store_.run.siteCalib.outZeroAzimuth.label(), store_.run.siteCalib.outZeroAzimuth.edit());
    form->addRow(store_.run.siteCalib.outZeroElevation.label(), store_.run.siteCalib.outZeroElevation.edit());
    form->addRow(store_.run.siteCalib.outZeroRoll.label(), store_.run.siteCalib.outZeroRoll.edit());
    form->addRow(store_.run.siteCalib.outResidual.label(), store_.run.siteCalib.outResidual.edit());
    return item;
}

// ============================================================
// buildPLT3DHOMTab
// ============================================================
QWidget *AppWindow::buildPLT3DHOMTab() const
{
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(store_.plt.hom3D.row.label(), r, 0);
    grid->addWidget(store_.plt.hom3D.row.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.hom3D.row.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.hom3D.col.label(), r, 0);
    grid->addWidget(store_.plt.hom3D.col.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.hom3D.col.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.hom3D.val.label(), r, 0);
    grid->addWidget(store_.plt.hom3D.val.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.hom3D.val.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.hom3D.colorMap.label(), r, 0);
    grid->addWidget(store_.plt.hom3D.colorMap.combo(), r, 1, 1, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// buildPLT3DCDLTab
// ============================================================
QWidget *AppWindow::buildPLT3DCDLTab() const
{
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(store_.plt.cdl3D.row.label(), r, 0);
    grid->addWidget(store_.plt.cdl3D.row.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.cdl3D.row.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.cdl3D.col.label(), r, 0);
    grid->addWidget(store_.plt.cdl3D.col.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.cdl3D.col.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.cdl3D.val.label(), r, 0);
    grid->addWidget(store_.plt.cdl3D.val.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.cdl3D.val.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.cdl3D.colorMap.label(), r, 0);
    grid->addWidget(store_.plt.cdl3D.colorMap.combo(), r, 1, 1, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// buildPLT2DHOMTab
// ============================================================
QWidget *AppWindow::buildPLT2DHOMTab() const
{
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(store_.plt.hom2D.dist.label(), r, 0);
    grid->addWidget(store_.plt.hom2D.dist.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.hom2D.dist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.hom2D.ws.label(), r, 0);
    grid->addWidget(store_.plt.hom2D.ws.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.hom2D.ws.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.hom2D.cnr.label(), r, 0);
    grid->addWidget(store_.plt.hom2D.cnr.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.hom2D.cnr.upperEdit(), r, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// buildPLT2DCDLTab
// ============================================================
QWidget *AppWindow::buildPLT2DCDLTab() const
{
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(store_.plt.cdl2D.dist.label(), r, 0);
    grid->addWidget(store_.plt.cdl2D.dist.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.cdl2D.dist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.cdl2D.ws.label(), r, 0);
    grid->addWidget(store_.plt.cdl2D.ws.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.cdl2D.ws.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.cdl2D.cnr.label(), r, 0);
    grid->addWidget(store_.plt.cdl2D.cnr.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.cdl2D.cnr.upperEdit(), r, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// connectRUN — RUN 开始/停止 → runManager_（管理器级 startAcq/stopAcq）。
//   从工具页导入 + 计算标定是纯 UI 内部联动，在 RUNModule ctor 里接，不到这里。
// ============================================================
void AppWindow::connectRUN()
{
    // 定轴 = 单世界目标：站点标定三元组 + {方位角} + 高度角 → RunPlan（1 个云台指令）。
    connect(store_.run.fixed.btnStart, &QPushButton::clicked, this, [this] {
        runManager_.startAcq(RunPlan(store_.run.fixed.zeroAzimuth.value(), store_.run.fixed.zeroElevation.value(),
                                     store_.run.fixed.zeroRoll.value(), {store_.run.fixed.hAngle.value()},
                                     store_.run.fixed.vAngle.value()),
                             store_.run.fixed.duration.value(), QStringLiteral("FixedAxis"));
    });
    connect(store_.run.fixed.btnStop, &QPushButton::clicked, &runManager_, &RUNManager::stopAcq);

    // 四轴 = 4 个世界方位角共用一个高度角：站点标定三元组 + {方位角×4} + 高度角 → RunPlan。
    connect(store_.run.four.btnStart, &QPushButton::clicked, this, [this] {
        runManager_.startAcq(RunPlan(store_.run.four.zeroAzimuth.value(), store_.run.four.zeroElevation.value(),
                                     store_.run.four.zeroRoll.value(),
                                     {store_.run.four.h1.value(), store_.run.four.h2.value(),
                                      store_.run.four.h3.value(), store_.run.four.h4.value()},
                                     store_.run.four.vAngle.value()),
                             store_.run.four.duration.value(), QStringLiteral("FourAxis"));
    });
    connect(store_.run.four.btnStop, &QPushButton::clicked, &runManager_, &RUNManager::stopAcq);
}
