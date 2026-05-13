#pragma once
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCubeAxesActor.h>
#include <vtkExtractVOI.h>
#include <vtkGeometryFilter.h>
#include <vtkImageData.h>
#include <vtkImageDataGeometryFilter.h>
#include <vtkNew.h>
#include <vtkPolyDataMapper.h>
#include <vtkRenderer.h>
#include <vtkThreshold.h>
#include <vtkUnsignedLongLongArray.h>
#include <vtkWarpScalar.h>
#include "NoRollInteractorStyle.h"

enum class ColorMap : int;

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
// VTK3DBase — 3D 功率谱渲染基类
//
// 持有完整 VTK 管线：ImageData → VOI / Threshold → Warp → Mapper → Actor
// + CubeAxes + NoRollInteractor。
// HOM / CDL 仅通过 VTK3DConfig 区分尺寸，无虚函数。
// ============================================================
class VTK3DBase : public QVTKOpenGLNativeWidget {
    Q_OBJECT public:
    explicit VTK3DBase(const VTK3DConfig &cfg, vtkLookupTable *lut, QWidget *parent = nullptr);

public slots:
    void updateSpectrum(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec) const;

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

    // 通道相关
    vtkNew<vtkImageData> vtkImage;
    vtkNew<vtkExtractVOI> vtkVOI;
    vtkNew<vtkImageDataGeometryFilter> vtkImageGeomFilter;
    vtkNew<vtkGeometryFilter> vtkGeomFilter;
    vtkNew<vtkThreshold> vtkThreshold;

    // 通道无关
    vtkNew<vtkWarpScalar> vtkSurfWarp;
    vtkNew<vtkPolyDataMapper> vtkSurfMapper;
    vtkNew<vtkActor> vtkSurfActor;
    vtkNew<vtkCubeAxesActor> vtkCubeAxes;
    vtkNew<vtkRenderer> vtkRender;
    vtkNew<NoRollInteractorStyle> vtkNoRollStyle;
};
