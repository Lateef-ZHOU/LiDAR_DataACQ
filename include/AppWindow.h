#pragma once
#include "AppParamUIStore.h"
#include "DAQ/DAQConnection.h"
#include "DAQ/DAQManager.h"
#include "DAQ/DAQPacketBuilder.h"
#include "DAQ/DAQPacketReceiver.h"
#include "PLTManager/DataProcessor.h"
#include "PLTManager/DataSaver.h"
#include "PTZ/PTZConnection.h"
#include "PTZ/PTZManager.h"
#include "PTZ/PTZPacketBuilder.h"
#include "PTZ/PTZPacketReceiver.h"
#include "RUNManager/RUNManager.h"

// ============================================================
// AppWindow — 主窗口
//
// 以值方式持有 AppParamUIStore（含参数对象、UI 控件与 AppStatusBar）。
// 持有 DAQ/PTZ 的连接、组包、收包子对象，并通过 Manager 编排流程。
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
    // ── DAQ 子对象 ────────────────────────────────────────────
    DAQConnection daqConnection_{store_.statusBar, this};
    DAQPacketBuilder daqBuilder_{daqConnection_};
    DAQPacketReceiver daqReceiver_{daqConnection_};
    DAQManager daqManager_{daqConnection_, daqReceiver_, store_.statusBar};
    // ── PTZ 子对象 ────────────────────────────────────────────
    PTZConnection ptzConnection_{store_.statusBar, this};
    PTZPacketBuilder ptzBuilder_{ptzConnection_};
    PTZPacketReceiver ptzReceiver_{ptzConnection_};
    PTZManager ptzManager_{ptzConnection_, ptzBuilder_, ptzReceiver_, store_.statusBar};
    // ── 数据处理 ──────────────────────────────────────────────
    DataProcessor dataProcessor_{daqReceiver_,
                                 *store_.hom3DChart_, *store_.cdl3DChart_,
                                 *store_.hom2DChart_, *store_.cdl2DChart_};
    // ── 采集运行 ──────────────────────────────────────────────
    RUNManager runManager_{daqManager_, ptzManager_, dataProcessor_, store_.statusBar};
    DataSaver dataSaver_{dataProcessor_, runManager_};
};
