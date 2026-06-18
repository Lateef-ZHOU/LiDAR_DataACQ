#pragma once
#include "AppParamUIStore.h"
#include "RUNManager/RUNManager.h"

// ============================================================
// AppWindow — 主窗口
//
// 以值方式持有 AppParamUIStore（含参数对象、UI 控件与 AppStatusBar）。
// 持有 DAQ/PTZ 的连接、组包、收包子对象，并通过 Manager 编排流程。
// ============================================================
class AppWindow final : public QMainWindow
{
Q_OBJECT public : explicit AppWindow(QWidget *parent = nullptr);

    ~AppWindow() override = default;

private:
    // ── DAQ Tab 构建（连接逻辑已下沉至 DAQModule::wire）──────
    [[nodiscard]] QWidget *buildDAQNetworkTab() const;
    [[nodiscard]] QWidget *buildDAQParamsTab() const;
    [[nodiscard]] QWidget *buildDAQTestTab() const;

    // ── PTZ Tab 构建（连接逻辑已下沉至 PTZModule::wire）──────
    [[nodiscard]] QWidget *buildPTZSerialTab() const;
    [[nodiscard]] QWidget *buildPTZParamsTab() const;
    [[nodiscard]] QWidget *buildPTZTestTab() const;

    // ── RUN Tab 构建（连接逻辑已下沉至 RUNModule::wire）────────
    [[nodiscard]] QWidget *buildRUNFixedAxisTab() const;
    [[nodiscard]] QWidget *buildRUNFourAxisTab() const;
    [[nodiscard]] QWidget *buildRUNSiteCalibTab() const;

    // ── PLT 3D Tab 构建 ─────────────────────────────────────
    [[nodiscard]] QWidget *buildPLT3DHOMTab() const;
    [[nodiscard]] QWidget *buildPLT3DCDLTab() const;

    // ── PLT 2D Tab 构建 ─────────────────────────────────────
    [[nodiscard]] QWidget *buildPLT2DHOMTab() const;
    [[nodiscard]] QWidget *buildPLT2DCDLTab() const;

    // ── 参数与 UI 控件聚合 ────────────────────────────────────
    AppParamUIStore store_;
    // ── 采集运行（RUNManager 持 ptz_/daq_ 两台设备，各自带锁层；result
    //              静态回调统一吃下"完成 / 断开 / 失败"三种上抛事件）
    //              内部拥有 FrameProcessor → FrameSaver 整条数据链。
    RUNManager runManager_{store_.statusBar,
                           *store_.plt.hom3DChart, *store_.plt.cdl3DChart,
                           *store_.plt.hom2DChart, *store_.plt.cdl2DChart,
                           this};
};
