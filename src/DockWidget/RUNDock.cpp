#include "RUNDock.h"
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTabWidget>
#include <QWidget>
#include "FrameProcessor/LidarToolkit.h" // Wrap360（四轴等距）+ EstimateSiteCalib（站点标定）

// ============================================================
// RUNDock — 构造：组装"采集运行"面板 + PMF 接线（开始/停止采集 · 等距联动 · 计算/导入）。
// ============================================================
RUNDock::RUNDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent)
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

// ============================================================
// 跨层槽：开始采集（单轴 / 四轴）→ RunPlan → runManager_.startAcq
// ============================================================
void RUNDock::onFixedStart()
{
    // 定轴 = 单世界目标：站点标定三元组 + {方位角} + 高度角 → RunPlan（1 个云台指令）。
    runManager_.startAcq(RunPlan(fixed.zeroAzimuth.value(), fixed.zeroElevation.value(), fixed.zeroRoll.value(),
                                 {fixed.hAngle.value()}, fixed.vAngle.value()),
                         fixed.duration.value(), QStringLiteral("FixedAxis"));
}

void RUNDock::onFourStart()
{
    // 四轴 = 4 个世界方位角共用一个高度角：站点标定三元组 + {方位角×4} + 高度角 → RunPlan。
    runManager_.startAcq(RunPlan(four.zeroAzimuth.value(), four.zeroElevation.value(), four.zeroRoll.value(),
                                 {four.h1.value(), four.h2.value(), four.h3.value(), four.h4.value()},
                                 four.vAngle.value()),
                         four.duration.value(), QStringLiteral("FourAxis"));
}

// ============================================================
// 纯 UI 槽：从工具页导入标定（把 siteCalib 只读输出拷进采集页零位三元组）
// ============================================================
void RUNDock::onFixedPaste()
{
    fixed.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
    fixed.zeroElevation.setValue(siteCalib.outZeroElevation.value());
    fixed.zeroRoll.setValue(siteCalib.outZeroRoll.value());
    status_.showMessage("已从工具页导入站点标定参数");
}

void RUNDock::onFourPaste()
{
    four.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
    four.zeroElevation.setValue(siteCalib.outZeroElevation.value());
    four.zeroRoll.setValue(siteCalib.outZeroRoll.value());
    status_.showMessage("已从工具页导入站点标定参数");
}

// ============================================================
// 纯 UI 槽：四点 → EstimateSiteCalib → 写只读输出
// ============================================================
void RUNDock::onCompute()
{
    // 第一个字段是固定的云台水平角指令（0/90/180/270），后两个是该点实测方位角/高度角。
    const QList<LidarToolkit::SiteCalibSample> samples = {
        {0.0, siteCalib.point1.first(), siteCalib.point1.second()},
        {90.0, siteCalib.point2.first(), siteCalib.point2.second()},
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
}

// ============================================================
// 纯 UI 槽：四轴等距 +90° 联动（仅勾选时生效；setValue 走 QSignalBlocker 不递归）
// ============================================================
void RUNDock::onH1Edited()
{
    if (!four.equidistant.value()) { return; }
    const double b = LidarToolkit::Wrap360(four.h1.value());
    four.h2.setValue(LidarToolkit::Wrap360(b + 90.0));
    four.h3.setValue(LidarToolkit::Wrap360(b + 180.0));
    four.h4.setValue(LidarToolkit::Wrap360(b + 270.0));
}

void RUNDock::onH2Edited()
{
    if (!four.equidistant.value()) { return; }
    const double b = LidarToolkit::Wrap360(four.h2.value());
    four.h1.setValue(LidarToolkit::Wrap360(b + 270.0));
    four.h3.setValue(LidarToolkit::Wrap360(b + 90.0));
    four.h4.setValue(LidarToolkit::Wrap360(b + 180.0));
}

void RUNDock::onH3Edited()
{
    if (!four.equidistant.value()) { return; }
    const double b = LidarToolkit::Wrap360(four.h3.value());
    four.h1.setValue(LidarToolkit::Wrap360(b + 180.0));
    four.h2.setValue(LidarToolkit::Wrap360(b + 270.0));
    four.h4.setValue(LidarToolkit::Wrap360(b + 90.0));
}

void RUNDock::onH4Edited()
{
    if (!four.equidistant.value()) { return; }
    const double b = LidarToolkit::Wrap360(four.h4.value());
    four.h1.setValue(LidarToolkit::Wrap360(b + 90.0));
    four.h2.setValue(LidarToolkit::Wrap360(b + 180.0));
    four.h3.setValue(LidarToolkit::Wrap360(b + 270.0));
}

void RUNDock::onEquidistantToggled(const bool on)
{
    if (!on) { return; }
    const double b = LidarToolkit::Wrap360(four.h1.value());
    four.h2.setValue(LidarToolkit::Wrap360(b + 90.0));
    four.h3.setValue(LidarToolkit::Wrap360(b + 180.0));
    four.h4.setValue(LidarToolkit::Wrap360(b + 270.0));
}

// ============================================================
// addCalibSection — 采集页顶部"站点标定参数"区段（定轴/四轴共用）
// ============================================================
static void addCalibSection(QFormLayout *form, const DoubleParamForLineEdit &zeroAzimuth,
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
// buildFixedAxisTab
// ============================================================
QWidget *RUNDock::buildFixedAxisTab()
{
    fixed.btnStop->setEnabled(false);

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

// ============================================================
// buildFourAxisTab — 四轴采集（等距/自定合并，"等距约束"勾选框切换）
// ============================================================
QWidget *RUNDock::buildFourAxisTab()
{
    four.btnStop->setEnabled(false);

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

// ============================================================
// buildSiteCalibTab — 站点标定（四点方位角/高度角 → α₀/β/γ）
//   计算输出只读（setEnabled(false)）是纯控件配置，落在这里。
// ============================================================
QWidget *RUNDock::buildSiteCalibTab()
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
