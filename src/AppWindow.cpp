#include "AppWindow.h"
#include <QCheckBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSlider>
#include <QToolButton>
#include <QStatusBar>
#include <QTabWidget>

// ============================================================
// 构造函数
// ============================================================
AppWindow::AppWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(tr("LiDAR 数据采集系统 V7"));

    // ── 中央图表 Tab（占位符）─────────────────────────────────────────────────────
    const auto chartTab_ = new QTabWidget();
    chartTab_->addTab(new QWidget, "HOM 功率谱 3D");
    chartTab_->addTab(new QWidget, "CDL 功率谱 3D");
    chartTab_->addTab(new QWidget, "HOM 风速|CNR");
    chartTab_->addTab(new QWidget, "CDL 风速|CNR");
    QMainWindow::setCentralWidget(chartTab_);

    {
        // ── 左侧 Dock：DAQ（上）────────────────────────────────────────────────────
        const auto daqConfigTab_ = new QTabWidget();
        daqConfigTab_->addTab(buildDAQNetworkTab(), "网络配置");
        daqConfigTab_->addTab(buildDAQParamsTab(), "采集参数");
        daqConfigTab_->addTab(buildDAQTestTab(), "采集测试");
        const auto daqDock_ = new QDockWidget("数采配置面板");
        daqDock_->setWidget(daqConfigTab_);
        QMainWindow::addDockWidget(Qt::LeftDockWidgetArea, daqDock_);

        // ── 左侧 Dock：PTZ（下）────────────────────────────────────────────────────
        const auto ptzControlTab_ = new QTabWidget();
        ptzControlTab_->addTab(buildPTZSerialTab(), "串口配置");
        ptzControlTab_->addTab(buildPTZParamsTab(), "云台参数");
        ptzControlTab_->addTab(buildPTZTestTab(), "云台测试");
        const auto ptzDock_ = new QDockWidget("云台控制面板");
        ptzDock_->setWidget(ptzControlTab_);
        QMainWindow::addDockWidget(Qt::LeftDockWidgetArea, ptzDock_);

        // ── 初始化UI排列────────────────────────────────────────────────────────────
        splitDockWidget(daqDock_, ptzDock_, Qt::Vertical);
    }
    {
        // ── 右侧 Dock：RUN（上）────────────────────────────────────────────────────
        const auto runTab_ = new QTabWidget();
        runTab_->addTab(buildRUNFixedAxisTab(), "定轴采集");
        runTab_->addTab(buildRUNOffsetFourTab(), "等距四轴采集");
        runTab_->addTab(buildRUNManualFourTab(), "自定四轴采集");
        const auto runDock_ = new QDockWidget("采集运行面板");
        runDock_->setWidget(runTab_);
        QMainWindow::addDockWidget(Qt::RightDockWidgetArea, runDock_);

        // ── 右侧 Dock：PLT 3D（中）─────────────────────────────────────────────────
        const auto plt3DTab_ = new QTabWidget();
        plt3DTab_->addTab(buildPLT3DHOMTab(), "HOM功率谱");
        plt3DTab_->addTab(buildPLT3DCDLTab(), "CDL功率谱");
        const auto plt3DDock_ = new QDockWidget("功率谱 图表设置");
        plt3DDock_->setWidget(plt3DTab_);
        QMainWindow::addDockWidget(Qt::RightDockWidgetArea, plt3DDock_);

        // ── 右侧 Dock：PLT 2D（下）─────────────────────────────────────────────────
        const auto plt2DTab_ = new QTabWidget();
        plt2DTab_->addTab(buildPLT2DHOMTab(), "HOM风速|CNR");
        plt2DTab_->addTab(buildPLT2DCDLTab(), "CDL风速|CNR");
        const auto plt2DDock_ = new QDockWidget("风速|CNR 图表设置");
        plt2DDock_->setWidget(plt2DTab_);
        QMainWindow::addDockWidget(Qt::RightDockWidgetArea, plt2DDock_);

        // ── 初始化UI排列────────────────────────────────────────────────────────────
        splitDockWidget(runDock_, plt3DDock_, Qt::Vertical);
        splitDockWidget(plt3DDock_, plt2DDock_, Qt::Vertical);
    }
    {
        // ── 状态栏 ────────────────────────────────────────────────────────────────
        const auto statusHBox_ = new QHBoxLayout();
        statusHBox_->addWidget(params_.statusBar.daqNetworkLabel());
        statusHBox_->addWidget(params_.statusBar.ptzSerialLabel());
        statusHBox_->addWidget(params_.statusBar.daqReceiveBar());
        statusHBox_->addWidget(params_.statusBar.ptzReceiveBar());
        statusHBox_->addWidget(params_.statusBar.messageBar());
        const auto statusDock_ = new QDockWidget("2D 参数");
        statusDock_->setLayout(statusHBox_);
        addDockWidget(Qt::BottomDockWidgetArea, statusDock_);
    }

    // ════════════════════════════════════════════════════════════
    // PTZManager 信号连接
    // ════════════════════════════════════════════════════════════
    // ── 串口连接 ──────────────────────────────────────────────
    connect(uiStore.btnPTZConnect_, &QPushButton::clicked, this, [this] {
        ptzManager_.connectToDevice(params_.serialPort.value(), params_.baudRate.value(),
                                    params_.dataBits.value(), params_.stopBits.value(), params_.parity.value());
    });
    connect(uiStore.btnPTZDisconnect_, &QPushButton::clicked, this, [this] {
        ptzManager_.disconnectFromDevice();
    });

    // ── 电机参数 ──────────────────────────────────────────────
    connect(uiStore.btnPTZSetPreset_, &QPushButton::clicked, this, [this] {
        ptzManager_.setPresetting(params_.preset.value());
    });
    connect(uiStore.btnPTZRecallPreset_, &QPushButton::clicked, this, [this] {
        ptzManager_.recallPresetting(params_.preset.value());
    });
    connect(uiStore.btnPTZSelfCheckOn_, &QPushButton::clicked, this, [this] {
        ptzManager_.setDeviceSelfCheck();
    });
    connect(uiStore.btnPTZSelfCheckOff_, &QPushButton::clicked, this, [this] {
        ptzManager_.recallDeviceSelfCheck();
    });
    connect(uiStore.btnPTZAngleRealtime_, &QPushButton::clicked, this, [this] {
        ptzManager_.angleRealTransBack();
    });
    connect(uiStore.btnPTZAngleQuery_, &QPushButton::clicked, this, [this] {
        ptzManager_.angleManualTransBack();
    });
    connect(uiStore.btnPTZQueryH_, &QPushButton::clicked, this, [this] {
        ptzManager_.queryLongitude();
    });
    connect(uiStore.btnPTZQueryV_, &QPushButton::clicked, this, [this] {
        ptzManager_.queryLatitude();
    });

    // ── 九宫格方向测试 ────────────────────────────────────────
    const auto makeDirectionTest = [this](const QPointer<QToolButton> &btn, const PTZSerialPort::Direction dir) {
        connect(btn, &QToolButton::pressed, this, [this, dir] {
            ptzManager_.startDirecTest(dir, static_cast<quint8>(params_.ptzHSpeed.value()),
                                  static_cast<quint8>(params_.ptzVSpeed.value()));
        });
        connect(btn, &QToolButton::released, this, [this] { ptzManager_.stopTest(); });
    };

    makeDirectionTest(uiStore.btnPTZLeftUp_, PTZSerialPort::Direction::LeftUp);
    makeDirectionTest(uiStore.btnPTZUp_, PTZSerialPort::Direction::Up);
    makeDirectionTest(uiStore.btnPTZRightUp_, PTZSerialPort::Direction::RightUp);
    makeDirectionTest(uiStore.btnPTZLeft_, PTZSerialPort::Direction::Left);
    makeDirectionTest(uiStore.btnPTZRight_, PTZSerialPort::Direction::Right);
    makeDirectionTest(uiStore.btnPTZLeftDown_, PTZSerialPort::Direction::LeftDown);
    makeDirectionTest(uiStore.btnPTZDown_, PTZSerialPort::Direction::Down);
    makeDirectionTest(uiStore.btnPTZRightDown_, PTZSerialPort::Direction::RightDown);

    // ── 角度测试（goto angle）─────────────────────────────────
    connect(uiStore.btnPTZTestStart_, &QPushButton::clicked, this, [this] {
        ptzManager_.startTest(static_cast<double>(params_.ptzHAngle.value()),
                              static_cast<double>(params_.ptzVAngle.value()));
    });
    connect(uiStore.btnPTZTestStop_, &QPushButton::clicked, this, [this] {
        ptzManager_.stopTest();
    });

    // ── 居中停止 ──────────────────────────────────────────────
    connect(uiStore.btnPTZStop_, &QToolButton::clicked, this, [this] { ptzManager_.stopTest(); });
}

// ============================================================
// buildDAQNetworkTab
// ============================================================
QWidget *AppWindow::buildDAQNetworkTab() const {
    uiStore.btnDAQDisconnect_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.networkInterface.label(), params_.networkInterface.combo());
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
    uiStore.btnDAQTestStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
    form->addRow(params_.testDuration.label(), params_.testDuration.edit());
    form->addRow(uiStore.chkDAQTestSave_);
    form->addRow(uiStore.btnDAQTestStart_);
    form->addRow(uiStore.btnDAQTestStop_);
    return item;
}

// ============================================================
// buildPTZSerialTab
// ============================================================
QWidget *AppWindow::buildPTZSerialTab() const {
    uiStore.btnPTZDisconnect_->setEnabled(false);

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
    auto *form = new QFormLayout(item);
    form->addRow(params_.preset.label(), params_.preset.edit());
    form->addRow(uiStore.btnPTZSetPreset_, uiStore.btnPTZRecallPreset_);
    form->addRow(uiStore.btnPTZSelfCheckOn_, uiStore.btnPTZSelfCheckOff_);
    form->addRow(uiStore.btnPTZAngleRealtime_, uiStore.btnPTZAngleQuery_);
    form->addRow(uiStore.btnPTZQueryH_, uiStore.btnPTZQueryV_);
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
    return item;
}

// ============================================================
// buildRUNManualFourTab
// ============================================================
QWidget *AppWindow::buildRUNManualFourTab() const {
    uiStore.btnRUNManualStop_->setEnabled(false);

    auto *item = new QWidget;
    auto *form = new QFormLayout(item);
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
