#include "PLTDock.h"
#include <QGridLayout>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

// ============================================================
// PLTDock — 构造：组装"图表设置"面板（4 个 range/colorMap 设置 tab）。
//   图表 widget 由各 sub-struct 持有，但摆进 AppWindow 中央区，不在本 Dock 的 tab 里。
// ============================================================
PLTDock::PLTDock(AppStatusBar &status, QWidget *parent)
    : QDockWidget("图表设置", parent), status_(status)
{
    auto *tab = new QTabWidget(this);
    tab->setUsesScrollButtons(false);
    tab->setElideMode(Qt::ElideNone);
    tab->addTab(buildHom3DTab(), "HOM 3D");
    tab->addTab(buildCdl3DTab(), "CDL 3D");
    tab->addTab(buildHom2DTab(), "HOM 2D");
    tab->addTab(buildCdl2DTab(), "CDL 2D");
    setWidget(tab);
}

// ============================================================
// buildHom3DTab
// ============================================================
QWidget *PLTDock::buildHom3DTab()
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

// ============================================================
// buildCdl3DTab
// ============================================================
QWidget *PLTDock::buildCdl3DTab()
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

// ============================================================
// buildHom2DTab
// ============================================================
QWidget *PLTDock::buildHom2DTab()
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

// ============================================================
// buildCdl2DTab
// ============================================================
QWidget *PLTDock::buildCdl2DTab()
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
