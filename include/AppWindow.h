#pragma once
#include <QHBoxLayout>
#include <QMainWindow>
#include <QTabWidget>
#include <QWidget>
#include "DAQDock.h"
#include "PLTDock.h"
#include "GMBDock.h"
#include "RUNDock.h"
#include "RUNManager/RUNManager.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// AppWindow — 主窗口（纯头实现：只负责中央图表区 + 把四个 Dock 摆好 + 状态栏）
//
// 原来平铺在 AppParamUIStore 里的参数/控件，已"集合式"地并入各 Dock 子类
// （DAQDock / GMBDock / RUNDock / PLTDock，统一收在 DockWidget/）。每个 Dock 自包含：
// 自己 build tab、自己用 PMF 把按钮接到自己的具名槽（receiver=Dock → 天然不悬空）。
// AppWindow 不再写任何 build*Tab / connect*，只摆位置，故整体精简到一个 ctor，header-only。
//
// 成员声明序 = 构造序，刻意安排成"被依赖者先构造、后析构"（析构逆序）：
//   statusBar_  最先构造 → 最后析构（所有 Dock 的 showMsg_ 都引用它，析构期安全）
//   pltDock_    构造时 new 出 4 张图表 widget（runManager_ 要按引用拿去当数据汇）
//   runManager_ 收 statusBar_ + pltDock_ 的 4 张图表
//   daq/ptz/runDock_ 收 statusBar_ + runManager_（跨层按钮→设备/采集 的 PMF 接线在各 Dock 内）
// 析构逆序：三输入 Dock → runManager_ → pltDock_ → statusBar_，全程引用有效。
// ============================================================
class AppWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit AppWindow(QWidget *parent = nullptr) : QMainWindow(parent)
    {
        setWindowTitle("LiDAR 数据采集系统 V7.00");

        // ── 中央图表 Tab（4 张图表 widget 由 pltDock_ 持有，这里 reparent 进中央区）──
        {
            const auto chartTab = new QTabWidget();
            chartTab->setUsesScrollButtons(false);
            chartTab->setElideMode(Qt::ElideNone);
            chartTab->addTab(pltDock_.hom3D.chart, "HOM 功率谱 3D");
            chartTab->addTab(pltDock_.cdl3D.chart, "CDL 功率谱 3D");
            chartTab->addTab(pltDock_.hom2D.chart, "HOM 风速 | CNR");
            chartTab->addTab(pltDock_.cdl2D.chart, "CDL 风速 | CNR");
            chartTab->addTab(pltDock_.homBarb.chart, "HOM 风羽图");
            chartTab->addTab(pltDock_.cdlBarb.chart, "CDL 风羽图");
            setCentralWidget(chartTab);
        }

        // ── 左侧：DAQ（上）/ GMB（下）──────────────────────────────
        addDockWidget(Qt::LeftDockWidgetArea, &daqDock_);
        addDockWidget(Qt::LeftDockWidgetArea, &ptzDock_);
        splitDockWidget(&daqDock_, &ptzDock_, Qt::Vertical);

        // ── 右侧：RUN（上）/ PLT 图表设置（下）─────────────────────
        addDockWidget(Qt::RightDockWidgetArea, &runDock_);
        addDockWidget(Qt::RightDockWidgetArea, &pltDock_);
        splitDockWidget(&runDock_, &pltDock_, Qt::Vertical);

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
    AppStatusBar statusBar_;
    PLTDock pltDock_{statusBar_};
    RUNManager runManager_{statusBar_,
                           *pltDock_.hom3D.chart, *pltDock_.cdl3D.chart,
                           *pltDock_.hom2D.chart, *pltDock_.cdl2D.chart,
                           *pltDock_.homBarb.chart, *pltDock_.cdlBarb.chart,
                           this};
    DAQDock daqDock_{statusBar_, runManager_};
    GMBDock ptzDock_{statusBar_, runManager_};
    RUNDock runDock_{statusBar_, runManager_};
};
