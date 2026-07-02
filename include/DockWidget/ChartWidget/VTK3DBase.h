#pragma once
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCubeAxesActor.h>
#include <vtkExtractVOI.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkGeometryFilter.h>
#include <vtkImageData.h>
#include <vtkImageDataGeometryFilter.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkTextProperty.h>
#include <vtkThreshold.h>
#include <vtkUnsignedLongLongArray.h>
#include <vtkWarpScalar.h>
#include <functional>
#include <initializer_list>
#include <QFrame>
#include <QHBoxLayout>
#include <QPointer>
#include <QVBoxLayout>
#include <QWidget>
#include "NoRollInteractorStyle.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"
#include "Params/RangeForLineEdit.h"

// ============================================================
// VTK3DConfig
// ============================================================
struct VTK3DConfig {
    int specCols;
    int specRows;
    double absRowSize = 1.00;
    double absColSize = 1.00;
    double absValSize = 0.75;
};

// ============================================================
// VTK3DPanel — 3D 功率谱渲染基类
//
// 持有完整 VTK 管线。构造时传入范围参数与颜色图引用，
// 内部完成信号连接与初始颜色图设置。
// ============================================================
class VTK3DPanel : public QVTKOpenGLNativeWidget {
    Q_OBJECT public:
    explicit VTK3DPanel(const VTK3DConfig &cfg, QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用。跨线程 hop 由调用方负责
    // （约定：worker 模块自己 invokeMethod 排到 GUI，主线程类只管单线程同步语义）。
    void updateSpectrum(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec) const;
    void setColRange(const int &colMin, const int &colMax) const;
    void setRowRange(const int &rowMin, const int &rowMax) const;
    void setValRange(qint64 valMin, qint64 valMax) const;
    void setColorMap(const ColorMap &cmap) const;

private:
    void Render() const;
    void ApplyThemeToVtk() const;
    [[nodiscard]] bool isVOIInstalled() const;
    void installVOI() const;
    void removeVOI() const;

    VTK3DConfig cfg_;

    vtkNew<vtkImageData> vtkImage;
    vtkNew<vtkExtractVOI> vtkVOI;
    vtkNew<vtkImageDataGeometryFilter> vtkImageGeomFilter;
    vtkNew<vtkGeometryFilter> vtkGeomFilter;
    vtkNew<vtkThreshold> vtkThreshold;
    vtkNew<vtkWarpScalar> vtkSurfWarp;
    vtkNew<vtkPolyDataMapper> vtkSurfMapper;
    vtkNew<vtkActor> vtkSurfActor;
    vtkNew<vtkCubeAxesActor> vtkCubeAxes;
    vtkNew<vtkRenderer> vtkRender;
};

// ============================================================
// VTK3DPanel — inline 实现（合并自 VTK3DPanel.cpp，header-only）
// ============================================================

inline VTK3DPanel::VTK3DPanel(const VTK3DConfig &cfg, QWidget *parent)
    : QVTKOpenGLNativeWidget(parent), cfg_(cfg) {
    // 参数与信号连接由外层 VTK3DBase 负责（本面板只是纯 GL 渲染 + setter 槽）。

    // 初始化 vtkImageData（零填充）
    const auto initArr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    initArr->SetNumberOfComponents(1);
    initArr->SetNumberOfTuples(cfg_.specCols * cfg_.specRows);
    initArr->Fill(0);
    vtkImage->SetDimensions(cfg_.specCols, cfg_.specRows, 1);
    vtkImage->GetPointData()->SetScalars(initArr);

    vtkVOI->SetInputData(vtkImage);
    vtkImageGeomFilter->SetInputData(vtkImage);
    vtkThreshold->SetInputData(vtkImage);
    vtkGeomFilter->SetInputConnection(vtkThreshold->GetOutputPort());
    vtkSurfWarp->SetInputConnection(vtkImageGeomFilter->GetOutputPort());
    vtkSurfMapper->SetInputConnection(vtkSurfWarp->GetOutputPort());
    vtkSurfActor->SetMapper(vtkSurfMapper);
    vtkCubeAxes->SetBounds(vtkSurfActor->GetBounds());
    vtkCubeAxes->SetCamera(vtkRender->GetActiveCamera());
    vtkRender->AddActor(vtkSurfActor);
    vtkRender->AddActor(vtkCubeAxes);
    renderWindow()->AddRenderer(vtkRender);

    // 交互器
    renderWindow()->GetInteractor()->SetInteractorStyle(new NoRollInteractorStyle);

    // 外观参数
    vtkThreshold->SetThresholdFunction(vtkThreshold::THRESHOLD_BETWEEN);
    vtkSurfActor->GetProperty()->LightingOff();
    vtkCubeAxes->SetFlyModeToOuterEdges();
    vtkCubeAxes->SetUseTextActor3D(false);
    vtkCubeAxes->SetScreenSize(14);
    vtkCubeAxes->SetXTitle("Frequency");
    vtkCubeAxes->SetYTitle("Distance");
    vtkCubeAxes->SetZTitle("Intensity");
    vtkCubeAxes->DrawXGridlinesOn();
    vtkCubeAxes->DrawYGridlinesOn();
    vtkCubeAxes->DrawZGridlinesOn();
    vtkCubeAxes->SetXAxisMinorTickVisibility(false);
    vtkCubeAxes->SetYAxisMinorTickVisibility(false);
    vtkCubeAxes->SetZAxisMinorTickVisibility(false);
    vtkCubeAxes->SetGridLineLocation(vtkCubeAxesActor::VTK_GRID_LINES_FURTHEST);
    vtkCubeAxes->GetXAxesGridlinesProperty()->SetLineWidth(2);
    vtkCubeAxes->GetYAxesGridlinesProperty()->SetLineWidth(2);
    vtkCubeAxes->GetZAxesGridlinesProperty()->SetLineWidth(2);

    ApplyThemeToVtk();
    Render();
}

// 同步方法 —— 跨线程 hop 由调用方在 invokeMethod 里负责。
inline void VTK3DPanel::updateSpectrum(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec) const {
    // VTK 的 SetScalars 吃 vtkDataArray*（非 const）—— VTK 体系本身的 const
    // 模型就是漏的（很多写读混合的 setter 都要 non-const）。一次 const_cast
    // 把泄漏收在唯一一个调用点，上游 (ProcessTask::SpecPtr) 完整保持 pointee const。
    vtkImage->GetPointData()->SetScalars(
        const_cast<vtkUnsignedLongLongArray *>(spec.GetPointer()));
    vtkImage->Modified();
    Render();
}

inline void VTK3DPanel::setColRange(const int &colMin, const int &colMax) const {
    const int actualColMin = colMin != colMax ? colMin : 0;
    const int actualColMax = colMin != colMax ? colMax : cfg_.specCols;
    const int actualRowMin = isVOIInstalled() ? vtkVOI->GetVOI()[2] : 0;
    const int actualRowMax = isVOIInstalled() ? vtkVOI->GetVOI()[3] : cfg_.specRows;
    const bool isAutoNeeded = actualColMin == 0 && actualColMax == cfg_.specCols && actualRowMin == 0 && actualRowMax ==
                              cfg_.specRows;
    if (isAutoNeeded) { removeVOI(); } else {
        installVOI();
        vtkVOI->SetVOI(actualColMin, actualColMax, actualRowMin, actualRowMax, 0, 0);
        vtkVOI->Update();
    }
    Render();
}

inline void VTK3DPanel::setRowRange(const int &rowMin, const int &rowMax) const {
    const int actualColMin = isVOIInstalled() ? vtkVOI->GetVOI()[0] : 0;
    const int actualColMax = isVOIInstalled() ? vtkVOI->GetVOI()[1] : cfg_.specCols;
    const int actualRowMin = rowMin != rowMax ? rowMin : 0;
    const int actualRowMax = rowMin != rowMax ? rowMax : cfg_.specRows;
    const bool isAutoNeeded = actualColMin == 0 && actualColMax == cfg_.specCols && actualRowMin == 0 && actualRowMax ==
                              cfg_.specRows;
    if (isAutoNeeded) { removeVOI(); } else {
        installVOI();
        vtkVOI->SetVOI(actualColMin, actualColMax, actualRowMin, actualRowMax, 0, 0);
        vtkVOI->Update();
    }
    Render();
}

inline void VTK3DPanel::setValRange(const qint64 valMin, const qint64 valMax) const {
    if (valMin == valMax) { vtkSurfWarp->SetInputConnection(vtkImageGeomFilter->GetOutputPort()); } else {
        vtkSurfWarp->SetInputConnection(vtkGeomFilter->GetOutputPort());
        vtkThreshold->SetLowerThreshold(static_cast<double>(valMin));
        vtkThreshold->SetUpperThreshold(static_cast<double>(valMax));
        vtkGeomFilter->Update();
    }
    Render();
}

inline void VTK3DPanel::setColorMap(const ColorMap &cmap) const {
    vtkSurfMapper->SetLookupTable(const_cast<vtkLookupTable *>(ColorMapListForComboBox::getLut(cmap)));
    renderWindow()->Render();
}

inline void VTK3DPanel::Render() const {
    vtkSurfWarp->Update();
    const double *bounds = vtkSurfWarp->GetOutput()->GetBounds();
    const double colFactor = bounds[1] == bounds[0] ? cfg_.absColSize : cfg_.absColSize / (bounds[1] - bounds[0]);
    const double rowFactor = bounds[3] == bounds[2] ? cfg_.absRowSize : cfg_.absRowSize / (bounds[3] - bounds[2]);
    const double valFactor = bounds[5] == bounds[4] ? cfg_.absValSize : cfg_.absValSize / (bounds[5] - bounds[4]);
    vtkSurfMapper->SetScalarRange(bounds[4], bounds[5]);
    vtkSurfMapper->Update();
    vtkSurfActor->SetScale(colFactor, rowFactor, valFactor);
    vtkSurfActor->SetPosition(-(bounds[0] + bounds[1]) / 2.0 * colFactor, -(bounds[2] + bounds[3]) / 2.0 * rowFactor,
                              -(bounds[4] + bounds[5]) / 2.0 * valFactor);
    vtkCubeAxes->SetBounds(vtkSurfActor->GetBounds());
    vtkCubeAxes->SetXAxisRange(bounds + 0);
    vtkCubeAxes->SetYAxisRange(bounds + 2);
    vtkCubeAxes->SetZAxisRange(bounds + 4);
    vtkRender->ResetCameraClippingRange();
    renderWindow()->Render();
}

inline void VTK3DPanel::ApplyThemeToVtk() const {
    const QPalette pal = this->palette();
    const QColor bg = pal.color(QPalette::Base);
    const QColor fg = pal.color(QPalette::WindowText);

    vtkRender->SetBackground(bg.redF(), bg.greenF(), bg.blueF());

    for (auto *prop: {
             vtkCubeAxes->GetXAxesGridlinesProperty(), vtkCubeAxes->GetYAxesGridlinesProperty(),
             vtkCubeAxes->GetZAxesGridlinesProperty(), vtkCubeAxes->GetXAxesLinesProperty(),
             vtkCubeAxes->GetYAxesLinesProperty(), vtkCubeAxes->GetZAxesLinesProperty()
         }) { prop->SetColor(fg.redF(), fg.greenF(), fg.blueF()); }

    for (auto *prop: {
             vtkCubeAxes->GetXAxesLabelProperty(), vtkCubeAxes->GetYAxesLabelProperty(),
             vtkCubeAxes->GetZAxesLabelProperty(), vtkCubeAxes->GetXAxesTitleProperty(),
             vtkCubeAxes->GetYAxesTitleProperty(), vtkCubeAxes->GetZAxesTitleProperty()
         }) { prop->SetColor(fg.redF(), fg.greenF(), fg.blueF()); }
    renderWindow()->Render();
}

inline bool VTK3DPanel::isVOIInstalled() const { return vtkImageGeomFilter->GetNumberOfInputConnections(0) > 0; }

inline void VTK3DPanel::installVOI() const {
    vtkImageGeomFilter->SetInputConnection(vtkVOI->GetOutputPort());
    vtkThreshold->SetInputConnection(vtkVOI->GetOutputPort());
}

inline void VTK3DPanel::removeVOI() const {
    vtkImageGeomFilter->SetInputData(vtkImage);
    vtkThreshold->SetInputData(vtkImage);
}

// ============================================================
// VTK3DBase — 3D 功率谱绘图模块 = VTK3DPanel（GL 面板）+ 底部控件条
//
// QVTKOpenGLNativeWidget 是原生 GL 窗口、内部不能塞 Qt 布局，故与 2D 对齐：GL 面板单拆成 VTK3DPanel，
// 本类 IS-A QWidget，竖直排列 [面板撑满 + 底部控件条(距离门/频率/功率谱区间 + 颜色图)]。**自持参数**
// (row_/col_/val_/cmap_)，ctor 内自连到面板 setter。上层只 new + 摆位 + updateSpectrum 喂谱（转发给面板）。
// ============================================================
class VTK3DBase : public QWidget {
    Q_OBJECT public:
    VTK3DBase(const VTK3DConfig &cfg, int rowMin, int rowMax, int colMin, int colMax,
              qint64 valMin, qint64 valMax, const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

    // 供 FrameProcessor 喂谱（invokeMethod 目标为本模块，转发到内部 GL 面板）。
    void updateSpectrum(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec) const { panel_->updateSpectrum(spec); }

private:
    IntRangeForLineEdit row_, col_;
    Int64RangeForLineEdit val_;
    ColorMapListForComboBox cmap_;
    QPointer<VTK3DPanel> panel_;
};

inline VTK3DBase::VTK3DBase(const VTK3DConfig &cfg, const int rowMin, const int rowMax, const int colMin,
                            const int colMax, const qint64 valMin, const qint64 valMax,
                            const std::function<void(const QString &)> &m, QWidget *parent)
    : QWidget(parent),
      row_("距离门范围", rowMin, rowMax, rowMin, rowMax, m),
      col_("频率值范围", colMin, colMax, colMin, colMax, m),
      val_("功率谱范围", valMin, valMax, m),
      cmap_("颜色图", m),
      panel_(new VTK3DPanel(cfg)) {
    connect(&col_, &IntRangeForLineEdit::rangeEdited, panel_, &VTK3DPanel::setColRange);
    connect(&row_, &IntRangeForLineEdit::rangeEdited, panel_, &VTK3DPanel::setRowRange);
    connect(&val_, &Int64RangeForLineEdit::rangeEdited, panel_, &VTK3DPanel::setValRange);
    connect(&cmap_, &ColorMapListForComboBox::colorMapChanged, panel_, &VTK3DPanel::setColorMap);
    panel_->setColorMap(cmap_.value()); // 初始颜色图

    // 底部控件条：距离门 | 频率值 | 功率谱 | 颜色图，各为一列「上 label + 下编辑框」，竖线分隔，整体一行。
    // 列宽随较宽者自适应 → label 可写得更详细。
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
    hc->addWidget(column(row_.label(), {row_.lowerEdit(), row_.upperEdit()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(col_.label(), {col_.lowerEdit(), col_.upperEdit()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(val_.label(), {val_.lowerEdit(), val_.upperEdit()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(cmap_.label(), {cmap_.combo()}), 1);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(panel_, 1);
    v->addWidget(ctrl);
}
