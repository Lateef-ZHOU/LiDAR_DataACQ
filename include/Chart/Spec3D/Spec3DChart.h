#pragma once
#include <algorithm>
#include <functional>
#include <utility>
#include <QColor>
#include <QObject>
#include <QQuickItem>
#include <QString>
#include <QVariant>
#include <QtGlobal>
#include <QQuickVTKItem.h>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCubeAxesActor.h>
#include <vtkImageData.h>
#include <vtkImageDataGeometryFilter.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkNew.h>
#include <vtkObject.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkTextProperty.h>
#include <vtkUnsignedLongLongArray.h>
#include <vtkWarpScalar.h>

#include "Algorithm/Geometry/Matrix.h" // LinAlg::Vec3（NoRollInteractorStyle 只需向量代数，不碰朝向，故不依赖 SO3）
#include "Chart/Spec3D/ColorMap.h"

// ============================================================
// Spec3DConfig — 3D 功率谱图的量程配置（本图表自己的词汇）。
// 数值由型号层供给（官邸读宪法填本结构，经 ctor 注入）——本图表层对型号零认知。
// ============================================================
struct Spec3DConfig {
    int rowMin, rowMax;    // 距离门轴范围滑块量程；rowMax = 数据距离门数（图像 Y 维）
    int colMin, colMax;    // 频率值轴范围滑块量程；colMax = 数据频率点数（图像 X 维）
    qint64 valMin, valMax; // 功率谱范围量程
};

// ============================================================
// NoRollInteractorStyle — 3D 面板的交互样式：旋转 / 平移后把相机翻滚归零（只服务本面板，故同居本文件）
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
// Spec3DPipeline — **全部 VTK 对象装在一个 vtkObject 里**（QQuickVTKItem 的硬约束）
//
// 它们归 QML 渲染线程所有，随 QSGNode 一起生一起死，**只能在 Spec3DItem 的 initializeVTK /
// destroyingVTK / dispatch_async 的函数体里碰**。
// 管线：数据源 → [钳值] → 按下标转网格 → warp → mapper → actor（+ 坐标盒）。
// ============================================================
class Spec3DPipeline : public vtkObject
{
public:
    static Spec3DPipeline *New() { VTK_STANDARD_NEW_BODY(Spec3DPipeline); }
    vtkTypeMacro(Spec3DPipeline, vtkObject);

    vtkNew<vtkUnsignedLongLongArray> clamped; // 钳值结果的复用缓冲（出生零谱）
    vtkNew<vtkImageData> image;               // 全幅图像：scalars 指向原始谱或 clamped
    vtkNew<vtkImageDataGeometryFilter> geom;  // image 的范围内格点 → 网格 polydata（兼任裁剪）
    vtkNew<vtkWarpScalar> warp;               // 按标量位移成 3D 曲面
    vtkNew<vtkPolyDataMapper> mapper;
    vtkNew<vtkActor> actor;
    vtkNew<vtkCubeAxesActor> axes;
    vtkNew<vtkRenderer> renderer;

protected:
    Spec3DPipeline() = default;
    ~Spec3DPipeline() override = default;
};

// ============================================================
// Spec3DItem — 3D 功率谱面板，**一个 QQuickItem**（QQuickVTKItem）
//
// **两个更新口**（用户定）：
//   · setRange(距离门, 频率)：设几何过滤器 extent → 重建坐标 → 重画。
//   · setData(原始谱, 值域)：数据到了、值域变了都走这里 → 重算钳值 → 重建坐标 → 重画。
// 每一口都**不直接改 VTK**：记下状态 + 排一条 dispatch_async，由渲染线程在下一次渲染前执行。
//
// **状态留在本类（GUI 侧），initializeVTK 时回放**：场景图随时可能销毁 QSGNode 并重新初始化，
// 那时 VTK 对象全是新的，得把最近一帧谱、范围、值域、颜色图重新喂一遍。
// **相机也要接**：destroyingVTK 是唯一能读 VTK 状态的地方，在那儿把相机抄回本类，
// initializeVTK 再写回去——不然重建一次视角就归位了。
//
// **背景要连 alpha 一起设**：QQuickVTKItem 默认把自己那块清成**全透明**（alpha = 0），
// 于是 SetBackground 光设颜色看着像"空转"——其实是被 alpha 0 抹掉了。本 item 铺满整块画布，
// 那一清就是整张 FBO，宿主的 clearColor 也留不下。配上 SetBackgroundAlpha(1) 才真填色。
// 故 syncPalette 同时取前景与背景两个颜色。
// ============================================================
class Spec3DItem final : public QQuickVTKItem
{
    Q_OBJECT
public:
    // colCount = 频率点数（图像 X 维），rowCount = 距离门数（图像 Y 维）。
    Spec3DItem(const int colCount, const int rowCount, QQuickItem *parent = nullptr)
        : QQuickVTKItem(parent), colCount_(colCount), rowCount_(rowCount),
          spec_(vtkSmartPointer<vtkUnsignedLongLongArray>::New())
    {
        setAcceptedMouseButtons(Qt::AllButtons); // 轨迹球要收鼠标
        spec_->SetNumberOfComponents(1);
        spec_->SetNumberOfTuples(static_cast<vtkIdType>(colCount_) * rowCount_);
        spec_->Fill(0); // 首帧前是一张零谱，于是出生即可画
        connect(this, &QQuickItem::paletteChanged, this, &Spec3DItem::syncPalette); // 主题变了跟着变
    }

    // 距离门 / 频率范围变了：设 extent → 重建坐标 → 重画。各范围两端含端点。
    void setRange(const int rowLo, const int rowHi, const int colLo, const int colHi)
    {
        // 两端相等 = 该轴全幅；否则夹到 [0, 维度−1]。这一步是**纯算**，留在 GUI 侧算好再送。
        const bool colFull = colLo == colHi;
        const bool rowFull = rowLo == rowHi;
        cLo_ = colFull ? 0 : std::max(0, colLo);
        cHi_ = colFull ? colCount_ - 1 : std::min(colCount_ - 1, colHi);
        rLo_ = rowFull ? 0 : std::max(0, rowLo);
        rHi_ = rowFull ? rowCount_ - 1 : std::min(rowCount_ - 1, rowHi);
        dispatch_async([lo = cLo_, hi = cHi_, rlo = rLo_, rhi = rHi_, valLo = valLo_, valHi = valHi_](
                           vtkRenderWindow *, vtkUserData ud)
                       {
                           auto *p = Spec3DPipeline::SafeDownCast(ud);
                           if (!p)
                               return;
                           p->geom->SetExtent(lo, hi, rlo, rhi, 0, 0);
                           rebuildAxes(p, valLo, valHi);
                       });
        scheduleRender();
    }

    // 数据到了或值域变了：钳值 → 重建坐标 → 重画。原始谱**不拷、只读**；
    // 空份额或尺寸对不上本图维度则整次不收（值域也不记）。
    void setData(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec, const qint64 valLo, const qint64 valHi)
    {
        if (!spec) // 空份额：不收（判空归使用端）
            return;
        if (spec->GetNumberOfTuples() != static_cast<vtkIdType>(colCount_) * rowCount_)
            return; // 尺寸对不上本图维度：不收
        spec_ = spec;
        valLo_ = valLo;
        valHi_ = valHi;
        dispatch_async([spec, valLo, valHi](vtkRenderWindow *, vtkUserData ud)
                       {
                           auto *p = Spec3DPipeline::SafeDownCast(ud);
                           if (!p)
                               return;
                           applyClamp(p, spec, valLo, valHi);
                           rebuildAxes(p, valLo, valHi);
                       });
        scheduleRender();
    }

    // 颜色图变了 → 换 LUT + 重画（cmap 记一份，重建时要回放）
    void applyColorMap(const ColorMap &cmap)
    {
        cmap_ = cmap;
        dispatch_async([cmap](vtkRenderWindow *, vtkUserData ud)
                       {
                           if (auto *p = Spec3DPipeline::SafeDownCast(ud))
                               p->mapper->SetLookupTable(
                                   ColorMaps::lut(cmap));
                       });
        scheduleRender();
    }

protected:
    // [渲染线程，GUI 已阻塞] 造管线 + 回放全部状态。场景图销毁重建时会再来一次。
    vtkUserData initializeVTK(vtkRenderWindow *renderWindow) override
    {
        vtkNew<Spec3DPipeline> p;

        p->clamped->SetNumberOfComponents(1);
        p->clamped->SetNumberOfTuples(static_cast<vtkIdType>(colCount_) * rowCount_);
        p->clamped->Fill(0);
        p->image->SetDimensions(colCount_, rowCount_, 1); // X=频率(colCount) × Y=距离门(rowCount)
        p->image->GetPointData()->SetScalars(p->clamped);

        // 管线一次接好：image 原地改 + Modified()，几何过滤器凭修改时间戳重算，不必逐帧 SetInputData。
        p->geom->SetInputData(p->image);
        p->warp->SetInputConnection(p->geom->GetOutputPort());
        p->mapper->SetInputConnection(p->warp->GetOutputPort());
        p->actor->SetMapper(p->mapper);
        p->actor->GetProperty()->LightingOff();
        p->axes->SetCamera(p->renderer->GetActiveCamera());
        p->axes->SetFlyModeToOuterEdges();
        p->axes->SetUseTextActor3D(false);
        p->axes->SetScreenSize(14);
        p->axes->SetXTitle("Frequency");
        p->axes->SetYTitle("Distance");
        p->axes->SetZTitle("Intensity");
        p->axes->DrawXGridlinesOn();
        p->axes->DrawYGridlinesOn();
        p->axes->DrawZGridlinesOn();
        p->axes->SetXAxisMinorTickVisibility(false);
        p->axes->SetYAxisMinorTickVisibility(false);
        p->axes->SetZAxisMinorTickVisibility(false);
        p->axes->SetGridLineLocation(vtkCubeAxesActor::VTK_GRID_LINES_FURTHEST);
        p->axes->GetXAxesGridlinesProperty()->SetLineWidth(2);
        p->axes->GetYAxesGridlinesProperty()->SetLineWidth(2);
        p->axes->GetZAxesGridlinesProperty()->SetLineWidth(2);

        // **抗锯齿用 FXAA，不要碰 SetMultiSamples**：QQuickVTKItem 把 VTK 画进自己那块 FBO，没有窗口
        // surface 的采样数可继承，不处理的话边缘是毛的。而在它上面调
        // `renderWindow->SetMultiSamples(8)`，整块**什么都不画**——整帧 alpha 全 0，不崩、不报错、
        // 无任何警告（实测；改回 0 立刻正常）。它那块 FBO 走的不是带多重采样的路。
        // FXAA 是渲染器自己的后处理，不挑 FBO，代价是一个全屏 pass。
        p->renderer->UseFXAAOn();

        p->renderer->AddActor(p->actor);
        p->renderer->AddActor(p->axes);
        renderWindow->AddRenderer(p->renderer);
        if (auto *interactor = renderWindow->GetInteractor())
        {
            const vtkNew<NoRollInteractorStyle> style; // SetInteractorStyle 自加一份引用，本地这份出作用域即放
            interactor->SetInteractorStyle(style);
        }

        // ── 回放：谱 / 裁剪范围 / 值域 / 颜色图 / 主题 ──
        applyClamp(p, spec_, valLo_, valHi_);
        p->geom->SetExtent(cLo_ < 0 ? 0 : cLo_, cHi_ < 0 ? colCount_ - 1 : cHi_, rLo_ < 0 ? 0 : rLo_,
                           rHi_ < 0 ? rowCount_ - 1 : rHi_, 0, 0);
        rebuildAxes(p, valLo_, valHi_);
        p->mapper->SetLookupTable(ColorMaps::lut(cmap_));
        paintTheme(p, fg_, bg_);

        // ── 回放相机：destroyingVTK 里抄回来的那一份（没有就 ResetCamera 给个初值）──
        if (haveCamera_)
        {
            vtkCamera *camera = p->renderer->GetActiveCamera();
            camera->SetPosition(camPos_);
            camera->SetFocalPoint(camFocal_);
            camera->SetViewUp(camUp_);
            camera->SetParallelScale(camScale_);
            p->renderer->ResetCameraClippingRange();
        }
        else
            p->renderer->ResetCamera();
        return p;
    }

    // [渲染线程，GUI 已阻塞] **唯一能读 VTK 状态的地方**：把相机抄回 GUI 侧，供下次 initializeVTK 回放。
    void destroyingVTK(vtkRenderWindow *, vtkUserData ud) override
    {
        auto *p = Spec3DPipeline::SafeDownCast(ud);
        if (!p)
            return;
        vtkCamera *camera = p->renderer->GetActiveCamera();
        camera->GetPosition(camPos_);
        camera->GetFocalPoint(camFocal_);
        camera->GetViewUp(camUp_);
        camScale_ = camera->GetParallelScale();
        haveCamera_ = true;
    }

private:
    // 曲面各轴归一后拉满到的目标视觉尺寸（编译期常量，非成员状态）。
    static constexpr double kAbsColSize = 1.00;
    static constexpr double kAbsRowSize = 1.00;
    static constexpr double kAbsValSize = 0.75;
    static constexpr double kMinSpan = 1.0; // 各轴刻度区间的最小跨度（防退化，见 rebuildAxes）

    // [渲染线程] 两端相等：图像直接接原始谱；否则钳进复用缓冲、图像改接缓冲。原始谱只读。
    static void applyClamp(Spec3DPipeline *p, const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
                           const qint64 valLo, const qint64 valHi)
    {
        if (!spec)
            return;
        if (valLo == valHi)
            p->image->GetPointData()->SetScalars(spec); // 不钳：直接接原始谱（曲面不留洞）
        else
        {
            const vtkIdType n = spec->GetNumberOfTuples();
            const unsigned long long *in = spec->GetPointer(0);
            unsigned long long *out = p->clamped->GetPointer(0);
            const auto lo = static_cast<unsigned long long>(std::max<qint64>(0, valLo));
            const auto hi = static_cast<unsigned long long>(std::max<qint64>(0, valHi));
            for (vtkIdType i = 0; i < n; ++i)
                out[i] = std::clamp(in[i], lo, hi); // 紧凑循环，可矢量化
            p->clamped->Modified();
            p->image->GetPointData()->SetScalars(p->clamped);
        }
        p->image->Modified(); // 几何过滤器凭修改时间戳重算
    }

    // [渲染线程] warp → 包围盒 → 缩放 / 中心 / 上色范围 / 坐标盒。
    // **z 刻度**：设了值域就锁在 [lo, hi]——缩放、中心、上色范围、z 轴读数都不随数据走，帧间强弱直接看曲面高度和颜色；
    // 两端相等（不钳）仍按实际数据自适应。warp 的位移就是标量本身，故值域即 z 坐标。
    // **跨度下限**（用户定）：两端相等或过近时把上端抬到下端 + kMinSpan，从根上杜绝退化区间——缩放不除零，
    // 坐标盒、上色范围、轴读数也不会是零长度。会退化的情形：首帧前全零谱、钳值两端都 ≤ 0（夹成 0,0）、裁剪只剩一列格点。
    // 谱是计数、格点是下标，可区分的两个值至少差 1，故余量取 1；超过 2^53 的计数转 double 后可能并成同值，也归此处兜住。
    static void rebuildAxes(Spec3DPipeline *p, const qint64 valLo, const qint64 valHi)
    {
        p->warp->Update();
        const double *bounds = p->warp->GetOutput()->GetBounds(); // x / y = 裁剪下标两端；z = 钳后数据实际两端
        const auto spanned = [](const double lo, const double hi)
        { return std::pair{lo, hi - lo < kMinSpan ? lo + kMinSpan : hi}; };
        const bool valFixed = valLo != valHi;
        const auto [xLo, xHi] = spanned(bounds[0], bounds[1]);
        const auto [yLo, yHi] = spanned(bounds[2], bounds[3]);
        const auto [zLo, zHi] = valFixed ? spanned(static_cast<double>(std::max<qint64>(0, valLo)),
                                                   static_cast<double>(std::max<qint64>(0, valHi)))
                                         : spanned(bounds[4], bounds[5]);
        const double colFactor = kAbsColSize / (xHi - xLo);
        const double rowFactor = kAbsRowSize / (yHi - yLo);
        const double valFactor = kAbsValSize / (zHi - zLo);
        const double posX = -(xLo + xHi) / 2.0 * colFactor;
        const double posY = -(yLo + yHi) / 2.0 * rowFactor;
        const double posZ = -(zLo + zHi) / 2.0 * valFactor;
        p->mapper->SetScalarRange(zLo, zHi);
        p->actor->SetScale(colFactor, rowFactor, valFactor);
        p->actor->SetPosition(posX, posY, posZ);
        // 坐标盒按刻度范围算（不取 actor 包围盒：锁刻度时数据可能只占盒子的一部分）
        p->axes->SetBounds(xLo * colFactor + posX, xHi * colFactor + posX, yLo * rowFactor + posY,
                           yHi * rowFactor + posY, zLo * valFactor + posZ, zHi * valFactor + posZ);
        p->axes->SetXAxisRange(xLo, xHi);
        p->axes->SetYAxisRange(yLo, yHi);
        p->axes->SetZAxisRange(zLo, zHi);
        p->renderer->ResetCameraClippingRange();
    }

    // [渲染线程] 底色 + 坐标盒的线与字上色。
    static void paintTheme(Spec3DPipeline *p, const QColor &fg, const QColor &bg)
    {
        if (bg.isValid())
        {
            p->renderer->SetBackground(bg.redF(), bg.greenF(), bg.blueF());
            p->renderer->SetBackgroundAlpha(1.0); // 少这一行就等于没设（见类注）
        }
        if (!fg.isValid())
            return;
        for (vtkProperty *prop : {p->axes->GetXAxesGridlinesProperty(), p->axes->GetYAxesGridlinesProperty(),
                                  p->axes->GetZAxesGridlinesProperty(), p->axes->GetXAxesLinesProperty(),
                                  p->axes->GetYAxesLinesProperty(), p->axes->GetZAxesLinesProperty()})
            prop->SetColor(fg.redF(), fg.greenF(), fg.blueF());
        for (vtkTextProperty *prop : {p->axes->GetXAxesLabelProperty(), p->axes->GetYAxesLabelProperty(),
                                      p->axes->GetZAxesLabelProperty(), p->axes->GetXAxesTitleProperty(),
                                      p->axes->GetYAxesTitleProperty(), p->axes->GetZAxesTitleProperty()})
            prop->SetColor(fg.redF(), fg.greenF(), fg.blueF());
    }

    const int colCount_, rowCount_;
    // ── GUI 侧的状态：initializeVTK 要照这一份把管线重新喂一遍 ──
    vtkSmartPointer<vtkUnsignedLongLongArray> spec_; // 最近一帧原始谱（只读份额；首帧前是本类生成的零谱）
    qint64 valLo_ = 0, valHi_ = 0;                   // 当前值域（两端相等 = 不钳、z 自适应）
    int cLo_ = -1, cHi_ = -1, rLo_ = -1, rHi_ = -1;  // 当前裁剪范围（−1 = 还没设过，回放时取全幅）
    ColorMap cmap_ = ColorMap::Turbo;
    // 主题：坐标盒的线与字跟前景色走，底色跟背景色走（连 alpha 一起，理由见类注）。颜色从本 item 自己的调色板读
    // （QQuickItem::palette 随窗口、随系统主题走；QQuickPalette 是 Qt 的私有类型，只经属性系统读，不拉私有头）：
    // 进窗口 / 换父项那一拍读一次，此后跟 paletteChanged。
    void syncPalette()
    {
        auto *pal = qvariant_cast<QObject *>(property("palette"));
        fg_ = pal->property("windowText").value<QColor>();
        bg_ = pal->property("base").value<QColor>();
        dispatch_async([fg = fg_, bg = bg_](vtkRenderWindow *, vtkUserData ud)
                       {
                           if (auto *p = Spec3DPipeline::SafeDownCast(ud))
                               paintTheme(p, fg, bg);
                       });
        scheduleRender();
    }
    void itemChange(const ItemChange change, const ItemChangeData &data) override
    {
        QQuickVTKItem::itemChange(change, data);
        if (change == ItemSceneChange || change == ItemParentHasChanged)
            syncPalette();
    }

    QColor fg_, bg_; // 由 syncPalette 解析
    // ── 相机：destroyingVTK 抄下来、initializeVTK 写回去 ──
    double camPos_[3]{}, camFocal_[3]{}, camUp_[3]{};
    double camScale_ = 1.0;
    bool haveCamera_ = false;
};

// ============================================================
// Spec3DChart — 3D 功率谱：面板 + 控件条的参数（自包含绘图模块，形同 Wind2DChart / WindBarbChart）
//
// 一个 QObject：持绘图 item 与四组参数（距离门范围 / 频率范围 / 值域 / 颜色图）；
// [ 画布 + 控件条 ] 怎么摆在 Spec3DView.qml 里。
// 距离门 / 频率范围变了推 setRange，数据到了或值域变了推 setData；范围怎么执行（钳值、按下标转
// 网格、z 刻度）全在面板。上层只把它造出来、把 worker 的谱信号接到 updateSpectrum。
//
// **四组参数的值都住 C++，不住界面**：场景图随时会被销毁重建，initializeVTK 那一刻要把它们重新
// 喂一遍，而那一刻没有任何 QML 事件能把值捎进来；值域更是每来一帧谱都要用一次（pushData 由上行
// 数据触发）。**值住哪儿看寿命**——只在点按钮那一刻读的量才住界面。
// ============================================================
class Spec3DChart : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item CONSTANT)
    // 距离门 / 频率两个范围：量程（Lo / Hi，恒定）+ 当前区间（Lower / Upper）
    Q_PROPERTY(int rowLo READ rowLo CONSTANT)   // 量程下界（= 0）
    Q_PROPERTY(int rowHi READ rowHi CONSTANT)   // 量程上界 = 最后一档的下标（距离门数 − 1）
    Q_PROPERTY(int rowLower READ rowLower NOTIFY rowRangeChanged)
    Q_PROPERTY(int rowUpper READ rowUpper NOTIFY rowRangeChanged)
    Q_PROPERTY(int colLo READ colLo CONSTANT)
    Q_PROPERTY(int colHi READ colHi CONSTANT)
    Q_PROPERTY(int colLower READ colLower NOTIFY colRangeChanged)
    Q_PROPERTY(int colUpper READ colUpper NOTIFY colRangeChanged)
    // 颜色图：界面拿名字表 + 下标，枚举不跨进 QML
    Q_PROPERTY(QStringList colorMapOptions READ colorMapOptions CONSTANT)
    Q_PROPERTY(int colorMapIndex READ colorMapIndex WRITE setColorMapIndex NOTIFY colorMapIndexChanged)
    // 功率谱值域。`valLo == valHi` 是**活的语义**：applyClamp 见到它就不钳，直接接原始谱（自适应值域）。
    Q_PROPERTY(qlonglong valLo READ valLo WRITE setValLo NOTIFY valLoChanged)
    Q_PROPERTY(qlonglong valHi READ valHi WRITE setValHi NOTIFY valHiChanged)
    Q_PROPERTY(qlonglong valMin READ valMin CONSTANT)
    Q_PROPERTY(qlonglong valMax READ valMax CONSTANT)
public:
    Spec3DChart(const Spec3DConfig &cfg, const std::function<void(const QString &)> &m, QObject *parent = nullptr);

    ~Spec3DChart() override { delete panel_; } // item 无 parent，本类独持

    [[nodiscard]] QQuickItem *item() const { return panel_; }
    [[nodiscard]] int rowLo() const noexcept { return rowLo_; }
    [[nodiscard]] int rowHi() const noexcept { return rowHi_; }
    [[nodiscard]] int rowLower() const noexcept { return rowLower_; }
    [[nodiscard]] int rowUpper() const noexcept { return rowUpper_; }
    [[nodiscard]] int colLo() const noexcept { return colLo_; }
    [[nodiscard]] int colHi() const noexcept { return colHi_; }
    [[nodiscard]] int colLower() const noexcept { return colLower_; }
    [[nodiscard]] int colUpper() const noexcept { return colUpper_; }

    // **两头一起写**（同安装标定那条：一个区间是一件事，拆成两口就得在某处再凑齐）。
    // 钳进量程 + 保证 lo ≤ hi 在这儿做一次，界面不写判断（RangeSlider 两头本就不越位，
    // 这道是防程序那头传进怪值）。写口记日志。
    Q_INVOKABLE void setRowRange(const int lower, const int upper)
    {
        if (setRange(rowLower_, rowUpper_, lower, upper, rowLo_, rowHi_, QStringLiteral("距离门范围")))
        {
            Q_EMIT rowRangeChanged();
            pushRange();
        }
    }
    Q_INVOKABLE void setColRange(const int lower, const int upper)
    {
        if (setRange(colLower_, colUpper_, lower, upper, colLo_, colHi_, QStringLiteral("频率值范围")))
        {
            Q_EMIT colRangeChanged();
            pushRange();
        }
    }
    [[nodiscard]] static QStringList colorMapOptions() { return ColorMaps::names(); }
    [[nodiscard]] int colorMapIndex() const noexcept { return colorMapIndex_; }
    void setColorMapIndex(const int i)
    {
        if (i < 0 || i >= ColorMaps::all().size() || i == colorMapIndex_)
            return;
        colorMapIndex_ = i;
        Q_EMIT colorMapIndexChanged();
        if (msg_) msg_(QStringLiteral("颜色图：") + ColorMaps::names().at(i));
        panel_->applyColorMap(colorMap());
    }
    [[nodiscard]] ColorMap colorMap() const { return ColorMaps::all().at(colorMapIndex_); }

    [[nodiscard]] qlonglong valLo() const noexcept { return valLo_; }
    [[nodiscard]] qlonglong valHi() const noexcept { return valHi_; }
    [[nodiscard]] qlonglong valMin() const noexcept { return valMin_; }
    [[nodiscard]] qlonglong valMax() const noexcept { return valMax_; }

    // **写口记日志**：记在这儿而不是每个调用点，才漏不掉。
    // 上下界互不交叉那条规矩不在这儿判——两个框的 validator 互相咬住对方的当前值即可
    // （Spec3DView.qml）。validate 把审查做了，这里就没有第二道。
    void setValLo(const qlonglong v)
    {
        if (v == valLo_) return;
        valLo_ = v;
        Q_EMIT valLoChanged();
        if (msg_) msg_(QStringLiteral("功率谱范围 下限：%1").arg(v));
        pushData();
    }
    void setValHi(const qlonglong v)
    {
        if (v == valHi_) return;
        valHi_ = v;
        Q_EMIT valHiChanged();
        if (msg_) msg_(QStringLiteral("功率谱范围 上限：%1").arg(v));
        pushData();
    }

Q_SIGNALS:
    void rowRangeChanged();
    void colRangeChanged();
    void colorMapIndexChanged();
    void valLoChanged();
    void valHiChanged();

public Q_SLOTS:
    // 同步方法：必须在 GUI 线程调用（worker 的谱信号经队列连接到这里）。
    // 数据到达 = 记下原始谱份额 + 按当前值域交面板。份额原样递交，判空与尺寸归面板。
    void updateSpectrum(vtkSmartPointer<vtkUnsignedLongLongArray> spec) {
        spec_ = std::move(spec);
        pushData();
    }

    // [主] **不可见就不重画**：页面没显示时照样每帧钳值 + 渲染纯属白算，设备一多就是几倍的浪费。
    // 隐藏期间只记一个脏标志（最近一帧原始谱本来就存在 spec_ 里），切回来按当前参数补推一次。
    // **门控在本层而不是面板**：`QQuickItem::isVisible` 说的是它在场景里可不可见，而整页没显示时
    // 场景压根不渲染——item 自己看不出这件事，dispatch 排的命令会一直攒着。
    // 可见性由 QML 那层告诉本类（Spec3DView.qml 接 Item::visibleChanged）。
    void setVisibleToUser(const bool visible)
    {
        visible_ = visible;
        if (!visible || !stale_)
            return;
        stale_ = false;
        pushData();
        pushRange();
    }

private:
    // 区间写口内核：钳 + 定序 + 记日志，两根轴共用。返"变了没"。
    bool setRange(int &lowerSlot, int &upperSlot, const int lower, const int upper, const int lo, const int hi,
                  const QString &what)
    {
        const int a = std::clamp(std::min(lower, upper), lo, hi);
        const int b = std::clamp(std::max(lower, upper), lo, hi);
        if (a == lowerSlot && b == upperSlot)
            return false;
        lowerSlot = a;
        upperSlot = b;
        if (msg_)
            msg_(QStringLiteral("%1：%2 – %3").arg(what).arg(a).arg(b));
        return true;
    }

    // 读当前参数 → 下发面板。不可见时只记脏（见 setVisibleToUser）。
    void pushRange()
    {
        if (!visible_) { stale_ = true; return; }
        panel_->setRange(rowLower_, rowUpper_, colLower_, colUpper_);
    }
    void pushData()
    {
        if (!visible_) { stale_ = true; return; }
        panel_->setData(spec_, valLo_, valHi_);
    }

    const int rowLo_, rowHi_, colLo_, colHi_; // 两根轴的量程（型号层经 Spec3DConfig 交来）
    int rowLower_, rowUpper_, colLower_, colUpper_; // 当前区间（出生 = 全幅）
    qlonglong valLo_, valHi_;      // 功率谱值域（相等 = 自适应、不钳）
    const qlonglong valMin_, valMax_; // 量程，只供界面画占位字与 validator
    const std::function<void(const QString &)> msg_; // 写口记日志用
    int colorMapIndex_ = 0; // 颜色图（ColorMaps::all() 的下标，0 = Turbo）；纯渲染，直推面板
    vtkSmartPointer<vtkUnsignedLongLongArray> spec_; // 最近一帧原始谱（worker 的份额，只读；首帧前是本类生成的零谱）
    Spec3DItem *panel_;            // 绘图 item（无 parent，本类独持；QML 挂它只是换 parent）
    bool visible_ = false;         // QML 那层告知（出生按不可见算，首次显示时补推）
    bool stale_ = false;           // 隐藏期间来过新谱 / 新范围，切回可见时补推
};

// ============================================================
// Spec3DChart — inline 实现（header-only）
// ============================================================

inline Spec3DChart::Spec3DChart(const Spec3DConfig &cfg, const std::function<void(const QString &)> &m, QObject *parent)
    : QObject(parent),
      // 滑块量程与出生区间的上界 = **最后一档的下标**（维度 − 1）；维度本身只用来定面板尺寸与零谱大小。
      rowLo_(cfg.rowMin), rowHi_(cfg.rowMax - 1), colLo_(cfg.colMin), colHi_(cfg.colMax - 1),
      rowLower_(cfg.rowMin), rowUpper_(cfg.rowMax - 1), colLower_(cfg.colMin), colUpper_(cfg.colMax - 1),
      // 出生即自适应：lo == hi == 量程下界，applyClamp 见相等就不钳。
      valLo_(cfg.valMin), valHi_(cfg.valMin), valMin_(cfg.valMin), valMax_(cfg.valMax), msg_(m),
      spec_(vtkSmartPointer<vtkUnsignedLongLongArray>::New()),
      panel_(new Spec3DItem(cfg.colMax, cfg.rowMax)) {

    // **初始化两边各做一次**（用户定）：面板出生即立好零谱；本类这边也生成一帧零谱当首帧前的数据，
    // 于是首帧前改值域也照常生效——spec_ 从不为空。推送不在这儿做：出生按不可见算，推了也只是记脏。
    spec_->SetNumberOfComponents(1);
    spec_->SetNumberOfTuples(static_cast<vtkIdType>(cfg.colMax) * cfg.rowMax);
    spec_->Fill(0);
    stale_ = true; // 出生即脏：QML 头一回说"我看得见了"就把数据与范围按当前参数推下去
    panel_->applyColorMap(colorMap()); // 初始颜色图
}
