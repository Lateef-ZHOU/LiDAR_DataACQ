#pragma once
#include <functional>
#include <memory>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QPointer>
#include <QTabWidget>
#include <QWidget>
#include "AppConfig.h"            // AppConfig 读取权收紧到本类：用于填各 Dock 的 Config 契约
#include "DAQDock.h"
#include "GMBDock.h"
#include "RUNDock.h"
#include "RUNManager/RUNManager.h"
#include "Device/Pcap/hfnlDAQ/HfnlDAQ.h" // 国实卡型号 UI 模块（连接后装配：参数/测试页 + 六图 + 帧处理器 + 自持测试协程）
#include "Device/Serial/sqafGMB/SqafGMB.h" // sqaf 云台型号 UI 模块（连接后装配：参数/测试页 + 自持测试协程）
#include "Widgets/AppStatusBar.h"

// ============================================================
// AppWindow — 主窗口（纯头实现：中央图表宿主 + 把三个 Dock 摆好 + 状态栏 + 型号模块生命周期）
//
// 绘图不再是本类的静态成员：显示哪些图、图的维度是**采集卡型号知识**，随型号模块
// （HfnlDAQ）在 PcapDevice 首次连接时惰性创建——模块用 ChartWidget 基类 + 型号参数造图，
// 挂进本类的中央 Tab（chartTab_）与 DAQDock 的页容器；此后随连接态显隐（不销毁，断线
// 重连图和数据都在）。连接前用户面前只有网络配置页 + 空图区。
//
// 成员声明序 = 构造序（析构逆序，被依赖者后亡）：
//   statusBar_  最先构造、最后亡（各模块/Dock 的 showMsg_ 都引用它）
//   showMsg_    状态栏消息回调（转给各 Dock / 型号模块）
//   runManager_ 收 statusBar_（帧处理器由型号模块连接后 installProcessor 装入）
//   daq/ptz/runDock_ 收 statusBar_ + runManager_（跨层按钮→设备/采集 的 PMF 接线在各 Dock 内）
//   hfnl_       声明最末 → 最先析构：先于 Dock 与中央 Tab（它值持有的图从宿主自动摘除，
//               无双删），析构首事把处理器从 runManager_ 卸下（runManager_ 死在它之后，安全）
// ============================================================
class AppWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit AppWindow(QWidget *parent = nullptr) : QMainWindow(parent)
    {
        setWindowTitle("LiDAR 数据采集系统 V7.00");

        // ── 中央图表宿主（空壳 Tab：图由型号模块连接后挂入）──
        chartTab_ = new QTabWidget();
        chartTab_->setUsesScrollButtons(false);
        chartTab_->setElideMode(Qt::ElideNone);
        setCentralWidget(chartTab_);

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

        // ── 型号模块生命周期：跟各设备连接态走（worker 发信号，AutoConnection 自动
        //    queued 回主线程——模块创建/显隐全在 GUI 线程）──
        connect(&runManager_.daq().handle(), &PcapHandle::connectionChanged,
                this, &AppWindow::onDAQConnectionChanged);
        connect(&runManager_.ptz().handle(), &SerialHandle::connectionChanged,
                this, &AppWindow::onGMBConnectionChanged);

        // Frame 通路（协程 → processor → FrameSaver / widgets）在 runManager_ 与型号模块
        // 之间直接函数调用走完，AppWindow 只管模块生死，不参与数据流。
    }

    ~AppWindow() override = default;

private slots:
    // [主] DAQ 连接态 → 型号 UI：首次连接惰性创建，此后随连接态显隐。设备与模块**配对**
    // （模块收自己那台卡的族基引用）——加国耀 = RUNManager 加一台 LidarQDevice + 此处平行
    // 加一组 connect/槽/unique_ptr（三行接线，型号选择权留在装配层；不经 AppStatusBar 转发）。
    void onDAQConnectionChanged(const bool connected)
    {
        if (connected && !hfnl_)
            hfnl_ = std::make_unique<HfnlDAQ>(showMsg_, runManager_, runManager_.daq(),
                                              daqDock_.tabs(), *chartTab_);
        if (hfnl_)
            hfnl_->setPanelsVisible(connected);
    }

    // [主] GMB 连接态 → 型号 UI（对仗 DAQ 侧；云台模块只有两页 + 自持测试协程，不碰中央图表区）。
    void onGMBConnectionChanged(const bool connected)
    {
        if (connected && !sqaf_)
            sqaf_ = std::make_unique<SqafGMB>(showMsg_, runManager_, ptzDock_.tabs());
        if (sqaf_)
            sqaf_->setPanelsVisible(connected);
    }

private:
    AppStatusBar statusBar_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = statusBar_](const QString &msg) { s.showMessage(msg); };

    RUNManager runManager_{statusBar_, this};

    // Config 契约由本类借 AppConfig 填好后传入（Dock 自己不再读 AppConfig）。
    DAQDock daqDock_{
        DAQDock::Config{
            // IPv4/MAC：AppConfig 存可读书写形式，这里用 Param 静态 parse 转成原生值（quint32 / QByteArray）填入。
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4), AppConfig::DAQNetwork::hostPort,
            AppConfig::DAQNetwork::hostPortMin, AppConfig::DAQNetwork::hostPortMax,
            MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC),
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4),
            AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
            AppConfig::DAQNetwork::devicePortMax},
        statusBar_, runManager_};
    GMBDock ptzDock_{
        GMBDock::Config{
            AppConfig::GMBSerial::baudRate, AppConfig::GMBSerial::dataBits,
            AppConfig::GMBSerial::stopBits, AppConfig::GMBSerial::parity},
        statusBar_, runManager_};
    RUNDock runDock_{
        RUNDock::Config{
            AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
            AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
            AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax,
            AppConfig::RUNFixedAxis::hAngle, AppConfig::RUNFixedAxis::vAngle,
            AppConfig::RUNFourAxis::equidistant,
            AppConfig::RUNFourAxis::h1, AppConfig::RUNFourAxis::h2, AppConfig::RUNFourAxis::h3,
            AppConfig::RUNFourAxis::h4, AppConfig::RUNFourAxis::vAngle,
            AppConfig::SiteCalib::gimbalTiltExcite, AppConfig::SiteCalib::gimbalTiltExciteMin,
            AppConfig::SiteCalib::gimbalTiltExciteMax,
            AppConfig::SiteCalib::azimuth1, AppConfig::SiteCalib::azimuth2, AppConfig::SiteCalib::azimuth3,
            AppConfig::SiteCalib::azimuth4, AppConfig::SiteCalib::elevation},
        statusBar_, runManager_};

    QPointer<QTabWidget> chartTab_; // 中央图表宿主（child，setCentralWidget 归本窗口拥有）

    // 型号模块：声明最末 → 最先析构（见类头注释的析构序契约：先于 Dock 与中央 Tab，
    // 析构首事 cancel 自持协程 / 卸处理器）。unique_ptr 独占，不给 QObject parent。
    std::unique_ptr<HfnlDAQ> hfnl_;
    std::unique_ptr<SqafGMB> sqaf_;
};
