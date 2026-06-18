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
        chartTab_->addTab(store_.plt.hom3DChart, "HOM 功率谱 3D");
        chartTab_->addTab(store_.plt.cdl3DChart, "CDL 功率谱 3D");
        chartTab_->addTab(store_.plt.hom2DChart, "HOM 风速 | CNR");
        chartTab_->addTab(store_.plt.cdl2DChart, "CDL 风速 | CNR");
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
        // 信号连接：DAQ 模块自连接（两段式 wire，runManager_ 已就绪）
        store_.daq.wire(runManager_);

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
        // 信号连接：PTZ 模块自连接（两段式 wire）
        store_.ptz.wire(runManager_);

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
        // 信号连接：RUN 模块自连接（两段式 wire）
        store_.run.wire(runManager_);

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
    store_.daq.networkInterface.label()->setVisible(false);
    store_.daq.networkInterface.label()->setParent(store_.daq.networkInterface.combo());
    form->addRow(store_.daq.networkInterface.combo());
    form->addRow(store_.daq.hostIPv4.label(), store_.daq.hostIPv4.edit());
    form->addRow(store_.daq.hostPort.label(), store_.daq.hostPort.edit());
    form->addRow(store_.daq.deviceMAC.label(), store_.daq.deviceMAC.edit());
    form->addRow(store_.daq.deviceIPv4.label(), store_.daq.deviceIPv4.edit());
    form->addRow(store_.daq.devicePort.label(), store_.daq.devicePort.edit());
    form->addRow(store_.daq.btnConnect);
    form->addRow(store_.daq.btnDisconnect);
    return item;
}

// ============================================================
// buildDAQParamsTab
// ============================================================
QWidget *AppWindow::buildDAQParamsTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.daq.gain.label(), store_.daq.gain.edit());
    form->addRow(store_.daq.maxValue.label(), store_.daq.maxValue.edit());
    form->addRow(store_.daq.acqDuration.label(), store_.daq.acqDuration.edit());
    form->addRow(store_.daq.btnSendParams);
    return item;
}

// ============================================================
// buildDAQTestTab
// ============================================================
QWidget *AppWindow::buildDAQTestTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.daq.testDuration.label(), store_.daq.testDuration.edit());
    form->addRow(store_.daq.testSave.checkBox());
    form->addRow(store_.daq.btnTestStart);
    form->addRow(store_.daq.btnTestStop);
    return item;
}

// ============================================================
// DAQModule::wire — DAQ 自连接（连/断设备 · 下发采集参数 · 采集测试TODO）
//   两段式：store 先构造（模块只持 params + 按钮），AppWindow 在 runManager_
//   就绪后调本函数。接收方=本模块（QObject）→ ~QObject 自动断连；按钮 clicked
//   只从事件循环触发，teardown 期不会射向已亡 runManager_，与原 AppWindow 等价。
// ============================================================
void DAQModule::wire(RUNManager &rm)
{
    connect(btnConnect, &QPushButton::clicked, this, [this, &rm]
            { rm.daq().handle().connectToDevice(DAQParams{
                  networkInterface.value(), hostIPv4.value(),
                  static_cast<quint16>(hostPort.value()), deviceIPv4.value(),
                  static_cast<quint16>(devicePort.value())}); });
    connect(btnDisconnect, &QPushButton::clicked, this, [&rm]
            { rm.daq().handle().disconnectFromDevice(); });
    connect(btnSendParams, &QPushButton::clicked, this, [this, &rm]
            { return rm.daq().handle().send(PcapDevice::buildParamsGain(static_cast<quint16>(gain.value()))) &&
                     rm.daq().handle().send(PcapDevice::buildParamsMaxValue(static_cast<quint16>(maxValue.value()))) &&
                     rm.daq().handle().send(PcapDevice::buildParamsDuration(static_cast<quint16>(acqDuration.value()))); });
    // 采集测试：TODO（后续由 RUNManager 实现）
    Q_UNUSED(btnTestStart);
    Q_UNUSED(btnTestStop);
}

// ============================================================
// buildPTZSerialTab
// ============================================================
QWidget *AppWindow::buildPTZSerialTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.ptz.serialPort.label(), store_.ptz.serialPort.combo());
    form->addRow(store_.ptz.baudRate.label(), store_.ptz.baudRate.combo());
    form->addRow(store_.ptz.dataBits.label(), store_.ptz.dataBits.combo());
    form->addRow(store_.ptz.stopBits.label(), store_.ptz.stopBits.combo());
    form->addRow(store_.ptz.parity.label(), store_.ptz.parity.combo());
    form->addRow(store_.ptz.btnConnect);
    form->addRow(store_.ptz.btnDisconnect);
    return item;
}

// ============================================================
// buildPTZParamsTab
// ============================================================
QWidget *AppWindow::buildPTZParamsTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout();
    form->addRow(store_.ptz.preset.label(), store_.ptz.preset.edit());
    auto *vbox1 = new QVBoxLayout();
    vbox1->addWidget(store_.ptz.btnSetPreset);
    vbox1->addSpacing(20);
    vbox1->addWidget(store_.ptz.btnSelfCheckOn);
    vbox1->addWidget(store_.ptz.btnAngleRealtime);
    vbox1->addWidget(store_.ptz.btnQueryH);
    auto *vbox2 = new QVBoxLayout();
    vbox2->addWidget(store_.ptz.btnRecallPreset);
    vbox2->addSpacing(20);
    vbox2->addWidget(store_.ptz.btnSelfCheckOff);
    vbox2->addWidget(store_.ptz.btnAngleQuery);
    vbox2->addWidget(store_.ptz.btnQueryV);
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
    gridLayout->addWidget(store_.ptz.btnLeftUp, 0, 0);
    gridLayout->addWidget(store_.ptz.btnUp, 0, 1);
    gridLayout->addWidget(store_.ptz.btnRightUp, 0, 2);
    gridLayout->addWidget(store_.ptz.btnLeft, 1, 0);
    gridLayout->addWidget(store_.ptz.btnStop, 1, 1);
    gridLayout->addWidget(store_.ptz.btnRight, 1, 2);
    gridLayout->addWidget(store_.ptz.btnLeftDown, 2, 0);
    gridLayout->addWidget(store_.ptz.btnDown, 2, 1);
    gridLayout->addWidget(store_.ptz.btnRightDown, 2, 2);
    vLayout->addWidget(gridWidget, 0, Qt::AlignCenter);

    // ── 速度滑块 + 角度输入 ──────────────────────────────────────
    auto *form = new QFormLayout;
    form->addRow(store_.ptz.hSpeed.label(), store_.ptz.hSpeed.slider());
    form->addRow(store_.ptz.vSpeed.label(), store_.ptz.vSpeed.slider());
    form->addRow(store_.ptz.hAngle.label(), store_.ptz.hAngle.edit());
    form->addRow(store_.ptz.vAngle.label(), store_.ptz.vAngle.edit());
    vLayout->addLayout(form);

    // ── 测试控制 ──────────────────────────────────────────────────
    store_.ptz.btnTestStop->setEnabled(false);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(store_.ptz.btnTestStart);
    btnRow->addWidget(store_.ptz.btnTestStop);
    vLayout->addLayout(btnRow);
    vLayout->addStretch();

    return item;
}

// ============================================================
// PTZModule::wire — PTZ 自连接（串口连/断 · 电机参数指令 · 云台测试TODO）
//   两段式：runManager_ 就绪后由 AppWindow 调；接收方=本模块 → ~QObject 自动断连。
// ============================================================
void PTZModule::wire(RUNManager &rm)
{
    connect(btnConnect, &QPushButton::clicked, this, [this, &rm]
            { rm.ptz().handle().connectToDevice(PTZParams{
                  serialPort.value(), baudRate.value(), dataBits.value(),
                  stopBits.value(), parity.value()}); });
    connect(btnDisconnect, &QPushButton::clicked, this, [&rm]
            { rm.ptz().handle().disconnectFromDevice(); });
    connect(btnSetPreset, &QPushButton::clicked, this, [this, &rm]
            { return rm.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(preset.value()), true)); });
    connect(btnRecallPreset, &QPushButton::clicked, this, [this, &rm]
            { return rm.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(preset.value()), false)); });
    connect(btnSelfCheckOn, &QPushButton::clicked, this, [&rm]
            { return rm.ptz().handle().send(SerialDevice::buildPresetting(0xd3, true)); });
    connect(btnSelfCheckOff, &QPushButton::clicked, this, [&rm]
            { return rm.ptz().handle().send(SerialDevice::buildPresetting(0xd3, false)); });
    connect(btnAngleRealtime, &QPushButton::clicked, this, [&rm]
            { return rm.ptz().handle().send(SerialDevice::buildPresetting(0xc8, true)); });
    connect(btnAngleQuery, &QPushButton::clicked, this, [&rm]
            { return rm.ptz().handle().send(SerialDevice::buildPresetting(0xc8, false)); });
    connect(btnQueryH, &QPushButton::clicked, this, [&rm]
            { return rm.ptz().handle().send(SerialDevice::buildQueryLongitude()); });
    connect(btnQueryV, &QPushButton::clicked, this, [&rm]
            { return rm.ptz().handle().send(SerialDevice::buildQueryLatitude()); });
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
    store_.run.btnFixedStop->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.run.fixedZeroAzimuth, store_.run.fixedZeroElevation, store_.run.fixedZeroRoll,
                    store_.run.btnFixedPaste);
    form->addRow(store_.run.fixedHAngle.label(), store_.run.fixedHAngle.edit());
    form->addRow(store_.run.fixedVAngle.label(), store_.run.fixedVAngle.edit());
    form->addRow(store_.run.fixedDuration.label(), store_.run.fixedDuration.edit());
    form->addRow(store_.run.btnFixedStart);
    form->addRow(store_.run.btnFixedStop);
    return item;
}

// ============================================================
// buildRUNFourAxisTab — 四轴采集（等距/自定合并，"等距约束"勾选框切换）
// ============================================================
QWidget *AppWindow::buildRUNFourAxisTab() const
{
    store_.run.btnFourStop->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.run.fourAxisZeroAzimuth, store_.run.fourAxisZeroElevation, store_.run.fourAxisZeroRoll,
                    store_.run.btnFourPaste);
    form->addRow(store_.run.fourAxisEquidistant.checkBox());
    form->addRow(store_.run.fourAxisH1.label(), store_.run.fourAxisH1.edit());
    form->addRow(store_.run.fourAxisH2.label(), store_.run.fourAxisH2.edit());
    form->addRow(store_.run.fourAxisH3.label(), store_.run.fourAxisH3.edit());
    form->addRow(store_.run.fourAxisH4.label(), store_.run.fourAxisH4.edit());
    form->addRow(store_.run.fourAxisVAngle.label(), store_.run.fourAxisVAngle.edit());
    form->addRow(store_.run.fourAxisDuration.label(), store_.run.fourAxisDuration.edit());
    form->addRow(store_.run.btnFourStart);
    form->addRow(store_.run.btnFourStop);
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
    addDualRow(store_.run.calibPoint1);
    addDualRow(store_.run.calibPoint2);
    addDualRow(store_.run.calibPoint3);
    addDualRow(store_.run.calibPoint4);

    form->addRow(store_.run.btnCalibCompute);

    form->addRow(bold(new QLabel(QStringLiteral("计算结果（只读，供采集页导入）"))));
    form->addRow(store_.run.calibOutZeroAzimuth.label(), store_.run.calibOutZeroAzimuth.edit());
    form->addRow(store_.run.calibOutZeroElevation.label(), store_.run.calibOutZeroElevation.edit());
    form->addRow(store_.run.calibOutZeroRoll.label(), store_.run.calibOutZeroRoll.edit());
    form->addRow(store_.run.calibOutResidual.label(), store_.run.calibOutResidual.edit());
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
    grid->addWidget(store_.plt.plt3DHOMRow.label(), r, 0);
    grid->addWidget(store_.plt.plt3DHOMRow.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt3DHOMRow.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt3DHOMCol.label(), r, 0);
    grid->addWidget(store_.plt.plt3DHOMCol.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt3DHOMCol.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt3DHOMVal.label(), r, 0);
    grid->addWidget(store_.plt.plt3DHOMVal.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt3DHOMVal.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt3DHOMColorMap.label(), r, 0);
    grid->addWidget(store_.plt.plt3DHOMColorMap.combo(), r, 1, 1, 2);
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
    grid->addWidget(store_.plt.plt3DCDLRow.label(), r, 0);
    grid->addWidget(store_.plt.plt3DCDLRow.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt3DCDLRow.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt3DCDLCol.label(), r, 0);
    grid->addWidget(store_.plt.plt3DCDLCol.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt3DCDLCol.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt3DCDLVal.label(), r, 0);
    grid->addWidget(store_.plt.plt3DCDLVal.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt3DCDLVal.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt3DCDLColorMap.label(), r, 0);
    grid->addWidget(store_.plt.plt3DCDLColorMap.combo(), r, 1, 1, 2);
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
    grid->addWidget(store_.plt.plt2DHOMDist.label(), r, 0);
    grid->addWidget(store_.plt.plt2DHOMDist.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt2DHOMDist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt2DHOMWS.label(), r, 0);
    grid->addWidget(store_.plt.plt2DHOMWS.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt2DHOMWS.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt2DHOMCNR.label(), r, 0);
    grid->addWidget(store_.plt.plt2DHOMCNR.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt2DHOMCNR.upperEdit(), r, 2);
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
    grid->addWidget(store_.plt.plt2DCDLDist.label(), r, 0);
    grid->addWidget(store_.plt.plt2DCDLDist.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt2DCDLDist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt2DCDLWS.label(), r, 0);
    grid->addWidget(store_.plt.plt2DCDLWS.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt2DCDLWS.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt.plt2DCDLCNR.label(), r, 0);
    grid->addWidget(store_.plt.plt2DCDLCNR.lowerEdit(), r, 1);
    grid->addWidget(store_.plt.plt2DCDLCNR.upperEdit(), r, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// RUNModule::wire — RUN 自连接（定轴/四轴 开始·停止·导入标定 · 计算标定）
//   两段式：runManager_ 就绪后由 AppWindow 调；接收方=本模块 → ~QObject 自动断连。
//   stop 直接 PMF 到 runManager_.stopAcq（接收方=runManager_）。
// ============================================================
void RUNModule::wire(RUNManager &rm)
{
    // 定轴 = 单个世界目标：站点标定三元组 + {方位角} + 高度角 → RunPlan（1 个云台指令）。
    connect(btnFixedStart, &QPushButton::clicked, this, [this, &rm]
            { rm.startAcq(RunPlan(fixedZeroAzimuth.value(), fixedZeroElevation.value(), fixedZeroRoll.value(),
                                  {fixedHAngle.value()}, fixedVAngle.value()),
                          fixedDuration.value(), QStringLiteral("FixedAxis")); });
    connect(btnFixedStop, &QPushButton::clicked, &rm, &RUNManager::stopAcq);
    connect(btnFixedPaste, &QPushButton::clicked, this, [this]
            {
        fixedZeroAzimuth.setValue(calibOutZeroAzimuth.value());
        fixedZeroElevation.setValue(calibOutZeroElevation.value());
        fixedZeroRoll.setValue(calibOutZeroRoll.value());
        status_.showMessage("已从工具页导入站点标定参数"); });

    // 四轴 = 4 个世界方位角共用一个高度角：站点标定三元组 + {方位角×4} + 高度角 → RunPlan。
    connect(btnFourStart, &QPushButton::clicked, this, [this, &rm]
            { rm.startAcq(RunPlan(fourAxisZeroAzimuth.value(), fourAxisZeroElevation.value(), fourAxisZeroRoll.value(),
                                  {fourAxisH1.value(), fourAxisH2.value(), fourAxisH3.value(), fourAxisH4.value()},
                                  fourAxisVAngle.value()),
                          fourAxisDuration.value(), QStringLiteral("FourAxis")); });
    connect(btnFourStop, &QPushButton::clicked, &rm, &RUNManager::stopAcq);
    connect(btnFourPaste, &QPushButton::clicked, this, [this]
            {
        fourAxisZeroAzimuth.setValue(calibOutZeroAzimuth.value());
        fourAxisZeroElevation.setValue(calibOutZeroElevation.value());
        fourAxisZeroRoll.setValue(calibOutZeroRoll.value());
        status_.showMessage("已从工具页导入站点标定参数"); });

    // 站点标定：收四点 → EstimateSiteCalib → 写只读输出（采集页"导入"的数据源）。
    connect(btnCalibCompute, &QPushButton::clicked, this, [this]
            {
        // 第一个字段是固定的云台水平角指令（0/90/180/270），后两个是该点实测方位角/高度角。
        const QList<LidarToolkit::SiteCalibSample> samples = {
            {0.0,   calibPoint1.first(), calibPoint1.second()},
            {90.0,  calibPoint2.first(), calibPoint2.second()},
            {180.0, calibPoint3.first(), calibPoint3.second()},
            {270.0, calibPoint4.first(), calibPoint4.second()},
        };
        const auto r = LidarToolkit::EstimateSiteCalib(samples);
        if (!r.ok)
        {
            status_.showMessage("站点标定失败：四点近似共线或数据非法");
            return;
        }
        calibOutZeroAzimuth.setValue(r.zeroAzimuth);
        calibOutZeroElevation.setValue(r.zeroElevation);
        calibOutZeroRoll.setValue(r.zeroRoll);
        calibOutResidual.setValue(r.residualDeg);
        status_.showMessage(
            r.residualDeg > 1.0
                ? QString("站点标定完成，但残差偏大 (%1°)，请检查各点测量").arg(r.residualDeg, 0, 'f', 2)
                : "站点标定完成"); });
}
