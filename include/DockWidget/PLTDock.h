#pragma once
#include <QDockWidget>
#include <QGridLayout>
#include <QPointer>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForSlider.h"
#include "Params/RangeForLineEdit.h"
#include "QCP2DBase.h"
#include "VTK3DBase.h"
#include "WindBarbChart.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// PLTDock — 绘图设置面板（QDockWidget 子类，纯头实现，自包含）
//
// 原 AppParamUIStore::PLTModule 的成员直接并入：4 个 sub-struct（Hom3D / Cdl3D /
// Hom2D / Cdl2D），各持 range / colorMap 参数 + 一张图表 widget。
//   · 图表 widget 由本 Dock 持有（QPointer 非拥有），但摆进 AppWindow 中央区（reparent
//     给中央 TabWidget，由中央区拥有）；本 Dock 自己的 tab 只放 range / colorMap 设置。
//   · 无"按钮→设备"连接：图表在自身 ctor 里消费 range 参数自连，故本 Dock 无槽、
//     不依赖 RUNManager，无需 Q_OBJECT。
// chart 须声明在其消费的 range 参数之后（成员初始化按声明序）。
// ============================================================
class PLTDock : public QDockWidget {
    // status_ / showMsg_ 必须声明在分组成员之前（成员初始化按声明序：showMsg_ 先于各 sub-struct）。
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit PLTDock(AppStatusBar &status, QWidget *parent = nullptr)
        : QDockWidget("图表设置", parent), status_(status)
    {
        auto *tab = new QTabWidget(this);
        tab->setUsesScrollButtons(false);
        tab->setElideMode(Qt::ElideNone);
        tab->addTab(buildHom3DTab(), "HOM 3D");
        tab->addTab(buildCdl3DTab(), "CDL 3D");
        tab->addTab(buildHom2DTab(), "HOM 2D");
        tab->addTab(buildCdl2DTab(), "CDL 2D");
        tab->addTab(buildBarbTab(homBarb), "HOM 风羽");
        tab->addTab(buildBarbTab(cdlBarb), "CDL 风羽");
        setWidget(tab);
    }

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

    // ── 风羽图（时间×高度）。两幅仅高度通道不同：HOM 80档@150m / CDL 400档@60m。
    //   maxColumns = 时间窗容量（从开始采集累积，满则环形覆盖最旧列）。≈24h @ 10s/列；
    //   CDL 400档 内存 ≈ 8640×400×2×4 ≈ 27MB，可接受。
    //   4 个旋钮：时间窗（最近 N 分钟）/ 高度窗（米）/ 横向最多风羽 / 纵向最多风羽。ctor 内
    //   连到 chart 并推一次初值。时间窗暂用单值滑块，后续可换 DateTimeRangeForLineEdit。
    static constexpr int kBarbMaxColumns = 8640;
    struct HomBarb {
        explicit HomBarb(const std::function<void(const QString &)> &m)
            : timeMin("时间窗（最近分钟）", 1440, 1, 1440, m),
              height("高度范围（米）", 0, AppConfig::PLT2DHOM::distMax, 0, AppConfig::PLT2DHOM::distMax, m),
              maxH("横向最多风羽", 200, 10, 2000, m),
              maxV("纵向最多风羽", AppConfig::DataProcessConfig::homSpecDbin, 10,
                   AppConfig::DataProcessConfig::homSpecDbin, m)
        {
            QObject::connect(&timeMin, &IntParamForSlider::valueChanged, chart, &WindBarbChart::setTimeWindowMinutes);
            QObject::connect(&height, &IntRangeForLineEdit::rangeEdited, chart, &WindBarbChart::setHeightRange);
            QObject::connect(&maxH, &IntParamForSlider::valueChanged, chart, &WindBarbChart::setMaxHoriz);
            QObject::connect(&maxV, &IntParamForSlider::valueChanged, chart, &WindBarbChart::setMaxVert);
            chart->setTimeWindowMinutes(timeMin.value());
            chart->setHeightRange(height.lower(), height.upper());
            chart->setMaxHoriz(maxH.value());
            chart->setMaxVert(maxV.value());
        }
        IntParamForSlider timeMin;
        IntRangeForLineEdit height;
        IntParamForSlider maxH;
        IntParamForSlider maxV;
        QPointer<WindBarbChart> chart =
            new WindBarbChart({AppConfig::DataProcessConfig::homSpecDbin, kBarbMaxColumns});
    } homBarb{showMsg_};

    struct CdlBarb {
        explicit CdlBarb(const std::function<void(const QString &)> &m)
            : timeMin("时间窗（最近分钟）", 1440, 1, 1440, m),
              height("高度范围（米）", 0, AppConfig::PLT2DCDL::distMax, 0, AppConfig::PLT2DCDL::distMax, m),
              maxH("横向最多风羽", 200, 10, 2000, m),
              maxV("纵向最多风羽", 100, 10, AppConfig::DataProcessConfig::cdlSpecDbin, m)
        {
            QObject::connect(&timeMin, &IntParamForSlider::valueChanged, chart, &WindBarbChart::setTimeWindowMinutes);
            QObject::connect(&height, &IntRangeForLineEdit::rangeEdited, chart, &WindBarbChart::setHeightRange);
            QObject::connect(&maxH, &IntParamForSlider::valueChanged, chart, &WindBarbChart::setMaxHoriz);
            QObject::connect(&maxV, &IntParamForSlider::valueChanged, chart, &WindBarbChart::setMaxVert);
            chart->setTimeWindowMinutes(timeMin.value());
            chart->setHeightRange(height.lower(), height.upper());
            chart->setMaxHoriz(maxH.value());
            chart->setMaxVert(maxV.value());
        }
        IntParamForSlider timeMin;
        IntRangeForLineEdit height;
        IntParamForSlider maxH;
        IntParamForSlider maxV;
        QPointer<WindBarbChart> chart =
            new WindBarbChart({AppConfig::DataProcessConfig::cdlSpecDbin, kBarbMaxColumns});
    } cdlBarb{showMsg_};

private:
    // 风羽图设置 tab（4 个旋钮）；HomBarb/CdlBarb 成员同名，模板共用一套布局。
    template <typename Barb>
    QWidget *buildBarbTab(Barb &b)
    {
        auto *item = new QWidget;
        auto *vLayout = new QVBoxLayout(item);
        vLayout->setContentsMargins(8, 8, 8, 8);
        auto *grid = new QGridLayout;
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(2, 1);
        int r = 0;
        grid->addWidget(b.timeMin.label(), r, 0);
        grid->addWidget(b.timeMin.slider(), r, 1, 1, 2);
        ++r;
        grid->addWidget(b.height.label(), r, 0);
        grid->addWidget(b.height.lowerEdit(), r, 1);
        grid->addWidget(b.height.upperEdit(), r, 2);
        ++r;
        grid->addWidget(b.maxH.label(), r, 0);
        grid->addWidget(b.maxH.slider(), r, 1, 1, 2);
        ++r;
        grid->addWidget(b.maxV.label(), r, 0);
        grid->addWidget(b.maxV.slider(), r, 1, 1, 2);
        vLayout->addLayout(grid);
        vLayout->addStretch();
        return item;
    }

    // ── 各图表的 range / colorMap 设置 tab（图表 widget 本身在中央区）──
    QWidget *buildHom3DTab()
    {
        auto *item = new QWidget;
        auto *vLayout = new QVBoxLayout(item);
        vLayout->setContentsMargins(8, 8, 8, 8);
        auto *grid = new QGridLayout;
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(2, 1);
        int r = 0;
        grid->addWidget(hom3D.row.label(), r, 0);
        grid->addWidget(hom3D.row.lowerEdit(), r, 1);
        grid->addWidget(hom3D.row.upperEdit(), r, 2);
        ++r;
        grid->addWidget(hom3D.col.label(), r, 0);
        grid->addWidget(hom3D.col.lowerEdit(), r, 1);
        grid->addWidget(hom3D.col.upperEdit(), r, 2);
        ++r;
        grid->addWidget(hom3D.val.label(), r, 0);
        grid->addWidget(hom3D.val.lowerEdit(), r, 1);
        grid->addWidget(hom3D.val.upperEdit(), r, 2);
        ++r;
        grid->addWidget(hom3D.colorMap.label(), r, 0);
        grid->addWidget(hom3D.colorMap.combo(), r, 1, 1, 2);
        vLayout->addLayout(grid);
        vLayout->addStretch();
        return item;
    }

    QWidget *buildCdl3DTab()
    {
        auto *item = new QWidget;
        auto *vLayout = new QVBoxLayout(item);
        vLayout->setContentsMargins(8, 8, 8, 8);
        auto *grid = new QGridLayout;
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(2, 1);
        int r = 0;
        grid->addWidget(cdl3D.row.label(), r, 0);
        grid->addWidget(cdl3D.row.lowerEdit(), r, 1);
        grid->addWidget(cdl3D.row.upperEdit(), r, 2);
        ++r;
        grid->addWidget(cdl3D.col.label(), r, 0);
        grid->addWidget(cdl3D.col.lowerEdit(), r, 1);
        grid->addWidget(cdl3D.col.upperEdit(), r, 2);
        ++r;
        grid->addWidget(cdl3D.val.label(), r, 0);
        grid->addWidget(cdl3D.val.lowerEdit(), r, 1);
        grid->addWidget(cdl3D.val.upperEdit(), r, 2);
        ++r;
        grid->addWidget(cdl3D.colorMap.label(), r, 0);
        grid->addWidget(cdl3D.colorMap.combo(), r, 1, 1, 2);
        vLayout->addLayout(grid);
        vLayout->addStretch();
        return item;
    }

    QWidget *buildHom2DTab()
    {
        auto *item = new QWidget;
        auto *vLayout = new QVBoxLayout(item);
        vLayout->setContentsMargins(8, 8, 8, 8);
        auto *grid = new QGridLayout;
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(2, 1);
        int r = 0;
        grid->addWidget(hom2D.dist.label(), r, 0);
        grid->addWidget(hom2D.dist.lowerEdit(), r, 1);
        grid->addWidget(hom2D.dist.upperEdit(), r, 2);
        ++r;
        grid->addWidget(hom2D.ws.label(), r, 0);
        grid->addWidget(hom2D.ws.lowerEdit(), r, 1);
        grid->addWidget(hom2D.ws.upperEdit(), r, 2);
        ++r;
        grid->addWidget(hom2D.cnr.label(), r, 0);
        grid->addWidget(hom2D.cnr.lowerEdit(), r, 1);
        grid->addWidget(hom2D.cnr.upperEdit(), r, 2);
        vLayout->addLayout(grid);
        vLayout->addStretch();
        return item;
    }

    QWidget *buildCdl2DTab()
    {
        auto *item = new QWidget;
        auto *vLayout = new QVBoxLayout(item);
        vLayout->setContentsMargins(8, 8, 8, 8);
        auto *grid = new QGridLayout;
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(2, 1);
        int r = 0;
        grid->addWidget(cdl2D.dist.label(), r, 0);
        grid->addWidget(cdl2D.dist.lowerEdit(), r, 1);
        grid->addWidget(cdl2D.dist.upperEdit(), r, 2);
        ++r;
        grid->addWidget(cdl2D.ws.label(), r, 0);
        grid->addWidget(cdl2D.ws.lowerEdit(), r, 1);
        grid->addWidget(cdl2D.ws.upperEdit(), r, 2);
        ++r;
        grid->addWidget(cdl2D.cnr.label(), r, 0);
        grid->addWidget(cdl2D.cnr.lowerEdit(), r, 1);
        grid->addWidget(cdl2D.cnr.upperEdit(), r, 2);
        vLayout->addLayout(grid);
        vLayout->addStretch();
        return item;
    }
};
