#pragma once
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCubeAxesActor.h>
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
#include <utility>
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
// 对范围 / 颜色 / 数据完全无状态：redraw(image, 下标范围) 把图像连同范围灌给自己的 imageGeom（只转范围内的格点），
// 再位移 + 归一定标 + 重画；applyColorMap(cmap) 只换 LUT + 重画（不存）。
// 范围由上层 VTK3DBase 读参数算好传入，本类只执行、不存、不判全幅——同 QCP2DPanel 收到范围自己设轴。
// ============================================================
class VTK3DPanel : public QVTKOpenGLNativeWidget {
    Q_OBJECT
public:
    explicit VTK3DPanel(QWidget *parent = nullptr);

    // 图像 + 格点下标范围（含两端）→ 只转范围内的格点 + warp + 归一定标 + 重画。
    void redraw(const vtkSmartPointer<vtkImageData> &image, int colLo, int colHi, int rowLo, int rowHi);
    void applyColorMap(const ColorMap &cmap) const;          // 颜色图变了 → 换 LUT + 重画（cmap 每次传入，面板不存）

private:
    void applyTheme() const;

    // 曲面各轴归一后拉满到的目标视觉尺寸（编译期常量，非成员状态）。
    static constexpr double kAbsColSize = 1.00;
    static constexpr double kAbsRowSize = 1.00;
    static constexpr double kAbsValSize = 0.75;

    vtkNew<vtkImageDataGeometryFilter> vtkImageGeom; // 图像的范围内格点 → 网格 polydata（兼任裁剪）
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

inline void VTK3DPanel::redraw(const vtkSmartPointer<vtkImageData> &image, const int colLo, const int colHi,
                               const int rowLo, const int rowHi) {
    if (!image) return; // 空图像 → 跳过（判空归使用端）
    vtkImageGeom->SetInputData(image);
    // **裁剪在转网格时一并完成**（2026-09-14 取代 vtkExtractVOI）：只取范围内的格点，范围外的根本不转。
    // 下标保持原值不平移，故曲面坐标与坐标轴读数和从前 VOI 裁出的子图一致。X = 频率列，Y = 距离门行。
    vtkImageGeom->SetExtent(colLo, colHi, rowLo, rowHi, 0, 0);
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
// VTK3DBase — 3D 功率谱：GL 面板 + 底部控件条（自包含绘图模块）
//
// IS-A QWidget：竖直排列 [ VTK3DPanel 撑满 + 底部控件条(距离门 / 频率值 / 功率谱范围 / 颜色图) ]。
// **自持参数与数据**：row_ / col_ / val_ / cmap_ 与原始谱都在本类，ctor 内自连。上层只造出来摆进中央区、
// 把 worker 的谱信号接到 updateSpectrum，零布局代码。
//
// **外壳与 QCP2DBase 同形，范围控制的分层不同**（用户 2026-09-14 指出）：2D 的范围只是坐标轴，面板收到
// 范围自己设轴，Base 只做简单封装；3D 的值域要**改数据**（clamp），故由本类做；裁剪由本类读参数算出下标范围，
// 交面板的几何过滤器只转那一块（执行在面板，决策在本类——与 2D 面板收到范围自己设轴同形）。
//
// **2026-09-14 由 VTK3DController + VTKTab 合并而来**（用户裁定，对齐 QCP2DBase）。从前拆成两类，是为控制器
// "日后移到 worker 线程"留路：控制器产出脱钩快照、经 processed(Image) 信号交给面板，还专门登记了
// vtkImageData 的元类型。那一步从未发生——控制器一直住 GUI 线程，重计算早已归 worker 做完再发谱。
// 为一次没发生的线程迁移付两个类、一条快照信号、一次元类型登记，不划算（"不为没遇到的情况做抽象"），
// 遂合并：裁剪完直接交面板重画。
//
// 数据路径（**每帧只有必要的变换，没有搬运**，2026-09-14 去掉三次隐性拷贝）：
//   worker 抽谱（QByteArray → vtk 数组，唯一一次搬运）→ 信号递份额 → updateSpectrum **接住份额不拷** →
//   applyAndRefresh：[设了值域] clamp 写进复用缓冲 → 算下标范围 → **vtkImage 本身**连同范围交面板 →
//   面板几何过滤只转范围内格点 + warp（渲染本身的变换）。
// clamp 恒从原始谱重钳（无漂移）；范围滑块塌缩（lower==upper）= 该轴全幅。
// （从前裁剪由 vtkExtractVOI 先拷出一张子图、几何过滤再转一遍；2026-09-14 改由几何过滤器的 SetExtent 在转网格时
//   一并裁掉，VOI 与那次子块拷贝一起删除。代价明码：VOI 能抽稀、能给别的消费者一张裁好的图，几何过滤器都不能——
//   真要降采样或出现第二个消费者时再请回。）
// ============================================================
class VTK3DBase : public QWidget {
    Q_OBJECT
public:
    VTK3DBase(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用（worker 的谱信号经队列连接到这里）。
    // **接住份额，不深拷**（2026-09-14）：worker 每帧 New 一块新数组，发出后只剩径向风计算与落盘在**读**，
    // 没有写者——从前那次 DeepCopy 防的是"上游复用缓冲"，而上游从不复用。契约写在两只 worker 的 emit 处。
    // 形参与信号同型（非 const 指向物）：VTK 的 SetScalars 不收 const。
    void updateSpectrum(vtkSmartPointer<vtkUnsignedLongLongArray> spec);

private:
    // 读当前参数 → clamp + 裁剪 → 交面板重画。范围真源只此一份（参数对象），面板不留副本。
    // rangeEdited(...) → 无参槽（Qt 允许信号实参多于槽）；receiver = this → 析构自动断连。
    void applyAndRefresh();

    VTK3DConfig cfg_;
    vtkSmartPointer<vtkUnsignedLongLongArray> rawScalars_; // 当前原始谱（worker 的份额，只读；ctor 起恒非空）
    vtkNew<vtkUnsignedLongLongArray> clamped_;             // clamp 结果的复用缓冲（每次 refresh 原地重写，不再逐次分配）
    vtkNew<vtkImageData> vtkImage;                         // 全幅数据源（clamp 后塞入；裁剪由面板按下标取）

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
    // 全幅数据源 vtkImage（零填充，clamp 后原始谱塞进它）。
    const auto initArr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    initArr->SetNumberOfComponents(1);
    initArr->SetNumberOfTuples(cfg_.colMax * cfg_.rowMax);
    initArr->Fill(0);
    vtkImage->SetDimensions(cfg_.colMax, cfg_.rowMax, 1); // X=频率(colMax) × Y=距离门(rowMax)
    vtkImage->GetPointData()->SetScalars(initArr);
    rawScalars_ = initArr;
    clamped_->SetNumberOfComponents(1);
    clamped_->SetNumberOfTuples(cfg_.colMax * cfg_.rowMax);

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

inline void VTK3DBase::updateSpectrum(vtkSmartPointer<vtkUnsignedLongLongArray> spec) {
    if (!spec) return; // 空份额：不喂（判空归使用端）
    if (spec->GetNumberOfTuples() != static_cast<vtkIdType>(cfg_.colMax) * cfg_.rowMax)
        return; // 长度对不上本图的维度：不收（从前 DeepCopy 会把错尺寸拷进来，再与图像维度打架）
    rawScalars_ = std::move(spec);
    applyAndRefresh();
}

inline void VTK3DBase::applyAndRefresh() {
    // clamp：原始谱只读，钳后的值写进复用缓冲 clamped_。lower==upper 不钳，直接用原始（曲面不留洞）。
    const qint64 valLo = val_.lower(), valHi = val_.upper();
    vtkUnsignedLongLongArray *display = rawScalars_;
    if (valLo != valHi) {
        const vtkIdType n = rawScalars_->GetNumberOfTuples();
        if (clamped_->GetNumberOfTuples() != n)
            clamped_->SetNumberOfTuples(n); // 尺寸恒定时不重分配
        const unsigned long long *in = rawScalars_->GetPointer(0);
        unsigned long long *out = clamped_->GetPointer(0);
        const unsigned long long lo = static_cast<unsigned long long>(std::max<qint64>(0, valLo));
        const unsigned long long hi = static_cast<unsigned long long>(std::max<qint64>(0, valHi));
        for (vtkIdType i = 0; i < n; ++i) out[i] = std::clamp(in[i], lo, hi); // 紧凑循环，可矢量化
        clamped_->Modified();
        display = clamped_;
    }
    vtkImage->GetPointData()->SetScalars(display);
    vtkImage->Modified();

    // 下标范围：滑块塌缩(lower==upper) = 该轴全幅；否则夹到 [0, 维度−1]。**只算范围、不拷数据**，裁剪由面板的
    // 几何过滤器在转网格时执行。
    const bool colFull = col_.lower() == col_.upper();
    const bool rowFull = row_.lower() == row_.upper();
    const int cLo = colFull ? 0 : std::max(0, col_.lower());
    const int cHi = colFull ? cfg_.colMax - 1 : std::min(cfg_.colMax - 1, col_.upper());
    const int rLo = rowFull ? 0 : std::max(0, row_.lower());
    const int rHi = rowFull ? cfg_.rowMax - 1 : std::min(cfg_.rowMax - 1, row_.upper());

    // **直接交 vtkImage，不拷**（2026-09-14 用户指出）：它是本类独有的数据对象，不是任何算法的输出——面板以
    // SetInputData 接上是 VTK 的标准用法；本类改了它就 Modified()，面板重画时管线凭修改时间戳重算。
    // 同日曾浅拷一层外壳，防的是"两条管线共用 VOI 的输出对象"；VOI 删掉后那层顾虑不复存在。
    panel_->redraw(vtkImage, cLo, cHi, rLo, rHi);
}
