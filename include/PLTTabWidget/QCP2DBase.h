#pragma once
#include "qcustomplot.h"

#include "Params/RangeForLineEdit.h"

// ============================================================
// QCP2DConfig
// ============================================================
struct QCP2DConfig {
    int rowCount;
    double distPerBin;
};

// ============================================================
// QCP2DPanel — 单通道 QCP 面板
//
// 封装一条 QCPCurve + crosshair + 主题。
// yOnLeft=true 时 y 轴标签在左（WS），false 在右（CNR）。
// 鼠标悬停通过信号 rowHovered 上报，供母布局联动。
// ============================================================
class QCP2DPanel : public QCustomPlot {
    Q_OBJECT public:
    explicit QCP2DPanel(const int &rowCount, const double &distPerBin, const QColor &curveColor, const bool &yOnLeft,
                        QWidget *parent = nullptr);

    void updateData(const std::shared_ptr<const QVector<double>> &data);
    void setDataRange(const int &dataMin, const int &dataMax);
    void setDistRange(const int &distMin, const int &distMax);
    void applyCrosshair(const int &row);

signals:
    void rowHovered(const int &row);

protected:
    void changeEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void setupCrosshair();
    void hideCrosshair();
    void applyTheme();

    int rowCount_;
    double distPerBin_;
    QCPCurve *curve_ = nullptr;
    QVector<double> curveIdx_, heightIdx_;
    QCPItemStraightLine *hLine_ = nullptr;
    QCPItemEllipse *marker_ = nullptr;
    QCPItemText *label_ = nullptr;
};

// ============================================================
// QCP2DBase — WS + CNR 双视图容器
//
// 内部左右排列两个 QCP2DPanel，crosshair 联动。
// 构造时传入 IntRangeForLineEdit 引用，内部完成信号连接。
// ============================================================
class QCP2DBase : public QWidget {
    Q_OBJECT public:
    explicit QCP2DBase(const QCP2DConfig &cfg, const IntRangeForLineEdit &distRange, const IntRangeForLineEdit &wsRange, const IntRangeForLineEdit &cnrRange,
                       QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用。跨线程 hop 由调用方负责。
    void updateWS(const std::shared_ptr<const QVector<double>> &data) const { wsPanel_->updateData(data); }
    void updateCNR(const std::shared_ptr<const QVector<double>> &data) const { cnrPanel_->updateData(data); }

    void setDistRange(const int &distMin, const int &distMax) const {
        wsPanel_->setDistRange(distMin, distMax);
        cnrPanel_->setDistRange(distMin, distMax);
    }
    void setWSRange(const int &dataMin, const int &dataMax) const { wsPanel_->setDataRange(dataMin, dataMax); }
    void setCNRRange(const int &dataMin, const int &dataMax) const { cnrPanel_->setDataRange(dataMin, dataMax); }

private:
    QCP2DPanel *wsPanel_;
    QCP2DPanel *cnrPanel_;
};
