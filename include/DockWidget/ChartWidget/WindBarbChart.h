#pragma once
#include "qcustomplot.h"

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QPointer>
#include <QVBoxLayout>
#include <QVector>

#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForLineEdit.h"
#include "Params/RangeForLineEdit.h"
#include "WindBarbPlottable.h"

// ============================================================
// WindBarbPanel — 风羽图容器（QCustomPlot，X=时间 / Y=高度）
//
// 一张图一个 WindBarbPlottable（自持环形矩阵）。本容器只管：建轴（时间轴用
// DateTime ticker、高度轴米）、把一列数据喂给 plottable、并暴露 appendColumn 槽供
// worker invokeMethod。环形数组的维护与抽稀绘制都在 plottable 内。
//
// 窗口控制（refreshView 每次刷新现算）：
//   · 时间窗：当前用「最近 N 分钟」——xRange = [max(数据起, 数据末 - N·60), 数据末]。
//     默认 N=1440(24h)≈全显。后续要绝对 from/to 框选，换 DateTimeRangeForLineEdit 即可。
//   · 高度窗：yRange = [heightLo_, heightHi_]（米）。
//   · 横/纵最多风羽数：转发给 plottable.setMaxBarbs，draw() 据此抽稀。
// 旋钮变 → 对应 setter → refreshView/setMaxBarbs → 重绘；draw() 内 ROI + 步长自动重算。
// ============================================================
class WindBarbPanel : public QCustomPlot
{
    Q_OBJECT
public:
    explicit WindBarbPanel(const WindBarbConfig &cfg, QWidget *parent = nullptr)
        : QCustomPlot(parent)
    {
        barb_ = new WindBarbPlottable(xAxis, yAxis, cfg); // ctor 自动注册到本 plot

        auto ticker = QSharedPointer<QCPAxisTickerDateTime>::create();
        ticker->setDateTimeFormat("HH:mm:ss");
        xAxis->setTicker(ticker);
        xAxis->setLabel("时间");
        yAxis->setLabel("高度 (m)");
        axisRect()->setupFullAxesBox(true); // 四边 Box，与 2D 风速/CNR 图一致
        applyTheme();                       // 暗/浅主题随调色板（同 QCP2DPanel）
    }

public slots:
    // [GUI] 追加一列并按当前窗口刷新（worker 算完一轮风廓线 → invokeMethod 到此）。
    // 入参是本轮完成时刻的 QDateTime；DateTime 轴以「秒数」为键，转换在此一处完成。
    void appendColumn(const QDateTime &time, const QVector<double> &height,
                      const QVector<double> &speed, const QVector<double> &dir)
    {
        barb_->appendColumn(time.toMSecsSinceEpoch() / 1000.0, height, speed, dir);
        refreshView();
    }

    void setTimeWindowMinutes(int minutes) { timeWinMin_ = std::max(1, minutes); refreshView(); }
    void setHeightRange(int lo, int hi) { heightLo_ = lo; heightHi_ = hi; refreshView(); }
    void setMaxHoriz(int n) { maxHoriz_ = std::max(1, n); barb_->setMaxBarbs(maxHoriz_, maxVert_); }
    void setMaxVert(int n) { maxVert_ = std::max(1, n); barb_->setMaxBarbs(maxHoriz_, maxVert_); }
    void clearData() { barb_->clearData(); }

protected:
    // 主题切换（暗/浅）→ 重新上色，同 QCP2DPanel。
    void changeEvent(QEvent *event) override
    {
        QCustomPlot::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
            applyTheme();
    }

private:
    // 背景/轴/网格随调色板（Base=底色、WindowText=前景），box + 虚线网格风格与 2D 风速/CNR 图一致。
    void applyTheme()
    {
        const QPalette pal = palette();
        const QColor bg = pal.color(QPalette::Base);
        const QColor fg = pal.color(QPalette::WindowText);
        const QColor gridColor(qRound(bg.red() * 0.55 + fg.red() * 0.45),
                               qRound(bg.green() * 0.55 + fg.green() * 0.45),
                               qRound(bg.blue() * 0.55 + fg.blue() * 0.45));

        setBackground(QBrush(bg));
        for (auto *axis : {xAxis, yAxis, xAxis2, yAxis2})
        {
            axis->setBasePen(QPen(fg));
            axis->setTickPen(QPen(fg));
            axis->setSubTickPen(QPen(fg));
            axis->setTickLabelColor(fg);
            axis->setLabelColor(fg);
        }
        xAxis->grid()->setPen(QPen(gridColor, 1, Qt::DashLine));
        yAxis->grid()->setPen(QPen(gridColor, 1, Qt::DashLine));
        xAxis->grid()->setZeroLinePen(Qt::NoPen);
        yAxis->grid()->setZeroLinePen(Qt::NoPen);
        replot();
    }

    // 时间窗 = 最近 timeWinMin_ 分钟；高度窗 = [heightLo_, heightHi_]（hi<=lo 则不设、保持现状）。
    void refreshView()
    {
        bool found = false;
        const QCPRange kr = barb_->getKeyRange(found);
        if (found)
        {
            const double hi = kr.upper;
            const double lo = std::max(kr.lower, hi - static_cast<double>(timeWinMin_) * 60.0);
            xAxis->setRange(lo, hi);
        }
        if (heightHi_ > heightLo_)
            yAxis->setRange(heightLo_, heightHi_);
        replot(rpQueuedReplot);
    }

    WindBarbPlottable *barb_ = nullptr; // 由本 QCustomPlot 拥有
    int timeWinMin_ = 1440;             // 最近分钟数（默认 24h≈全显）
    int heightLo_ = 0, heightHi_ = 0;   // 高度窗（米）；hi<=lo 表示未设
    int maxHoriz_ = 200, maxVert_ = 200;
};

// ============================================================
// WindBarbChart — 风羽绘图模块 = WindBarbPanel（图）+ 底部控件条
//
// 与 3D 对齐：QCustomPlot 是绘图画布、不宜内嵌控件，故图单拆成 WindBarbPanel，本类 IS-A QWidget，竖直
// 排列 [面板撑满 + 底部控件条(时间窗/高度/横纵最多风羽)]。**自持参数**，ctor 内自连到面板 setter 并推初值。
// 上层只 new + 摆位 + appendColumn 喂数据（转发给面板）。
// ============================================================
class WindBarbChart : public QWidget
{
    Q_OBJECT
public:
    WindBarbChart(const WindBarbConfig &cfg, const int heightMax, const int maxVDefault, const int maxVMax,
                  const std::function<void(const QString &)> &m, QWidget *parent = nullptr)
        : QWidget(parent),
          timeMin_("时间窗（最近分钟）", 1440, 1, 1440, m),
          height_("高度范围（米）", 0, heightMax, 0, heightMax, m),
          maxBarbs_("最多风羽", "横向", 200, 10, 2000, "纵向", maxVDefault, 10, maxVMax, m),
          panel_(new WindBarbPanel(cfg))
    {
        connect(&timeMin_, &IntParamForLineEdit::valueEdited, panel_, &WindBarbPanel::setTimeWindowMinutes);
        connect(&height_, &IntRangeForLineEdit::rangeEdited, panel_, &WindBarbPanel::setHeightRange);
        connect(&maxBarbs_, &DualIntParamForLineEdit::firstEdited, panel_, &WindBarbPanel::setMaxHoriz);
        connect(&maxBarbs_, &DualIntParamForLineEdit::secondEdited, panel_, &WindBarbPanel::setMaxVert);
        panel_->setTimeWindowMinutes(timeMin_.value());
        panel_->setHeightRange(height_.lower(), height_.upper());
        panel_->setMaxHoriz(maxBarbs_.first());
        panel_->setMaxVert(maxBarbs_.second());

        // 底部控件条：时间窗 | 高度范围 | 最多风羽(横向|纵向)，各为一列「上 label + 下编辑框」，竖线分隔，一行。
        const auto column = [](QWidget *label, std::initializer_list<QWidget *> editors) {
            QFont lf = label->font();
            lf.setBold(true);
            label->setFont(lf); // 提示词加粗
            auto *w = new QWidget;
            auto *gv = new QVBoxLayout(w);
            gv->setContentsMargins(0, 0, 0, 0);
            gv->setSpacing(2);
            gv->addWidget(label);
            auto *ge = new QHBoxLayout;
            ge->setContentsMargins(0, 0, 0, 0);
            for (QWidget *e : editors) ge->addWidget(e);
            gv->addLayout(ge);
            return w;
        };
        const auto sep = [] {
            auto *line = new QFrame;
            line->setFrameShape(QFrame::VLine);
            line->setFrameShadow(QFrame::Sunken);
            return line;
        };
        auto *ctrl = new QWidget;
        auto *hc = new QHBoxLayout(ctrl);
        hc->setContentsMargins(8, 4, 8, 4);
        hc->addWidget(column(timeMin_.label(), {timeMin_.edit()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(height_.label(), {height_.lowerEdit(), height_.upperEdit()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(maxBarbs_.label(), {maxBarbs_.firstEdit(), maxBarbs_.secondEdit()}), 1);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(panel_, 1);
        v->addWidget(ctrl);
    }

    // 供 FrameProcessor 喂一轮风廓线（invokeMethod 目标为本模块，转发到内部面板）。
    void appendColumn(const QDateTime &time, const QVector<double> &height,
                      const QVector<double> &speed, const QVector<double> &dir)
    {
        panel_->appendColumn(time, height, speed, dir);
    }
    void clearData() { panel_->clearData(); }

private:
    IntParamForLineEdit timeMin_;
    IntRangeForLineEdit height_;
    DualIntParamForLineEdit maxBarbs_; // 横向|纵向最多风羽（合成一个双值控件）
    QPointer<WindBarbPanel> panel_;
};
