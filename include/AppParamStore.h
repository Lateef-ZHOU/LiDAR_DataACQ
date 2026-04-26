#pragma once
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Params/RangeForLineEdit.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// AppParamStore — 全局参数对象聚合
//
// 所有运行期参数对象在此统一创建，以 AppConfig 中的编译期常量为默认值。
// 构造函数第一参数为 QLabel 标签文字，bindTo 时自动赋给对应 QLabel。
//
// 访问策略：
//   成员均为 public，外部代码可直接调用参数对象的
//   value() / bindTo() / setValue() 等方法。
//   由于参数对象类型均不可拷贝/移动赋值，外部代码无法替换成员变量。
//
// 生命周期：
//   由顶层 MainWidget 以值方式持有，通过引用传递给各子模块。
// ============================================================

// 内部别名，减少重复书写，仅在本文件有效

class AppParamStore {
public:
    AppParamStore() = default;

    ~AppParamStore() = default;

    AppParamStore(const AppParamStore &) = delete;

    AppParamStore &operator=(const AppParamStore &) = delete;

    AppParamStore(AppParamStore &&) = delete;

    AppParamStore &operator=(AppParamStore &&) = delete;

    // ── DAQ 网络 ──────────────────────────────────────────────
    NetworkInterfaceListForComboBox networkInterface{"网卡"};
    IPv4ParamForLineEdit hostIPv4{"本机 IP", AppConfig::DAQNetwork::hostIPv4};
    IntParamForLineEdit hostPort{
        "本机端口", AppConfig::DAQNetwork::hostPort,
        AppConfig::DAQNetwork::hostPortMin,
        AppConfig::DAQNetwork::hostPortMax
    };
    MACParamForLineEdit deviceMAC{"设备 MAC", AppConfig::DAQNetwork::deviceMAC};
    IPv4ParamForLineEdit deviceIPv4{"设备 IP", AppConfig::DAQNetwork::deviceIPv4};
    IntParamForLineEdit devicePort{
        "设备端口", AppConfig::DAQNetwork::devicePort,
        AppConfig::DAQNetwork::devicePortMin,
        AppConfig::DAQNetwork::devicePortMax
    };

    // ── DAQ 采集参数 ───────────────────────────────────────────
    IntParamForLineEdit gain{
        "增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax
    };
    IntParamForLineEdit maxValue{
        "最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin, AppConfig::DAQAcqer::maxValueMax
    };
    IntParamForLineEdit acqDuration{
        "累积时间",
        AppConfig::DAQAcqer::duration,
        AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax
    };

    // ── DAQ 采集测试 ───────────────────────────────────────────
    IntParamForLineEdit testDuration{
        "累积时间",
        AppConfig::DAQAcqer::duration,
        AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax
    };

    // ── PTZ 电机参数 ───────────────────────────────────────────
    IntParamForLineEdit preset{
        "预置位", AppConfig::PTZMotor::preset, AppConfig::PTZMotor::presetMin, AppConfig::PTZMotor::presetMax
    };

    // ── PTZ 串口 ───────────────────────────────────────────────
    SerialPortListForComboBox serialPort{"串口"};
    BaudRateListForComboBox baudRate{"波特率", AppConfig::PTZSerial::baudRate};
    DataBitsListForComboBox dataBits{"数据位", AppConfig::PTZSerial::dataBits};
    StopBitsListForComboBox stopBits{"停止位", AppConfig::PTZSerial::stopBits};
    ParityListForComboBox parity{"校验位", AppConfig::PTZSerial::parity};

    // ── PTZ 云台测试 ───────────────────────────────────────────
    IntParamForSlider ptzHSpeed{
        "水平速度", AppConfig::PTZTest::hSpeed,
        AppConfig::PTZTest::hSpeedMin,
        AppConfig::PTZTest::hSpeedMax,
        AppConfig::PTZTest::hSpeedStep
    };
    IntParamForSlider ptzVSpeed{
        "垂直速度", AppConfig::PTZTest::vSpeed,
        AppConfig::PTZTest::vSpeedMin,
        AppConfig::PTZTest::vSpeedMax,
        AppConfig::PTZTest::vSpeedStep
    };
    IntParamForLineEdit ptzHAngle{
        "水平角度", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit ptzVAngle{
        "垂直角度", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax
    };

    // ── RUN 定轴采集 ───────────────────────────────────────────
    IntParamForLineEdit fixedHAngle{
        "水平角度", AppConfig::RUNFixedAxis::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit fixedVAngle{
        "垂直角度", AppConfig::RUNFixedAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax
    };
    IntParamForLineEdit fixedDuration{
        "累积时间",
        AppConfig::DAQAcqer::duration,
        AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax
    };

    // ── RUN 偏移四轴采集 ───────────────────────────────────────
    IntParamForLineEdit offsetFourOffset{
        "角度偏移", AppConfig::RUNOffsetFourAxis::offset, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit offsetFourH1{
        "水平轴 1", AppConfig::RUNOffsetFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit offsetFourH2{
        "水平轴 2", AppConfig::RUNOffsetFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit offsetFourH3{
        "水平轴 3", AppConfig::RUNOffsetFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit offsetFourH4{
        "水平轴 4", AppConfig::RUNOffsetFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit offsetFourVAngle{
        "垂直角度", AppConfig::RUNOffsetFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax
    };
    IntParamForLineEdit offsetFourDuration{
        "累积时间",
        AppConfig::DAQAcqer::duration,
        AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax
    };

    // ── RUN 手动四轴采集 ───────────────────────────────────────
    IntParamForLineEdit manualFourH1{
        "水平轴 1", AppConfig::RUNManualFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit manualFourH2{
        "水平轴 2", AppConfig::RUNManualFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit manualFourH3{
        "水平轴 3", AppConfig::RUNManualFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit manualFourH4{
        "水平轴 4", AppConfig::RUNManualFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax
    };
    IntParamForLineEdit manualFourVAngle{
        "垂直角度", AppConfig::RUNManualFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax
    };
    IntParamForLineEdit manualFourDuration{
        "累积时间",
        AppConfig::DAQAcqer::duration,
        AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax
    };

    // ── 状态栏 ────────────────────────────────────────────────
    AppStatusBar statusBar;

    // ── PLT 3D HOM 功率谱 ─────────────────────────────────────
    // Row/Col 初始显示全量程；Val 初始自适应（lower==upper==0）
    IntRangeForLineEdit plt3DHOMRow{
        "距离门范围",
        AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax,
        AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax
    };
    IntRangeForLineEdit plt3DHOMCol{
        "频率值范围",
        AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax,
        AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax
    };
    Int64RangeForLineEdit plt3DHOMVal{
        "功率谱范围",
        AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax
    };
    ColorMapListForComboBox plt3DHOMColorMap{"颜色图"};

    // ── PLT 3D CDL 功率谱 ─────────────────────────────────────
    IntRangeForLineEdit plt3DCDLRow{
        "距离门范围",
        AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax,
        AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax
    };
    IntRangeForLineEdit plt3DCDLCol{
        "频率值范围",
        AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax,
        AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax
    };
    Int64RangeForLineEdit plt3DCDLVal{
        "功率谱范围",
        AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax
    };
    ColorMapListForComboBox plt3DCDLColorMap{"颜色图"};

    // ── PLT 2D HOM ────────────────────────────────────────────
    // Dist/WS/CNR 初始均自适应（lower==upper==0）
    IntRangeForLineEdit plt2DHOMDist{
        "距离范围",
        AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax
    };
    IntRangeForLineEdit plt2DHOMWS{
        "风速范围",
        AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax
    };
    IntRangeForLineEdit plt2DHOMCNR{
        "CNR 范围",
        AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax
    };

    // ── PLT 2D CDL ────────────────────────────────────────────
    IntRangeForLineEdit plt2DCDLDist{
        "距离范围",
        AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax
    };
    IntRangeForLineEdit plt2DCDLWS{
        "风速范围",
        AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax
    };
    IntRangeForLineEdit plt2DCDLCNR{
        "CNR 范围",
        AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax
    };
};
