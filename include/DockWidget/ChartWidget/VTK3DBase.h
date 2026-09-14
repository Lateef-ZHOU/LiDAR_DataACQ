#pragma once
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCubeAxesActor.h>
#include <vtkExtractVOI.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkImageData.h>
#include <vtkImageDataGeometryFilter.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkTextProperty.h>
#include <vtkUnsignedLongLongArray.h>
#include <vtkWarpScalar.h>
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include <QtGlobal>
#include "NoRollInteractorStyle.h"
#include "Params/ListForComboBox.h"
#include "Params/RangeForLineEdit.h"
#include "Params/RangeForSlider.h"

// ============================================================
// VTK3DConfig — 3D 功率谱图的量程配置（本图表自己的词汇）。
// 数值由型号层供给（官邸直读宪法的 plt3d* + 谱维度帧常量，现填本结构经 ctor 注入）——本图表层对
// 型号 / AppConfig 零认知。
// ============================================================
struct VTK3DConfig {
    int rowMin, rowMax;    // 距离门轴范围滑块量程；rowMax = 数据距离门数（图像 Y 维）
    int colMin, colMax;    // 频率值轴范围滑块量程；colMax = 数据频率点数（图像 X 维）
    qint64 valMin, valMax; // 功率谱范围量程
};

// ============================================================
// VTK3DPanel — GL 渲染面板（VTK 管线后段：imageGeom → warp → mapper → actor → GL，绑本 widget 的 GL 上下文）
//
// 对范围 / 颜色 / 数据完全无状态：redraw(image) 把裁剪好的快照灌给自己的 imageGeom，再位移 + 归一定标 + 重画；
// applyColorMap(cmap) 只换 LUT + 重画（不存）。上层 VTK3DBase 读参数、做裁剪，再把结果交给本类。
// ============================================================
class VTK3DPanel : public QVTKOpenGLNativeWidget {
    Q_OBJECT
public:
    explicit VTK3DPanel(QWidget *parent = nullptr);

    void redraw(const vtkSmartPointer<vtkImageData> &image); // 快照 → 灌 imageGeom + warp + 归一定标 + 重画
    void applyColorMap(const ColorMap &cmap) const;          // 颜色图变了 → 换 LUT + 重画（cmap 每次传入，面板不存）

private:
    void applyTheme() const;

    // 曲面各轴归一后拉满到的目标视觉尺寸（编译期常量，非成员状态）。
    static constexpr double kAbsColSize = 1.00;
    static constexpr double kAbsRowSize = 1.00;
    static constexpr double kAbsValSize = 0.75;

    vtkNew<vtkImageDataGeometryFilter> vtkImageGeom; // 快照 Image → 网格 polydata（redraw 里 SetInputData）
    vtkNew<vtkWarpScalar> vtkSurfWarp;               // 按标量位移成 3D 曲面
    vtkNew<vtkPolyDataMapper> vtkSurfMapper;
    vtkNew<vtkActor> vtkSurfActor;
    vtkNew<vtkCubeAxesActor> vtkCubeAxes;
    vtkNew<vtkRenderer> vtkRender;
};

// ============================================================
// VTK3DPanel — inline 实现（header-only）
// ============================================================

inline VTK3DPanel::VTK3DPanel(QWidget *parent) : QVTKOpenGLNativeWidget(parent) {
    // 内部后段管线：imageGeom(每帧收 Image) → warp → mapper → actor。imageGeom 输入由 redraw 逐帧 SetInputData。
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

    applyTheme();
}

inline void VTK3DPanel::redraw(const vtkSmartPointer<vtkImageData> &image) {
    if (!image) return; // 空快照 → 跳过（判空归使用端）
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

inline void VTK3DPanel::applyTheme() const {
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
// VTK3DBase — 3D 功率谱：GL 面板 + 底部控件条（自包含绘图模块，形制同 QCP2DBase）
//
// IS-A QWidget：竖直排列 [ VTK3DPanel 撑满 + 底部控件条(距离门 / 频率值 / 功率谱范围 / 颜色图) ]。
// **自持参数与数据**：row_ / col_ / val_ / cmap_ 与原始谱都在本类，ctor 内自连。上层只造出来摆进中央区、
// 把 worker 的谱信号接到 updateSpectrum，零布局代码。
//
// **2026-09-14 由 VTK3DController + VTKTab 合并而来**（用户裁定，对齐 QCP2DBase）。从前拆成两类，是为控制器
// "日后移到 worker 线程"留路：控制器产出脱钩快照、经 processed(Image) 信号交给面板，还专门登记了
// vtkImageData 的元类型。那一步从未发生——控制器一直住 GUI 线程，重计算早已归 worker 做完再发谱。
// 为一次没发生的线程迁移付两个类、一条快照信号、一次元类型登记，不划算（"不为没遇到的情况做抽象"），
// 遂合并：裁剪完直接交面板重画。
//
// 数据路径：updateSpectrum 把谱 DeepCopy 进自持缓冲 → applyAndRefresh 做 clamp 值域抹平 + VOI 空间裁剪 →
// 产出一份快照交 panel_->redraw。clamp 恒从自持原始谱重钳（无漂移）；VOI 塌缩轴 = 全幅（直拷，VOI 不执行）。
// ============================================================
class VTK3DBase : public QWidget {
    Q_OBJECT
public:
    VTK3DBase(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用（worker 的谱信号经队列连接到这里）。
    // DeepCopy 进自持缓冲：不 alias 上游易变缓冲；每帧一次归属拷贝（微秒级），换数据稳定 + 调范围时可从原始谱重钳。
    void updateSpectrum(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec);

private:
    // 读当前参数 → clamp + 裁剪 → 交面板重画。范围真源只此一份（参数对象），面板不留副本。
    // rangeEdited(...) → 无参槽（Qt 允许信号实参多于槽）；receiver = this → 析构自动断连。
    void applyAndRefresh();

    VTK3DConfig cfg_;
    vtkSmartPointer<vtkUnsignedLongLongArray> rawScalars_; // 自持原始谱（ctor 起恒非空；val 范围变时从它重钳）
    vtkNew<vtkImageData> vtkImage;                         // 全幅数据源（clamp 后塞入）
    vtkNew<vtkExtractVOI> vtkVOI;                          // 空间裁剪（输入恒 = vtkImage）

    IntRangeForSlider row_, col_;   // 自持区间参数（声明在面板指针之前，ctor 体内先用）
    Int64RangeForLineEdit val_;
    ColorMapListForComboBox cmap_;  // 纯渲染控件，连到面板
    VTK3DPanel *panel_;             // 布局接管所有权（同 QCP2DBase 的两块面板）
};

// ============================================================
// VTK3DBase — inline 实现（header-only）
// ============================================================

inline VTK3DBase::VTK3DBase(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m, QWidget *parent)
    : QWidget(parent), cfg_(cfg),
      row_("距离门范围", cfg.rowMin, cfg.rowMax, cfg.rowMin, cfg.rowMax, m),
      col_("频率值范围", cfg.colMin, cfg.colMax, cfg.colMin, cfg.colMax, m),
      val_("功率谱范围", cfg.valMin, cfg.valMax, m),
      cmap_("颜色图"),
      panel_(new VTK3DPanel) {
    // 全幅数据源 vtkImage（零填充，clamp 后原始谱塞进它）→ VOI 输入恒 = vtkImage。
    const auto initArr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    initArr->SetNumberOfComponents(1);
    initArr->SetNumberOfTuples(cfg_.colMax * cfg_.rowMax);
    initArr->Fill(0);
    vtkImage->SetDimensions(cfg_.colMax, cfg_.rowMax, 1); // X=频率(colMax) × Y=距离门(rowMax)
    vtkImage->GetPointData()->SetScalars(initArr);
    rawScalars_ = initArr;
    vtkVOI->SetInputData(vtkImage);

    connect(&col_, &IntRangeForSlider::rangeEdited, this, &VTK3DBase::applyAndRefresh);
    connect(&row_, &IntRangeForSlider::rangeEdited, this, &VTK3DBase::applyAndRefresh);
    connect(&val_, &Int64RangeForLineEdit::rangeEdited, this, &VTK3DBase::applyAndRefresh);
    // cmap 纯渲染：签名吻合（colorMapChanged(ColorMap) → applyColorMap(ColorMap)），直接 PMF、receiver = panel_。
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
    hc->addWidget(column(row_.label(), {row_.slider()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(col_.label(), {col_.slider()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(val_.label(), {val_.lowerEdit(), val_.upperEdit()}), 1);
    hc->addWidget(sep());
    hc->addWidget(column(cmap_.label(), {cmap_.combo()}), 1);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(panel_, 1); // GL 面板撑满上方
    v->addWidget(ctrl);

    applyAndRefresh();                    // 首帧零谱几何
    panel_->applyColorMap(cmap_.value()); // 初始颜色图
}

inline void VTK3DBase::updateSpectrum(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec) {
    if (!spec) return; // 空份额：不喂（判空归使用端）
    rawScalars_->DeepCopy(const_cast<vtkUnsignedLongLongArray *>(spec.GetPointer()));
    applyAndRefresh();
}

inline void VTK3DBase::applyAndRefresh() {
    // clamp：写进 vtkImage 的 scalars（自持原始 → 无漂移）。lower==upper 不钳，直接用原始（曲面不留洞）。
    const qint64 valLo = val_.lower(), valHi = val_.upper();
    vtkUnsignedLongLongArray *display = rawScalars_;
    vtkSmartPointer<vtkUnsignedLongLongArray> clamped;
    if (valLo != valHi) {
        const vtkIdType n = rawScalars_->GetNumberOfTuples();
        clamped = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
        clamped->SetNumberOfComponents(1);
        clamped->SetNumberOfTuples(n);
        clamped->SetName(rawScalars_->GetName());
        const unsigned long long *in = rawScalars_->GetPointer(0);
        unsigned long long *out = clamped->GetPointer(0);
        const unsigned long long lo = static_cast<unsigned long long>(std::max<qint64>(0, valLo));
        const unsigned long long hi = static_cast<unsigned long long>(std::max<qint64>(0, valHi));
        for (vtkIdType i = 0; i < n; ++i) out[i] = std::clamp(in[i], lo, hi); // 紧凑循环，可矢量化
        display = clamped;
    }
    vtkImage->GetPointData()->SetScalars(display);
    vtkImage->Modified();

    // 裁剪 → 快照交面板。col/row 塌缩(lower==upper)=该轴全幅：全幅直拷 vtkImage（VOI 不执行），否则跑 VOI 再拷。
    const bool colFull = col_.lower() == col_.upper();
    const bool rowFull = row_.lower() == row_.upper();
    const auto image = vtkSmartPointer<vtkImageData>::New();
    if (colFull && rowFull) {
        image->DeepCopy(vtkImage);
    } else {
        const int cLo = colFull ? 0 : std::max(0, col_.lower());
        const int cHi = colFull ? cfg_.colMax : std::min(cfg_.colMax, col_.upper());
        const int rLo = rowFull ? 0 : std::max(0, row_.lower());
        const int rHi = rowFull ? cfg_.rowMax : std::min(cfg_.rowMax, row_.upper());
        vtkVOI->SetVOI(cLo, cHi, rLo, rHi, 0, 0);
        vtkVOI->Update();
        image->DeepCopy(vtkVOI->GetOutput());
    }
    panel_->redraw(image);
}
