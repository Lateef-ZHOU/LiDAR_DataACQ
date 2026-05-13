#pragma once
#include "AppParamStore.h"
#include "AppUIStore.h"
#include "DAQManager/DAQManager.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"
#include "PLTManager/DataProcessor.h"
#include "PTZManager/PTZManager.h"

// ============================================================
// AppWindow — 主窗口
//
// 以值方式持有 AppParamStore（含 AppStatusBar）。
// 持有四个 DetachableTabWidget 成员，并在构造时调用 build*Tab()
// 把内容注入对应的 tab widget。
// 所有非绘图面板直接在本类内构建，不再拆分子文件。
// 四个绘图 Tab（VTK 3D / QCP 2D）暂用空 QWidget 占位。
// 按钮成员保留，待对应 Manager 移植后统一在此连接信号。
// ============================================================
class AppWindow final : public QMainWindow {
    Q_OBJECT public:
    explicit AppWindow(QWidget *parent = nullptr);

    ~AppWindow() override = default;

private:
    // ── DAQ Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildDAQNetworkTab() const;

    [[nodiscard]] QWidget *buildDAQParamsTab() const;

    [[nodiscard]] QWidget *buildDAQTestTab() const;

    // ── PTZ Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildPTZSerialTab() const;

    [[nodiscard]] QWidget *buildPTZParamsTab() const;

    [[nodiscard]] QWidget *buildPTZTestTab() const;

    // ── DAQ 信号连接 ────────────────────────────────────────
    void connectDAQNetworkCommands();
    void connectDAQParamsCommands();
    void connectDAQTestCommands();

    // ── PTZ 信号连接 ────────────────────────────────────────
    void connectPTZSerialCommands();
    void connectPTZParamCommands();
    void connectPTZTestCommands();

    // ── PLT 信号连接 ────────────────────────────────────────
    void connectPLTData();
    void connectPLT3DHOM();
    void connectPLT3DCDL();
    void connectPLT2DHOM();
    void connectPLT2DCDL();

    // ── RUN Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildRUNFixedAxisTab() const;

    [[nodiscard]] QWidget *buildRUNOffsetFourTab() const;

    [[nodiscard]] QWidget *buildRUNManualFourTab() const;

    // ── PLT 3D Tab 构建 ─────────────────────────────────────
    [[nodiscard]] QWidget *buildPLT3DHOMTab() const;

    [[nodiscard]] QWidget *buildPLT3DCDLTab() const;

    // ── PLT 2D Tab 构建 ─────────────────────────────────────
    [[nodiscard]] QWidget *buildPLT2DHOMTab() const;

    [[nodiscard]] QWidget *buildPLT2DCDLTab() const;

    // ── UI控件集合 ──────────────────────────────────────────
    AppUIStore uiStore;
    // ── 参数与状态栏聚合 ──────────────────────────────────────
    AppParamStore params_;
    // ── 管理器（参数注入 params_.statusBar）────────────────────
    DAQManager daqManager_{params_.statusBar};
    PTZManager ptzManager_{params_.statusBar};
    DataProcessor dataProcessor_{daqManager_.capture()};

    // ── 图表 Widget ──────────────────────────────────────────
    VTK3DBase *hom3DChart_ = nullptr;
    VTK3DBase *cdl3DChart_ = nullptr;
    QCP2DBase *hom2DChart_ = nullptr;
    QCP2DBase *cdl2DChart_ = nullptr;
};
