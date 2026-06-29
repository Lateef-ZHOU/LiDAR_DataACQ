#pragma once
#include <QDockWidget>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QWidget>
#include <functional>
#include "AppConfig.h"
#include "Algorithm/Geometry.h"        // Wrap360（四轴等距）
#include "Algorithm/SiteCalibration.h" // 站点标定估计（estimateFromSamples）
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Task/PTZTask.h"          // Gimbal::toQuat/toAngles（云台约定收口：欧拉↔四元数）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：startAcq / stopAcq
#include "Widgets/AppStatusBar.h"

// 采集页顶部"站点标定参数"区段（定轴/四轴共用；header-only 故 inline）。
inline void addCalibSection(QFormLayout *form, const DoubleParamForLineEdit &zeroAzimuth,
                            const DoubleParamForLineEdit &zeroElevation, const DoubleParamForLineEdit &zeroRoll,
                            QPushButton *pasteBtn)
{
    auto *sec = new QLabel(QStringLiteral("站点标定参数"));
    auto f = sec->font();
    f.setBold(true);
    sec->setFont(f);
    form->addRow(sec);
    form->addRow(zeroAzimuth.label(), zeroAzimuth.edit());
    form->addRow(zeroElevation.label(), zeroElevation.edit());
    form->addRow(zeroRoll.label(), zeroRoll.edit());
    form->addRow(pasteBtn);
}

// ============================================================
// RUNDock — 采集运行面板（QDockWidget 子类，纯头实现，自包含）
//
// 原 AppParamUIStore::RUNModule 的成员（定轴 / 四轴 / 站点标定 三 sub-struct）直接并入
// 本 Dock。两类接线全部 **PMF 具名槽**（receiver=this，~RUNDock 自动断连）：
//   · 跨层：开始/停止采集 → runManager_.startAcq / stopAcq。
//   · 纯 UI 内部联动：四轴等距 +90°、从工具页导入标定、四点计算标定。
// 计算输出只读（setEnabled(false)）是纯控件配置，留在 buildSiteCalibTab。
// 小工程方法全部 inline 在头里，不再拆 .cpp。
// ============================================================
class RUNDock : public QDockWidget {
    Q_OBJECT
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit RUNDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr)
        : QDockWidget("采集运行面板", parent), status_(status), runManager_(runManager)
    {
        auto *tab = new QTabWidget(this);
        tab->setUsesScrollButtons(false);
        tab->setElideMode(Qt::ElideNone);
        tab->addTab(buildFixedAxisTab(), "定轴采集");
        tab->addTab(buildFourAxisTab(), "四轴采集");
        tab->addTab(buildSiteCalibTab(), "站点标定");
        setWidget(tab);

        // ── 跨层：开始/停止采集（receiver=this；停止直接 PMF 到管理器槽）──
        connect(fixed.btnStart, &QPushButton::clicked, this, &RUNDock::onFixedStart);
        connect(fixed.btnStop, &QPushButton::clicked, &runManager_, &RUNManager::stopAcq);
        connect(four.btnStart, &QPushButton::clicked, this, &RUNDock::onFourStart);
        connect(four.btnStop, &QPushButton::clicked, &runManager_, &RUNManager::stopAcq);

        // ── 纯 UI 内部联动：导入标定 + 计算标定 ──
        connect(fixed.btnPaste, &QPushButton::clicked, this, &RUNDock::onFixedPaste);
        connect(four.btnPaste, &QPushButton::clicked, this, &RUNDock::onFourPaste);
        connect(siteCalib.btnCompute, &QPushButton::clicked, this, &RUNDock::onCompute);

        // ── 四轴等距 +90° 联动 ──
        connect(&four.h1, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH1Edited);
        connect(&four.h2, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH2Edited);
        connect(&four.h3, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH3Edited);
        connect(&four.h4, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH4Edited);
        connect(&four.equidistant, &BoolForCheckBox::toggled, this, &RUNDock::onEquidistantToggled);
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
    void onFixedStart()
    {
        // 定轴 = 单世界目标：零位姿态 Angles + {方位角} + 高度角（标定/计划对象由 startAcq 构造）。
        runManager_.startAcq({fixed.zeroAzimuth.value(), fixed.zeroElevation.value(), fixed.zeroRoll.value()},
                             {fixed.hAngle.value()}, fixed.vAngle.value(),
                             fixed.duration.value(), QStringLiteral("FixedAxis"));
    }
    void onFourStart()
    {
        // 四轴 = 4 个世界方位角共用一个高度角：零位姿态 Angles + {方位角×4} + 高度角。
        runManager_.startAcq({four.zeroAzimuth.value(), four.zeroElevation.value(), four.zeroRoll.value()},
                             {four.h1.value(), four.h2.value(), four.h3.value(), four.h4.value()}, four.vAngle.value(),
                             four.duration.value(), QStringLiteral("FourAxis"));
    }

    // 纯 UI：从工具页导入标定（把 siteCalib 只读输出拷进采集页零位三元组）
    void onFixedPaste()
    {
        fixed.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
        fixed.zeroElevation.setValue(siteCalib.outZeroElevation.value());
        fixed.zeroRoll.setValue(siteCalib.outZeroRoll.value());
        status_.showMessage("已从工具页导入站点标定参数");
    }
    void onFourPaste()
    {
        four.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
        four.zeroElevation.setValue(siteCalib.outZeroElevation.value());
        four.zeroRoll.setValue(siteCalib.outZeroRoll.value());
        status_.showMessage("已从工具页导入站点标定参数");
    }

    // 纯 UI：四点 → EstimateSiteCalib → 写只读输出
    void onCompute()
    {
        // 云台姿态(pan=0/90/180/270，tilt=0) + 手机实测世界系朝向(方位/高度)。欧拉→旋转矩阵经 Gimbal
        // 收口（它持本台云台约定），Geometry 只收矩阵。当前 UI 只采 pan、不采 tilt/roll，故各点
        // 俯仰=0、翻滚=0——手眼退化为只解 R_base（offset=I）。待 UI 扩成「每点 pan+tilt | 方位+高度+
        // 翻滚」并加俯仰激励点后，R_offset 才会被显式解出。
        const QList<SiteCalibration::Sample> samples = {
            {Gimbal::toRotation({0.0, 0.0}), Gimbal::toRotation({siteCalib.point1.first(), siteCalib.point1.second()})},
            {Gimbal::toRotation({90.0, 0.0}), Gimbal::toRotation({siteCalib.point2.first(), siteCalib.point2.second()})},
            {Gimbal::toRotation({180.0, 0.0}), Gimbal::toRotation({siteCalib.point3.first(), siteCalib.point3.second()})},
            {Gimbal::toRotation({270.0, 0.0}), Gimbal::toRotation({siteCalib.point4.first(), siteCalib.point4.second()})},
        };
        const auto r = SiteCalibration::estimateFromSamples(samples);
        if (!r.ok) {
            status_.showMessage("站点标定失败：朝向数据自相矛盾或样本不足");
            return;
        }
        const Geometry::Angles base = Gimbal::toAngles(r.base); // 矩阵结果经收口转回欧拉显示
        siteCalib.outZeroAzimuth.setValue(base.horizontal);
        siteCalib.outZeroElevation.setValue(base.vertical);
        siteCalib.outZeroRoll.setValue(base.roll);
        siteCalib.outResidual.setValue(r.residualDeg);
        status_.showMessage(r.residualDeg > 1.0
                                ? QString("站点标定完成，但残差偏大 (%1°)，请检查各点测量").arg(r.residualDeg, 0, 'f', 2)
                                : "站点标定完成");
    }

    // 纯 UI：四轴等距 +90° 联动（仅勾选时生效；setValue 走 QSignalBlocker 不递归）
    void onH1Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = Geometry::Wrap360(four.h1.value());
        four.h2.setValue(Geometry::Wrap360(b + 90.0));
        four.h3.setValue(Geometry::Wrap360(b + 180.0));
        four.h4.setValue(Geometry::Wrap360(b + 270.0));
    }
    void onH2Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = Geometry::Wrap360(four.h2.value());
        four.h1.setValue(Geometry::Wrap360(b + 270.0));
        four.h3.setValue(Geometry::Wrap360(b + 90.0));
        four.h4.setValue(Geometry::Wrap360(b + 180.0));
    }
    void onH3Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = Geometry::Wrap360(four.h3.value());
        four.h1.setValue(Geometry::Wrap360(b + 180.0));
        four.h2.setValue(Geometry::Wrap360(b + 270.0));
        four.h4.setValue(Geometry::Wrap360(b + 90.0));
    }
    void onH4Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = Geometry::Wrap360(four.h4.value());
        four.h1.setValue(Geometry::Wrap360(b + 90.0));
        four.h2.setValue(Geometry::Wrap360(b + 180.0));
        four.h3.setValue(Geometry::Wrap360(b + 270.0));
    }
    void onEquidistantToggled(const bool on)
    {
        if (!on) { return; }
        const double b = Geometry::Wrap360(four.h1.value());
        four.h2.setValue(Geometry::Wrap360(b + 90.0));
        four.h3.setValue(Geometry::Wrap360(b + 180.0));
        four.h4.setValue(Geometry::Wrap360(b + 270.0));
    }

private:
    QWidget *buildFixedAxisTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        addCalibSection(form, fixed.zeroAzimuth, fixed.zeroElevation, fixed.zeroRoll, fixed.btnPaste);
        form->addRow(fixed.hAngle.label(), fixed.hAngle.edit());
        form->addRow(fixed.vAngle.label(), fixed.vAngle.edit());
        form->addRow(fixed.duration.label(), fixed.duration.edit());
        form->addRow(fixed.btnStart);
        form->addRow(fixed.btnStop);
        return item;
    }

    QWidget *buildFourAxisTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        addCalibSection(form, four.zeroAzimuth, four.zeroElevation, four.zeroRoll, four.btnPaste);
        form->addRow(four.equidistant.checkBox());
        form->addRow(four.h1.label(), four.h1.edit());
        form->addRow(four.h2.label(), four.h2.edit());
        form->addRow(four.h3.label(), four.h3.edit());
        form->addRow(four.h4.label(), four.h4.edit());
        form->addRow(four.vAngle.label(), four.vAngle.edit());
        form->addRow(four.duration.label(), four.duration.edit());
        form->addRow(four.btnStart);
        form->addRow(four.btnStop);
        return item;
    }

    QWidget *buildSiteCalibTab()
    {
        siteCalib.outZeroAzimuth.edit()->setEnabled(false);
        siteCalib.outZeroElevation.edit()->setEnabled(false);
        siteCalib.outZeroRoll.edit()->setEnabled(false);
        siteCalib.outResidual.edit()->setEnabled(false);

        auto *item = new QWidget;
        auto *form = new QFormLayout(item);

        const auto bold = [](QLabel *l) {
            auto f = l->font();
            f.setBold(true);
            l->setFont(f);
            return l;
        };
        // 每个测量点一行：行标签 + [方位角][高度角] 并排（DualParamForLineEdit）。
        const auto addDualRow = [&](const DualDoubleParamForLineEdit &dp) {
            auto *hb = new QHBoxLayout;
            hb->setContentsMargins(0, 0, 0, 0);
            hb->addWidget(dp.firstEdit());
            hb->addWidget(dp.secondEdit());
            form->addRow(dp.label(), hb);
        };

        form->addRow(bold(new QLabel(QStringLiteral("测量点（俯仰角置 0° 测；方位角 | 高度角）"))));
        addDualRow(siteCalib.point1);
        addDualRow(siteCalib.point2);
        addDualRow(siteCalib.point3);
        addDualRow(siteCalib.point4);

        form->addRow(siteCalib.btnCompute);

        form->addRow(bold(new QLabel(QStringLiteral("计算结果（只读，供采集页导入）"))));
        form->addRow(siteCalib.outZeroAzimuth.label(), siteCalib.outZeroAzimuth.edit());
        form->addRow(siteCalib.outZeroElevation.label(), siteCalib.outZeroElevation.edit());
        form->addRow(siteCalib.outZeroRoll.label(), siteCalib.outZeroRoll.edit());
        form->addRow(siteCalib.outResidual.label(), siteCalib.outResidual.edit());
        return item;
    }
};
