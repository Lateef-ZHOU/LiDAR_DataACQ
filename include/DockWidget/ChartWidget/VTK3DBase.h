#pragma once
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCubeAxesActor.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkImageData.h>
#include <vtkImageDataGeometryFilter.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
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
#include "Algorithm/Matrix.h" // LinAlg::Vec3（NoRollInteractorStyle 只需向量代数，不碰朝向，故不依赖 SO3）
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
// NoRollInteractorStyle — 3D 面板的交互样式：旋转 / 平移后把相机翻滚归零（只服务 VTK3DPanel，故同居本文件）
// ============================================================
// VTK 引用计数对象：只经 New() 造、Delete() 放（用 vtkNew 持有）。vtkStandardNewMacro 展开成类外非 inline 定义，
// 本工程纯头文件、多 TU 包含会重定义，故 New() 手写成 inline，函数体仍用 VTK 同一个宏。
class NoRollInteractorStyle : public vtkInteractorStyleTrackballCamera {
public:
    vtkTypeMacro(NoRollInteractorStyle, vtkInteractorStyleTrackballCamera);
    static NoRollInteractorStyle *New() { VTK_STANDARD_NEW_BODY(NoRollInteractorStyle); }

    void Rotate() override {
        vtkInteractorStyleTrackballCamera::Rotate();
        FixRoll();
    }

    void Pan() override {
        vtkInteractorStyleTrackballCamera::Pan();
        FixRoll();
    }

protected:
    NoRollInteractorStyle() = default;
    ~NoRollInteractorStyle() override = default;

private:
    inline static const LinAlg::Vec3 kWorldUp{0.0, 0.0, 1.0}; // 世界上向（固定 +Z）

    // 去 roll = 两次叉积：up' = (forward×up)×forward。**不归一**（相机 SetViewUp 自会归一），仅在结果
    // 过小（forward∥up 或视线≈0）时返 Empty。判退化用模方、免 sqrt——本函数每帧高频调用，越简越好。
    [[nodiscard]] static LinAlg::Vec3 noRollUp(const LinAlg::Vec3 &forward, const LinAlg::Vec3 &up) {
        const LinAlg::Vec3 up2 = LinAlg::Vec3::cross(LinAlg::Vec3::cross(forward, up), forward);
        return up2.norm2() < 1e-12 ? LinAlg::Vec3::Empty() : up2;
    }

    // 旋转/平移后把相机翻滚归零：视线 + 世界上向 → 无滚转上向，写回 ViewUp。
    void FixRoll() {
        if (!this->CurrentRenderer) { return; }
        vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
        if (!camera) { return; }
        double pos[3], focal[3];
        camera->GetPosition(pos);
        camera->GetFocalPoint(focal);

        const LinAlg::Vec3 viewDir{focal[0] - pos[0], focal[1] - pos[1], focal[2] - pos[2]};
        const LinAlg::Vec3 up = noRollUp(viewDir, kWorldUp);
        if (up) // 视线∥上向→Empty()，退化不修
            camera->SetViewUp(up.x(), up.y(), up.z());
    }
};

// ============================================================
// VTK3DPanel — 3D 功率谱面板（VTK：数据源 → 钳值 → 按下标转网格 → warp → mapper → actor → GL）
//
// **范围的执行全在本类**（2026-09-14 用户裁定，与 QCP2DPanel 同形）：setData(谱) 只换数据源、不重绘；
// render(距离门范围, 频率范围, 值域) 施加范围并重绘。值域钳进复用缓冲，距离门 / 频率范围交几何过滤器按下标只转
// 那一块格点。范围不存——每次 render 由上层读参数传入，真源只在上层参数对象。
// "范围两端相等 = 该轴全幅 / 值域不钳"与"夹到数据维度内"也归本类：那是怎么执行范围，不是要什么范围。
// applyColorMap(cmap) 只换 LUT + 重画（不存）。
//
// **每帧没有搬运，只有必要的变换**：setData 接住 worker 的份额（不拷；worker 发出后只读，契约写在 emit 处）→
// [设了值域] 钳进复用缓冲 → 几何过滤器只转范围内格点（下标不平移，坐标轴读数即原始下标）→ warp 抬成曲面。
// ============================================================
class VTK3DPanel : public QVTKOpenGLNativeWidget {
    Q_OBJECT
public:
    // colCount = 频率点数（图像 X 维），rowCount = 距离门数（图像 Y 维）。
    VTK3DPanel(int colCount, int rowCount, QWidget *parent = nullptr);

    // 只换数据源，不重绘（重绘留给 render）。**接住份额不拷**；空份额或尺寸对不上本图维度则不收。
    // 形参与 worker 信号同型（非 const 指向物）：VTK 的 SetScalars 不收 const。
    void setData(vtkSmartPointer<vtkUnsignedLongLongArray> spec);
    // 施加范围 + 重绘（范围由上层传入，本类不存）。各范围两端含端点。
    void render(int rowLo, int rowHi, int colLo, int colHi, qint64 valLo, qint64 valHi);
    void applyColorMap(const ColorMap &cmap) const; // 颜色图变了 → 换 LUT + 重画（cmap 每次传入，面板不存）

private:
    void applyTheme() const;

    // 曲面各轴归一后拉满到的目标视觉尺寸（编译期常量，非成员状态）。
    static constexpr double kAbsColSize = 1.00;
    static constexpr double kAbsRowSize = 1.00;
    static constexpr double kAbsValSize = 0.75;

    const int colCount_, rowCount_;

    vtkSmartPointer<vtkUnsignedLongLongArray> raw_; // 当前数据源（worker 的份额，只读；ctor 起恒非空）
    vtkNew<vtkUnsignedLongLongArray> clamped_;      // 钳值结果的复用缓冲（每次 render 原地重写，不逐次分配）
    vtkNew<vtkImageData> image_;                    // 全幅图像：scalars 指向 raw_ 或 clamped_

    vtkNew<vtkImageDataGeometryFilter> vtkImageGeom; // image_ 的范围内格点 → 网格 polydata（兼任裁剪）
    vtkNew<vtkWarpScalar> vtkSurfWarp;               // 按标量位移成 3D 曲面
    vtkNew<vtkPolyDataMapper> vtkSurfMapper;
    vtkNew<vtkActor> vtkSurfActor;
    vtkNew<vtkCubeAxesActor> vtkCubeAxes;
    vtkNew<vtkRenderer> vtkRender;
};

// ============================================================
// VTK3DPanel — inline 实现（header-only）
// ============================================================

inline VTK3DPanel::VTK3DPanel(const int colCount, const int rowCount, QWidget *parent)
    : QVTKOpenGLNativeWidget(parent), colCount_(colCount), rowCount_(rowCount) {
    // 数据源零谱起步；图像维度与复用缓冲出生即定。
    const vtkIdType n = static_cast<vtkIdType>(colCount_) * rowCount_;
    raw_ = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    raw_->SetNumberOfComponents(1);
    raw_->SetNumberOfTuples(n);
    raw_->Fill(0);
    clamped_->SetNumberOfComponents(1);
    clamped_->SetNumberOfTuples(n);
    image_->SetDimensions(colCount_, rowCount_, 1); // X=频率(colCount) × Y=距离门(rowCount)
    image_->GetPointData()->SetScalars(raw_);

    // 管线一次接好：image_ 原地改 + Modified()，几何过滤器凭修改时间戳重算，不必逐帧 SetInputData。
    vtkImageGeom->SetInputData(image_);
    vtkSurfWarp->SetInputConnection(vtkImageGeom->GetOutputPort());
    vtkSurfMapper->SetInputConnection(vtkSurfWarp->GetOutputPort());
    vtkSurfActor->SetMapper(vtkSurfMapper);
    vtkCubeAxes->SetBounds(vtkSurfActor->GetBounds());
    vtkCubeAxes->SetCamera(vtkRender->GetActiveCamera());
    vtkRender->AddActor(vtkSurfActor);
    vtkRender->AddActor(vtkCubeAxes);
    renderWindow()->AddRenderer(vtkRender);
    const vtkNew<NoRollInteractorStyle> style; // 交互器 SetInteractorStyle 自加一份引用，本地这份出作用域即放
    renderWindow()->GetInteractor()->SetInteractorStyle(style);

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

inline void VTK3DPanel::setData(vtkSmartPointer<vtkUnsignedLongLongArray> spec) {
    if (!spec) return; // 空份额：不收（判空归使用端）
    if (spec->GetNumberOfTuples() != static_cast<vtkIdType>(colCount_) * rowCount_)
        return; // 尺寸对不上本图维度：不收
    raw_ = std::move(spec);
}

inline void VTK3DPanel::render(const int rowLo, const int rowHi, const int colLo, const int colHi,
                               const qint64 valLo, const qint64 valHi) {
    // ── 值域：两端相等不钳，直接用原始（曲面不留洞）；否则钳进复用缓冲，原始谱只读 ──
    const bool valFixed = valLo != valHi;
    const unsigned long long lo = static_cast<unsigned long long>(std::max<qint64>(0, valLo));
    const unsigned long long hi = static_cast<unsigned long long>(std::max<qint64>(0, valHi));
    vtkUnsignedLongLongArray *display = raw_;
    if (valFixed) {
        const vtkIdType n = raw_->GetNumberOfTuples();
        const unsigned long long *in = raw_->GetPointer(0);
        unsigned long long *out = clamped_->GetPointer(0);
        for (vtkIdType i = 0; i < n; ++i) out[i] = std::clamp(in[i], lo, hi); // 紧凑循环，可矢量化
        clamped_->Modified();
        display = clamped_;
    }
    image_->GetPointData()->SetScalars(display);
    image_->Modified();

    // ── 距离门 / 频率范围：两端相等 = 该轴全幅；否则夹到 [0, 维度−1]。几何过滤器只转这一块格点 ──
    const bool colFull = colLo == colHi;
    const bool rowFull = rowLo == rowHi;
    const int cLo = colFull ? 0 : std::max(0, colLo);
    const int cHi = colFull ? colCount_ - 1 : std::min(colCount_ - 1, colHi);
    const int rLo = rowFull ? 0 : std::max(0, rowLo);
    const int rHi = rowFull ? rowCount_ - 1 : std::min(rowCount_ - 1, rowHi);
    vtkImageGeom->SetExtent(cLo, cHi, rLo, rHi, 0, 0);

    // ── 抬曲面 + 归一定标 + 重画 ──
    vtkSurfWarp->Update();
    const double *bounds = vtkSurfWarp->GetOutput()->GetBounds(); // x / y = 裁剪下标两端；z = 钳后数据实际两端
    // **z 刻度**（2026-09-14 用户裁定）：设了值域就锁在 [lo, hi]——缩放、中心、上色范围、z 轴读数都不随数据走，
    // 帧间强弱直接看曲面高度和颜色；两端相等（不钳）仍按实际数据自适应。warp 的位移就是标量本身，故值域即 z 坐标。
    const double zLo = valFixed ? static_cast<double>(lo) : bounds[4];
    const double zHi = valFixed ? static_cast<double>(hi) : bounds[5];
    const double colFactor = bounds[1] == bounds[0] ? kAbsColSize : kAbsColSize / (bounds[1] - bounds[0]);
    const double rowFactor = bounds[3] == bounds[2] ? kAbsRowSize : kAbsRowSize / (bounds[3] - bounds[2]);
    const double valFactor = zHi == zLo ? kAbsValSize : kAbsValSize / (zHi - zLo);
    const double posX = -(bounds[0] + bounds[1]) / 2.0 * colFactor;
    const double posY = -(bounds[2] + bounds[3]) / 2.0 * rowFactor;
    const double posZ = -(zLo + zHi) / 2.0 * valFactor;
    vtkSurfMapper->SetScalarRange(zLo, zHi);
    vtkSurfActor->SetScale(colFactor, rowFactor, valFactor);
    vtkSurfActor->SetPosition(posX, posY, posZ);
    // 坐标盒按刻度范围算（不取 actor 包围盒：锁刻度时数据可能只占盒子的一部分）
    vtkCubeAxes->SetBounds(bounds[0] * colFactor + posX, bounds[1] * colFactor + posX,
                           bounds[2] * rowFactor + posY, bounds[3] * rowFactor + posY,
                           zLo * valFactor + posZ, zHi * valFactor + posZ);
    vtkCubeAxes->SetXAxisRange(bounds[0], bounds[1]);
    vtkCubeAxes->SetYAxisRange(bounds[2], bounds[3]);
    vtkCubeAxes->SetZAxisRange(zLo, zHi);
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
// VTK3DBase — 3D 功率谱：面板 + 底部控件条（自包含绘图模块，形同 QCP2DBase / WindBarbChart）
//
// IS-A QWidget：竖直排列 [ VTK3DPanel 撑满 + 底部控件条(距离门 / 频率值 / 功率谱范围 / 颜色图) ]。
// **简单封装**：自持参数、摆控件、把数据源和范围推给面板；范围怎么执行（钳值、按下标转网格）全在面板。
// 上层只造出来摆进中央区、把 worker 的谱信号接到 updateSpectrum，零布局代码。
//
// 演进（均 2026-09-14）：由 VTK3DController + VTKTab 合并而来——原控制器为"日后移到 worker 线程"留路，
// 快照经 processed(Image) 信号交面板、还登记了 vtkImageData 元类型，那一步从未发生，遂合并；同日去掉三次隐性
// 拷贝（接住份额、钳值复用缓冲、快照不拷），裁剪由 vtkExtractVOI 改为几何过滤器 SetExtent（VOI 能抽稀、能给
// 第二个消费者一张裁好的图，几何过滤器都不能——真要时再请回）；最后把钳值与裁剪一并下放面板，与 2D 分层统一。
// ============================================================
class VTK3DBase : public QWidget {
    Q_OBJECT
public:
    VTK3DBase(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用（worker 的谱信号经队列连接到这里）。
    // 数据到达 = 换数据源 + 立即按当前参数重渲染（同 QCP2DBase::updateWS）。份额原样递交，判空与尺寸归面板。
    void updateSpectrum(vtkSmartPointer<vtkUnsignedLongLongArray> spec) {
        panel_->setData(std::move(spec));
        pushToPanel();
    }

private:
    // 读当前参数 → 下发面板重绘。范围真源只此一份（参数对象），面板不留副本、不回报。
    // rangeEdited(...) → 无参槽（Qt 允许信号实参多于槽）；receiver = this → 析构自动断连。
    void pushToPanel() const {
        panel_->render(row_.lower(), row_.upper(), col_.lower(), col_.upper(), val_.lower(), val_.upper());
    }

    IntRangeForSlider row_, col_;  // 自持区间参数（声明在面板指针之前，ctor 体内先用）
    Int64RangeForLineEdit val_;
    ColorMapListForComboBox cmap_; // 纯渲染控件，连到面板
    VTK3DPanel *panel_;            // 布局接管所有权（同 QCP2DBase 的两块面板）
};

// ============================================================
// VTK3DBase — inline 实现（header-only）
// ============================================================

inline VTK3DBase::VTK3DBase(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m, QWidget *parent)
    : QWidget(parent),
      row_("距离门范围", cfg.rowMin, cfg.rowMax, cfg.rowMin, cfg.rowMax, m),
      col_("频率值范围", cfg.colMin, cfg.colMax, cfg.colMin, cfg.colMax, m),
      val_("功率谱范围", cfg.valMin, cfg.valMax, m),
      cmap_("颜色图"),
      panel_(new VTK3DPanel(cfg.colMax, cfg.rowMax)) {
    connect(&col_, &IntRangeForSlider::rangeEdited, this, &VTK3DBase::pushToPanel);
    connect(&row_, &IntRangeForSlider::rangeEdited, this, &VTK3DBase::pushToPanel);
    connect(&val_, &Int64RangeForLineEdit::rangeEdited, this, &VTK3DBase::pushToPanel);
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

    pushToPanel();                        // 首帧零谱几何（按初始参数立好范围）
    panel_->applyColorMap(cmap_.value()); // 初始颜色图
}
