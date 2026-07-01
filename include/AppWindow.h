#pragma once
#include <functional>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QTabWidget>
#include <QWidget>
#include "DAQDock.h"
#include "GMBDock.h"
#include "QCP2DBase.h"
#include "RUNDock.h"
#include "RUNManager/RUNManager.h"
#include "VTK3DBase.h"
#include "Widgets/AppStatusBar.h"
#include "WindBarbChart.h"

// ============================================================
// AppWindow — 主窗口（纯头实现：只负责中央图表区 + 把三个 Dock 摆好 + 状态栏）
//
// 绘图控件已融进各绘图模块自身（VTK3DBase / QCP2DBase / WindBarbChart 现各 IS-A QWidget = 图 + 底部控件条，
// 自持参数、自连信号；GL/画布类图单拆成 *Panel）。故 AppWindow 只把 6 个模块摆进中央 Tab、把三个输入 Dock
// 摆到两侧，**不再 build*Tab / connect***，也没有 PLT 设置 dock。
//
// 成员声明序 = 构造序（析构逆序，被依赖者后亡）：
//   statusBar_  最先构造、最后亡（各模块/Dock 的 showMsg_ 都引用它）
//   showMsg_    状态栏消息回调（各绘图模块的参数构造要用）
//   6 个绘图模块 各含一张图（runManager_ 按引用拿去当数据汇：updateSpectrum/updateWS/appendColumn）
//   runManager_ 收 statusBar_ + 6 模块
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

    // ── 6 个绘图模块（各 = 图 + 底部控件条，自包含）──
    VTK3DBase hom3D_{
        {AppConfig::DataProcessConfig::homSpecFreq, AppConfig::DataProcessConfig::homSpecDbin},
        AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax,
        AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax,
        AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax, showMsg_};
    VTK3DBase cdl3D_{
        {AppConfig::DataProcessConfig::cdlSpecFreq, AppConfig::DataProcessConfig::cdlSpecDbin},
        AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax,
        AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax,
        AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax, showMsg_};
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

    RUNManager runManager_{statusBar_, hom3D_, cdl3D_, hom2D_, cdl2D_, homBarb_, cdlBarb_, this};
    DAQDock daqDock_{statusBar_, runManager_};
    GMBDock ptzDock_{statusBar_, runManager_};
    RUNDock runDock_{statusBar_, runManager_};
};
