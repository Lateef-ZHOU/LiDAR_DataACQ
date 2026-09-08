#pragma once
#include <QHBoxLayout>
#include <QMainWindow>
#include <QPointer>
#include <QTabWidget>
#include <QWidget>
#include "DAQDock.h"
#include "GMBDock.h"
#include "RUNDock.h"
#include "RUNManager/RUNManager.h"
#include "Device/DeviceHub.h" // 装配根：全工程唯一造具体官邸的地方（六图经 hfnl().processor() 取）
#include "Widgets/AppStatusBar.h"

// ============================================================
// AppWindow — 主窗口（纯头实现：中央图表宿主 + 把三个 Dock 摆好 + 状态栏）
//
// 型号 UI 模块已全数裁撤（HfnlDAQ / SqafGMB）：型号页归各 Dock 自理（DAQDock 采集参数/测试、
// GMBDock 云台参数/测试），六图归官邸 HfnlDevice 值持有的 HfnlProcessor（算 + 汇 + 图一体，
// 与设备同生）。本类只做一件型号事：构造期把六图 widget 挂进中央 Tab（addTab reparent 不夺
// 所有权）——**挂上即常驻可见**，不随任何连接态显隐（见下方接线处的处决注）。云台暂无图；
// 未来若加（如轨迹图），照 DAQ 形制：官邸 SqafDevice 值持有 + 此处平行挂载。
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
            auto &proc = hub_.hfnl().processor();
            chartTab_->addTab(&proc.hom3DTab(), "HOM 功率谱 3D");
            chartTab_->addTab(&proc.cdl3DTab(), "CDL 功率谱 3D");
            chartTab_->addTab(&proc.hom2D(), "HOM 风速 | CNR");
            chartTab_->addTab(&proc.cdl2D(), "CDL 风速 | CNR");
            chartTab_->addTab(&proc.homBarb(), "HOM 风羽图");
            chartTab_->addTab(&proc.cdlBarb(), "CDL 风羽图");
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

        // （原"六图显隐随 DAQ 连接态走"的接线与槽已删——2026-07-17 用户裁："目前删了吧，
        //   **之后的 UI 肯定是多设备多页面的**"：这版要做**多云台多采集卡 + 云台与采集卡绑定**，
        //   "**那**台 DAQ 的连接态"这个单数概念届时不成立，六图跟着谁显隐无从谈起。顺带它本
        //   就撞了"UI 不做交互门控"的既有判例——图是纯展示，没有理由因为没连接就藏起来。
        //   六图遂**常驻可见**：连接前空图，连上即有数据，断线重连图和数据都在。）

        // Frame 通路（官邸 onRX 判齐当场 → processor → HfnlSaver / widgets）在设备栈内走完，
        // AppWindow 只管挂载，不参与数据流。
    }

    ~AppWindow() override = default;

private:
    AppStatusBar statusBar_;
    // （showMsg 回调不再由本类持有：原本转发给型号模块，模块裁撤后各 Dock / 设备栈
    //   自己从 statusBar 成形。）

    // 装配根在前、编排层在后：RUNManager 收的是族基引用，本体归 hub_（声明序即构造序）。
    DeviceHub hub_{statusBar_, this};
    RUNManager runManager_{hub_.gmb(), hub_.daq(), statusBar_, this};

    // 各 Dock 直读宪法（AppConfig / 型号店）——Config 契约与本类的填发摆渡已解散
    // （2026-07-06 修正案：形参结构体只立在通用边界；Dock 与 AppConfig 同域直读。
    //   原 RUNDock::Config 的 25 个位置实参是全工程最脆的一处，随之消亡）。
    DAQDock daqDock_{statusBar_, hub_};
    GMBDock ptzDock_{statusBar_, hub_};
    RUNDock runDock_{statusBar_, runManager_, hub_};

    QPointer<QTabWidget> chartTab_; // 中央图表宿主（child，setCentralWidget 归本窗口拥有）
    // （原 chartIdx_ 已随六图显隐消亡：挂载不再需要留 index——addTab 的返回值无人再问。）
};
