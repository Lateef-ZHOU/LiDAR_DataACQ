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
#include <QShowEvent>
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
// VTK3DPanel — 3D 功率谱面板（VTK：数据源 → [钳值] → 按下标转网格 → warp → mapper → actor → GL）
//
// **两个更新口**（2026-09-14 用户裁定）：
//   · setRange(距离门, 频率)：设几何过滤器 extent → 重建坐标 → 重画。
//   · setData(原始谱, 值域)：数据到了、值域变了都走这里 → 重算钳值（不钳则直接接原始谱）→ 重建坐标 → 重画。
//     两种触发签名本就相同；砍掉"是否全范围才重建坐标"的判断、无条件重建，换来合并成一口。
//     原始谱由上层持有、每次带来（钳值须从原始数据生成，本类不另存）；值域本类记下，setRange 重建坐标时要用它锁 z 刻度。
// 两件工具：applyClamp 从原始谱**生成**钳后数据并替换图像数据源（绝不改原始谱）；rebuildAxes 抬曲面、定标、立坐标盒。
// "两端相等 = 该轴全幅 / 值域不钳"与"夹到数据维度内"归本类：那是怎么执行范围，不是要什么范围。
// z 刻度：设了值域锁在 [valLo, valHi]；两端相等按钳后数据实际两端自适应。applyColorMap(cmap) 只换 LUT + 重画。
// ============================================================
class VTK3DPanel : public QVTKOpenGLNativeWidget {
    Q_OBJECT
public:
    // colCount = 频率点数（图像 X 维），rowCount = 距离门数（图像 Y 维）。
    VTK3DPanel(int colCount, int rowCount, QWidget *parent = nullptr);

    // 距离门 / 频率范围变了：设 extent → 重建坐标 → 重画。各范围两端含端点。
    void setRange(int rowLo, int rowHi, int colLo, int colHi);
    // 数据到了或值域变了：钳值 → 重建坐标 → 重画。原始谱**不拷、只读**；空份额或尺寸对不上本图维度则整次不收（值域也不记）。
    // 指向物非 const：VTK 的 SetScalars 不收 const。
    void setData(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, qint64 valLo, qint64 valHi);
    void applyColorMap(const ColorMap &cmap) const; // 颜色图变了 → 换 LUT + 重画（cmap 每次传入，面板不存）

private:
    // 两端相等：图像直接接原始谱；否则钳进复用缓冲、图像改接缓冲。原始谱只读。
    void applyClamp(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, qint64 valLo, qint64 valHi);
    void rebuildAxes(); // warp → 包围盒 → 缩放 / 中心 / 上色范围 / 坐标盒（z 刻度读 valLo_ / valHi_）
    void applyTheme() const;

    // 曲面各轴归一后拉满到的目标视觉尺寸（编译期常量，非成员状态）。
    static constexpr double kAbsColSize = 1.00;
    static constexpr double kAbsRowSize = 1.00;
    static constexpr double kAbsValSize = 0.75;
    static constexpr double kMinSpan = 1.0; // 各轴刻度区间的最小跨度（防退化，见 rebuildAxes）

    const int colCount_, rowCount_;
    qint64 valLo_ = 0, valHi_ = 0; // 当前值域（两端相等 = 不钳、z 自适应）；只由 setData 写，rebuildAxes 读

    vtkNew<vtkUnsignedLongLongArray> clamped_; // 钳值结果的复用缓冲（出生零谱，兼任上层首次 setData 前的显示数据）
    vtkNew<vtkImageData> image_;               // 全幅图像：scalars 指向原始谱或 clamped_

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
    // **本类自己初始化好**（2026-09-14 用户裁定：面板出生即是可画的完整状态，上层作为调整方另推一次）：
    // 图像维度与复用缓冲出生即定，数据源先接零谱；构造末尾重建一次坐标（全幅、值域不钳）。
    clamped_->SetNumberOfComponents(1);
    clamped_->SetNumberOfTuples(static_cast<vtkIdType>(colCount_) * rowCount_);
    clamped_->Fill(0);
    image_->SetDimensions(colCount_, rowCount_, 1); // X=频率(colCount) × Y=距离门(rowCount)
    image_->GetPointData()->SetScalars(clamped_);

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

    rebuildAxes();
    applyTheme();
}

inline void VTK3DPanel::setRange(const int rowLo, const int rowHi, const int colLo, const int colHi) {
    // 两端相等 = 该轴全幅；否则夹到 [0, 维度−1]。几何过滤器只转这一块格点。
    const bool colFull = colLo == colHi;
    const bool rowFull = rowLo == rowHi;
    const int cLo = colFull ? 0 : std::max(0, colLo);
    const int cHi = colFull ? colCount_ - 1 : std::min(colCount_ - 1, colHi);
    const int rLo = rowFull ? 0 : std::max(0, rowLo);
    const int rHi = rowFull ? rowCount_ - 1 : std::min(rowCount_ - 1, rowHi);
    vtkImageGeom->SetExtent(cLo, cHi, rLo, rHi, 0, 0);
    rebuildAxes();
    renderWindow()->Render();
}

inline void VTK3DPanel::setData(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, const qint64 valLo,
                                const qint64 valHi) {
    if (!spec) return; // 空份额：不收（判空归使用端）
    if (spec->GetNumberOfTuples() != static_cast<vtkIdType>(colCount_) * rowCount_)
        return; // 尺寸对不上本图维度：不收
    valLo_ = valLo;
    valHi_ = valHi;
    applyClamp(spec, valLo, valHi);
    rebuildAxes();
    renderWindow()->Render();
}

inline void VTK3DPanel::applyClamp(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, const qint64 valLo,
                                   const qint64 valHi) {
    if (valLo == valHi) {
        image_->GetPointData()->SetScalars(spec); // 不钳：直接接原始谱（曲面不留洞）
    } else {
        const vtkIdType n = spec->GetNumberOfTuples();
        const unsigned long long *in = spec->GetPointer(0);
        unsigned long long *out = clamped_->GetPointer(0);
        const unsigned long long lo = static_cast<unsigned long long>(std::max<qint64>(0, valLo));
        const unsigned long long hi = static_cast<unsigned long long>(std::max<qint64>(0, valHi));
        for (vtkIdType i = 0; i < n; ++i) out[i] = std::clamp(in[i], lo, hi); // 紧凑循环，可矢量化
        clamped_->Modified();
        image_->GetPointData()->SetScalars(clamped_);
    }
    image_->Modified(); // 几何过滤器凭修改时间戳重算
}

inline void VTK3DPanel::rebuildAxes() {
    vtkSurfWarp->Update();
    const double *bounds = vtkSurfWarp->GetOutput()->GetBounds(); // x / y = 裁剪下标两端；z = 钳后数据实际两端
    // **z 刻度**：设了值域就锁在 [lo, hi]——缩放、中心、上色范围、z 轴读数都不随数据走，帧间强弱直接看曲面高度和颜色；
    // 两端相等（不钳）仍按实际数据自适应。warp 的位移就是标量本身，故值域即 z 坐标。
    // **跨度下限**（2026-09-14 用户裁定）：两端相等或过近时把上端抬到下端 + kMinSpan，从根上杜绝退化区间——缩放不除零，
    // 坐标盒、上色范围、轴读数也不会是零长度。会退化的情形：首帧前全零谱、钳值两端都 ≤ 0（夹成 0,0）、裁剪只剩一列格点。
    // 谱是计数、格点是下标，可区分的两个值至少差 1，故余量取 1；超过 2^53 的计数转 double 后可能并成同值，也归此处兜住。
    const auto spanned = [](const double lo, const double hi) {
        return std::pair{lo, hi - lo < kMinSpan ? lo + kMinSpan : hi};
    };
    const bool valFixed = valLo_ != valHi_;
    const auto [xLo, xHi] = spanned(bounds[0], bounds[1]);
    const auto [yLo, yHi] = spanned(bounds[2], bounds[3]);
    const auto [zLo, zHi] = valFixed ? spanned(static_cast<double>(std::max<qint64>(0, valLo_)),
                                               static_cast<double>(std::max<qint64>(0, valHi_)))
                                     : spanned(bounds[4], bounds[5]);
    const double colFactor = kAbsColSize / (xHi - xLo);
    const double rowFactor = kAbsRowSize / (yHi - yLo);
    const double valFactor = kAbsValSize / (zHi - zLo);
    const double posX = -(xLo + xHi) / 2.0 * colFactor;
    const double posY = -(yLo + yHi) / 2.0 * rowFactor;
    const double posZ = -(zLo + zHi) / 2.0 * valFactor;
    vtkSurfMapper->SetScalarRange(zLo, zHi);
    vtkSurfActor->SetScale(colFactor, rowFactor, valFactor);
    vtkSurfActor->SetPosition(posX, posY, posZ);
    // 坐标盒按刻度范围算（不取 actor 包围盒：锁刻度时数据可能只占盒子的一部分）
    vtkCubeAxes->SetBounds(xLo * colFactor + posX, xHi * colFactor + posX, yLo * rowFactor + posY,
                           yHi * rowFactor + posY, zLo * valFactor + posZ, zHi * valFactor + posZ);
    vtkCubeAxes->SetXAxisRange(xLo, xHi);
    vtkCubeAxes->SetYAxisRange(yLo, yHi);
    vtkCubeAxes->SetZAxisRange(zLo, zHi);
    vtkRender->ResetCameraClippingRange();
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
// VTK3DBase — 3D 功率谱：面板 + 底部控件条（自包含绘图模块，形同 Wind2DChart / WindBarbChart）
//
// IS-A QWidget：竖直排列 [ VTK3DPanel 撑满 + 底部控件条(距离门 / 频率值 / 功率谱范围 / 颜色图) ]。
// **简单封装**：自持参数与最近一帧原始谱份额、摆控件；距离门 / 频率范围变了推 setRange，数据到了或值域变了推 setData。
// 范围怎么执行（钳值、按下标转网格、z 刻度）全在面板。上层只造出来摆进中央区、把 worker 的谱信号接到 updateSpectrum。
//
// 演进（均 2026-09-14）：由 VTK3DController + VTKTab 合并而来——原控制器为"日后移到 worker 线程"留路，
// 快照经 processed(Image) 信号交面板、还登记了 vtkImageData 元类型，那一步从未发生，遂合并；同日去掉三次隐性
// 拷贝（接住份额、钳值复用缓冲、快照不拷），裁剪由 vtkExtractVOI 改为几何过滤器 SetExtent（VOI 能抽稀、能给
// 第二个消费者一张裁好的图，几何过滤器都不能——真要时再请回）；最后把钳值与裁剪一并下放面板，与 2D 分层统一；再拆成
// setRange / setData 两口（数据与值域共用一口），原始谱份额改由本类持有、每次带给面板。
// ============================================================
class VTK3DBase : public QWidget {
    Q_OBJECT
public:
    VTK3DBase(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m, QWidget *parent = nullptr);

public slots:
    // 同步方法：必须在 GUI 线程调用（worker 的谱信号经队列连接到这里）。
    // 数据到达 = 记下原始谱份额 + 按当前值域交面板。份额原样递交，判空与尺寸归面板。
    void updateSpectrum(vtkSmartPointer<vtkUnsignedLongLongArray> spec) {
        spec_ = std::move(spec);
        pushData();
    }

protected:
    // **不可见就不重画**（2026-09-20）：设备页没显示时照样每帧钳值 + Render 纯属白算，设备一多就是几倍的浪费。
    // 隐藏期间只记一个脏标志（最近一帧原始谱本来就存在 spec_ 里），切回来按当前参数补推一次。
    // **Quick 那三张图不需要这套**（Qt 自己会在重新可见时补画，实测见 QuickChartItem.h 的头注）；
    // 本图要，因为 Render() 是我们自己调的。前提"showEvent 里 isVisible() 已是 true"同日实测成立。
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (!stale_) return;
        stale_ = false;
        pushData();
        pushRange();
    }

private:
    // 读当前参数 → 下发面板。范围真源只此一份（参数对象），面板不回报。
    // rangeEdited(...) → 无参槽（Qt 允许信号实参多于槽）；receiver = this → 析构自动断连。
    void pushRange()
    {
        if (!isVisible()) { stale_ = true; return; }
        panel_->setRange(row_.lower(), row_.upper(), col_.lower(), col_.upper());
    }
    void pushData()
    {
        if (!isVisible()) { stale_ = true; return; }
        panel_->setData(spec_, val_.lower(), val_.upper());
    }

    IntRangeForSlider row_, col_;  // 自持区间参数（声明在面板指针之前，ctor 体内先用）
    Int64RangeForLineEdit val_;
    ColorMapListForComboBox cmap_; // 纯渲染控件，连到面板
    vtkSmartPointer<vtkUnsignedLongLongArray> spec_; // 最近一帧原始谱（worker 的份额，只读；首帧前是本类生成的零谱）
    VTK3DPanel *panel_;            // 布局接管所有权（同 Wind2DChart 的两块面板）
    bool stale_ = false;           // 隐藏期间来过新谱 / 新范围，切回可见时补推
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
      spec_(vtkSmartPointer<vtkUnsignedLongLongArray>::New()),
      panel_(new VTK3DPanel(cfg.colMax, cfg.rowMax)) {
    connect(&col_, &IntRangeForSlider::rangeEdited, this, &VTK3DBase::pushRange);
    connect(&row_, &IntRangeForSlider::rangeEdited, this, &VTK3DBase::pushRange);
    connect(&val_, &Int64RangeForLineEdit::rangeEdited, this, &VTK3DBase::pushData);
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

    // **初始化两边各做一次**（2026-09-14 用户裁定）：面板构造体已自己立好零谱；本类作为调整方，生成一帧零谱按初始参数
    // 推一次数据与范围。于是首帧前改值域也照常生效——spec_ 从不为空。
    spec_->SetNumberOfComponents(1);
    spec_->SetNumberOfTuples(static_cast<vtkIdType>(cfg.colMax) * cfg.rowMax);
    spec_->Fill(0);
    pushData();
    pushRange();
    panel_->applyColorMap(cmap_.value()); // 初始颜色图
}
