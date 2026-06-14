#pragma once
#include <QPointer>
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
    AppParamUIStore() {
        // 站点标定·计算输出：只读展示，关 Enable（值由工具页计算 setValue 写入）
        calibOutZeroAzimuth.edit()->setEnabled(false);
        calibOutZeroElevation.edit()->setEnabled(false);
        calibOutZeroRoll.edit()->setEnabled(false);
        calibOutResidual.edit()->setEnabled(false);

        // 四轴采集·等距约束：四个水平轴均可编辑，改任一个，其余三个自动按 +90° 顺延。
        // 仅当「等距约束」勾选时联动；取消勾选 → 四轴各自独立（自定模式），联动直接返回。
        // setValue 只刷新、不发 valueEdited（QSignalBlocker），故互相 setValue 不会递归。
        // 角度为 double，回绕用 LidarToolkit::Wrap360（fmod 到 [0, 360)）。
        QObject::connect(&fourAxisH1, &DoubleParamForLineEdit::valueEdited, &statusBar, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH1.value());
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 270.0));
        });
        QObject::connect(&fourAxisH2, &DoubleParamForLineEdit::valueEdited, &statusBar, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH2.value());
            fourAxisH1.setValue(LidarToolkit::Wrap360(b + 270.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 180.0));
        });
        QObject::connect(&fourAxisH3, &DoubleParamForLineEdit::valueEdited, &statusBar, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH3.value());
            fourAxisH1.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 270.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 90.0));
        });
        QObject::connect(&fourAxisH4, &DoubleParamForLineEdit::valueEdited, &statusBar, [this] {
            if (!fourAxisEquidistant.value()) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH4.value());
            fourAxisH1.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 270.0));
        });
        // 勾选「等距约束」的一刻立即把四轴拉回等距（以 H1 为基准 +90° 顺延）。
        QObject::connect(&fourAxisEquidistant, &BoolForCheckBox::toggled, &statusBar, [this](const bool on) {
            if (!on) { return; }
            const double b = LidarToolkit::Wrap360(fourAxisH1.value());
            fourAxisH2.setValue(LidarToolkit::Wrap360(b + 90.0));
            fourAxisH3.setValue(LidarToolkit::Wrap360(b + 180.0));
            fourAxisH4.setValue(LidarToolkit::Wrap360(b + 270.0));
        });
    }

    ~AppParamUIStore() = default;

    AppParamUIStore(const AppParamUIStore &) = delete;
    AppParamUIStore &operator=(const AppParamUIStore &) = delete;
    AppParamUIStore(AppParamUIStore &&) = delete;
    AppParamUIStore &operator=(AppParamUIStore &&) = delete;

    static QToolButton *makeBtn(const QString &text, QWidget *parent = nullptr) {
        auto *btn = new QToolButton(parent);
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

    // ════════════════════════════════════════════════════════════
    // 参数对象
    // ════════════════════════════════════════════════════════════

    // ── DAQ 网络 ──────────────────────────────────────────────
    NetworkInterfaceListForComboBox networkInterface{
        "网卡", {}, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IPv4ParamForLineEdit hostIPv4{
        "本机 IPv4", [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::DAQNetwork::hostIPv4
    };
    IntParamForLineEdit hostPort{
        "本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin, AppConfig::DAQNetwork::hostPortMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    MACParamForLineEdit deviceMAC{
        "设备 MAC", [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::DAQNetwork::deviceMAC
    };
    IPv4ParamForLineEdit deviceIPv4{
        "设备 IPv4", [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::DAQNetwork::deviceIPv4
    };
    IntParamForLineEdit devicePort{
        "设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
        AppConfig::DAQNetwork::devicePortMax, [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── DAQ 采集参数 ───────────────────────────────────────────
    IntParamForLineEdit gain{
        "增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit maxValue{
        "最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin, AppConfig::DAQAcqer::maxValueMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit acqDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── DAQ 采集测试 ───────────────────────────────────────────
    BoolForCheckBox daqTestSave{"保存数据", false, [this](const QString &msg) { statusBar.showMessage(msg); }};
    IntParamForLineEdit testDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── PTZ 电机参数 ───────────────────────────────────────────
    IntParamForLineEdit preset{
        "预置位", AppConfig::PTZMotor::preset, AppConfig::PTZMotor::presetMin, AppConfig::PTZMotor::presetMax,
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
        "水平速度", AppConfig::PTZTest::hSpeed, AppConfig::PTZTest::hSpeedMin, AppConfig::PTZTest::hSpeedMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZTest::hSpeedStep
    };
    IntParamForSlider ptzVSpeed{
        "垂直速度", AppConfig::PTZTest::vSpeed, AppConfig::PTZTest::vSpeedMin, AppConfig::PTZTest::vSpeedMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }, AppConfig::PTZTest::vSpeedStep
    };
    DoubleParamForLineEdit ptzHAngle{
        "水平角", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit ptzVAngle{
        "俯仰角", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 定轴采集 ───────────────────────────────────────────
    DoubleParamForLineEdit fixedHAngle{
        "方位角", AppConfig::RUNFixedAxis::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fixedVAngle{
        "高度角", AppConfig::RUNFixedAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit fixedDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 四轴采集（等距/自定合并；等距约束开→四轴 +90° 联动，关→各自独立）──
    BoolForCheckBox fourAxisEquidistant{
        "等距约束", AppConfig::RUNFourAxis::equidistant, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisH1{
        "方位角① （°）", AppConfig::RUNFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisH2{
        "方位角② （°）", AppConfig::RUNFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisH3{
        "方位角③ （°）", AppConfig::RUNFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisH4{
        "方位角④ （°）", AppConfig::RUNFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisVAngle{
        "高度角（°）", AppConfig::RUNFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit fourAxisDuration{
        "累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 站点标定（四点，每点 方位角+高度角 挤一行；水平角固定 0/90/180/270）─
    DualDoubleParamForLineEdit calibPoint1{
        "① 水平角 = 0°",
        "方位角", AppConfig::SiteCalib::azimuth1, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DualDoubleParamForLineEdit calibPoint2{
        "② 水平角 = 90°",
        "方位角", AppConfig::SiteCalib::azimuth2, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DualDoubleParamForLineEdit calibPoint3{
        "③ 水平角 = 180°",
        "方位角", AppConfig::SiteCalib::azimuth3, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DualDoubleParamForLineEdit calibPoint4{
        "④ 水平角 = 270°",
        "方位角", AppConfig::SiteCalib::azimuth4, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        "高度角", AppConfig::SiteCalib::elevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 站点标定·计算输出（只读：关 Enable；采集页"导入"从这三个参数对象取数）──
    DoubleParamForLineEdit calibOutZeroAzimuth{
        "零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibOutZeroElevation{
        "零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibOutZeroRoll{
        "零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibOutResidual{
        "拟合角残差（°）", 0.0, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 各采集页"现用站点标定"（零位方位角/高度角/翻滚角，可手填或从工具页导入）──
    // 三页各一份（不同采集用户、各自自包含）；统一从工具页最近结果导入避免漂移。
    DoubleParamForLineEdit fixedZeroAzimuth{
        "零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fixedZeroElevation{
        "零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fixedZeroRoll{
        "零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisZeroAzimuth{
        "零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisZeroElevation{
        "零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fourAxisZeroRoll{
        "零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── 状态栏 ────────────────────────────────────────────────
    AppStatusBar statusBar;

    // ── PLT 3D HOM 功率谱 ─────────────────────────────────────
    IntRangeForLineEdit plt3DHOMRow{
        "距离门范围", AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax, AppConfig::PLT3DHOM::rowMin,
        AppConfig::PLT3DHOM::rowMax, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt3DHOMCol{
        "频率值范围", AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax, AppConfig::PLT3DHOM::colMin,
        AppConfig::PLT3DHOM::colMax, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    Int64RangeForLineEdit plt3DHOMVal{
        "功率谱范围", AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    ColorMapListForComboBox plt3DHOMColorMap{"颜色图", [this](const QString &msg) { statusBar.showMessage(msg); }};

    // ── PLT 3D CDL 功率谱 ─────────────────────────────────────
    IntRangeForLineEdit plt3DCDLRow{
        "距离门范围", AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax, AppConfig::PLT3DCDL::rowMin,
        AppConfig::PLT3DCDL::rowMax, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt3DCDLCol{
        "频率值范围", AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax, AppConfig::PLT3DCDL::colMin,
        AppConfig::PLT3DCDL::colMax, [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    Int64RangeForLineEdit plt3DCDLVal{
        "功率谱范围", AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    ColorMapListForComboBox plt3DCDLColorMap{"颜色图", [this](const QString &msg) { statusBar.showMessage(msg); }};

    // ── PLT 2D HOM ────────────────────────────────────────────
    IntRangeForLineEdit plt2DHOMDist{
        "距离范围", AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DHOMWS{
        "风速范围", AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax,
        AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DHOMCNR{
        "CNR 范围", AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax,
        AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── PLT 2D CDL ────────────────────────────────────────────
    IntRangeForLineEdit plt2DCDLDist{
        "距离范围", AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DCDLWS{
        "风速范围", AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax,
        AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntRangeForLineEdit plt2DCDLCNR{
        "CNR 范围", AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax,
        AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ════════════════════════════════════════════════════════════
    // UI 控件
    // ════════════════════════════════════════════════════════════

    // ── DAQ 网络 ──────────────────────────────────────────────
    QPointer<QPushButton> btnDAQConnect_ = new QPushButton("连接设备");
    QPointer<QPushButton> btnDAQDisconnect_ = new QPushButton("断开连接");

    // ── DAQ 采集参数 ──────────────────────────────────────────
    QPointer<QPushButton> btnDAQSendParams_ = new QPushButton("发送参数");

    // ── DAQ 采集测试 ──────────────────────────────────────────
    QPointer<QPushButton> btnDAQTestStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnDAQTestStop_ = new QPushButton("停止采集");

    // ── PTZ 串口 ──────────────────────────────────────────────
    QPointer<QPushButton> btnPTZConnect_ = new QPushButton("连接串口");
    QPointer<QPushButton> btnPTZDisconnect_ = new QPushButton("断开串口");

    // ── PTZ 电机参数 ──────────────────────────────────────────
    QPointer<QPushButton> btnPTZSetPreset_ = new QPushButton("设置预置位");
    QPointer<QPushButton> btnPTZRecallPreset_ = new QPushButton("取消预置位");
    QPointer<QPushButton> btnPTZSelfCheckOn_ = new QPushButton("开启自检");
    QPointer<QPushButton> btnPTZSelfCheckOff_ = new QPushButton("关闭自检");
    QPointer<QPushButton> btnPTZAngleRealtime_ = new QPushButton("角度实时回传");
    QPointer<QPushButton> btnPTZAngleQuery_ = new QPushButton("角度手动查询");
    QPointer<QPushButton> btnPTZQueryH_ = new QPushButton("查询水平角");
    QPointer<QPushButton> btnPTZQueryV_ = new QPushButton("查询俯仰角");

    // ── PTZ 云台测试（九宫格 + 角度测试）────────────────────
    QPointer<QToolButton> btnPTZLeftUp_ = makeBtn(QStringLiteral("↖"));
    QPointer<QToolButton> btnPTZUp_ = makeBtn(QStringLiteral("↑"));
    QPointer<QToolButton> btnPTZRightUp_ = makeBtn(QStringLiteral("↗"));
    QPointer<QToolButton> btnPTZLeft_ = makeBtn(QStringLiteral("←"));
    QPointer<QToolButton> btnPTZStop_ = makeBtn(QStringLiteral("■"));
    QPointer<QToolButton> btnPTZRight_ = makeBtn(QStringLiteral("→"));
    QPointer<QToolButton> btnPTZLeftDown_ = makeBtn(QStringLiteral("↙"));
    QPointer<QToolButton> btnPTZDown_ = makeBtn(QStringLiteral("↓"));
    QPointer<QToolButton> btnPTZRightDown_ = makeBtn(QStringLiteral("↘"));
    QPointer<QPushButton> btnPTZTestStart_ = new QPushButton("开始测试");
    QPointer<QPushButton> btnPTZTestStop_ = new QPushButton("立即停止");

    // ── RUN 定轴采集 ──────────────────────────────────────────
    QPointer<QPushButton> btnRUNFixedStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNFixedStop_ = new QPushButton("停止采集");

    // ── RUN 四轴采集 ──────────────────────────────────────────
    QPointer<QPushButton> btnRUNFourStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNFourStop_ = new QPushButton("停止采集");

    // ── RUN 站点标定（计算按钮；残差与零位姿态输出均见 calibOut* 参数对象）──
    QPointer<QPushButton> btnSiteCalibCompute_ = new QPushButton("计算标定");

    // ── RUN 各采集页"导入标定"按钮（从工具页最近结果拷数）──────
    QPointer<QPushButton> btnFixedPasteCalib_ = new QPushButton("从工具页导入标定");
    QPointer<QPushButton> btnFourPasteCalib_ = new QPushButton("从工具页导入标定");

    // ── 图表 Widget ──────────────────────────────────────────
    QPointer<VTK3DBase> hom3DChart_ = new VTK3DBase(
        {AppConfig::DataProcessConfig::homSpecFreq, AppConfig::DataProcessConfig::homSpecDbin},
        plt3DHOMRow, plt3DHOMCol, plt3DHOMVal, plt3DHOMColorMap);
    QPointer<VTK3DBase> cdl3DChart_ = new VTK3DBase(
        {AppConfig::DataProcessConfig::cdlSpecFreq, AppConfig::DataProcessConfig::cdlSpecDbin},
        plt3DCDLRow, plt3DCDLCol, plt3DCDLVal, plt3DCDLColorMap);
    QPointer<QCP2DBase> hom2DChart_ = new QCP2DBase(
        {AppConfig::DataProcessConfig::homSpecDbin, AppConfig::DataProcessConfig::homDBinDist},
        plt2DHOMDist, plt2DHOMWS, plt2DHOMCNR);
    QPointer<QCP2DBase> cdl2DChart_ = new QCP2DBase(
        {AppConfig::DataProcessConfig::cdlSpecDbin, AppConfig::DataProcessConfig::cdlDBinDist},
        plt2DCDLDist, plt2DCDLWS, plt2DCDLCNR);
};
