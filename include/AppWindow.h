#pragma once
#include "AppParamUIStore.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"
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
    // ── DAQ Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildDAQNetworkTab() const;
    [[nodiscard]] QWidget *buildDAQParamsTab() const;
    [[nodiscard]] QWidget *buildDAQTestTab() const;

    // ── DAQ 信号连接 ────────────────────────────────────────
    void connectDAQNetworkCommands();
    void connectDAQParamsCommands();
    void connectDAQTestCommands();

    // ── PTZ Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildPTZSerialTab() const;
    [[nodiscard]] QWidget *buildPTZParamsTab() const;
    [[nodiscard]] QWidget *buildPTZTestTab() const;

    // ── PTZ 信号连接 ────────────────────────────────────────
    void connectPTZSerialCommands();
    void connectPTZParamCommands();
    void connectPTZTestCommands();

    // ── RUN Tab 构建 ────────────────────────────────────────
    [[nodiscard]] QWidget *buildRUNFixedAxisTab() const;
    [[nodiscard]] QWidget *buildRUNOffsetFourTab() const;
    [[nodiscard]] QWidget *buildRUNManualFourTab() const;

    // ── RUN 信号连接 ────────────────────────────────────────
    void connectRUNFixedAxis();
    void connectRUNOffsetFourAxis();
    void connectRUNManualFourAxis();

    // ── PLT 3D Tab 构建 ─────────────────────────────────────
    [[nodiscard]] QWidget *buildPLT3DHOMTab() const;
    [[nodiscard]] QWidget *buildPLT3DCDLTab() const;

    // ── PLT 2D Tab 构建 ─────────────────────────────────────
    [[nodiscard]] QWidget *buildPLT2DHOMTab() const;
    [[nodiscard]] QWidget *buildPLT2DCDLTab() const;

    // ── 参数与 UI 控件聚合 ────────────────────────────────────
    AppParamUIStore store_;
    // ── 数据处理（DataProcessor 不再持 Device 引用，可先于 RUNManager）──
    DataProcessor dataProcessor_{*store_.hom3DChart_, *store_.cdl3DChart_,
                                 *store_.hom2DChart_, *store_.cdl2DChart_};
    // ── 采集运行（DeviceManager 持 PTZ/DAQ Device；result 静态回调 +
    //              虚信号 connectionChanged 都在 DeviceManager 内部消化）
    RUNManager runManager_{store_.statusBar, dataProcessor_, this};
    DataSaver dataSaver_{dataProcessor_};
};
