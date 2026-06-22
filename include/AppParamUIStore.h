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

// 各模块是纯数据聚合：持 params + 按钮，零后端依赖（不 include 设备/RUNManager，无前置声明）。
// 仅"纯 UI 内部联动"（无设备依赖）在自己 ctor 里接：四轴等距、标定输出只读、导入/计算标定。
// 按钮→设备/采集 的跨层 connect 一律在 AppWindow（最上层，同时见 store 与 RUNManager）做。

// ============================================================
// DAQModule — 数采（DAQ）设备模块
//
// 纯 struct（不继承 QObject）：connect 用 3 参重载，连接寿命挂在 sender（按钮 / 参数
// 对象，本就是 QObject）上；按钮 clicked 只从事件循环触发，teardown 期没有事件射向
// 已亡对象，故不需要模块自身做接收方。模块内部按 tab 再拆 3 个 sub-struct
// （网络 / 采集参数 / 采集测试）；各 sub-struct ctor 收 showMsg 转发给自己的 param。
//
// 两段式 wire：store 先整体构造（零 runManager 依赖），AppWindow 在 runManager_
// 就绪后调 wire(runManager_) 完成按钮 connect。wire 定义在 AppWindow.cpp。
// ============================================================
struct DAQModule {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

    explicit DAQModule(AppStatusBar &status) : status_(status) {}

    // ── 网络 ──────────────────────────────────────────────────
    struct Network {
        explicit Network(const std::function<void(const QString &)> &m)
            : networkInterface("网卡", {}, m),
              hostIPv4("本机 IPv4", m, AppConfig::DAQNetwork::hostIPv4),
              hostPort("本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin,
                       AppConfig::DAQNetwork::hostPortMax, m),
              deviceMAC("设备 MAC", m, AppConfig::DAQNetwork::deviceMAC),
              deviceIPv4("设备 IPv4", m, AppConfig::DAQNetwork::deviceIPv4),
              devicePort("设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
                         AppConfig::DAQNetwork::devicePortMax, m) {}
        NetworkInterfaceListForComboBox networkInterface;
        IPv4ParamForLineEdit hostIPv4;
        IntParamForLineEdit hostPort;
        MACParamForLineEdit deviceMAC;
        IPv4ParamForLineEdit deviceIPv4;
        IntParamForLineEdit devicePort;
        QPointer<QPushButton> btnConnect = new QPushButton("连接设备");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开连接");
    } network{showMsg_};

    // ── 采集参数 ──────────────────────────────────────────────
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax, m),
              maxValue("最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin,
                       AppConfig::DAQAcqer::maxValueMax, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params{showMsg_};

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test{showMsg_};
};

// 九宫格大字方向键工厂（仅 PTZ 云台测试用）
inline QToolButton *makeGridBtn(const QString &text) {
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

// ============================================================
// PTZModule — 云台（PTZ）设备模块（串口 / 电机参数 / 云台测试）
// 纯 struct，结构同 DAQModule：内部 3 个 sub-struct，ctor 转发 showMsg，3 参 connect。
// ============================================================
struct PTZModule {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

    explicit PTZModule(AppStatusBar &status) : status_(status) {}

    // ── 串口 ──────────────────────────────────────────────────
    struct Serial {
        explicit Serial(const std::function<void(const QString &)> &m)
            : serialPort("串口", {}, m),
              baudRate("波特率", {}, m, AppConfig::PTZSerial::baudRate),
              dataBits("数据位", {}, m, AppConfig::PTZSerial::dataBits),
              stopBits("停止位", {}, m, AppConfig::PTZSerial::stopBits),
              parity("校验位", {}, m, AppConfig::PTZSerial::parity) {}
        SerialPortListForComboBox serialPort;
        BaudRateListForComboBox baudRate;
        DataBitsListForComboBox dataBits;
        StopBitsListForComboBox stopBits;
        ParityListForComboBox parity;
        QPointer<QPushButton> btnConnect = new QPushButton("连接串口");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开串口");
    } serial{showMsg_};

    // ── 电机参数 ──────────────────────────────────────────────
    struct Motor {
        explicit Motor(const std::function<void(const QString &)> &m)
            : preset("预置位", AppConfig::PTZMotor::preset, AppConfig::PTZMotor::presetMin,
                     AppConfig::PTZMotor::presetMax, m) {}
        IntParamForLineEdit preset;
        QPointer<QPushButton> btnSetPreset = new QPushButton("设置预置位");
        QPointer<QPushButton> btnRecallPreset = new QPushButton("取消预置位");
        QPointer<QPushButton> btnSelfCheckOn = new QPushButton("开启自检");
        QPointer<QPushButton> btnSelfCheckOff = new QPushButton("关闭自检");
        QPointer<QPushButton> btnAngleRealtime = new QPushButton("角度实时回传");
        QPointer<QPushButton> btnAngleQuery = new QPushButton("角度手动查询");
        QPointer<QPushButton> btnQueryH = new QPushButton("查询水平角");
        QPointer<QPushButton> btnQueryV = new QPushButton("查询俯仰角");
    } motor{showMsg_};

    // ── 云台测试（九宫格方向 + 速度滑块 + 角度输入）────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : hSpeed("水平速度", AppConfig::PTZTest::hSpeed, AppConfig::PTZTest::hSpeedMin,
                     AppConfig::PTZTest::hSpeedMax, m, AppConfig::PTZTest::hSpeedStep),
              vSpeed("垂直速度", AppConfig::PTZTest::vSpeed, AppConfig::PTZTest::vSpeedMin,
                     AppConfig::PTZTest::vSpeedMax, m, AppConfig::PTZTest::vSpeedStep),
              hAngle("水平角", AppConfig::PTZTest::hAngle, AppConfig::PTZMotor::hAngleMin,
                     AppConfig::PTZMotor::hAngleMax, m),
              vAngle("俯仰角", AppConfig::PTZTest::vAngle, AppConfig::PTZMotor::vAngleMin,
                     AppConfig::PTZMotor::vAngleMax, m) {}
        IntParamForSlider hSpeed;
        IntParamForSlider vSpeed;
        DoubleParamForLineEdit hAngle;
        DoubleParamForLineEdit vAngle;
        QPointer<QToolButton> btnLeftUp = makeGridBtn(QStringLiteral("↖"));
        QPointer<QToolButton> btnUp = makeGridBtn(QStringLiteral("↑"));
        QPointer<QToolButton> btnRightUp = makeGridBtn(QStringLiteral("↗"));
        QPointer<QToolButton> btnLeft = makeGridBtn(QStringLiteral("←"));
        QPointer<QToolButton> btnStop = makeGridBtn(QStringLiteral("■"));
        QPointer<QToolButton> btnRight = makeGridBtn(QStringLiteral("→"));
        QPointer<QToolButton> btnLeftDown = makeGridBtn(QStringLiteral("↙"));
        QPointer<QToolButton> btnDown = makeGridBtn(QStringLiteral("↓"));
        QPointer<QToolButton> btnRightDown = makeGridBtn(QStringLiteral("↘"));
        QPointer<QPushButton> btnTestStart = new QPushButton("开始测试");
        QPointer<QPushButton> btnTestStop = new QPushButton("立即停止");
    } test{showMsg_};
};

// ============================================================
// RUNModule — 采集运行模块（定轴 / 四轴 / 站点标定）
// 纯 struct，内部 3 个 sub-struct。两类连接：
//   · 内部联动（无 runManager）在 sub-struct ctor 里：Four 四轴等距 +90° 联动、
//     SiteCalib 计算输出只读。均用 3 参 connect（sender 即参数对象自身）。
//   · wire(RUNManager&)：开始/停止采集、从工具页导入标定、计算标定。
// ============================================================
struct RUNModule {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

    explicit RUNModule(AppStatusBar &status) : status_(status) {
        // 内部联动（无 runManager 依赖，3 参 connect 寿命挂 sender 按钮上）：
        //   · 从工具页导入标定：把 siteCalib 的只读输出拷进各采集页的零位三元组。
        //   · 计算标定：四点 → EstimateSiteCalib → 写只读输出。
        // 开始/停止采集是管理器级（startAcq/stopAcq），由 RUNManager ctor 反向接。
        QObject::connect(fixed.btnPaste, &QPushButton::clicked, [this] {
            fixed.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
            fixed.zeroElevation.setValue(siteCalib.outZeroElevation.value());
            fixed.zeroRoll.setValue(siteCalib.outZeroRoll.value());
            status_.showMessage("已从工具页导入站点标定参数");
        });
        QObject::connect(four.btnPaste, &QPushButton::clicked, [this] {
            four.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
            four.zeroElevation.setValue(siteCalib.outZeroElevation.value());
            four.zeroRoll.setValue(siteCalib.outZeroRoll.value());
            status_.showMessage("已从工具页导入站点标定参数");
        });
        QObject::connect(siteCalib.btnCompute, &QPushButton::clicked, [this] {
            // 第一个字段是固定的云台水平角指令（0/90/180/270），后两个是该点实测方位角/高度角。
            const QList<LidarToolkit::SiteCalibSample> samples = {
                {0.0,   siteCalib.point1.first(), siteCalib.point1.second()},
                {90.0,  siteCalib.point2.first(), siteCalib.point2.second()},
                {180.0, siteCalib.point3.first(), siteCalib.point3.second()},
                {270.0, siteCalib.point4.first(), siteCalib.point4.second()},
            };
            const auto r = LidarToolkit::EstimateSiteCalib(samples);
            if (!r.ok) {
                status_.showMessage("站点标定失败：四点近似共线或数据非法");
                return;
            }
            siteCalib.outZeroAzimuth.setValue(r.zeroAzimuth);
            siteCalib.outZeroElevation.setValue(r.zeroElevation);
            siteCalib.outZeroRoll.setValue(r.zeroRoll);
            siteCalib.outResidual.setValue(r.residualDeg);
            status_.showMessage(r.residualDeg > 1.0
                                    ? QString("站点标定完成，但残差偏大 (%1°)，请检查各点测量").arg(r.residualDeg, 0, 'f', 2)
                                    : "站点标定完成");
        });
    }

    // ── 定轴采集（站点标定三元组 + 方位角 + 高度角）────────────
    struct Fixed {
        explicit Fixed(const std::function<void(const QString &)> &m)
            : zeroAzimuth("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
                          AppConfig::SiteCalib::azimuthMax, m),
              zeroElevation("零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
                            AppConfig::SiteCalib::elevationMax, m),
              zeroRoll("零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
                       AppConfig::SiteCalib::rollMax, m),
              hAngle("方位角", AppConfig::RUNFixedAxis::hAngle, AppConfig::PTZMotor::hAngleMin,
                     AppConfig::PTZMotor::hAngleMax, m),
              vAngle("高度角", AppConfig::RUNFixedAxis::vAngle, AppConfig::PTZMotor::vAngleMin,
                     AppConfig::PTZMotor::vAngleMax, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        DoubleParamForLineEdit zeroAzimuth;
        DoubleParamForLineEdit zeroElevation;
        DoubleParamForLineEdit zeroRoll;
        DoubleParamForLineEdit hAngle;
        DoubleParamForLineEdit vAngle;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
        QPointer<QPushButton> btnPaste = new QPushButton("从工具页导入标定");
    } fixed{showMsg_};

    // ── 四轴采集（等距/自定合并；ctor 内建 +90° 等距联动）──────
    struct Four {
        explicit Four(const std::function<void(const QString &)> &m)
            : zeroAzimuth("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
                          AppConfig::SiteCalib::azimuthMax, m),
              zeroElevation("零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
                            AppConfig::SiteCalib::elevationMax, m),
              zeroRoll("零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
                       AppConfig::SiteCalib::rollMax, m),
              equidistant("等距约束", AppConfig::RUNFourAxis::equidistant, m),
              h1("方位角① （°）", AppConfig::RUNFourAxis::h1, AppConfig::PTZMotor::hAngleMin,
                 AppConfig::PTZMotor::hAngleMax, m),
              h2("方位角② （°）", AppConfig::RUNFourAxis::h2, AppConfig::PTZMotor::hAngleMin,
                 AppConfig::PTZMotor::hAngleMax, m),
              h3("方位角③ （°）", AppConfig::RUNFourAxis::h3, AppConfig::PTZMotor::hAngleMin,
                 AppConfig::PTZMotor::hAngleMax, m),
              h4("方位角④ （°）", AppConfig::RUNFourAxis::h4, AppConfig::PTZMotor::hAngleMin,
                 AppConfig::PTZMotor::hAngleMax, m),
              vAngle("高度角（°）", AppConfig::RUNFourAxis::vAngle, AppConfig::PTZMotor::vAngleMin,
                     AppConfig::PTZMotor::vAngleMax, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {
            // 等距约束：改任一水平轴 → 其余三个按 +90° 顺延（仅勾选时联动；取消则各自独立）。
            // setValue 走 QSignalBlocker 不发 valueEdited，互相 setValue 不递归。3 参 connect →
            // 寿命挂在 sender（hX）上。
            QObject::connect(&h1, &DoubleParamForLineEdit::valueEdited, [this] {
                if (!equidistant.value()) { return; }
                const double b = LidarToolkit::Wrap360(h1.value());
                h2.setValue(LidarToolkit::Wrap360(b + 90.0));
                h3.setValue(LidarToolkit::Wrap360(b + 180.0));
                h4.setValue(LidarToolkit::Wrap360(b + 270.0));
            });
            QObject::connect(&h2, &DoubleParamForLineEdit::valueEdited, [this] {
                if (!equidistant.value()) { return; }
                const double b = LidarToolkit::Wrap360(h2.value());
                h1.setValue(LidarToolkit::Wrap360(b + 270.0));
                h3.setValue(LidarToolkit::Wrap360(b + 90.0));
                h4.setValue(LidarToolkit::Wrap360(b + 180.0));
            });
            QObject::connect(&h3, &DoubleParamForLineEdit::valueEdited, [this] {
                if (!equidistant.value()) { return; }
                const double b = LidarToolkit::Wrap360(h3.value());
                h1.setValue(LidarToolkit::Wrap360(b + 180.0));
                h2.setValue(LidarToolkit::Wrap360(b + 270.0));
                h4.setValue(LidarToolkit::Wrap360(b + 90.0));
            });
            QObject::connect(&h4, &DoubleParamForLineEdit::valueEdited, [this] {
                if (!equidistant.value()) { return; }
                const double b = LidarToolkit::Wrap360(h4.value());
                h1.setValue(LidarToolkit::Wrap360(b + 90.0));
                h2.setValue(LidarToolkit::Wrap360(b + 180.0));
                h3.setValue(LidarToolkit::Wrap360(b + 270.0));
            });
            QObject::connect(&equidistant, &BoolForCheckBox::toggled, [this](const bool on) {
                if (!on) { return; }
                const double b = LidarToolkit::Wrap360(h1.value());
                h2.setValue(LidarToolkit::Wrap360(b + 90.0));
                h3.setValue(LidarToolkit::Wrap360(b + 180.0));
                h4.setValue(LidarToolkit::Wrap360(b + 270.0));
            });
        }
        DoubleParamForLineEdit zeroAzimuth;
        DoubleParamForLineEdit zeroElevation;
        DoubleParamForLineEdit zeroRoll;
        BoolForCheckBox equidistant;
        DoubleParamForLineEdit h1;
        DoubleParamForLineEdit h2;
        DoubleParamForLineEdit h3;
        DoubleParamForLineEdit h4;
        DoubleParamForLineEdit vAngle;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
        QPointer<QPushButton> btnPaste = new QPushButton("从工具页导入标定");
    } four{showMsg_};

    // ── 站点标定（四点 + 计算 + 只读输出；ctor 关输出 Enable）────
    struct SiteCalib {
        explicit SiteCalib(const std::function<void(const QString &)> &m)
            : point1("① 水平角 = 0°", "方位角", AppConfig::SiteCalib::azimuth1, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              point2("② 水平角 = 90°", "方位角", AppConfig::SiteCalib::azimuth2, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              point3("③ 水平角 = 180°", "方位角", AppConfig::SiteCalib::azimuth3, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              point4("④ 水平角 = 270°", "方位角", AppConfig::SiteCalib::azimuth4, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              outZeroAzimuth("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
                             AppConfig::SiteCalib::azimuthMax, m),
              outZeroElevation("零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
                               AppConfig::SiteCalib::elevationMax, m),
              outZeroRoll("零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
                          AppConfig::SiteCalib::rollMax, m),
              outResidual("拟合角残差（°）", 0.0, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, m) {
            // 计算输出只读（值由"计算标定"setValue 写入）
            outZeroAzimuth.edit()->setEnabled(false);
            outZeroElevation.edit()->setEnabled(false);
            outZeroRoll.edit()->setEnabled(false);
            outResidual.edit()->setEnabled(false);
        }
        DualDoubleParamForLineEdit point1;
        DualDoubleParamForLineEdit point2;
        DualDoubleParamForLineEdit point3;
        DualDoubleParamForLineEdit point4;
        QPointer<QPushButton> btnCompute = new QPushButton("计算标定");
        DoubleParamForLineEdit outZeroAzimuth;
        DoubleParamForLineEdit outZeroElevation;
        DoubleParamForLineEdit outZeroRoll;
        DoubleParamForLineEdit outResidual;
    } siteCalib{showMsg_};
};

// ============================================================
// PLTModule — 绘图（PLT）模块：4 张图表，各一个 sub-struct（range/colorMap + chart）。
// 纯 struct，无设备连接（图表经自身 ctor 消费 range 参数自连），故无 wire。
// chart 须声明在其消费的 range 参数之后（成员初始化按声明序）。
// ============================================================
struct PLTModule {
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

    explicit PLTModule(AppStatusBar &status) : status_(status) {}

    // ── 3D HOM 功率谱 ─────────────────────────────────────────
    struct Hom3D {
        explicit Hom3D(const std::function<void(const QString &)> &m)
            : row("距离门范围", AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax, AppConfig::PLT3DHOM::rowMin,
                  AppConfig::PLT3DHOM::rowMax, m),
              col("频率值范围", AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax, AppConfig::PLT3DHOM::colMin,
                  AppConfig::PLT3DHOM::colMax, m),
              val("功率谱范围", AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax, m),
              colorMap("颜色图", m) {}
        IntRangeForLineEdit row;
        IntRangeForLineEdit col;
        Int64RangeForLineEdit val;
        ColorMapListForComboBox colorMap;
        QPointer<VTK3DBase> chart = new VTK3DBase(
            {AppConfig::DataProcessConfig::homSpecFreq, AppConfig::DataProcessConfig::homSpecDbin},
            row, col, val, colorMap);
    } hom3D{showMsg_};

    // ── 3D CDL 功率谱 ─────────────────────────────────────────
    struct Cdl3D {
        explicit Cdl3D(const std::function<void(const QString &)> &m)
            : row("距离门范围", AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax, AppConfig::PLT3DCDL::rowMin,
                  AppConfig::PLT3DCDL::rowMax, m),
              col("频率值范围", AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax, AppConfig::PLT3DCDL::colMin,
                  AppConfig::PLT3DCDL::colMax, m),
              val("功率谱范围", AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax, m),
              colorMap("颜色图", m) {}
        IntRangeForLineEdit row;
        IntRangeForLineEdit col;
        Int64RangeForLineEdit val;
        ColorMapListForComboBox colorMap;
        QPointer<VTK3DBase> chart = new VTK3DBase(
            {AppConfig::DataProcessConfig::cdlSpecFreq, AppConfig::DataProcessConfig::cdlSpecDbin},
            row, col, val, colorMap);
    } cdl3D{showMsg_};

    // ── 2D HOM 风速 | CNR ─────────────────────────────────────
    struct Hom2D {
        explicit Hom2D(const std::function<void(const QString &)> &m)
            : dist("距离范围", AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax, m),
              ws("风速范围", AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax, AppConfig::PLT2DHOM::wsMin,
                 AppConfig::PLT2DHOM::wsMax, m),
              cnr("CNR 范围", AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax, AppConfig::PLT2DHOM::cnrMin,
                  AppConfig::PLT2DHOM::cnrMax, m) {}
        IntRangeForLineEdit dist;
        IntRangeForLineEdit ws;
        IntRangeForLineEdit cnr;
        QPointer<QCP2DBase> chart = new QCP2DBase(
            {AppConfig::DataProcessConfig::homSpecDbin, AppConfig::DataProcessConfig::homDBinDist},
            dist, ws, cnr);
    } hom2D{showMsg_};

    // ── 2D CDL 风速 | CNR ─────────────────────────────────────
    struct Cdl2D {
        explicit Cdl2D(const std::function<void(const QString &)> &m)
            : dist("距离范围", AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax, m),
              ws("风速范围", AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax, AppConfig::PLT2DCDL::wsMin,
                 AppConfig::PLT2DCDL::wsMax, m),
              cnr("CNR 范围", AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax, AppConfig::PLT2DCDL::cnrMin,
                  AppConfig::PLT2DCDL::cnrMax, m) {}
        IntRangeForLineEdit dist;
        IntRangeForLineEdit ws;
        IntRangeForLineEdit cnr;
        QPointer<QCP2DBase> chart = new QCP2DBase(
            {AppConfig::DataProcessConfig::cdlSpecDbin, AppConfig::DataProcessConfig::cdlDBinDist},
            dist, ws, cnr);
    } cdl2D{showMsg_};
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
