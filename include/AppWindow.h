#pragma once
#include <array>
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
#include "Device/Pcap/hfnlDAQ/HfnlDevice.h" // 国实卡官邸（值持有处理器与六图：本类经 hfnl().processor() 取 widget 挂载）
#include "Widgets/AppStatusBar.h"

// ============================================================
// AppWindow — 主窗口（纯头实现：中央图表宿主 + 把三个 Dock 摆好 + 状态栏）
//
// 型号 UI 模块已全数裁撤（HfnlDAQ / SqafGMB）：型号页归各 Dock 自理（DAQDock 采集参数/测试、
// GMBDock 云台参数/测试——构造期挂上隐藏、自听 connectionChanged 显隐），六图归官邸
// HfnlDevice 值持有的 FrameProcessor（算 + 汇 + 图一体，与设备同生）。本类只做一件型号事：
// 构造期把六图 widget 挂进中央 Tab（addTab reparent 不夺所有权）并**隐藏**，此后随 DAQ
// 连接态显隐（不销毁，断线重连图和数据都在）。云台暂无图，本类对 GMB 连接零接线；未来若加
// （如轨迹图），照 DAQ 形制：官邸 SqafDevice 值持有 + 此处平行挂载。
// 连接前用户面前只有网络/串口配置页 + 空图区。
//
// 成员声明序 = 构造序（析构逆序，被依赖者后亡）：
//   statusBar_  最先构造、最后亡（各 Dock / 设备栈的 showMsg 都引用它）
//   runManager_ 收 statusBar_（设备实体在此：HfnlDevice 连带处理器与六图随之出生）
//   daq/ptz/runDock_ 收 statusBar_ + runManager_（跨层按钮→设备/采集 的 PMF 接线在各 Dock 内）
//   六图的析构在 runManager_ → daq_ → processor_ 链上：晚于本类各 Dock、早于中央 Tab
//   （child 归 ~QMainWindow 基类收尾），widget 析构自动从宿主摘除，无双删。
// ============================================================
class AppWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit AppWindow(QWidget *parent = nullptr) : QMainWindow(parent)
    {
        setWindowTitle("LiDAR 数据采集系统 V7.00");

        // ── 中央图表宿主 + 六图挂载（图归官邸的处理器拥有，本类只挂载；连接前隐藏）──
        chartTab_ = new QTabWidget();
        chartTab_->setUsesScrollButtons(false);
        chartTab_->setElideMode(Qt::ElideNone);
        setCentralWidget(chartTab_);
        {
            auto &proc = runManager_.hfnl().processor();
            chartIdx_ = {chartTab_->addTab(&proc.hom3DTab(), "HOM 功率谱 3D"),
                         chartTab_->addTab(&proc.cdl3DTab(), "CDL 功率谱 3D"),
                         chartTab_->addTab(&proc.hom2D(), "HOM 风速 | CNR"),
                         chartTab_->addTab(&proc.cdl2D(), "CDL 风速 | CNR"),
                         chartTab_->addTab(&proc.homBarb(), "HOM 风羽图"),
                         chartTab_->addTab(&proc.cdlBarb(), "CDL 风羽图")};
            for (const int i : chartIdx_)
                chartTab_->setTabVisible(i, false);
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

        // ── 显隐随连接态走（worker 发信号，AutoConnection 自动 queued 回主线程）：
        //    本类只管中央六图；两个 Dock 的型号页各自听同一信号自理。云台无图 → 本类对
        //    GMB 连接零接线 ──
        connect(&runManager_.daq().handle(), &PcapHandle::connectionChanged,
                this, &AppWindow::onDAQConnectionChanged);

        // Frame 通路（协程 → 族基虚汇点 submitFrame → 官邸 processor → FrameSaver / widgets）
        // 在设备栈内直接函数调用走完，AppWindow 只管挂载与显隐，不参与数据流。
    }

    ~AppWindow() override = default;

private slots:
    // [主] DAQ 连接态 → 中央六图显隐（图常驻——官邸值持有，挂载在构造期已完成）。
    // 加国耀 = RUNManager 加一台 LidarQDevice + 此处平行挂它的图组（不经 AppStatusBar 转发）。
    void onDAQConnectionChanged(const bool connected)
    {
        for (const int i : chartIdx_)
            chartTab_->setTabVisible(i, connected);
    }

private:
    AppStatusBar statusBar_;
    // （showMsg 回调不再由本类持有：原本转发给型号模块，模块裁撤后各 Dock / 设备栈
    //   自己从 statusBar 成形。）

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
    std::array<int, 6> chartIdx_{}; // 六图在中央 Tab 里的 index（构造期挂载，显隐用）
};
