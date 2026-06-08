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
#include "Params/ListForComboBox.h"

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
// VTK3DBase — 3D 功率谱渲染基类
//
// 持有完整 VTK 管线。构造时传入范围参数与颜色图引用，
// 内部完成信号连接与初始颜色图设置。
// ============================================================
class VTK3DBase : public QVTKOpenGLNativeWidget {
    Q_OBJECT public:
    explicit VTK3DBase(const VTK3DConfig &cfg,
                       IntRangeForLineEdit &row, IntRangeForLineEdit &col,
                       Int64RangeForLineEdit &val, ColorMapListForComboBox &cmap,
                       QWidget *parent = nullptr);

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
