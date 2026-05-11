#pragma once
#include "qcustomplot.h"

// ============================================================
// QCP2DRange
// ============================================================
struct QCP2DRange {
    int dataMin;
    int dataMax;
};

// ============================================================
// QCP2DConfig
// ============================================================
struct QCP2DConfig {
    int rowCount;
    double distPerBin;
};

// ============================================================
// QCP2DBase — 2D 曲线图（WS + CNR 左右双视图）
//
// 内部持有两个 QCustomPlot，左 WS（蓝色，y 轴左侧），
// 右 CNR（橙色，y 轴右侧），通过 HBoxLayout 并排。
// crosshair 左右联动。
// ============================================================
class QCP2DBase : public QWidget {
    Q_OBJECT
public:
    explicit QCP2DBase(const QCP2DConfig &cfg, const QCP2DRange &wsRange,const QCP2DRange &cnrRange,QWidget *parent = nullptr);

signals:
    void rowHovered(int row);

public slots:
    void applyCrosshair(int row);
    void updateWS(const std::shared_ptr<const QVector<double>> &data);
    void updateCNR(const std::shared_ptr<const QVector<double>> &data);
    void updateDistRange(int distMin, int distMax);
    void updateWSRange(int dataMin, int dataMax);
    void updateCNRRange(int dataMin, int dataMax);

protected:
    void changeEvent(QEvent *event) override;

private:
    void setupPlot(QCustomPlot *plot, QCPCurve *curve, const QColor &curveColor, bool yOnLeft);
    void setupCrosshair(QCustomPlot *plot);
    void updateCrosshair(QCustomPlot *plot, QCPCurve *curve, const QMouseEvent *event);
    void hideCrosshair(QCustomPlot *plot);
    void ApplyTheme(QCustomPlot *plot);

    QCP2DConfig cfg_;
    QHBoxLayout *layout_;

    // 左：WS
    QCustomPlot *wsPlot_ = nullptr;
    QCPCurve *wsCurve_ = nullptr;
    QVector<double> wsCurveIdx_, wsHeightIdx_;

    // 右：CNR
    QCustomPlot *cnrPlot_ = nullptr;
    QCPCurve *cnrCurve_ = nullptr;
    QVector<double> cnrCurveIdx_, cnrHeightIdx_;
};
