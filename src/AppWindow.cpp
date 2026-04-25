#include "AppWindow.h"
#include "Widgets/DetachableTabWidget.h"
#include <QCheckBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QStatusBar>
#include <QVBoxLayout>

// ============================================================
// 构造函数
// ============================================================
AppWindow::AppWindow(QWidget *parent)
    : QMainWindow(parent) {
    setWindowTitle(tr("LiDAR 数据采集系统 V7"));

    // ── 中央图表 Tab（占位符）────────────────────────────────────
    chartTab_ = new DetachableTabWidget(this);
    chartTab_->addDetachedTab(new DetachableTabItem, tr("HOM 功率谱 3D"));
    chartTab_->addDetachedTab(new DetachableTabItem, tr("CDL 功率谱 3D"));
    chartTab_->addDetachedTab(new DetachableTabItem, tr("HOM 风速 2D"));
    chartTab_->addDetachedTab(new DetachableTabItem, tr("CDL 风速 2D"));
    setCentralWidget(chartTab_);

    // ── 左侧 Dock：DAQ（上）/ PTZ（下）──────────────────────────
    daqDock_ = new DetachableDock(tr("DAQ"), this);
    buildDAQNetworkTab(daqDock_->tabWidget());
    buildDAQParamsTab(daqDock_->tabWidget());
    buildDAQTestTab(daqDock_->tabWidget());
    addDockWidget(Qt::LeftDockWidgetArea, daqDock_);

    ptzDock_ = new DetachableDock(tr("PTZ"), this);
    buildPTZSerialTab(ptzDock_->tabWidget());
    buildPTZParamsTab(ptzDock_->tabWidget());
    buildPTZTestTab(ptzDock_->tabWidget());
    addDockWidget(Qt::LeftDockWidgetArea, ptzDock_);

    splitDockWidget(daqDock_, ptzDock_, Qt::Vertical);

    // ── 右侧 Dock：RUN（上）/ PLT 3D（中）/ PLT 2D（下）────────
    runDock_ = new DetachableDock(tr("采集模式"), this);
    buildRUNFixedAxisTab(runDock_->tabWidget());
    buildRUNOffsetFourTab(runDock_->tabWidget());
    buildRUNManualFourTab(runDock_->tabWidget());
    addDockWidget(Qt::RightDockWidgetArea, runDock_);

    plt3DDock_ = new DetachableDock(tr("3D 参数"), this);
    buildPLT3DHOMTab(plt3DDock_->tabWidget());
    buildPLT3DCDLTab(plt3DDock_->tabWidget());

    plt2DDock_ = new DetachableDock(tr("2D 参数"), this);
    buildPLT2DHOMTab(plt2DDock_->tabWidget());
    buildPLT2DCDLTab(plt2DDock_->tabWidget());

    splitDockWidget(runDock_, plt3DDock_, Qt::Vertical);
    splitDockWidget(plt3DDock_, plt2DDock_, Qt::Vertical);

    // ── 状态栏 ────────────────────────────────────────────────────
    auto *sb = statusBar();
    sb->addWidget(params_.statusBar.daqNetworkLabel());
    sb->addWidget(params_.statusBar.ptzSerialLabel());
    sb->addPermanentWidget(params_.statusBar.daqReceiveBar());
    sb->addPermanentWidget(params_.statusBar.ptzReceiveBar());
    sb->addPermanentWidget(params_.statusBar.messageBar());
}

// ============================================================
// buildDAQNetworkTab
// ============================================================
DetachableTabItem *AppWindow::buildDAQNetworkTab(DetachableTabWidget *owner) {
    btnDAQConnect_ = new QPushButton(tr("连接设备"));
    btnDAQDisconnect_ = new QPushButton(tr("断开连接"));
    btnDAQDisconnect_->setEnabled(false);

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.networkInterface.label(), params_.networkInterface.combo());
    form->addRow(params_.hostIPv4.label(), params_.hostIPv4.edit());
    form->addRow(params_.hostPort.label(), params_.hostPort.edit());
    form->addRow(params_.deviceMAC.label(), params_.deviceMAC.edit());
    form->addRow(params_.deviceIPv4.label(), params_.deviceIPv4.edit());
    form->addRow(params_.devicePort.label(), params_.devicePort.edit());
    form->addRow(btnDAQConnect_);
    form->addRow(btnDAQDisconnect_);
    owner->addDetachedTab(item, tr("网络"));
    return item;
}

// ============================================================
// buildDAQParamsTab
// ============================================================
DetachableTabItem *AppWindow::buildDAQParamsTab(DetachableTabWidget *owner) {
    btnDAQSendParams_ = new QPushButton(tr("发送参数"));

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.gain.label(), params_.gain.edit());
    form->addRow(params_.maxValue.label(), params_.maxValue.edit());
    form->addRow(params_.acqDuration.label(), params_.acqDuration.edit());
    form->addRow(btnDAQSendParams_);
    owner->addDetachedTab(item, tr("采集参数"));
    return item;
}

// ============================================================
// buildDAQTestTab
// ============================================================
DetachableTabItem *AppWindow::buildDAQTestTab(DetachableTabWidget *owner) {
    chkDAQTestSave_ = new QCheckBox(tr("保存数据"));
    btnDAQTestStart_ = new QPushButton(tr("开始采集"));
    btnDAQTestStop_ = new QPushButton(tr("停止采集"));
    btnDAQTestStop_->setEnabled(false);

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.testDuration.label(), params_.testDuration.edit());
    form->addRow(chkDAQTestSave_);
    form->addRow(btnDAQTestStart_);
    form->addRow(btnDAQTestStop_);
    owner->addDetachedTab(item, tr("采集测试"));
    return item;
}

// ============================================================
// buildPTZSerialTab
// ============================================================
DetachableTabItem *AppWindow::buildPTZSerialTab(DetachableTabWidget *owner) {
    btnPTZConnect_ = new QPushButton(tr("连接串口"));
    btnPTZDisconnect_ = new QPushButton(tr("断开串口"));
    btnPTZDisconnect_->setEnabled(false);

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.serialPort.label(), params_.serialPort.combo());
    form->addRow(params_.baudRate.label(), params_.baudRate.combo());
    form->addRow(params_.dataBits.label(), params_.dataBits.combo());
    form->addRow(params_.stopBits.label(), params_.stopBits.combo());
    form->addRow(params_.parity.label(), params_.parity.combo());
    form->addRow(btnPTZConnect_);
    form->addRow(btnPTZDisconnect_);
    owner->addDetachedTab(item, tr("串口"));
    return item;
}

// ============================================================
// buildPTZParamsTab
// ============================================================
DetachableTabItem *AppWindow::buildPTZParamsTab(DetachableTabWidget *owner) {
    btnPTZSetPreset_ = new QPushButton(tr("设置预置位"));
    btnPTZRecallPreset_ = new QPushButton(tr("调用预置位"));
    btnPTZSelfCheckOn_ = new QPushButton(tr("自检 开"));
    btnPTZSelfCheckOff_ = new QPushButton(tr("自检 关"));
    btnPTZAngleRealtime_ = new QPushButton(tr("角度实时上报"));
    btnPTZAngleQuery_ = new QPushButton(tr("角度单次查询"));
    btnPTZQueryH_ = new QPushButton(tr("查询水平角"));
    btnPTZQueryV_ = new QPushButton(tr("查询垂直角"));

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.preset.label(), params_.preset.edit());
    form->addRow(btnPTZSetPreset_, btnPTZRecallPreset_);
    form->addRow(btnPTZSelfCheckOn_, btnPTZSelfCheckOff_);
    form->addRow(btnPTZAngleRealtime_, btnPTZAngleQuery_);
    form->addRow(btnPTZQueryH_, btnPTZQueryV_);
    owner->addDetachedTab(item, tr("电机参数"));
    return item;
}

// ============================================================
// buildPTZTestTab — 保持 QVBoxLayout（含九宫格）
// ============================================================
DetachableTabItem *AppWindow::buildPTZTestTab(DetachableTabWidget *owner) {
    auto *item = new DetachableTabItem;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);

    // ── 九宫格 ────────────────────────────────────────────────────
    auto makeBtn = [](const QString &label) -> QPushButton * {
        auto *b = new QPushButton(label);
        b->setFixedSize(52, 40);
        return b;
    };
    btnPTZLeftUp_ = makeBtn(QStringLiteral("↖"));
    btnPTZUp_ = makeBtn(QStringLiteral("↑"));
    btnPTZRightUp_ = makeBtn(QStringLiteral("↗"));
    btnPTZLeft_ = makeBtn(QStringLiteral("←"));
    btnPTZStop_ = makeBtn(QStringLiteral("■"));
    btnPTZRight_ = makeBtn(QStringLiteral("→"));
    btnPTZLeftDown_ = makeBtn(QStringLiteral("↙"));
    btnPTZDown_ = makeBtn(QStringLiteral("↓"));
    btnPTZRightDown_ = makeBtn(QStringLiteral("↘"));

    auto *gridWidget = new QWidget(item);
    auto *gridLayout = new QGridLayout(gridWidget);
    gridLayout->setSpacing(4);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->addWidget(btnPTZLeftUp_, 0, 0);
    gridLayout->addWidget(btnPTZUp_, 0, 1);
    gridLayout->addWidget(btnPTZRightUp_, 0, 2);
    gridLayout->addWidget(btnPTZLeft_, 1, 0);
    gridLayout->addWidget(btnPTZStop_, 1, 1);
    gridLayout->addWidget(btnPTZRight_, 1, 2);
    gridLayout->addWidget(btnPTZLeftDown_, 2, 0);
    gridLayout->addWidget(btnPTZDown_, 2, 1);
    gridLayout->addWidget(btnPTZRightDown_, 2, 2);
    vLayout->addWidget(gridWidget, 0, Qt::AlignCenter);

    // ── 速度滑块 + 角度输入 ──────────────────────────────────────
    auto *form = new QFormLayout;
    form->addRow(params_.ptzHSpeed.label(), params_.ptzHSpeed.slider());
    form->addRow(params_.ptzVSpeed.label(), params_.ptzVSpeed.slider());
    form->addRow(params_.ptzHAngle.label(), params_.ptzHAngle.edit());
    form->addRow(params_.ptzVAngle.label(), params_.ptzVAngle.edit());
    vLayout->addLayout(form);

    // ── 测试控制 ──────────────────────────────────────────────────
    btnPTZTestStart_ = new QPushButton(tr("开始运动测试"));
    btnPTZTestStop_ = new QPushButton(tr("停止运动测试"));
    btnPTZTestStop_->setEnabled(false);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(btnPTZTestStart_);
    btnRow->addWidget(btnPTZTestStop_);
    vLayout->addLayout(btnRow);
    vLayout->addStretch();

    owner->addDetachedTab(item, tr("云台测试"));
    return item;
}

// ============================================================
// buildRUNFixedAxisTab
// ============================================================
DetachableTabItem *AppWindow::buildRUNFixedAxisTab(DetachableTabWidget *owner) {
    btnRUNFixedStart_ = new QPushButton(tr("开始采集"));
    btnRUNFixedStop_ = new QPushButton(tr("停止采集"));
    btnRUNFixedStop_->setEnabled(false);

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.fixedHAngle.label(), params_.fixedHAngle.edit());
    form->addRow(params_.fixedVAngle.label(), params_.fixedVAngle.edit());
    form->addRow(params_.fixedDuration.label(), params_.fixedDuration.edit());
    form->addRow(btnRUNFixedStart_);
    form->addRow(btnRUNFixedStop_);
    owner->addDetachedTab(item, tr("定轴采集"));
    return item;
}

// ============================================================
// buildRUNOffsetFourTab
// ============================================================
DetachableTabItem *AppWindow::buildRUNOffsetFourTab(DetachableTabWidget *owner) {
    btnRUNOffsetStart_ = new QPushButton(tr("开始采集"));
    btnRUNOffsetStop_ = new QPushButton(tr("停止采集"));
    btnRUNOffsetStop_->setEnabled(false);

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.offsetFourOffset.label(), params_.offsetFourOffset.edit());
    form->addRow(params_.offsetFourH1.label(), params_.offsetFourH1.edit());
    form->addRow(params_.offsetFourH2.label(), params_.offsetFourH2.edit());
    form->addRow(params_.offsetFourH3.label(), params_.offsetFourH3.edit());
    form->addRow(params_.offsetFourH4.label(), params_.offsetFourH4.edit());
    form->addRow(params_.offsetFourVAngle.label(), params_.offsetFourVAngle.edit());
    form->addRow(params_.offsetFourDuration.label(), params_.offsetFourDuration.edit());
    form->addRow(btnRUNOffsetStart_);
    form->addRow(btnRUNOffsetStop_);
    owner->addDetachedTab(item, tr("偏移四轴"));
    return item;
}

// ============================================================
// buildRUNManualFourTab
// ============================================================
DetachableTabItem *AppWindow::buildRUNManualFourTab(DetachableTabWidget *owner) {
    btnRUNManualStart_ = new QPushButton(tr("开始采集"));
    btnRUNManualStop_ = new QPushButton(tr("停止采集"));
    btnRUNManualStop_->setEnabled(false);

    auto *item = new DetachableTabItem;
    auto *form = new QFormLayout(item);
    form->addRow(params_.manualFourH1.label(), params_.manualFourH1.edit());
    form->addRow(params_.manualFourH2.label(), params_.manualFourH2.edit());
    form->addRow(params_.manualFourH3.label(), params_.manualFourH3.edit());
    form->addRow(params_.manualFourH4.label(), params_.manualFourH4.edit());
    form->addRow(params_.manualFourVAngle.label(), params_.manualFourVAngle.edit());
    form->addRow(params_.manualFourDuration.label(), params_.manualFourDuration.edit());
    form->addRow(btnRUNManualStart_);
    form->addRow(btnRUNManualStop_);
    owner->addDetachedTab(item, tr("手动四轴"));
    return item;
}

// ============================================================
// 公共辅助：PLT Tab 表头
// ============================================================
static void addRangeHeader(QGridLayout *grid, int row) {
    auto makeHeader = [](const QString &text) {
        auto *lbl = new QLabel(text);
        QFont f = lbl->font();
        f.setBold(true);
        lbl->setFont(f);
        lbl->setAlignment(Qt::AlignCenter);
        return lbl;
    };
    grid->addWidget(makeHeader(QObject::tr("参数")), row, 0);
    grid->addWidget(makeHeader(QObject::tr("最小值")), row, 1);
    grid->addWidget(makeHeader(QObject::tr("最大值")), row, 2);
}

// ============================================================
// buildPLT3DHOMTab
// ============================================================
DetachableTabItem *AppWindow::buildPLT3DHOMTab(DetachableTabWidget *owner) {
    auto *item = new DetachableTabItem;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    addRangeHeader(grid, 0);
    int r = 1;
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
    owner->addDetachedTab(item, tr("HOM 3D 参数"));
    return item;
}

// ============================================================
// buildPLT3DCDLTab
// ============================================================
DetachableTabItem *AppWindow::buildPLT3DCDLTab(DetachableTabWidget *owner) {
    auto *item = new DetachableTabItem;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    addRangeHeader(grid, 0);
    int r = 1;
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
    owner->addDetachedTab(item, tr("CDL 3D 参数"));
    return item;
}

// ============================================================
// buildPLT2DHOMTab
// ============================================================
DetachableTabItem *AppWindow::buildPLT2DHOMTab(DetachableTabWidget *owner) {
    auto *item = new DetachableTabItem;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    addRangeHeader(grid, 0);
    int r = 1;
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
    owner->addDetachedTab(item, tr("HOM 2D 参数"));
    return item;
}

// ============================================================
// buildPLT2DCDLTab
// ============================================================
DetachableTabItem *AppWindow::buildPLT2DCDLTab(DetachableTabWidget *owner) {
    auto *item = new DetachableTabItem;
    auto *vLayout = new QVBoxLayout(item);
    vLayout->setContentsMargins(8, 8, 8, 8);
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    addRangeHeader(grid, 0);
    int r = 1;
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
    owner->addDetachedTab(item, tr("CDL 2D 参数"));
    return item;
}
