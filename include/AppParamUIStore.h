#pragma once
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include "AppConfig.h"
#include "FrameProcessor/LidarToolkit.h" // 复用 LidarToolkit::Wrap360（四轴等距联动）
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Params/RangeForLineEdit.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"
#include "Widgets/AppStatusBar.h"

// 前置声明：各设备模块 wire(RUNManager&) 只需声明，定义在 AppWindow.cpp，
// 借此把重型 RUNManager.h（设备/协程/FrameProcessor）挡在本头之外。
class RUNManager;

// ============================================================
// DAQModule — 数采（DAQ）设备模块
//
// 粗粒度按设备分模块；模块内部按 tab 再分组（网络 / 采集参数 / 采集测试，注释分区）。
// 持 AppStatusBar& 引用，自带 showMsg_（所有 param 的 messageCallback 共用一份）。
//
// 两段式 wire：store 先整体构造（模块只含 params + 按钮，零 runManager 依赖），
// AppWindow 在 runManager_ 就绪后调 wire(runManager_) 完成按钮 connect——"设备自连"。
// 本身派生 QObject 仅为充当 connect 接收方（~QObject 自动断连，延续 PMF 寿命纪律）；
// 无自有信号 / 槽，故不带 Q_OBJECT。
// ============================================================
class DAQModule : public QObject {
    AppStatusBar &status_; // 被依赖方：声明在最前，活得比本模块所有 param 久
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit DAQModule(AppStatusBar &status) : status_(status) {}

    void wire(RUNManager &rm); // 连/断设备 · 下发采集参数 · 采集测试（定义于 AppWindow.cpp）

    // ── 网络 ──────────────────────────────────────────────────
    NetworkInterfaceListForComboBox networkInterface{"网卡", {}, showMsg_};
    IPv4ParamForLineEdit hostIPv4{"本机 IPv4", showMsg_, AppConfig::DAQNetwork::hostIPv4};
    IntParamForLineEdit hostPort{
        "本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin,
        AppConfig::DAQNetwork::hostPortMax, showMsg_
    };
    MACParamForLineEdit deviceMAC{"设备 MAC", showMsg_, AppConfig::DAQNetwork::deviceMAC};
    IPv4ParamForLineEdit deviceIPv4{"设备 IPv4", showMsg_, AppConfig::DAQNetwork::deviceIPv4};
    IntParamForLineEdit devicePort{
        "设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
        AppConfig::DAQNetwork::devicePortMax, showMsg_
    };
    QPointer<QPushButton> btnConnect = new QPushButton("连接设备");
    QPointer<QPushButton> btnDisconnect = new QPushButton("断开连接");

    // ── 采集参数 ──────────────────────────────────────────────
    IntParamForLineEdit gain{
        "增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax, showMsg_
    };
    IntParamForLineEdit maxValue{
        "最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin, AppConfig::DAQAcqer::maxValueMax,
        showMsg_
    };
    IntParamForLineEdit acqDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax, showMsg_
    };
    QPointer<QPushButton> btnSendParams = new QPushButton("发送参数");

    // ── 采集测试 ──────────────────────────────────────────────
    BoolForCheckBox testSave{"保存数据", false, showMsg_};
    IntParamForLineEdit testDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax, showMsg_
    };
    QPointer<QPushButton> btnTestStart = new QPushButton("开始采集");
    QPointer<QPushButton> btnTestStop = new QPushButton("停止采集");
};

// ============================================================
// PTZModule — 云台（PTZ）设备模块（串口 / 电机参数 / 云台测试）
// 结构同 DAQModule：持 AppStatusBar&，两段式 wire(RUNManager&) 自连接。
// 九宫格方向键用 makeBtn 造（大字 QToolButton），仅本模块用，故移进来。
// ============================================================
class PTZModule : public QObject {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

    static QToolButton *makeBtn(const QString &text) {
        auto *btn = new QToolButton();
        btn->setContentsMargins(0, 0, 0, 0);
        btn->setText(text);
        btn->setAutoRaise(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        auto f = btn->font();
        f.setPointSize(24);
        f.setBold(true);
        btn->setFont(f);
        btn->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
        btn->setMinimumSize(56, 56);
        btn->setIconSize(QSize(0, 0));
        return btn;
    }

public:
    explicit PTZModule(AppStatusBar &status) : status_(status) {}

    void wire(RUNManager &rm); // 串口连/断 · 电机参数指令（云台测试 TODO）

    // ── 串口 ──────────────────────────────────────────────────
    SerialPortListForComboBox serialPort{"串口", {}, showMsg_};
    BaudRateListForComboBox baudRate{"波特率", {}, showMsg_, AppConfig::PTZSerial::baudRate};
    DataBitsListForComboBox dataBits{"数据位", {}, showMsg_, AppConfig::PTZSerial::dataBits};
    StopBitsListForComboBox stopBits{"停止位", {}, showMsg_, AppConfig::PTZSerial::stopBits};
    ParityListForComboBox parity{"校验位", {}, showMsg_, AppConfig::PTZSerial::parity};
    QPointer<QPushButton> btnConnect = new QPushButton("连接串口");
    QPointer<QPushButton> btnDisconnect = new QPushButton("断开串口");

    // ── 电机参数 ──────────────────────────────────────────────
    IntParamForLineEdit preset{
        "预置位", AppConfig::PTZMotor::preset, AppConfig::PTZMotor::presetMin, AppConfig::PTZMotor::presetMax, showMsg_
    };
    QPointer<QPushButton> btnSetPreset = new QPushButton("设置预置位");
    QPointer<QPushButton> btnRecallPreset = new QPushButton("取消预置位");
    QPointer<QPushButton> btnSelfCheckOn = new QPushButton("开启自检");
    QPointer<QPushButton> btnSelfCheckOff = new QPushButton("关闭自检");
    QPointer<QPushButton> btnAngleRealtime = new QPushButton("角度实时回传");
    QPointer<QPushButton> btnAngleQuery = new QPushButton("角度手动查询");
    QPointer<QPushButton> btnQueryH = new QPushButton("查询水平角");
    QPointer<QPushButton> btnQueryV = new QPushButton("查询俯仰角");

    // ── 云台测试（九宫格方向 + 速度滑块 + 角度输入）────────────
    IntParamForSlider hSpeed{
        "水平速度", AppConfig::PTZTest::hSpeed, AppConfig::PTZTest::hSpeedMin, AppConfig::PTZTest::hSpeedMax,
        showMsg_, AppConfig::PTZTest::hSpeedStep
    };
    IntParamForSlider vSpeed{
        "垂直速度", AppConfig::PTZTest::vSpeed, AppConfig::PTZTest::vSpeedMin, AppConfig::PTZTest::vSpeedMax,
        showMsg_, AppConfig::PTZTest::vSpeedStep
    };
    DoubleParamForLineEdit hAngle{
        "水平角", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, showMsg_
    };
    DoubleParamForLineEdit vAngle{
        "俯仰角", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax, showMsg_
    };
    QPointer<QToolButton> btnLeftUp = makeBtn(QStringLiteral("↖"));
    QPointer<QToolButton> btnUp = makeBtn(QStringLiteral("↑"));
    QPointer<QToolButton> btnRightUp = makeBtn(QStringLiteral("↗"));
    QPointer<QToolButton> btnLeft = makeBtn(QStringLiteral("←"));
    QPointer<QToolButton> btnStop = makeBtn(QStringLiteral("■"));
    QPointer<QToolButton> btnRight = makeBtn(QStringLiteral("→"));
    QPointer<QToolButton> btnLeftDown = makeBtn(QStringLiteral("↙"));
    QPointer<QToolButton> btnDown = makeBtn(QStringLiteral("↓"));
    QPointer<QToolButton> btnRightDown = makeBtn(QStringLiteral("↘"));
    QPointer<QPushButton> btnTestStart = new QPushButton("开始测试");
    QPointer<QPushButton> btnTestStop = new QPushButton("立即停止");
};

// ============================================================
// RUNModule — 采集运行模块（定轴 / 四轴 / 站点标定）
// 持 AppStatusBar&。两类连接：
//   · 内部联动（无 runManager 依赖）在 ctor 里：标定输出只读 + 四轴等距 +90° 联动。
//   · wire(RUNManager&)：开始/停止采集、从工具页导入标定、计算标定。
// ============================================================
class RUNModule : public QObject {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit RUNModule(AppStatusBar &status) : status_(status) {
        // 站点标定·计算输出：只读展示（值由"计算标定"setValue 写入）
        calibOutZeroAzimuth.edit()->setEnabled(false);
        calibOutZeroElevation.edit()->setEnabled(false);
        calibOutZeroRoll.edit()->setEnabled(false);
        calibOutResidual.edit()->setEnabled(false);

        // 四轴等距约束：改任一水平轴 → 其余三个按 +90° 顺延（仅勾选时联动；取消则各自独立）。
        // setValue 走 QSignalBlocker 不发 valueEdited，互相 setValue 不递归。接收方=本模块。
        connect(&fourAxisH1, &DoubleParamForLineEdit::valueEdited, this, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH1.value());
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 270.0));
        });
        connect(&fourAxisH2, &DoubleParamForLineEdit::valueEdited, this, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH2.value());
            fourAxisH1.setValue(LidarToolkit::Wrap360(b + 270.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 180.0));
        });
        connect(&fourAxisH3, &DoubleParamForLineEdit::valueEdited, this, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH3.value());
            fourAxisH1.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 270.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 90.0));
        });
        connect(&fourAxisH4, &DoubleParamForLineEdit::valueEdited, this, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH4.value());
            fourAxisH1.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 270.0));
        });
        // 勾选「等距约束」的一刻立即把四轴拉回等距（以 H1 为基准 +90° 顺延）。
        connect(&fourAxisEquidistant, &BoolForCheckBox::toggled, this, [this](const bool on) {
            if (!on) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH1.value());
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 270.0));
        });
    }

    void wire(RUNManager &rm); // 开始/停止采集 · 从工具页导入标定 · 计算标定

    // ── 定轴采集（站点标定三元组 + 方位角 + 高度角）────────────
    DoubleParamForLineEdit fixedZeroAzimuth{
        "零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
        AppConfig::SiteCalib::azimuthMax, showMsg_
    };
    DoubleParamForLineEdit fixedZeroElevation{
        "零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
        AppConfig::SiteCalib::elevationMax, showMsg_
    };
    DoubleParamForLineEdit fixedZeroRoll{
        "零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
        AppConfig::SiteCalib::rollMax, showMsg_
    };
    DoubleParamForLineEdit fixedHAngle{
        "方位角", AppConfig::RUNFixedAxis::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, showMsg_
    };
    DoubleParamForLineEdit fixedVAngle{
        "高度角", AppConfig::RUNFixedAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax, showMsg_
    };
    IntParamForLineEdit fixedDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax, showMsg_
    };
    QPointer<QPushButton> btnFixedStart = new QPushButton("开始采集");
    QPointer<QPushButton> btnFixedStop = new QPushButton("停止采集");
    QPointer<QPushButton> btnFixedPaste = new QPushButton("从工具页导入标定");

    // ── 四轴采集（等距/自定合并；等距约束开→四轴 +90° 联动，关→各自独立）──
    DoubleParamForLineEdit fourAxisZeroAzimuth{
        "零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
        AppConfig::SiteCalib::azimuthMax, showMsg_
    };
    DoubleParamForLineEdit fourAxisZeroElevation{
        "零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
        AppConfig::SiteCalib::elevationMax, showMsg_
    };
    DoubleParamForLineEdit fourAxisZeroRoll{
        "零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
        AppConfig::SiteCalib::rollMax, showMsg_
    };
    BoolForCheckBox fourAxisEquidistant{"等距约束", AppConfig::RUNFourAxis::equidistant, showMsg_};
    DoubleParamForLineEdit fourAxisH1{
        "方位角① （°）", AppConfig::RUNFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, showMsg_
    };
    DoubleParamForLineEdit fourAxisH2{
        "方位角② （°）", AppConfig::RUNFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, showMsg_
    };
    DoubleParamForLineEdit fourAxisH3{
        "方位角③ （°）", AppConfig::RUNFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, showMsg_
    };
    DoubleParamForLineEdit fourAxisH4{
        "方位角④ （°）", AppConfig::RUNFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax, showMsg_
    };
    DoubleParamForLineEdit fourAxisVAngle{
        "高度角（°）", AppConfig::RUNFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax, showMsg_
    };
    IntParamForLineEdit fourAxisDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
        AppConfig::DAQAcqer::durationMax, showMsg_
    };
    QPointer<QPushButton> btnFourStart = new QPushButton("开始采集");
    QPointer<QPushButton> btnFourStop = new QPushButton("停止采集");
    QPointer<QPushButton> btnFourPaste = new QPushButton("从工具页导入标定");

    // ── 站点标定（四点，每点 方位角+高度角 挤一行；水平角固定 0/90/180/270）──
    DualDoubleParamForLineEdit calibPoint1{
        "① 水平角 = 0°",
        "方位角", AppConfig::SiteCalib::azimuth1, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        showMsg_
    };
    DualDoubleParamForLineEdit calibPoint2{
        "② 水平角 = 90°",
        "方位角", AppConfig::SiteCalib::azimuth2, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        showMsg_
    };
    DualDoubleParamForLineEdit calibPoint3{
        "③ 水平角 = 180°",
        "方位角", AppConfig::SiteCalib::azimuth3, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        showMsg_
    };
    DualDoubleParamForLineEdit calibPoint4{
        "④ 水平角 = 270°",
        "方位角", AppConfig::SiteCalib::azimuth4, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        showMsg_
    };
    QPointer<QPushButton> btnCalibCompute = new QPushButton("计算标定");

    // ── 站点标定·计算输出（只读，ctor 关 Enable；采集页"导入"从这四个取数）──
    DoubleParamForLineEdit calibOutZeroAzimuth{
        "零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
        AppConfig::SiteCalib::azimuthMax, showMsg_
    };
    DoubleParamForLineEdit calibOutZeroElevation{
        "零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
        AppConfig::SiteCalib::elevationMax, showMsg_
    };
    DoubleParamForLineEdit calibOutZeroRoll{
        "零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
        AppConfig::SiteCalib::rollMax, showMsg_
    };
    DoubleParamForLineEdit calibOutResidual{
        "拟合角残差（°）", 0.0, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, showMsg_
    };
};

// ============================================================
// PLTModule — 绘图（PLT）模块：4 张图表 + 各自的 range / colorMap 设置参数
// 无设备连接（图表经自身 ctor 消费 range 参数自连），故无 wire、非 QObject。
// 图表 widget 须声明在其消费的 range 参数之后（成员初始化按声明序）。
// ============================================================
class PLTModule {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit PLTModule(AppStatusBar &status) : status_(status) {}

    // ── 3D HOM 功率谱 ─────────────────────────────────────────
    IntRangeForLineEdit plt3DHOMRow{
        "距离门范围", AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax, AppConfig::PLT3DHOM::rowMin,
        AppConfig::PLT3DHOM::rowMax, showMsg_
    };
    IntRangeForLineEdit plt3DHOMCol{
        "频率值范围", AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax, AppConfig::PLT3DHOM::colMin,
        AppConfig::PLT3DHOM::colMax, showMsg_
    };
    Int64RangeForLineEdit plt3DHOMVal{"功率谱范围", AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax, showMsg_};
    ColorMapListForComboBox plt3DHOMColorMap{"颜色图", showMsg_};

    // ── 3D CDL 功率谱 ─────────────────────────────────────────
    IntRangeForLineEdit plt3DCDLRow{
        "距离门范围", AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax, AppConfig::PLT3DCDL::rowMin,
        AppConfig::PLT3DCDL::rowMax, showMsg_
    };
    IntRangeForLineEdit plt3DCDLCol{
        "频率值范围", AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax, AppConfig::PLT3DCDL::colMin,
        AppConfig::PLT3DCDL::colMax, showMsg_
    };
    Int64RangeForLineEdit plt3DCDLVal{"功率谱范围", AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax, showMsg_};
    ColorMapListForComboBox plt3DCDLColorMap{"颜色图", showMsg_};

    // ── 2D HOM ────────────────────────────────────────────────
    IntRangeForLineEdit plt2DHOMDist{"距离范围", AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax, showMsg_};
    IntRangeForLineEdit plt2DHOMWS{
        "风速范围", AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax, AppConfig::PLT2DHOM::wsMin,
        AppConfig::PLT2DHOM::wsMax, showMsg_
    };
    IntRangeForLineEdit plt2DHOMCNR{
        "CNR 范围", AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax, AppConfig::PLT2DHOM::cnrMin,
        AppConfig::PLT2DHOM::cnrMax, showMsg_
    };

    // ── 2D CDL ────────────────────────────────────────────────
    IntRangeForLineEdit plt2DCDLDist{"距离范围", AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax, showMsg_};
    IntRangeForLineEdit plt2DCDLWS{
        "风速范围", AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax, AppConfig::PLT2DCDL::wsMin,
        AppConfig::PLT2DCDL::wsMax, showMsg_
    };
    IntRangeForLineEdit plt2DCDLCNR{
        "CNR 范围", AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax, AppConfig::PLT2DCDL::cnrMin,
        AppConfig::PLT2DCDL::cnrMax, showMsg_
    };

    // ── 图表 Widget（消费上面的 range 参数，故声明在其后）──────
    QPointer<VTK3DBase> hom3DChart = new VTK3DBase(
        {AppConfig::DataProcessConfig::homSpecFreq, AppConfig::DataProcessConfig::homSpecDbin},
        plt3DHOMRow, plt3DHOMCol, plt3DHOMVal, plt3DHOMColorMap);
    QPointer<VTK3DBase> cdl3DChart = new VTK3DBase(
        {AppConfig::DataProcessConfig::cdlSpecFreq, AppConfig::DataProcessConfig::cdlSpecDbin},
        plt3DCDLRow, plt3DCDLCol, plt3DCDLVal, plt3DCDLColorMap);
    QPointer<QCP2DBase> hom2DChart = new QCP2DBase(
        {AppConfig::DataProcessConfig::homSpecDbin, AppConfig::DataProcessConfig::homDBinDist},
        plt2DHOMDist, plt2DHOMWS, plt2DHOMCNR);
    QPointer<QCP2DBase> cdl2DChart = new QCP2DBase(
        {AppConfig::DataProcessConfig::cdlSpecDbin, AppConfig::DataProcessConfig::cdlDBinDist},
        plt2DCDLDist, plt2DCDLWS, plt2DCDLCNR);
};

// ============================================================
// AppParamUIStore — 全局参数与 UI 控件聚合
//
// 参数对象（原 AppParamStore）：
//   每个参数对象携带两个回调：
//     callback       — 值变更通知（程序逻辑用，如联动更新其他参数）
//     messageCallback — 状态栏消息
//   messageCallback 统一绑定到 statusBar.showMessage()，
//   callback 留空占位，后续按需填充。
//
// UI 控件（原 AppUIStore）：
//   聚合所有按钮和图表 widget 指针，使用 QPointer 防悬空。
// ============================================================

class AppParamUIStore {
public:
    // 标定输出只读、四轴等距联动等"内部联动"已下沉到各模块 ctor（RUNModule）。
    AppParamUIStore() = default;

    ~AppParamUIStore() = default;

    AppParamUIStore(const AppParamUIStore &) = delete;
    AppParamUIStore &operator=(const AppParamUIStore &) = delete;
    AppParamUIStore(AppParamUIStore &&) = delete;
    AppParamUIStore &operator=(AppParamUIStore &&) = delete;

    // ════════════════════════════════════════════════════════════
    // 状态栏（声明在所有模块之前 → 析构逆序时最后销毁 → 活得比每个模块都久）。
    //   各模块按 AppStatusBar& 引用持有它，并各自派生一份 showMsg_ 给 param 的
    //   messageCallback。statusBar 最后亡 → 模块析构期回调仍安全（结构性，非纪律）。
    // ════════════════════════════════════════════════════════════
    AppStatusBar statusBar;

    // ════════════════════════════════════════════════════════════
    // 四大模块（各自持 params + 按钮 + 图表，自带 showMsg_，并自连接）。
    //   wire(RUNManager&) 两段式：store 先整体构造（零 runManager 依赖），AppWindow
    //   在 runManager_ 就绪后逐模块 wire（PLT 无设备连接，无 wire）。
    // ════════════════════════════════════════════════════════════
    DAQModule daq{statusBar}; // 网络 / 采集参数 / 采集测试
    PTZModule ptz{statusBar}; // 串口 / 电机参数 / 云台测试
    RUNModule run{statusBar}; // 定轴 / 四轴 / 站点标定
    PLTModule plt{statusBar}; // 4 张图表 + range / colorMap 设置
};
