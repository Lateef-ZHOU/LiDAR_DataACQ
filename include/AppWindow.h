#pragma once
#include "AppParamUIStore.h"
#include "Device/DeviceBase.h"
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
    // ── DAQ 子对象 ────────────────────────────────────────────
    // Result 上抛走 RUNManager 静态回调 + &runManager_ 作 user 指针；
    // runManager_ 在下面才声明，但 &runManager_ 在 brace init 求值时只是地址
    // 表达式，回调真正触发已在 ctor 结束之后，那时 runManager_ 已就位。
    PcapDevice daqDevice_{store_.statusBar, this, &RUNManager::onDAQResult, &runManager_};
    // ── PTZ 子对象 ────────────────────────────────────────────
    SerialDevice ptzDevice_{store_.statusBar, this, &RUNManager::onPTZResult, &runManager_};
    // ── 数据处理 ──────────────────────────────────────────────
    DataProcessor dataProcessor_{daqDevice_,
                                 *store_.hom3DChart_, *store_.cdl3DChart_,
                                 *store_.hom2DChart_, *store_.cdl2DChart_};
    // ── 采集运行 ──────────────────────────────────────────────
    RUNManager runManager_{daqDevice_, ptzDevice_, dataProcessor_, store_.statusBar};
    DataSaver dataSaver_{dataProcessor_};
};
