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
        chartTab_->addTab(store_.hom3DChart_, "HOM 功率谱 3D");
        chartTab_->addTab(store_.cdl3DChart_, "CDL 功率谱 3D");
        chartTab_->addTab(store_.hom2DChart_, "HOM 风速 | CNR");
        chartTab_->addTab(store_.cdl2DChart_, "CDL 风速 | CNR");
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
        // 信号连接
        connectDAQNetworkCommands();
        connectDAQParamsCommands();
        connectDAQTestCommands();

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
        // 信号连接
        connectPTZSerialCommands();
        connectPTZParamCommands();
        connectPTZTestCommands();

        // ── 初始化UI排列────────────────────────────────────────────────────────────
        splitDockWidget(daqDock_, ptzDock_, Qt::Vertical);
    }
    {
        // ── 右侧 Dock：RUN（上）────────────────────────────────────────────────────
        const auto runTab_ = new QTabWidget();
        runTab_->setUsesScrollButtons(false);
        runTab_->setElideMode(Qt::ElideNone);
        runTab_->addTab(buildRUNFixedAxisTab(), "定轴采集");
        runTab_->addTab(buildRUNOffsetFourTab(), "等距四轴采集");
        runTab_->addTab(buildRUNManualFourTab(), "自定四轴采集");
        runTab_->addTab(buildRUNSiteCalibTab(), "站点标定");
        const auto runDock_ = new QDockWidget("采集运行面板");
        runDock_->setWidget(runTab_);
        addDockWidget(Qt::RightDockWidgetArea, runDock_);
        // 信号连接
        connectRUNFixedAxis();
        connectRUNOffsetFourAxis();
        connectRUNManualFourAxis();
        connectRUNSiteCalib();

        // ── 右侧 Dock：PLT 3D（中）─────────────────────────────────────────────────
        const auto plt3DTab_ = new QTabWidget();
        plt3DTab_->setUsesScrollButtons(false);
        plt3DTab_->setElideMode(Qt::ElideNone);
        plt3DTab_->addTab(buildPLT3DHOMTab(), "HOM功率谱");
        plt3DTab_->addTab(buildPLT3DCDLTab(), "CDL功率谱");
        const auto plt3DDock_ = new QDockWidget("功率谱 图表设置");
        plt3DDock_->setWidget(plt3DTab_);
        addDockWidget(Qt::RightDockWidgetArea, plt3DDock_);

        // ── 右侧 Dock：PLT 2D（下）─────────────────────────────────────────────────
        const auto plt2DTab_ = new QTabWidget();
        plt2DTab_->setUsesScrollButtons(false);
        plt2DTab_->setElideMode(Qt::ElideNone);
        plt2DTab_->addTab(buildPLT2DHOMTab(), "HOM风速 | CNR");
        plt2DTab_->addTab(buildPLT2DCDLTab(), "CDL风速 | CNR");
        const auto plt2DDock_ = new QDockWidget("风速 | CNR 图表设置");
        plt2DDock_->setWidget(plt2DTab_);
        addDockWidget(Qt::RightDockWidgetArea, plt2DDock_);

        // ── 初始化UI排列────────────────────────────────────────────────────────────
        splitDockWidget(runDock_, plt3DDock_, Qt::Vertical);
        splitDockWidget(plt3DDock_, plt2DDock_, Qt::Vertical);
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
    store_.networkInterface.label()->setVisible(false);
    store_.networkInterface.label()->setParent(store_.networkInterface.combo());
    form->addRow(store_.networkInterface.combo());
    form->addRow(store_.hostIPv4.label(), store_.hostIPv4.edit());
    form->addRow(store_.hostPort.label(), store_.hostPort.edit());
    form->addRow(store_.deviceMAC.label(), store_.deviceMAC.edit());
    form->addRow(store_.deviceIPv4.label(), store_.deviceIPv4.edit());
    form->addRow(store_.devicePort.label(), store_.devicePort.edit());
    form->addRow(store_.btnDAQConnect_);
    form->addRow(store_.btnDAQDisconnect_);
    return item;
}

// ============================================================
// buildDAQParamsTab
// ============================================================
QWidget *AppWindow::buildDAQParamsTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.gain.label(), store_.gain.edit());
    form->addRow(store_.maxValue.label(), store_.maxValue.edit());
    form->addRow(store_.acqDuration.label(), store_.acqDuration.edit());
    form->addRow(store_.btnDAQSendParams_);
    return item;
}

// ============================================================
// buildDAQTestTab
// ============================================================
QWidget *AppWindow::buildDAQTestTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.testDuration.label(), store_.testDuration.edit());
    form->addRow(store_.daqTestSave.checkBox());
    form->addRow(store_.btnDAQTestStart_);
    form->addRow(store_.btnDAQTestStop_);
    return item;
}

// ============================================================
// connectDAQNetworkCommands — DAQ 设备连接/断开
// ============================================================
void AppWindow::connectDAQNetworkCommands()
{
    connect(store_.btnDAQConnect_, &QPushButton::clicked, this, [this]
            { runManager_.daq().handle().connectToDevice(DAQParams{
                  store_.networkInterface.value(), store_.hostIPv4.value(),
                  static_cast<quint16>(store_.hostPort.value()), store_.deviceIPv4.value(),
                  static_cast<quint16>(store_.devicePort.value())}); });
    connect(store_.btnDAQDisconnect_, &QPushButton::clicked, this, [this]
            { runManager_.daq().handle().disconnectFromDevice(); });
}

// ============================================================
// connectDAQParamsCommands — DAQ 采集参数下发
// ============================================================
void AppWindow::connectDAQParamsCommands()
{
    connect(store_.btnDAQSendParams_, &QPushButton::clicked, this, [this]
            { return runManager_.daq().handle().send(PcapDevice::buildParamsGain(static_cast<quint16>(store_.gain.value()))) &&
                     runManager_.daq().handle().send(PcapDevice::buildParamsMaxValue(static_cast<quint16>(store_.maxValue.value()))) &&
                     runManager_.daq().handle().send(PcapDevice::buildParamsDuration(static_cast<quint16>(store_.acqDuration.value()))); });
}

// ============================================================
// connectDAQTestCommands — DAQ 采集测试 开始/停止
// ============================================================
void AppWindow::connectDAQTestCommands()
{
    // TODO: 测试功能后续由 RUNManager 实现
    Q_UNUSED(store_.btnDAQTestStart_);
    Q_UNUSED(store_.btnDAQTestStop_);
}

// ============================================================
// buildPTZSerialTab
// ============================================================
QWidget *AppWindow::buildPTZSerialTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(store_.serialPort.label(), store_.serialPort.combo());
    form->addRow(store_.baudRate.label(), store_.baudRate.combo());
    form->addRow(store_.dataBits.label(), store_.dataBits.combo());
    form->addRow(store_.stopBits.label(), store_.stopBits.combo());
    form->addRow(store_.parity.label(), store_.parity.combo());
    form->addRow(store_.btnPTZConnect_);
    form->addRow(store_.btnPTZDisconnect_);
    return item;
}

// ============================================================
// buildPTZParamsTab
// ============================================================
QWidget *AppWindow::buildPTZParamsTab() const
{
    auto *item = new QWidget;
    auto *form = new QFormLayout();
    form->addRow(store_.preset.label(), store_.preset.edit());
    auto *vbox1 = new QVBoxLayout();
    vbox1->addWidget(store_.btnPTZSetPreset_);
    vbox1->addSpacing(20);
    vbox1->addWidget(store_.btnPTZSelfCheckOn_);
    vbox1->addWidget(store_.btnPTZAngleRealtime_);
    vbox1->addWidget(store_.btnPTZQueryH_);
    auto *vbox2 = new QVBoxLayout();
    vbox2->addWidget(store_.btnPTZRecallPreset_);
    vbox2->addSpacing(20);
    vbox2->addWidget(store_.btnPTZSelfCheckOff_);
    vbox2->addWidget(store_.btnPTZAngleQuery_);
    vbox2->addWidget(store_.btnPTZQueryV_);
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
    gridLayout->addWidget(store_.btnPTZLeftUp_, 0, 0);
    gridLayout->addWidget(store_.btnPTZUp_, 0, 1);
    gridLayout->addWidget(store_.btnPTZRightUp_, 0, 2);
    gridLayout->addWidget(store_.btnPTZLeft_, 1, 0);
    gridLayout->addWidget(store_.btnPTZStop_, 1, 1);
    gridLayout->addWidget(store_.btnPTZRight_, 1, 2);
    gridLayout->addWidget(store_.btnPTZLeftDown_, 2, 0);
    gridLayout->addWidget(store_.btnPTZDown_, 2, 1);
    gridLayout->addWidget(store_.btnPTZRightDown_, 2, 2);
    vLayout->addWidget(gridWidget, 0, Qt::AlignCenter);

    // ── 速度滑块 + 角度输入 ──────────────────────────────────────
    auto *form = new QFormLayout;
    form->addRow(store_.ptzHSpeed.label(), store_.ptzHSpeed.slider());
    form->addRow(store_.ptzVSpeed.label(), store_.ptzVSpeed.slider());
    form->addRow(store_.ptzHAngle.label(), store_.ptzHAngle.edit());
    form->addRow(store_.ptzVAngle.label(), store_.ptzVAngle.edit());
    vLayout->addLayout(form);

    // ── 测试控制 ──────────────────────────────────────────────────
    store_.btnPTZTestStop_->setEnabled(false);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(store_.btnPTZTestStart_);
    btnRow->addWidget(store_.btnPTZTestStop_);
    vLayout->addLayout(btnRow);
    vLayout->addStretch();

    return item;
}

// ============================================================
// connectPTZSerialCommands — 串口连接/断开
// ============================================================
void AppWindow::connectPTZSerialCommands()
{
    connect(store_.btnPTZConnect_, &QPushButton::clicked, this, [this]
            { runManager_.ptz().handle().connectToDevice(PTZParams{
                  store_.serialPort.value(), store_.baudRate.value(), store_.dataBits.value(),
                  store_.stopBits.value(), store_.parity.value()}); });
    connect(store_.btnPTZDisconnect_, &QPushButton::clicked, this, [this]
            { runManager_.ptz().handle().disconnectFromDevice(); });
}

// ============================================================
// connectPTZParamCommands — 电机参数指令
// ============================================================
void AppWindow::connectPTZParamCommands()
{
    connect(store_.btnPTZSetPreset_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(store_.preset.value()), true)); });
    connect(store_.btnPTZRecallPreset_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildPresetting(static_cast<quint8>(store_.preset.value()), false)); });
    connect(store_.btnPTZSelfCheckOn_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, true)); });
    connect(store_.btnPTZSelfCheckOff_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xd3, false)); });
    connect(store_.btnPTZAngleRealtime_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, true)); });
    connect(store_.btnPTZAngleQuery_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildPresetting(0xc8, false)); });
    connect(store_.btnPTZQueryH_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildQueryLongitude()); });
    connect(store_.btnPTZQueryV_, &QPushButton::clicked, this, [this]
            { return runManager_.ptz().handle().send(SerialDevice::buildQueryLatitude()); });
}

// ============================================================
// connectPTZTestCommands — 方向测试 + 角度测试 + 停止
// ============================================================
void AppWindow::connectPTZTestCommands()
{
    // TODO: 测试功能后续由 RUNManager 实现
}

// ============================================================
// addCalibSection — 采集页顶部"站点标定参数"区段（三页共用）
//   α₀/β/γ 三行可手填，简单地形直接输入；复杂地形点"导入"从工具页粘数。
// ============================================================
static void addCalibSection(QFormLayout *form, const DoubleParamForLineEdit &zeroHeading,
                            const DoubleParamForLineEdit &tiltAzimuth, const DoubleParamForLineEdit &tiltMag,
                            QPushButton *pasteBtn)
{
    auto *sec = new QLabel(QStringLiteral("站点标定参数"));
    auto f = sec->font();
    f.setBold(true);
    sec->setFont(f);
    form->addRow(sec);
    form->addRow(zeroHeading.label(), zeroHeading.edit());
    form->addRow(tiltAzimuth.label(), tiltAzimuth.edit());
    form->addRow(tiltMag.label(), tiltMag.edit());
    form->addRow(pasteBtn);
}

// ============================================================
// buildRUNFixedAxisTab
// ============================================================
QWidget *AppWindow::buildRUNFixedAxisTab() const
{
    store_.btnRUNFixedStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.fixedZeroHeading, store_.fixedTiltAzimuth, store_.fixedTiltMag,
                    store_.btnFixedPasteCalib_);
    form->addRow(store_.fixedHAngle.label(), store_.fixedHAngle.edit());
    form->addRow(store_.fixedVAngle.label(), store_.fixedVAngle.edit());
    form->addRow(store_.fixedDuration.label(), store_.fixedDuration.edit());
    form->addRow(store_.btnRUNFixedStart_);
    form->addRow(store_.btnRUNFixedStop_);
    return item;
}

// ============================================================
// buildRUNOffsetFourTab
// ============================================================
QWidget *AppWindow::buildRUNOffsetFourTab() const
{
    store_.btnRUNOffsetStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.offsetZeroHeading, store_.offsetTiltAzimuth, store_.offsetTiltMag,
                    store_.btnOffsetPasteCalib_);
    form->addRow(store_.offsetFourOffset.label(), store_.offsetFourOffset.edit());
    form->addRow(store_.offsetFourH1.label(), store_.offsetFourH1.edit());
    form->addRow(store_.offsetFourH2.label(), store_.offsetFourH2.edit());
    form->addRow(store_.offsetFourH3.label(), store_.offsetFourH3.edit());
    form->addRow(store_.offsetFourH4.label(), store_.offsetFourH4.edit());
    form->addRow(store_.offsetFourVAngle.label(), store_.offsetFourVAngle.edit());
    form->addRow(store_.offsetFourDuration.label(), store_.offsetFourDuration.edit());
    form->addRow(store_.btnRUNOffsetStart_);
    form->addRow(store_.btnRUNOffsetStop_);
    return item;
}

// ============================================================
// buildRUNManualFourTab
// ============================================================
QWidget *AppWindow::buildRUNManualFourTab() const
{
    store_.btnRUNManualStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    addCalibSection(form, store_.manualZeroHeading, store_.manualTiltAzimuth, store_.manualTiltMag,
                    store_.btnManualPasteCalib_);
    form->addRow(store_.manualFourRef.label(), store_.manualFourRef.edit());
    form->addRow(store_.manualFourH1.label(), store_.manualFourH1.edit());
    form->addRow(store_.manualFourH2.label(), store_.manualFourH2.edit());
    form->addRow(store_.manualFourH3.label(), store_.manualFourH3.edit());
    form->addRow(store_.manualFourH4.label(), store_.manualFourH4.edit());
    form->addRow(store_.manualFourVAngle.label(), store_.manualFourVAngle.edit());
    form->addRow(store_.manualFourDuration.label(), store_.manualFourDuration.edit());
    form->addRow(store_.btnRUNManualStart_);
    form->addRow(store_.btnRUNManualStop_);
    return item;
}

// ============================================================
// buildRUNSiteCalibTab — 站点标定（四点航向/俯仰 → α₀/β/γ）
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
    const auto addPoint = [&](const QString &title, const DoubleParamForLineEdit &head,
                              const DoubleParamForLineEdit &pitch) {
        form->addRow(bold(new QLabel(title)));
        form->addRow(head.label(), head.edit());
        form->addRow(pitch.label(), pitch.edit());
    };

    addPoint(QStringLiteral("测量点 ①  pan = 0°"), store_.calibHead1, store_.calibPitch1);
    addPoint(QStringLiteral("测量点 ②  pan = 90°"), store_.calibHead2, store_.calibPitch2);
    addPoint(QStringLiteral("测量点 ③  pan = 180°"), store_.calibHead3, store_.calibPitch3);
    addPoint(QStringLiteral("测量点 ④  pan = 270°"), store_.calibHead4, store_.calibPitch4);

    form->addRow(store_.btnSiteCalibCompute_);

    form->addRow(bold(new QLabel(QStringLiteral("计算结果（只读，供采集页导入）"))));
    form->addRow(store_.calibOutZeroHeading.label(), store_.calibOutZeroHeading.edit());
    form->addRow(store_.calibOutTiltAzimuth.label(), store_.calibOutTiltAzimuth.edit());
    form->addRow(store_.calibOutTiltMag.label(), store_.calibOutTiltMag.edit());
    form->addRow(QStringLiteral("拟合残差"), store_.calibResResidual_);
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
    grid->addWidget(store_.plt3DHOMRow.label(), r, 0);
    grid->addWidget(store_.plt3DHOMRow.lowerEdit(), r, 1);
    grid->addWidget(store_.plt3DHOMRow.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt3DHOMCol.label(), r, 0);
    grid->addWidget(store_.plt3DHOMCol.lowerEdit(), r, 1);
    grid->addWidget(store_.plt3DHOMCol.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt3DHOMVal.label(), r, 0);
    grid->addWidget(store_.plt3DHOMVal.lowerEdit(), r, 1);
    grid->addWidget(store_.plt3DHOMVal.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt3DHOMColorMap.label(), r, 0);
    grid->addWidget(store_.plt3DHOMColorMap.combo(), r, 1, 1, 2);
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
    grid->addWidget(store_.plt3DCDLRow.label(), r, 0);
    grid->addWidget(store_.plt3DCDLRow.lowerEdit(), r, 1);
    grid->addWidget(store_.plt3DCDLRow.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt3DCDLCol.label(), r, 0);
    grid->addWidget(store_.plt3DCDLCol.lowerEdit(), r, 1);
    grid->addWidget(store_.plt3DCDLCol.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt3DCDLVal.label(), r, 0);
    grid->addWidget(store_.plt3DCDLVal.lowerEdit(), r, 1);
    grid->addWidget(store_.plt3DCDLVal.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt3DCDLColorMap.label(), r, 0);
    grid->addWidget(store_.plt3DCDLColorMap.combo(), r, 1, 1, 2);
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
    grid->addWidget(store_.plt2DHOMDist.label(), r, 0);
    grid->addWidget(store_.plt2DHOMDist.lowerEdit(), r, 1);
    grid->addWidget(store_.plt2DHOMDist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt2DHOMWS.label(), r, 0);
    grid->addWidget(store_.plt2DHOMWS.lowerEdit(), r, 1);
    grid->addWidget(store_.plt2DHOMWS.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt2DHOMCNR.label(), r, 0);
    grid->addWidget(store_.plt2DHOMCNR.lowerEdit(), r, 1);
    grid->addWidget(store_.plt2DHOMCNR.upperEdit(), r, 2);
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
    grid->addWidget(store_.plt2DCDLDist.label(), r, 0);
    grid->addWidget(store_.plt2DCDLDist.lowerEdit(), r, 1);
    grid->addWidget(store_.plt2DCDLDist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt2DCDLWS.label(), r, 0);
    grid->addWidget(store_.plt2DCDLWS.lowerEdit(), r, 1);
    grid->addWidget(store_.plt2DCDLWS.upperEdit(), r, 2);
    ++r;
    grid->addWidget(store_.plt2DCDLCNR.label(), r, 0);
    grid->addWidget(store_.plt2DCDLCNR.lowerEdit(), r, 1);
    grid->addWidget(store_.plt2DCDLCNR.upperEdit(), r, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// connectRUNFixedAxis — 定轴采集
// ============================================================
void AppWindow::connectRUNFixedAxis()
{
    connect(store_.btnRUNFixedStart_, &QPushButton::clicked, this, [this]
            { runManager_.startFixedAxis(store_.fixedHAngle.value(), store_.fixedVAngle.value(),
                                         store_.fixedDuration.value()); });
    connect(store_.btnRUNFixedStop_, &QPushButton::clicked, &runManager_, &RUNManager::stopFixedAxis);
    connect(store_.btnFixedPasteCalib_, &QPushButton::clicked, this, [this]
            {
        store_.fixedZeroHeading.setValue(store_.calibOutZeroHeading.value());
        store_.fixedTiltAzimuth.setValue(store_.calibOutTiltAzimuth.value());
        store_.fixedTiltMag.setValue(store_.calibOutTiltMag.value());
        store_.statusBar.showMessage("已从工具页导入站点标定参数"); });
}

// ============================================================
// connectRUNOffsetFourAxis — 偏移四轴采集
// ============================================================
void AppWindow::connectRUNOffsetFourAxis()
{
    connect(store_.btnRUNOffsetStart_, &QPushButton::clicked, this, [this]
            { runManager_.startOffsetFourAxis(store_.offsetFourOffset.value(), store_.offsetFourVAngle.value(),
                                              store_.offsetFourDuration.value()); });
    connect(store_.btnRUNOffsetStop_, &QPushButton::clicked, &runManager_, &RUNManager::stopOffsetFourAxis);
    connect(store_.btnOffsetPasteCalib_, &QPushButton::clicked, this, [this]
            {
        store_.offsetZeroHeading.setValue(store_.calibOutZeroHeading.value());
        store_.offsetTiltAzimuth.setValue(store_.calibOutTiltAzimuth.value());
        store_.offsetTiltMag.setValue(store_.calibOutTiltMag.value());
        store_.statusBar.showMessage("已从工具页导入站点标定参数"); });
}

// ============================================================
// connectRUNManualFourAxis — 手动四轴采集
// ============================================================
void AppWindow::connectRUNManualFourAxis()
{
    connect(store_.btnRUNManualStart_, &QPushButton::clicked, this, [this]
            { runManager_.startManualFourAxis(store_.manualFourH1.value(), store_.manualFourH2.value(),
                                              store_.manualFourH3.value(), store_.manualFourH4.value(),
                                              store_.manualFourVAngle.value(), store_.manualFourDuration.value()); });
    connect(store_.btnRUNManualStop_, &QPushButton::clicked, &runManager_, &RUNManager::stopManualFourAxis);
    connect(store_.btnManualPasteCalib_, &QPushButton::clicked, this, [this]
            {
        store_.manualZeroHeading.setValue(store_.calibOutZeroHeading.value());
        store_.manualTiltAzimuth.setValue(store_.calibOutTiltAzimuth.value());
        store_.manualTiltMag.setValue(store_.calibOutTiltMag.value());
        store_.statusBar.showMessage("已从工具页导入站点标定参数"); });
}

// ============================================================
// connectRUNSiteCalib — 站点标定：收四点 → EstimateSiteCalib → 展示
// ============================================================
void AppWindow::connectRUNSiteCalib()
{
    connect(store_.btnSiteCalibCompute_, &QPushButton::clicked, this, [this]
            {
        const QList<LidarToolkit::SiteCalibSample> samples = {
            {AppConfig::SiteCalib::pan1, store_.calibHead1.value(), store_.calibPitch1.value()},
            {AppConfig::SiteCalib::pan2, store_.calibHead2.value(), store_.calibPitch2.value()},
            {AppConfig::SiteCalib::pan3, store_.calibHead3.value(), store_.calibPitch3.value()},
            {AppConfig::SiteCalib::pan4, store_.calibHead4.value(), store_.calibPitch4.value()},
        };
        const auto r = LidarToolkit::EstimateSiteCalib(samples);
        if (!r.ok)
        {
            store_.statusBar.showMessage("站点标定失败：四点近似共线或数据非法");
            return;
        }
        // 结果写进只读参数对象——它们就是各采集页"导入"的数据源（无需另存结构体）
        store_.calibOutZeroHeading.setValue(r.zeroHeading);
        store_.calibOutTiltAzimuth.setValue(r.tiltAzimuth);
        store_.calibOutTiltMag.setValue(r.tiltMagnitude);
        store_.calibResResidual_->setText(QString::number(r.residualDeg, 'f', 3) + "°");
        store_.statusBar.showMessage(
            r.residualDeg > 1.0
                ? QString("站点标定完成，但残差偏大 (%1°)，请检查各点测量").arg(r.residualDeg, 0, 'f', 2)
                : "站点标定完成"); });
}
