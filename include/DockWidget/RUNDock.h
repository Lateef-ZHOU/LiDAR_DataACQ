#pragma once
#include <QDockWidget>
#include <QPointer>
#include <QPushButton>
#include <functional>
#include "AppConfig.h"
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：startAcq / stopAcq
#include "Widgets/AppStatusBar.h"

// ============================================================
// RUNDock — 采集运行面板（QDockWidget 子类，自包含）
//
// 原 AppParamUIStore::RUNModule 的成员（定轴 / 四轴 / 站点标定 三 sub-struct）直接并入
// 本 Dock。两类接线全部 **PMF 具名槽**（receiver=this，~RUNDock 自动断连）：
//   · 跨层：开始/停止采集 → runManager_.startAcq / stopAcq。
//   · 纯 UI 内部联动：四轴等距 +90°、从工具页导入标定、四点计算标定。
// 计算输出只读（setEnabled(false)）是纯控件配置，留在 buildSiteCalibTab。
// ============================================================
class RUNDock : public QDockWidget {
    Q_OBJECT
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit RUNDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr);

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

    // ── 四轴采集（等距/自定合并；+90° 等距联动现为 RUNDock 的 PMF 槽）──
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
                       AppConfig::DAQAcqer::durationMax, m) {}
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

    // ── 站点标定（四点 + 计算 + 只读输出）────────────────────────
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
              outResidual("拟合角残差（°）", 0.0, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, m) {}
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

private slots:
    // 跨层：开始采集（停止直接 PMF 到 &RUNManager::stopAcq，无需槽）。
    void onFixedStart();
    void onFourStart();
    // 纯 UI 内部联动：从工具页导入标定 + 四点计算标定。
    void onFixedPaste();
    void onFourPaste();
    void onCompute();
    // 四轴等距 +90° 联动（改任一轴 → 其余三轴顺延；仅勾选时生效）。
    void onH1Edited();
    void onH2Edited();
    void onH3Edited();
    void onH4Edited();
    void onEquidistantToggled(bool on);

private:
    [[nodiscard]] QWidget *buildFixedAxisTab();
    [[nodiscard]] QWidget *buildFourAxisTab();
    [[nodiscard]] QWidget *buildSiteCalibTab();
};
