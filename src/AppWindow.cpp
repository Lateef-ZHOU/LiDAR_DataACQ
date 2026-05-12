#include "AppWindow.h"
#include <QCheckBox>
#include <QDateTime>
#include <QPushButton>
#include <QSlider>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolButton>
#include "Params/ListForComboBox.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"

// ============================================================
// 构造函数
// ============================================================
AppWindow::AppWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("LiDAR 数据采集系统 V7");
    {
        // ── 中央图表 Tab ─────────────────────────────────────────────────────
        const auto chartTab_ = new QTabWidget();
        chartTab_->setUsesScrollButtons(false);
        chartTab_->setElideMode(Qt::ElideNone);
        hom3DChart_ = new VTK3DBase(
            {AppConfig::DataProcessConfig::homSpecFreq, AppConfig::DataProcessConfig::homSpecDbin},
            const_cast<vtkLookupTable *>(params_.plt3DHOMColorMap.getLut()));
        chartTab_->addTab(hom3DChart_, "HOM 功率谱 3D");

        cdl3DChart_ = new VTK3DBase(
            {AppConfig::DataProcessConfig::cdlSpecFreq, AppConfig::DataProcessConfig::cdlSpecDbin},
            const_cast<vtkLookupTable *>(params_.plt3DCDLColorMap.getLut()));
        chartTab_->addTab(cdl3DChart_, "CDL 功率谱 3D");

        hom2DChart_ = new QCP2DBase(
            {AppConfig::DataProcessConfig::homSpecDbin, AppConfig::DataProcessConfig::homDBinDist},
            {params_.plt2DHOMWS.rangeMin(), params_.plt2DHOMWS.rangeMax()},
            {params_.plt2DHOMCNR.rangeMin(), params_.plt2DHOMCNR.rangeMax()});
        chartTab_->addTab(hom2DChart_, "HOM 风速 | CNR");

        cdl2DChart_ = new QCP2DBase(
            {AppConfig::DataProcessConfig::cdlSpecDbin, AppConfig::DataProcessConfig::cdlDBinDist},
            {params_.plt2DCDLWS.rangeMin(), params_.plt2DCDLWS.rangeMax()},
            {params_.plt2DCDLCNR.rangeMin(), params_.plt2DCDLCNR.rangeMax()});
        chartTab_->addTab(cdl2DChart_, "CDL 风速 | CNR");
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
        const auto runDock_ = new QDockWidget("采集运行面板");
        runDock_->setWidget(runTab_);
        addDockWidget(Qt::RightDockWidgetArea, runDock_);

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
        statusHBox_->addWidget(params_.statusBar.daqNetworkLabel());
        statusHBox_->addWidget(params_.statusBar.ptzSerialLabel());
        statusHBox_->addWidget(params_.statusBar.daqReceiveBar());
        statusHBox_->addWidget(params_.statusBar.ptzReceiveBar());
        statusHBox_->addWidget(params_.statusBar.messageBar(), 1);
        statusContainer->setFixedHeight(statusContainer->sizeHint().height());

        const auto statusDock_ = new QDockWidget("状态栏");
        statusDock_->setWidget(statusContainer);
        statusDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);
        addDockWidget(Qt::BottomDockWidgetArea, statusDock_);
    }

    // ════════════════════════════════════════════════════════════
    // 信号连接（按所属 Tab 分类）
    // ════════════════════════════════════════════════════════════
    connectDAQNetworkCommands();
    connectDAQParamsCommands();
    connectDAQTestCommands();
    connectPTZSerialCommands();
    connectPTZParamCommands();
    connectPTZTestCommands();
    connectPLT3DHOM();
    connectPLT3DCDL();
    connectPLT2DHOM();
    connectPLT2DCDL();

    // ── RUN 偏移四轴：参考角度同步到手动轴 ──────────────────
    connect(&params_.offsetFourOffset, &IntParamForLineEdit::valueEdited, this, [this] {
        const int offset = params_.offsetFourOffset.value() % 360;
        params_.manualFourH1.setValue(offset);
        params_.manualFourH2.setValue((offset + 90) % 360);
        params_.manualFourH3.setValue((offset + 180) % 360);
        params_.manualFourH4.setValue((offset + 270) % 360);
    });
}

// ============================================================
// buildDAQNetworkTab
// ============================================================
QWidget *AppWindow::buildDAQNetworkTab() const {
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    params_.networkInterface.label()->setVisible(false);
    params_.networkInterface.label()->setParent(params_.networkInterface.combo());
    form->addRow(params_.networkInterface.combo());
    form->addRow(params_.hostIPv4.label(), params_.hostIPv4.edit());
    form->addRow(params_.hostPort.label(), params_.hostPort.edit());
    form->addRow(params_.deviceMAC.label(), params_.deviceMAC.edit());
    form->addRow(params_.deviceIPv4.label(), params_.deviceIPv4.edit());
    form->addRow(params_.devicePort.label(), params_.devicePort.edit());
    form->addRow(uiStore.btnDAQConnect_);
    form->addRow(uiStore.btnDAQDisconnect_);
    return item;
}

// ============================================================
// buildDAQParamsTab
// ============================================================
QWidget *AppWindow::buildDAQParamsTab() const {
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.gain.label(), params_.gain.edit());
    form->addRow(params_.maxValue.label(), params_.maxValue.edit());
    form->addRow(params_.acqDuration.label(), params_.acqDuration.edit());
    form->addRow(uiStore.btnDAQSendParams_);
    return item;
}

// ============================================================
// buildDAQTestTab
// ============================================================
QWidget *AppWindow::buildDAQTestTab() const {
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.testDuration.label(), params_.testDuration.edit());
    form->addRow(params_.daqTestSave.checkBox());
    form->addRow(uiStore.btnDAQTestStart_);
    form->addRow(uiStore.btnDAQTestStop_);
    return item;
}

// ============================================================
// buildPTZSerialTab
// ============================================================
QWidget *AppWindow::buildPTZSerialTab() const {
    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.serialPort.label(), params_.serialPort.combo());
    form->addRow(params_.baudRate.label(), params_.baudRate.combo());
    form->addRow(params_.dataBits.label(), params_.dataBits.combo());
    form->addRow(params_.stopBits.label(), params_.stopBits.combo());
    form->addRow(params_.parity.label(), params_.parity.combo());
    form->addRow(uiStore.btnPTZConnect_);
    form->addRow(uiStore.btnPTZDisconnect_);
    return item;
}

// ============================================================
// buildPTZParamsTab
// ============================================================
QWidget *AppWindow::buildPTZParamsTab() const {
    auto *item = new QWidget;
    auto *form = new QFormLayout();
    form->addRow(params_.preset.label(), params_.preset.edit());
    auto *vbox1 = new QVBoxLayout();
    vbox1->addWidget(uiStore.btnPTZSetPreset_);
    vbox1->addSpacing(20);
    vbox1->addWidget(uiStore.btnPTZSelfCheckOn_);
    vbox1->addWidget(uiStore.btnPTZAngleRealtime_);
    vbox1->addWidget(uiStore.btnPTZQueryH_);
    auto *vbox2 = new QVBoxLayout();
    vbox2->addWidget(uiStore.btnPTZRecallPreset_);
    vbox2->addSpacing(20);
    vbox2->addWidget(uiStore.btnPTZSelfCheckOff_);
    vbox2->addWidget(uiStore.btnPTZAngleQuery_);
    vbox2->addWidget(uiStore.btnPTZQueryV_);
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
QWidget *AppWindow::buildPTZTestTab() const {
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);

    // ── 九宫格 ────────────────────────────────────────────────────
    auto *gridWidget = new QWidget(item);
    auto *gridLayout = new QGridLayout(gridWidget);
    gridLayout->setSpacing(4);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->addWidget(uiStore.btnPTZLeftUp_, 0, 0);
    gridLayout->addWidget(uiStore.btnPTZUp_, 0, 1);
    gridLayout->addWidget(uiStore.btnPTZRightUp_, 0, 2);
    gridLayout->addWidget(uiStore.btnPTZLeft_, 1, 0);
    gridLayout->addWidget(uiStore.btnPTZStop_, 1, 1);
    gridLayout->addWidget(uiStore.btnPTZRight_, 1, 2);
    gridLayout->addWidget(uiStore.btnPTZLeftDown_, 2, 0);
    gridLayout->addWidget(uiStore.btnPTZDown_, 2, 1);
    gridLayout->addWidget(uiStore.btnPTZRightDown_, 2, 2);
    vLayout->addWidget(gridWidget, 0, Qt::AlignCenter);

    // ── 速度滑块 + 角度输入 ──────────────────────────────────────
    auto *form = new QFormLayout;
    form->addRow(params_.ptzHSpeed.label(), params_.ptzHSpeed.slider());
    form->addRow(params_.ptzVSpeed.label(), params_.ptzVSpeed.slider());
    form->addRow(params_.ptzHAngle.label(), params_.ptzHAngle.edit());
    form->addRow(params_.ptzVAngle.label(), params_.ptzVAngle.edit());
    vLayout->addLayout(form);

    // ── 测试控制 ──────────────────────────────────────────────────
    uiStore.btnPTZTestStop_->setEnabled(false);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(uiStore.btnPTZTestStart_);
    btnRow->addWidget(uiStore.btnPTZTestStop_);
    vLayout->addLayout(btnRow);
    vLayout->addStretch();

    return item;
}

// ============================================================
// connectDAQNetworkCommands — DAQ 设备连接/断开
// ============================================================
void AppWindow::connectDAQNetworkCommands() {
    connect(uiStore.btnDAQConnect_, &QPushButton::clicked, this, [this] {
        return daqManager_.connectToDevice(params_.networkInterface.value(), params_.hostIPv4.value(),
                                           params_.hostPort.value(), params_.deviceIPv4.value(),
                                           params_.devicePort.value());
    });
    connect(uiStore.btnDAQDisconnect_, &QPushButton::clicked, &daqManager_, &DAQManager::disconnectFromDevice);
}

// ============================================================
// connectDAQParamsCommands — DAQ 采集参数下发
// ============================================================
void AppWindow::connectDAQParamsCommands() {
    connect(uiStore.btnDAQSendParams_, &QPushButton::clicked, this, [this] {
        return daqManager_.sendParamsToDevice(params_.gain.value(), params_.maxValue.value(),
                                              params_.acqDuration.value());
    });
}

// ============================================================
// connectDAQTestCommands — DAQ 采集测试 开始/停止
// ============================================================
void AppWindow::connectDAQTestCommands() {
    connect(uiStore.btnDAQTestStart_, &QPushButton::clicked, this, [this] {
        return daqManager_.startTest(true, params_.daqTestSave.value(), params_.testDuration.value(), "Test",
                                     QDateTime::currentDateTime(), ptzManager_.getLongitude(),
                                     ptzManager_.getLatitude());
    });
    connect(uiStore.btnDAQTestStop_, &QPushButton::clicked, &daqManager_, &DAQManager::stopTest);
}

// ============================================================
// connectPTZSerialCommands — 串口连接/断开
// ============================================================
void AppWindow::connectPTZSerialCommands() {
    connect(uiStore.btnPTZConnect_, &QPushButton::clicked, this, [this] {
        return ptzManager_.connectToDevice(params_.serialPort.value(), params_.baudRate.value(),
                                           params_.dataBits.value(), params_.stopBits.value(), params_.parity.value());
    });
    connect(uiStore.btnPTZDisconnect_, &QPushButton::clicked, this, [this] { ptzManager_.disconnectFromDevice(); });
}

// ============================================================
// connectPTZParamCommands — 电机参数指令
// ============================================================
void AppWindow::connectPTZParamCommands() {
    connect(uiStore.btnPTZSetPreset_, &QPushButton::clicked, &ptzManager_, [this] {
        return ptzManager_.setPresetting(params_.preset.value());
    });
    connect(uiStore.btnPTZRecallPreset_, &QPushButton::clicked, &ptzManager_, [this] {
        return ptzManager_.recallPresetting(params_.preset.value());
    });
    connect(uiStore.btnPTZSelfCheckOn_, &QPushButton::clicked, &ptzManager_, &PTZManager::setDeviceSelfCheck);
    connect(uiStore.btnPTZSelfCheckOff_, &QPushButton::clicked, &ptzManager_, &PTZManager::recallDeviceSelfCheck);
    connect(uiStore.btnPTZAngleRealtime_, &QPushButton::clicked, &ptzManager_, &PTZManager::angleRealTransBack);
    connect(uiStore.btnPTZAngleQuery_, &QPushButton::clicked, &ptzManager_, &PTZManager::angleManualTransBack);
    connect(uiStore.btnPTZQueryH_, &QPushButton::clicked, &ptzManager_, &PTZManager::queryLongitude);
    connect(uiStore.btnPTZQueryV_, &QPushButton::clicked, &ptzManager_, &PTZManager::queryLatitude);
}

// ============================================================
// connectPTZTestCommands — 方向测试 + 角度测试 + 停止
// ============================================================
void AppWindow::connectPTZTestCommands() {
    connect(uiStore.btnPTZLeftUp_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::LeftUp, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZLeftUp_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZUp_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::Up, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZUp_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZRightUp_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::RightUp, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZRightUp_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZLeft_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::Left, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZLeft_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZRight_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::Right, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZRight_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZLeftDown_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::LeftDown, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZLeftDown_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZDown_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::Down, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZDown_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);
    connect(uiStore.btnPTZRightDown_, &QToolButton::pressed, this, [this] {
        return ptzManager_.startDirecTest(PTZSerialPort::Direction::RightDown, params_.ptzHSpeed.value(),
                                          params_.ptzVSpeed.value());
    });
    connect(uiStore.btnPTZRightDown_, &QToolButton::released, &ptzManager_, &PTZManager::stopTest);

    connect(uiStore.btnPTZTestStart_, &QPushButton::clicked, this, [this] {
        return ptzManager_.startAngleTest(params_.ptzHAngle.value(), params_.ptzVAngle.value());
    });
    connect(uiStore.btnPTZTestStop_, &QPushButton::clicked, &ptzManager_, &PTZManager::stopTest);

    connect(uiStore.btnPTZStop_, &QToolButton::clicked, &ptzManager_, &PTZManager::stopTest);
}

// ============================================================
// buildRUNFixedAxisTab
// ============================================================
QWidget *AppWindow::buildRUNFixedAxisTab() const {
    uiStore.btnRUNFixedStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.fixedHAngle.label(), params_.fixedHAngle.edit());
    form->addRow(params_.fixedVAngle.label(), params_.fixedVAngle.edit());
    form->addRow(params_.fixedDuration.label(), params_.fixedDuration.edit());
    form->addRow(uiStore.btnRUNFixedStart_);
    form->addRow(uiStore.btnRUNFixedStop_);
    return item;
}

// ============================================================
// buildRUNOffsetFourTab
// ============================================================
QWidget *AppWindow::buildRUNOffsetFourTab() const {
    uiStore.btnRUNOffsetStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.offsetFourOffset.label(), params_.offsetFourOffset.edit());
    form->addRow(params_.offsetFourH1.label(), params_.offsetFourH1.edit());
    form->addRow(params_.offsetFourH2.label(), params_.offsetFourH2.edit());
    form->addRow(params_.offsetFourH3.label(), params_.offsetFourH3.edit());
    form->addRow(params_.offsetFourH4.label(), params_.offsetFourH4.edit());
    form->addRow(params_.offsetFourVAngle.label(), params_.offsetFourVAngle.edit());
    form->addRow(params_.offsetFourDuration.label(), params_.offsetFourDuration.edit());
    form->addRow(uiStore.btnRUNOffsetStart_);
    form->addRow(uiStore.btnRUNOffsetStop_);
    params_.offsetFourH1.edit()->setEnabled(false);
    params_.offsetFourH2.edit()->setEnabled(false);
    params_.offsetFourH3.edit()->setEnabled(false);
    params_.offsetFourH4.edit()->setEnabled(false);
    return item;
}

// ============================================================
// buildRUNManualFourTab
// ============================================================
QWidget *AppWindow::buildRUNManualFourTab() const {
    uiStore.btnRUNManualStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.manualFourRef.label(), params_.manualFourRef.edit());
    form->addRow(params_.manualFourH1.label(), params_.manualFourH1.edit());
    form->addRow(params_.manualFourH2.label(), params_.manualFourH2.edit());
    form->addRow(params_.manualFourH3.label(), params_.manualFourH3.edit());
    form->addRow(params_.manualFourH4.label(), params_.manualFourH4.edit());
    form->addRow(params_.manualFourVAngle.label(), params_.manualFourVAngle.edit());
    form->addRow(params_.manualFourDuration.label(), params_.manualFourDuration.edit());
    form->addRow(uiStore.btnRUNManualStart_);
    form->addRow(uiStore.btnRUNManualStop_);
    return item;
}


// ============================================================
// buildPLT3DHOMTab
// ============================================================
QWidget *AppWindow::buildPLT3DHOMTab() const {
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(params_.plt3DHOMRow.label(), r, 0);
    grid->addWidget(params_.plt3DHOMRow.lowerEdit(), r, 1);
    grid->addWidget(params_.plt3DHOMRow.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt3DHOMCol.label(), r, 0);
    grid->addWidget(params_.plt3DHOMCol.lowerEdit(), r, 1);
    grid->addWidget(params_.plt3DHOMCol.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt3DHOMVal.label(), r, 0);
    grid->addWidget(params_.plt3DHOMVal.lowerEdit(), r, 1);
    grid->addWidget(params_.plt3DHOMVal.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt3DHOMColorMap.label(), r, 0);
    grid->addWidget(params_.plt3DHOMColorMap.combo(), r, 1, 1, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// buildPLT3DCDLTab
// ============================================================
QWidget *AppWindow::buildPLT3DCDLTab() const {
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(params_.plt3DCDLRow.label(), r, 0);
    grid->addWidget(params_.plt3DCDLRow.lowerEdit(), r, 1);
    grid->addWidget(params_.plt3DCDLRow.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt3DCDLCol.label(), r, 0);
    grid->addWidget(params_.plt3DCDLCol.lowerEdit(), r, 1);
    grid->addWidget(params_.plt3DCDLCol.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt3DCDLVal.label(), r, 0);
    grid->addWidget(params_.plt3DCDLVal.lowerEdit(), r, 1);
    grid->addWidget(params_.plt3DCDLVal.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt3DCDLColorMap.label(), r, 0);
    grid->addWidget(params_.plt3DCDLColorMap.combo(), r, 1, 1, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// buildPLT2DHOMTab
// ============================================================
QWidget *AppWindow::buildPLT2DHOMTab() const {
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(params_.plt2DHOMDist.label(), r, 0);
    grid->addWidget(params_.plt2DHOMDist.lowerEdit(), r, 1);
    grid->addWidget(params_.plt2DHOMDist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt2DHOMWS.label(), r, 0);
    grid->addWidget(params_.plt2DHOMWS.lowerEdit(), r, 1);
    grid->addWidget(params_.plt2DHOMWS.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt2DHOMCNR.label(), r, 0);
    grid->addWidget(params_.plt2DHOMCNR.lowerEdit(), r, 1);
    grid->addWidget(params_.plt2DHOMCNR.upperEdit(), r, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// buildPLT2DCDLTab
// ============================================================
QWidget *AppWindow::buildPLT2DCDLTab() const {
    auto *item = new QWidget;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    int r = 0;
    grid->addWidget(params_.plt2DCDLDist.label(), r, 0);
    grid->addWidget(params_.plt2DCDLDist.lowerEdit(), r, 1);
    grid->addWidget(params_.plt2DCDLDist.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt2DCDLWS.label(), r, 0);
    grid->addWidget(params_.plt2DCDLWS.lowerEdit(), r, 1);
    grid->addWidget(params_.plt2DCDLWS.upperEdit(), r, 2);
    ++r;
    grid->addWidget(params_.plt2DCDLCNR.label(), r, 0);
    grid->addWidget(params_.plt2DCDLCNR.lowerEdit(), r, 1);
    grid->addWidget(params_.plt2DCDLCNR.upperEdit(), r, 2);
    vLayout->addLayout(grid);
    vLayout->addStretch();
    return item;
}

// ============================================================
// connectPLT3DHOM — HOM 3D 功率谱范围 / 颜色图联动
// ============================================================
void AppWindow::connectPLT3DHOM() {
    const auto updateColRow = [this] {
        hom3DChart_->setColRowRange(params_.plt3DHOMCol.lower(), params_.plt3DHOMCol.upper(),
                                    params_.plt3DHOMRow.lower(), params_.plt3DHOMRow.upper());
    };
    const auto updateVal = [this] {
        hom3DChart_->setValRange(params_.plt3DHOMVal.lower(), params_.plt3DHOMVal.upper());
    };
    const auto updateCMap = [this] {
        hom3DChart_->setColorMap(
            const_cast<vtkLookupTable *>(params_.plt3DHOMColorMap.getLut()));
    };

    connect(&params_.plt3DHOMCol, &IntRangeForLineEdit::rangeEdited, this, updateColRow);
    connect(&params_.plt3DHOMRow, &IntRangeForLineEdit::rangeEdited, this, updateColRow);
    connect(&params_.plt3DHOMVal, &Int64RangeForLineEdit::rangeEdited, this, updateVal);
    connect(&params_.plt3DHOMColorMap, &ColorMapListForComboBox::colorMapChanged, this, updateCMap);
}

// ============================================================
// connectPLT3DCDL — CDL 3D 功率谱范围 / 颜色图联动
// ============================================================
void AppWindow::connectPLT3DCDL() {
    const auto updateColRow = [this] {
        cdl3DChart_->setColRowRange(params_.plt3DCDLCol.lower(), params_.plt3DCDLCol.upper(),
                                    params_.plt3DCDLRow.lower(), params_.plt3DCDLRow.upper());
    };
    const auto updateVal = [this] {
        cdl3DChart_->setValRange(params_.plt3DCDLVal.lower(), params_.plt3DCDLVal.upper());
    };
    const auto updateCMap = [this] {
        cdl3DChart_->setColorMap(
            const_cast<vtkLookupTable *>(params_.plt3DCDLColorMap.getLut()));
    };

    connect(&params_.plt3DCDLCol, &IntRangeForLineEdit::rangeEdited, this, updateColRow);
    connect(&params_.plt3DCDLRow, &IntRangeForLineEdit::rangeEdited, this, updateColRow);
    connect(&params_.plt3DCDLVal, &Int64RangeForLineEdit::rangeEdited, this, updateVal);
    connect(&params_.plt3DCDLColorMap, &ColorMapListForComboBox::colorMapChanged, this, updateCMap);
}

// ============================================================
// connectPLT2DHOM — HOM 2D 风速/CNR 范围联动
// ============================================================
void AppWindow::connectPLT2DHOM() {
    const auto updateDist = [this] {
        hom2DChart_->setDistRange(params_.plt2DHOMDist.lower(), params_.plt2DHOMDist.upper());
    };
    const auto updateWS = [this] {
        hom2DChart_->setWSRange(params_.plt2DHOMWS.lower(), params_.plt2DHOMWS.upper());
    };
    const auto updateCNR = [this] {
        hom2DChart_->setCNRRange(params_.plt2DHOMCNR.lower(), params_.plt2DHOMCNR.upper());
    };

    connect(&params_.plt2DHOMDist, &IntRangeForLineEdit::rangeEdited, this, updateDist);
    connect(&params_.plt2DHOMWS, &IntRangeForLineEdit::rangeEdited, this, updateWS);
    connect(&params_.plt2DHOMCNR, &IntRangeForLineEdit::rangeEdited, this, updateCNR);
}

// ============================================================
// connectPLT2DCDL — CDL 2D 风速/CNR 范围联动
// ============================================================
void AppWindow::connectPLT2DCDL() {
    const auto updateDist = [this] {
        cdl2DChart_->setDistRange(params_.plt2DCDLDist.lower(), params_.plt2DCDLDist.upper());
    };
    const auto updateWS = [this] {
        cdl2DChart_->setWSRange(params_.plt2DCDLWS.lower(), params_.plt2DCDLWS.upper());
    };
    const auto updateCNR = [this] {
        cdl2DChart_->setCNRRange(params_.plt2DCDLCNR.lower(), params_.plt2DCDLCNR.upper());
    };

    connect(&params_.plt2DCDLDist, &IntRangeForLineEdit::rangeEdited, this, updateDist);
    connect(&params_.plt2DCDLWS, &IntRangeForLineEdit::rangeEdited, this, updateWS);
    connect(&params_.plt2DCDLCNR, &IntRangeForLineEdit::rangeEdited, this, updateCNR);
}
