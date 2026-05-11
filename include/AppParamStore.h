#pragma once
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Params/RangeForLineEdit.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// AppParamStore — 全局参数对象聚合
//
// 每个参数对象携带两个回调：
//   callback       — 值变更通知（程序逻辑用，如联动更新其他参数）
//   messageCallback — 状态栏消息（Param 内部用 label_->text() 格式化好消息后调此回调）
//
// 此处将 messageCallback 统一绑定到 statusBar.showMessage()，
// callback 留空占位，后续按需填充。
// ============================================================

class AppParamStore {
public:
    AppParamStore() = default;

    ~AppParamStore() = default;

    AppParamStore(const AppParamStore &) = delete;

    AppParamStore &operator=(const AppParamStore &) = delete;

    AppParamStore(AppParamStore &&) = delete;

    AppParamStore &operator=(AppParamStore &&) = delete;

    // ── DAQ 网络 ──────────────────────────────────────────────
    NetworkInterfaceListForComboBox networkInterface{
        "网卡", {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IPv4ParamForLineEdit hostIPv4{
        "本机 IPv4", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::DAQNetwork::hostIPv4
    };
    IntParamForLineEdit hostPort{
        "本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin, AppConfig::DAQNetwork::hostPortMax,
        {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    MACParamForLineEdit deviceMAC{
        "设备 MAC", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::DAQNetwork::deviceMAC
    };
    IPv4ParamForLineEdit deviceIPv4{
        "设备 IPv4", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::DAQNetwork::deviceIPv4
    };
    IntParamForLineEdit devicePort{
        "设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
        AppConfig::DAQNetwork::devicePortMax, {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── DAQ 采集参数 ───────────────────────────────────────────
    IntParamForLineEdit gain{
        "增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit maxValue{
        "最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin, AppConfig::DAQAcqer::maxValueMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit acqDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── DAQ 采集测试 ───────────────────────────────────────────
    BoolForCheckBox daqTestSave{"保存数据", false, {}, [this](const QString &msg) { statusBar.showMessage(msg); }};
    IntParamForLineEdit testDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── PTZ 电机参数 ───────────────────────────────────────────
    IntParamForLineEdit preset{
        "预置位", AppConfig::PTZMotor::preset, AppConfig::PTZMotor::presetMin, AppConfig::PTZMotor::presetMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── PTZ 串口 ───────────────────────────────────────────────
    SerialPortListForComboBox serialPort{"串口", {}, [this](const QString &msg) { statusBar.showMessage(msg); }};
    BaudRateListForComboBox baudRate{
        "波特率", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZSerial::baudRate
    };
    DataBitsListForComboBox dataBits{
        "数据位", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZSerial::dataBits
    };
    StopBitsListForComboBox stopBits{
        "停止位", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZSerial::stopBits
    };
    ParityListForComboBox parity{
        "校验位", {}, [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZSerial::parity
    };

    // ── PTZ 云台测试 ───────────────────────────────────────────
    IntParamForSlider ptzHSpeed{
        "水平速度", AppConfig::PTZTest::hSpeed, AppConfig::PTZTest::hSpeedMin, AppConfig::PTZTest::hSpeedMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZTest::hSpeedStep
    };
    IntParamForSlider ptzVSpeed{
        "垂直速度", AppConfig::PTZTest::vSpeed, AppConfig::PTZTest::vSpeedMin, AppConfig::PTZTest::vSpeedMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZTest::vSpeedStep
    };
    IntParamForLineEdit ptzHAngle{
        "水平角度", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit ptzVAngle{
        "垂直角度", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 定轴采集 ───────────────────────────────────────────
    IntParamForLineEdit fixedHAngle{
        "水平角度", AppConfig::RUNFixedAxis::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit fixedVAngle{
        "垂直角度", AppConfig::RUNFixedAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit fixedDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 偏移四轴采集 ───────────────────────────────────────
    IntParamForLineEdit offsetFourOffset{
        "角度偏移", AppConfig::RUNOffsetFourAxis::offset, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, [
            this](const bool &ok, const int &val) {
            if (!ok) return;
            const int offset = val % 360;
            manualFourH1.setValue(offset);
            manualFourH2.setValue((offset + 90) % 360);
            manualFourH3.setValue((offset + 180) % 360);
            manualFourH4.setValue((offset + 270) % 360);
        },
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH1{
        "水平轴 1", AppConfig::RUNOffsetFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH2{
        "水平轴 2", AppConfig::RUNOffsetFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH3{
        "水平轴 3", AppConfig::RUNOffsetFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH4{
        "水平轴 4", AppConfig::RUNOffsetFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourVAngle{
        "垂直角度", AppConfig::RUNOffsetFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 手动四轴采集 ───────────────────────────────────────
    IntParamForLineEdit manualFourRef{
        "参考角度", AppConfig::RUNManualFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH1{
        "水平轴 1", AppConfig::RUNManualFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH2{
        "水平轴 2", AppConfig::RUNManualFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH3{
        "水平轴 3", AppConfig::RUNManualFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH4{
        "水平轴 4", AppConfig::RUNManualFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourVAngle{
        "垂直角度", AppConfig::RUNManualFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── 状态栏 ────────────────────────────────────────────────
    AppStatusBar statusBar;

    // ── PLT 3D HOM 功率谱 ─────────────────────────────────────
    IntRangeForLineEdit plt3DHOMRow{
        "距离门范围", AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax, AppConfig::PLT3DHOM::rowMin,
        AppConfig::PLT3DHOM::rowMax, {}, {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt3DHOMCol{
        "频率值范围", AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax, AppConfig::PLT3DHOM::colMin,
        AppConfig::PLT3DHOM::colMax, {}, {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    Int64RangeForLineEdit plt3DHOMVal{
        "功率谱范围", AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    ColorMapListForComboBox plt3DHOMColorMap{"颜色图", {}, [this](const QString &msg) { statusBar.showMessage(msg); }};

    // ── PLT 3D CDL 功率谱 ─────────────────────────────────────
    IntRangeForLineEdit plt3DCDLRow{
        "距离门范围", AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax, AppConfig::PLT3DCDL::rowMin,
        AppConfig::PLT3DCDL::rowMax, {}, {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt3DCDLCol{
        "频率值范围", AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax, AppConfig::PLT3DCDL::colMin,
        AppConfig::PLT3DCDL::colMax, {}, {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    Int64RangeForLineEdit plt3DCDLVal{
        "功率谱范围", AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    ColorMapListForComboBox plt3DCDLColorMap{"颜色图", {}, [this](const QString &msg) { statusBar.showMessage(msg); }};

    // ── PLT 2D HOM ────────────────────────────────────────────
    IntRangeForLineEdit plt2DHOMDist{
        "距离范围", AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DHOMWS{
        "风速范围", AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DHOMCNR{
        "CNR 范围", AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── PLT 2D CDL ────────────────────────────────────────────
    IntRangeForLineEdit plt2DCDLDist{
        "距离范围", AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DCDLWS{
        "风速范围", AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DCDLCNR{
        "CNR 范围", AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax, {}, {},
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
};
