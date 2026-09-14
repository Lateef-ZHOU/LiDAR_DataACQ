#pragma once
#include <cmath>
#include <QFont>
#include <QFontDatabase>
#include <QGridLayout>
#include <QLabel>
#include <QString>
#include <QWidget>
#include "GMBAngleChart.h"

// ============================================================
// AngleReadoutCard — 云台的实时角度读数（右栏卡片内容）
//
// 两台云台共用（视强、铭辰）：云台系水平 / 俯仰 + 世界系方位 / 高度。数据接族层角度图的 appended 信号——
// 实时信息与角度图同一条通路（每 0.5 s 一点、主线程），不另开信道。NaN = 世界角够不着，显示"—"。
// ============================================================
class AngleReadoutCard final : public QWidget
{
    Q_OBJECT
public:
    explicit AngleReadoutCard(const GMBAngleChart &chart, QWidget *parent = nullptr)
        : QWidget(parent), pan_(makeValue()), tilt_(makeValue()), azimuth_(makeValue()), elevation_(makeValue())
    {
        auto *grid = new QGridLayout(this);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->addWidget(new QLabel(QStringLiteral("云台水平")), 0, 0);
        grid->addWidget(new QLabel(QStringLiteral("云台俯仰")), 0, 1);
        grid->addWidget(pan_, 1, 0);
        grid->addWidget(tilt_, 1, 1);
        grid->addWidget(new QLabel(QStringLiteral("世界方位")), 2, 0);
        grid->addWidget(new QLabel(QStringLiteral("世界高度")), 2, 1);
        grid->addWidget(azimuth_, 3, 0);
        grid->addWidget(elevation_, 3, 1);

        connect(&chart, &GMBAngleChart::appended, this, &AngleReadoutCard::display);
    }

private slots:
    void display(double, const double pan, const double tilt, const double azimuth, const double elevation)
    {
        pan_->setText(format(pan));
        tilt_->setText(format(tilt));
        azimuth_->setText(format(azimuth));
        elevation_->setText(format(elevation));
    }

private:
    [[nodiscard]] static QLabel *makeValue()
    {
        auto *label = new QLabel(QStringLiteral("—"));
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        mono.setPointSizeF(mono.pointSizeF() * 1.3);
        label->setFont(mono);
        return label;
    }

    [[nodiscard]] static QString format(const double v)
    {
        return std::isnan(v) ? QStringLiteral("—") : QString::number(v, 'f', 2) + QStringLiteral("°");
    }

    QLabel *pan_; // 布局接管所有权
    QLabel *tilt_;
    QLabel *azimuth_;
    QLabel *elevation_;
};
