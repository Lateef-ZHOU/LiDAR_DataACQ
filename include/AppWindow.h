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

    // ── RUN Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildRUNFixedAxisTab() const;
    [[nodiscard]] QWidget *buildRUNFourAxisTab() const;
    [[nodiscard]] QWidget *buildRUNSiteCalibTab() const;

    // ── 按钮→设备 跨层接线（仅本最上层做：同时见 store 与 runManager_）──
    // 后端（设备/RUNManager）对 UI 零认知；这里经 runManager_.daq().handle() /
    // startAcq 把 store_ 的按钮接到设备操作。RUN 的导入/计算（纯 UI）在 RUNModule ctor。
    void connectDAQ();
    void connectPTZ();
    void connectRUN();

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
    // store_ 先构造（含 UI 模块 + 图表）；RUNManager 只收 statusBar + 4 图表（消息/数据
    // 接收口），对 UI 模块零认知。按钮→设备的接线由 AppWindow（connectDAQ/PTZ/RUN）做。
    RUNManager runManager_{store_.statusBar,
                           *store_.plt.hom3D.chart, *store_.plt.cdl3D.chart,
                           *store_.plt.hom2D.chart, *store_.plt.cdl2D.chart,
                           this};
};
