#pragma once
#include <QPointer>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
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
        offsetFourH1.edit()->setEnabled(false);
        offsetFourH2.edit()->setEnabled(false);
        offsetFourH3.edit()->setEnabled(false);
        offsetFourH4.edit()->setEnabled(false);
        // 站点标定·计算输出：只读展示，关 Enable（值由工具页计算 setValue 写入）
        calibOutZeroHeading.edit()->setEnabled(false);
        calibOutTiltAzimuth.edit()->setEnabled(false);
        calibOutTiltMag.edit()->setEnabled(false);
        QObject::connect(&offsetFourOffset, &IntParamForLineEdit::valueEdited, &statusBar, [this] {
            const int offset = offsetFourOffset.value() % 360;
            manualFourH1.setValue(offset);
            manualFourH2.setValue((offset + 90) % 360);
            manualFourH3.setValue((offset + 180) % 360);
            manualFourH4.setValue((offset + 270) % 360);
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
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── DAQ 采集测试 ───────────────────────────────────────────
    BoolForCheckBox daqTestSave{"保存数据", false, [this](const QString &msg) { statusBar.showMessage(msg); }};
    IntParamForLineEdit testDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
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
    IntParamForLineEdit ptzHAngle{
        "水平角度", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit ptzVAngle{
        "垂直角度", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 定轴采集 ───────────────────────────────────────────
    IntParamForLineEdit fixedHAngle{
        "水平角度", AppConfig::RUNFixedAxis::hAngle, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit fixedVAngle{
        "垂直角度", AppConfig::RUNFixedAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit fixedDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 偏移四轴采集 ───────────────────────────────────────
    IntParamForLineEdit offsetFourOffset{
        "角度偏移", AppConfig::RUNOffsetFourAxis::offset, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH1{
        "水平轴 1", AppConfig::RUNOffsetFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH2{
        "水平轴 2", AppConfig::RUNOffsetFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH3{
        "水平轴 3", AppConfig::RUNOffsetFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourH4{
        "水平轴 4", AppConfig::RUNOffsetFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourVAngle{
        "垂直角度", AppConfig::RUNOffsetFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit offsetFourDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 手动四轴采集 ───────────────────────────────────────
    IntParamForLineEdit manualFourRef{
        "参考角度", AppConfig::RUNManualFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH1{
        "水平轴 1", AppConfig::RUNManualFourAxis::h1, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH2{
        "水平轴 2", AppConfig::RUNManualFourAxis::h2, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH3{
        "水平轴 3", AppConfig::RUNManualFourAxis::h3, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourH4{
        "水平轴 4", AppConfig::RUNManualFourAxis::h4, AppConfig::PTZMotor::hAngleMin, AppConfig::PTZMotor::hAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourVAngle{
        "垂直角度", AppConfig::RUNManualFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin, AppConfig::PTZMotor::vAngleMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    IntParamForLineEdit manualFourDuration{
        "累积时间", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin, AppConfig::DAQAcqer::durationMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 站点标定（四点：航向 + 俯仰，pan 固定 0/90/180/270）─
    DoubleParamForLineEdit calibHead1{
        "航向", AppConfig::SiteCalib::heading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibPitch1{
        "俯仰", AppConfig::SiteCalib::pitch, AppConfig::SiteCalib::pitchMin, AppConfig::SiteCalib::pitchMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibHead2{
        "航向", AppConfig::SiteCalib::heading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibPitch2{
        "俯仰", AppConfig::SiteCalib::pitch, AppConfig::SiteCalib::pitchMin, AppConfig::SiteCalib::pitchMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibHead3{
        "航向", AppConfig::SiteCalib::heading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibPitch3{
        "俯仰", AppConfig::SiteCalib::pitch, AppConfig::SiteCalib::pitchMin, AppConfig::SiteCalib::pitchMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibHead4{
        "航向", AppConfig::SiteCalib::heading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibPitch4{
        "俯仰", AppConfig::SiteCalib::pitch, AppConfig::SiteCalib::pitchMin, AppConfig::SiteCalib::pitchMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 站点标定·计算输出（只读：关 Enable；采集页"导入"从这三个参数对象取数）──
    DoubleParamForLineEdit calibOutZeroHeading{
        "零位航向 α₀", AppConfig::SiteCalib::zeroHeading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibOutTiltAzimuth{
        "倾斜方位 β", AppConfig::SiteCalib::tiltAzimuth, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit calibOutTiltMag{
        "倾斜角 γ", AppConfig::SiteCalib::tiltMag, AppConfig::SiteCalib::tiltMagMin, AppConfig::SiteCalib::tiltMagMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };

    // ── RUN 各采集页"现用站点标定"（α₀/β/γ，可手填或从工具页导入）──
    // 三页各一份（不同采集用户、各自自包含）；统一从工具页最近结果导入避免漂移。
    DoubleParamForLineEdit fixedZeroHeading{
        "零位航向", AppConfig::SiteCalib::zeroHeading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fixedTiltAzimuth{
        "倾斜方位", AppConfig::SiteCalib::tiltAzimuth, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit fixedTiltMag{
        "倾斜角", AppConfig::SiteCalib::tiltMag, AppConfig::SiteCalib::tiltMagMin, AppConfig::SiteCalib::tiltMagMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit offsetZeroHeading{
        "零位航向", AppConfig::SiteCalib::zeroHeading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit offsetTiltAzimuth{
        "倾斜方位", AppConfig::SiteCalib::tiltAzimuth, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit offsetTiltMag{
        "倾斜角", AppConfig::SiteCalib::tiltMag, AppConfig::SiteCalib::tiltMagMin, AppConfig::SiteCalib::tiltMagMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit manualZeroHeading{
        "零位航向", AppConfig::SiteCalib::zeroHeading, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit manualTiltAzimuth{
        "倾斜方位", AppConfig::SiteCalib::tiltAzimuth, AppConfig::SiteCalib::headingMin, AppConfig::SiteCalib::headingMax,
        [this](const QString &msg) { statusBar.showMessage(msg); }
    };
    DoubleParamForLineEdit manualTiltMag{
        "倾斜角", AppConfig::SiteCalib::tiltMag, AppConfig::SiteCalib::tiltMagMin, AppConfig::SiteCalib::tiltMagMax,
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
    QPointer<QPushButton> btnPTZQueryH_ = new QPushButton("查询水平角度");
    QPointer<QPushButton> btnPTZQueryV_ = new QPushButton("查询垂直角度");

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

    // ── RUN 偏移四轴采集 ──────────────────────────────────────
    QPointer<QPushButton> btnRUNOffsetStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNOffsetStop_ = new QPushButton("停止采集");

    // ── RUN 手动四轴采集 ──────────────────────────────────────
    QPointer<QPushButton> btnRUNManualStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNManualStop_ = new QPushButton("停止采集");

    // ── RUN 站点标定（计算按钮 + 残差只读展示；α₀/β/γ 输出见 calibOut* 参数对象）──
    QPointer<QPushButton> btnSiteCalibCompute_ = new QPushButton("计算标定");
    QPointer<QLabel> calibResResidual_ = new QLabel("—");

    // ── RUN 各采集页"导入标定"按钮（从工具页最近结果拷数）──────
    QPointer<QPushButton> btnFixedPasteCalib_ = new QPushButton("从工具页导入标定");
    QPointer<QPushButton> btnOffsetPasteCalib_ = new QPushButton("从工具页导入标定");
    QPointer<QPushButton> btnManualPasteCalib_ = new QPushButton("从工具页导入标定");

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
