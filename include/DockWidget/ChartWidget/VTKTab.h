#pragma once
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCubeAxesActor.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkImageData.h>
#include <vtkImageDataGeometryFilter.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkTextProperty.h>
#include <vtkWarpScalar.h>
#include <initializer_list>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QPointer>
#include <QVBoxLayout>
#include <QWidget>
#include "NoRollInteractorStyle.h"
#include "Params/ListForComboBox.h"
#include "VTK3DController.h"

// ============================================================
// 3D 功率谱图 = 三层，分层与 app 层对齐（不再交叉）：
//   VTKTab（上层，QWidget）──── AppWindow 摆它（视觉 + 排列）
//     └─ VTK3DPanel（GL 渲染，back）
//   VTK3DController（下层，QObject）──── 官邸 HfnlDevice 持有 + 工作线程喂它（数据引擎 + 唯一读 AppConfig，见
//   VTK3DController.h）。VTKTab 与 Panel 构造时都按引用拿这个下层控制器：
//     · Panel 监听 controller.processed() → 自己 redraw（数据驱动、无状态、不碰 cmap）
//     · VTKTab 摆控件条 + 连 cmap.changed → panel.applyColorMap（cmap 每次传入，Panel 不存）
//   控制器自持 row/col/val 并自连（拖动 → applyAndRefresh → processed → Panel redraw），VTKTab 只摆其控件。
// ============================================================

// ============================================================
// VTK3DPanel — GL 渲染器（VTK 管线后段：imageGeom→warp→mapper→actor→GL，绑本 widget 的 GL 上下文）
// 对范围/颜色/数据完全无状态。**不在构造期跨对象接控制器管线**：绘图数据每帧经 processed(Image) 信号进来，
// redraw(image) 里把快照 SetInputData 灌给自己的 imageGeom（image→网格 polydata），再位移+归一定标+重画。
// 构造收控制器引用仅为自连 processed + 取首帧 currentImage()；applyColorMap(cmap) 只换 LUT + 重画（不存）。
// ============================================================
class VTK3DPanel : public QVTKOpenGLNativeWidget {
    Q_OBJECT
public:
    explicit VTK3DPanel(VTK3DController &controller, QWidget *parent = nullptr);

public slots:
    void redraw(vtkSmartPointer<vtkImageData> image); // 收到快照 Image → 灌 imageGeom + warp + 归一定标 + 重画
    void applyColorMap(const ColorMap &cmap) const;   // 颜色图变了 → 换 LUT + 重画（cmap 每次传入，面板不存）

private:
    void ApplyThemeToVtk() const;

    // 曲面各轴归一后拉满到的目标视觉尺寸（编译期常量，非成员状态）。
    static constexpr double kAbsColSize = 1.00;
    static constexpr double kAbsRowSize = 1.00;
    static constexpr double kAbsValSize = 0.75;

    vtkNew<vtkImageDataGeometryFilter> vtkImageGeom; // 收信号里的 Image → 网格 polydata（redraw 里 SetInputData）
    vtkNew<vtkWarpScalar> vtkSurfWarp;               // 按标量位移成 3D 曲面
    vtkNew<vtkPolyDataMapper> vtkSurfMapper;
    vtkNew<vtkActor> vtkSurfActor;
    vtkNew<vtkCubeAxesActor> vtkCubeAxes;
    vtkNew<vtkRenderer> vtkRender;
};

inline VTK3DPanel::VTK3DPanel(VTK3DController &controller, QWidget *parent) : QVTKOpenGLNativeWidget(parent) {
    // 内部后段管线：imageGeom(每帧收 Image) → warp → mapper → actor。imageGeom 输入由 redraw 逐帧 SetInputData，
    // 构造期不接任何外部（控制器）端口——绘图数据一律走 processed(Image) 信号载荷。
    vtkSurfWarp->SetInputConnection(vtkImageGeom->GetOutputPort());
    vtkSurfMapper->SetInputConnection(vtkSurfWarp->GetOutputPort());
    vtkSurfActor->SetMapper(vtkSurfMapper);
    vtkCubeAxes->SetBounds(vtkSurfActor->GetBounds());
    vtkCubeAxes->SetCamera(vtkRender->GetActiveCamera());
    vtkRender->AddActor(vtkSurfActor);
    vtkRender->AddActor(vtkCubeAxes);
    renderWindow()->AddRenderer(vtkRender);
    renderWindow()->GetInteractor()->SetInteractorStyle(new NoRollInteractorStyle);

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

    // 自连控制器 processed(Image)：拿到快照即重画。控制器 ctor 的首次 emit 早于本连接，故收尾主动用
    // currentImage() 取首帧（零谱快照）重画一次。
    connect(&controller, &VTK3DController::processed, this, &VTK3DPanel::redraw);
    redraw(controller.currentImage());
}

inline void VTK3DPanel::redraw(vtkSmartPointer<vtkImageData> image) {
    if (!image) return; // 首帧快照未就绪 → 跳过
    vtkImageGeom->SetInputData(image);
    vtkSurfWarp->Update();
    const double *bounds = vtkSurfWarp->GetOutput()->GetBounds(); // 大小从数据（曲面包围盒）推理
    const double colFactor = bounds[1] == bounds[0] ? kAbsColSize : kAbsColSize / (bounds[1] - bounds[0]);
    const double rowFactor = bounds[3] == bounds[2] ? kAbsRowSize : kAbsRowSize / (bounds[3] - bounds[2]);
    const double valFactor = bounds[5] == bounds[4] ? kAbsValSize : kAbsValSize / (bounds[5] - bounds[4]);
    vtkSurfMapper->SetScalarRange(bounds[4], bounds[5]);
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

inline void VTK3DPanel::applyColorMap(const ColorMap &cmap) const {
    vtkSurfMapper->SetLookupTable(const_cast<vtkLookupTable *>(ColorMapListForComboBox::getLut(cmap)));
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

// ============================================================
// VTKTab — 视觉包壳（上层，QWidget），与其他 *Dock 齐名的中央 Tab 页
// 构造收下层 controller 引用（官邸 HfnlDevice 拥有那个控制器）：装配 Panel（new，接同一 controller）+
// 自排 [Panel + 底部控件条]。AppWindow 只 addTab(本类)、零布局代码。
// UI 操控靠连接信号：row/col/val 是控制器自持自连（拖动→重裁→processed→Panel 重画），VTKTab 只摆其控件；
// cmap 是纯渲染控件，归本类持有并连 cmap.changed → Panel.applyColorMap（cmap 无 config、不进控制器）。
// ============================================================
class VTKTab : public QWidget {
    Q_OBJECT
public:
    explicit VTKTab(VTK3DController &controller, QWidget *parent = nullptr)
        : QWidget(parent), cmap_("颜色图"), panel_(new VTK3DPanel(controller)) {
        // cmap 纯渲染：签名吻合（colorMapChanged(ColorMap) → applyColorMap(ColorMap)），直接 PMF、receiver=panel_
        // （无需 lambda；Panel 亡则自动断连）。构造收尾主动上一次初始颜色图（Panel 首帧几何已在其 ctor redraw 建好）。
        connect(&cmap_, &ColorMapListForComboBox::colorMapChanged, panel_, &VTK3DPanel::applyColorMap);

        // 底部控件条：距离门 | 频率值 | 功率谱 | 颜色图，各为一列「上 label + 下编辑框」，竖线分隔，一行。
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
        hc->addWidget(column(controller.rowParam().label(), {controller.rowParam().slider()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(controller.colParam().label(), {controller.colParam().slider()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(controller.valParam().label(),
                             {controller.valParam().lowerEdit(), controller.valParam().upperEdit()}), 1);
        hc->addWidget(sep());
        hc->addWidget(column(cmap_.label(), {cmap_.combo()}), 1);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->addWidget(panel_, 1); // GL 面板撑满上方
        v->addWidget(ctrl);

        panel_->applyColorMap(cmap_.value()); // 初始颜色图（首帧几何已由 Panel ctor 的 redraw 建好）
    }

private:
    ColorMapListForComboBox cmap_; // 纯渲染控件（无 config），本类持有并连到 Panel
    QPointer<VTK3DPanel> panel_;
};
