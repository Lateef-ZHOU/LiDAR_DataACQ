#pragma once
#include <functional>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QTabWidget>
#include <QWidget>
#include "AppConfig.h" // AppConfig 读取权收紧到本类：用于填各 Dock 的 Config 契约
#include "DAQDock.h"
#include "GMBDock.h"
#include "QCP2DBase.h"
#include "RUNDock.h"
#include "RUNManager/RUNManager.h"
#include "VTKTab.h"
#include "Widgets/AppStatusBar.h"
#include "WindBarbChart.h"

// ============================================================
// AppWindow — 主窗口（纯头实现：只负责中央图表区 + 把三个 Dock 摆好 + 状态栏）
//
// 绘图控件各 IS-A QWidget = 图 + 底部控件条（VTKTab / QCP2DBase / WindBarbChart，自持参数、自连信号）。
// AppWindow 只把 6 张图摆进中央 Tab、把三个输入 Dock 摆到两侧，**不再 build*Tab / connect***。
//
// 分层：3D 的下层数据引擎 VTK3DController 已下沉到 runManager_ 的 processor_（Processor 喂它、借 worker
// 裁剪）；上层 VTKTab 只按引用装配那个控制器。2D / 风羽图无独立控制器，整张图仍由本层拥有、按引用喂。
//
// 成员声明序 = 构造序（析构逆序，被依赖者后亡）：
//   statusBar_  最先构造、最后亡（各模块/Dock 的 showMsg_ 都引用它）
//   showMsg_    状态栏消息回调（绘图参数构造 + 转给 processor_ 造 3D 控制器都要用）
//   2D / 风羽图 4 张图（runManager_ 按引用拿去当数据汇：updateWS/appendColumn）
//   runManager_ 收 statusBar_ + showMsg_ + 4 张图（内部 processor_ 造出两路 3D 控制器）
//   hom3D_/cdl3D_（VTKTab）在 runManager_ 之后，按引用拿 processor_ 的控制器装配
//   daq/ptz/runDock_ 收 statusBar_ + runManager_（跨层按钮→设备/采集 的 PMF 接线在各 Dock 内）
// ============================================================
class AppWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit AppWindow(QWidget *parent = nullptr) : QMainWindow(parent)
    {
        setWindowTitle("LiDAR 数据采集系统 V7.00");

        // ── 中央图表 Tab（6 个绘图模块，各含图 + 底部控件条）──
        {
            const auto chartTab = new QTabWidget();
            chartTab->setUsesScrollButtons(false);
            chartTab->setElideMode(Qt::ElideNone);
            chartTab->addTab(&hom3D_, "HOM 功率谱 3D");
            chartTab->addTab(&cdl3D_, "CDL 功率谱 3D");
            chartTab->addTab(&hom2D_, "HOM 风速 | CNR");
            chartTab->addTab(&cdl2D_, "CDL 风速 | CNR");
            chartTab->addTab(&homBarb_, "HOM 风羽图");
            chartTab->addTab(&cdlBarb_, "CDL 风羽图");
            setCentralWidget(chartTab);
        }

        // ── 左侧：DAQ（上）/ GMB（下）──────────────────────────────
        addDockWidget(Qt::LeftDockWidgetArea, &daqDock_);
        addDockWidget(Qt::LeftDockWidgetArea, &ptzDock_);
        splitDockWidget(&daqDock_, &ptzDock_, Qt::Vertical);

        // ── 右侧：RUN（绘图设置已并入中央各模块，右侧只剩采集控制）──
        addDockWidget(Qt::RightDockWidgetArea, &runDock_);

        // ── 状态栏 ────────────────────────────────────────────────
        {
            auto *statusContainer = new QWidget();
            const auto statusHBox = new QHBoxLayout(statusContainer);
            statusHBox->setContentsMargins(4, 0, 4, 0);
            statusHBox->setSpacing(4);
            statusHBox->addWidget(statusBar_.daqNetworkLabel());
            statusHBox->addWidget(statusBar_.ptzSerialLabel());
            statusHBox->addWidget(statusBar_.daqReceiveBar());
            statusHBox->addWidget(statusBar_.ptzReceiveBar());
            statusHBox->addWidget(statusBar_.messageBar(), 1);
            statusContainer->setFixedHeight(statusContainer->sizeHint().height());

            const auto statusDock = new QDockWidget("状态栏");
            statusDock->setWidget(statusContainer);
            statusDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
            addDockWidget(Qt::BottomDockWidgetArea, statusDock);
        }

        // Frame 通路（FrameProcessor → FrameSaver / widgets）全在 RUNManager 拥有的子树里
        // 直接函数调用走完，AppWindow 不参与。
    }

    ~AppWindow() override = default;

private:
    static constexpr int kBarbMaxColumns = 8640; // 风羽图时间窗容量（≈24h @ 10s/列）

    AppStatusBar statusBar_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = statusBar_](const QString &msg) { s.showMessage(msg); };

    // ── 绘图模块（各 = 图 + 底部控件条，自包含）。2D / 风羽图由本层拥有；3D 只余 VTKTab（见 runManager_
    //    之后）——其下层控制器改由 runManager_ 的 processor_ 拥有，本类按引用装配 ──
    QCP2DBase hom2D_{
        {AppConfig::DataProcessConfig::homSpecDbin, AppConfig::DataProcessConfig::homDBinDist},
        AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax,
        AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax,
        AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax, showMsg_};
    QCP2DBase cdl2D_{
        {AppConfig::DataProcessConfig::cdlSpecDbin, AppConfig::DataProcessConfig::cdlDBinDist},
        AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax,
        AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax,
        AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax, showMsg_};
    WindBarbChart homBarb_{
        {AppConfig::DataProcessConfig::homSpecDbin, kBarbMaxColumns},
        AppConfig::PLT2DHOM::distMax, AppConfig::DataProcessConfig::homSpecDbin,
        AppConfig::DataProcessConfig::homSpecDbin, showMsg_};
    WindBarbChart cdlBarb_{
        {AppConfig::DataProcessConfig::cdlSpecDbin, kBarbMaxColumns},
        AppConfig::PLT2DCDL::distMax, 100, AppConfig::DataProcessConfig::cdlSpecDbin, showMsg_};

    RUNManager runManager_{statusBar_, showMsg_, hom2D_, cdl2D_, homBarb_, cdlBarb_, this};

    // ── 3D 的 VTKTab（上层 UI）：在 runManager_ 之后构造，按引用拿其 processor_ 拥有的下层控制器。
    //    析构逆序 → VTKTab 先亡（Panel 先与控制器断连），runManager_（控制器）后亡，无悬空。──
    VTKTab hom3D_{runManager_.hom3DController()};
    VTKTab cdl3D_{runManager_.cdl3DController()};

    // Config 契约由本类借 AppConfig 填好后传入（Dock 自己不再读 AppConfig）。
    DAQDock daqDock_{
        DAQDock::Config{
            // IPv4/MAC：AppConfig 存可读书写形式，这里用 Param 静态 parse 转成原生值（quint32 / QByteArray）填入。
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4), AppConfig::DAQNetwork::hostPort,
            AppConfig::DAQNetwork::hostPortMin, AppConfig::DAQNetwork::hostPortMax,
            MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC),
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4),
            AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
            AppConfig::DAQNetwork::devicePortMax,
            AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax,
            AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin, AppConfig::DAQAcqer::maxValueMax,
            AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax},
        statusBar_, runManager_};
    GMBDock ptzDock_{
        GMBDock::Config{
            AppConfig::GMBSerial::baudRate, AppConfig::GMBSerial::dataBits,
            AppConfig::GMBSerial::stopBits, AppConfig::GMBSerial::parity,
            AppConfig::GMBMotor::preset, AppConfig::GMBMotor::presetMin, AppConfig::GMBMotor::presetMax,
            AppConfig::GMBTest::hSpeed, AppConfig::GMBTest::hSpeedMin, AppConfig::GMBTest::hSpeedMax,
            AppConfig::GMBTest::hSpeedStep,
            AppConfig::GMBTest::vSpeed, AppConfig::GMBTest::vSpeedMin, AppConfig::GMBTest::vSpeedMax,
            AppConfig::GMBTest::vSpeedStep,
            AppConfig::GMBTest::hAngle, AppConfig::GMBMotor::hAngleMin, AppConfig::GMBMotor::hAngleMax,
            AppConfig::GMBTest::vAngle, AppConfig::GMBMotor::vAngleMin, AppConfig::GMBMotor::vAngleMax},
        statusBar_, runManager_};
    RUNDock runDock_{
        RUNDock::Config{
            AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
            AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
            AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax,
            AppConfig::GMBMotor::hAngleMin, AppConfig::GMBMotor::hAngleMax,
            AppConfig::GMBMotor::vAngleMin, AppConfig::GMBMotor::vAngleMax,
            AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
            AppConfig::RUNFixedAxis::hAngle, AppConfig::RUNFixedAxis::vAngle,
            AppConfig::RUNFourAxis::equidistant,
            AppConfig::RUNFourAxis::h1, AppConfig::RUNFourAxis::h2, AppConfig::RUNFourAxis::h3,
            AppConfig::RUNFourAxis::h4, AppConfig::RUNFourAxis::vAngle,
            AppConfig::SiteCalib::gimbalTiltExcite, AppConfig::SiteCalib::gimbalTiltExciteMin,
            AppConfig::SiteCalib::gimbalTiltExciteMax,
            AppConfig::SiteCalib::azimuth1, AppConfig::SiteCalib::azimuth2, AppConfig::SiteCalib::azimuth3,
            AppConfig::SiteCalib::azimuth4, AppConfig::SiteCalib::elevation},
        statusBar_, runManager_};
};
