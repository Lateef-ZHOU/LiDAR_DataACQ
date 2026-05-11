#include "VTK3DBase.h"
#include <vtkCamera.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkPointData.h>
#include <vtkProperty.h>
#include <vtkTextProperty.h>
#include <vtkUnsignedLongLongArray.h>

VTK3DBase::VTK3DBase(const VTK3DConfig &cfg, vtkLookupTable *lut, QWidget *parent) : QVTKOpenGLNativeWidget(parent),
                                                                                     cfg_(cfg) {
    // 初始化 vtkImageData（零填充）
    const auto initArr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    initArr->SetNumberOfComponents(1);
    initArr->SetNumberOfTuples(cfg_.specCols * cfg_.specRows);
    initArr->Fill(0);
    vtkImage->SetDimensions(cfg_.specCols, cfg_.specRows, 1);
    vtkImage->GetPointData()->SetScalars(initArr);

    setupPipeline(lut);

    // 交互器
    renderWindow()->GetInteractor()->SetInteractorStyle(vtkNoRollStyle);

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

void VTK3DBase::setupPipeline(vtkLookupTable *lut) const {
    vtkVOI->SetInputData(vtkImage);
    vtkImageGeomFilter->SetInputData(vtkImage);
    vtkThreshold->SetInputData(vtkImage);
    vtkGeomFilter->SetInputConnection(vtkThreshold->GetOutputPort());
    vtkSurfWarp->SetInputConnection(vtkImageGeomFilter->GetOutputPort());
    vtkSurfMapper->SetInputConnection(vtkSurfWarp->GetOutputPort());
    vtkSurfMapper->SetLookupTable(lut);
    vtkSurfActor->SetMapper(vtkSurfMapper);
    vtkCubeAxes->SetBounds(vtkSurfActor->GetBounds());
    vtkCubeAxes->SetCamera(vtkRender->GetActiveCamera());
    vtkRender->AddActor(vtkSurfActor);
    vtkRender->AddActor(vtkCubeAxes);
    renderWindow()->AddRenderer(vtkRender);
}

void VTK3DBase::updateSpectrum(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec) const {
    vtkImage->GetPointData()->SetScalars(spec);
    vtkImage->Modified();
    Render();
}

void VTK3DBase::setColRowRange(const int &colMin, const int &colMax, const int &rowMin, const int &rowMax) const {
    const bool fullCol = colMin == colMax;
    const bool fullRow = rowMin == rowMax;
    if (colMin == colMax && rowMin == rowMax) {
        vtkImageGeomFilter->SetInputData(vtkImage);
        vtkThreshold->SetInputData(vtkImage);
    } else {
        vtkImageGeomFilter->SetInputConnection(vtkVOI->GetOutputPort());
        vtkThreshold->SetInputConnection(vtkVOI->GetOutputPort());
        vtkVOI->SetVOI(fullCol ? 0 : colMin, fullCol ? cfg_.specCols : colMax, fullRow ? 0 : rowMin,
                       fullRow ? cfg_.specRows : rowMax, 0, 0);
        vtkVOI->Update();
    }
    Render();
}

void VTK3DBase::setValRange(const double &valMin, const double &valMax) const {
    // valMin == 0 && valMax >= large threshold → full range
    if (valMin == valMax) { vtkSurfWarp->SetInputConnection(vtkImageGeomFilter->GetOutputPort()); } else {
        vtkSurfWarp->SetInputConnection(vtkGeomFilter->GetOutputPort());
        vtkThreshold->SetLowerThreshold(valMin);
        vtkThreshold->SetUpperThreshold(valMax);
        vtkGeomFilter->Update();
    }
    Render();
}

void VTK3DBase::setColorMap(vtkLookupTable *lut) const {
    vtkSurfMapper->SetLookupTable(lut);
    renderWindow()->Render();
}

void VTK3DBase::Render() const {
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

void VTK3DBase::ApplyThemeToVtk() const {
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
