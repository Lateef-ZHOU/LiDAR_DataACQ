#pragma once
#include <vtkExtractVOI.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include <algorithm>
#include <functional>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QtGlobal>
#include "Params/RangeForLineEdit.h"
#include "Params/RangeForSlider.h"

// ── 3D 功率谱图配置（本基类自己的词汇，原住 AppConfig）──
// 数值由型号层供给（常量店 HfnlConfig 的 plt3d* + 谱维度帧常量，官邸 HfnlDevice 填进
// FrameProcessor::Config），FrameProcessor 装配后经 ctor 注入
// ——基类 + 传参创建实例，本图表层对型号 / AppConfig 零认知。
struct VTK3DConfig {
    int rowMin, rowMax;    // 距离门轴范围滑块量程；rowMax = 数据距离门数（图像 Y 维）
    int colMin, colMax;    // 频率值轴范围滑块量程；colMax = 数据频率点数（图像 X 维）
    qint64 valMin, valMax; // 功率谱范围量程
};

// 绘图信号载荷：一份**脱钩快照 Image**（vtkImageData）。注册成 Qt 元类型 → 日后控制器移到 worker 线程时，
// processed(Image) 可经 QueuedConnection 安全跨线程投给 GUI 的 Panel（值语义拷指针、快照独立于本类管线）。
Q_DECLARE_METATYPE(vtkSmartPointer<vtkImageData>)

// ============================================================
// VTK3DController — 3D 功率谱的数据引擎（下层，QObject，非 widget）
//
// 分层：本类是**下层**，由 FrameProcessor 持有（见 FrameProcessor.h：hom3D_/cdl3D_ 值成员）——Processor
// 的 worker 拿它喂谱、顺带借 worker 线程做 clamp/裁剪。上层的 VTKTab / VTK3DPanel（见 VTKTab.h）只按引用
// 拿本控制器：Panel 监听 processed(Image) 拿到快照后自建几何渲染；「UI 需要的参数」(row/col/val) 就隐含在
// 本控制器里，自持自连。
//
// 职责：配置注入（ctor 收 VTK3DConfig，数值由型号层装配——不再读 AppConfig）：按量程建参数
// (row/col/val)；updateSpectrum 供 Processor 喂原始谱；applyAndRefresh 做 clamp 值域抹平 + VOI 空间裁剪，产出一份
// **脱钩快照 Image** 经 processed(Image) 信号交给 Panel。不再在构造期跨对象搭渲染管线、也不暴露 outputPort：
// 绘图数据一律走信号载荷，控制器与 Panel 的 VTK 管线彼此独立（无共享易变对象 → 天然可跨线程）。
// clamp 恒从自持原始谱重钳（无漂移）；VOI 塌缩轴=全幅（直拷 vtkImage，VOI 不执行）。
// ============================================================
class VTK3DController : public QObject {
    Q_OBJECT
public:
    // 配置注入入口：量程数值由型号层（FrameProcessor 从 HfnlTask 常量装配）传入。
    explicit VTK3DController(const VTK3DConfig &cfg, const std::function<void(const QString &)> &m,
                             QObject *parent = nullptr)
        : QObject(parent), cfg_(cfg),
          row_("距离门范围", cfg.rowMin, cfg.rowMax, cfg.rowMin, cfg.rowMax, m),
          col_("频率值范围", cfg.colMin, cfg.colMax, cfg.colMin, cfg.colMax, m),
          val_("功率谱范围", cfg.valMin, cfg.valMax, m) {
        qRegisterMetaType<vtkSmartPointer<vtkImageData>>(); // processed(Image) 跨线程排队所需（幂等）

        // 全幅数据源 vtkImage（零填充，clamp 后原始谱塞进它）→ VOI 输入恒 = vtkImage。裁剪产出经 DeepCopy
        // 脱钩后经信号交出，故本类管线不需下游 imageGeom（已移到 Panel）。
        const auto initArr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
        initArr->SetNumberOfComponents(1);
        initArr->SetNumberOfTuples(cfg_.colMax * cfg_.rowMax);
        initArr->Fill(0);
        vtkImage->SetDimensions(cfg_.colMax, cfg_.rowMax, 1); // X=频率(colMax) × Y=距离门(rowMax)
        vtkImage->GetPointData()->SetScalars(initArr);
        rawScalars_ = initArr;
        vtkVOI->SetInputData(vtkImage);

        connect(&col_, &IntRangeForSlider::rangeEdited, this, &VTK3DController::applyAndRefresh);
        connect(&row_, &IntRangeForSlider::rangeEdited, this, &VTK3DController::applyAndRefresh);
        connect(&val_, &Int64RangeForLineEdit::rangeEdited, this, &VTK3DController::applyAndRefresh);
        applyAndRefresh(); // 产出首帧零谱快照（此刻消费端未连，Panel 构造时经 currentImage() 主动取首帧）
    }

    // 供 FrameProcessor 喂谱。DeepCopy 进自持缓冲：不 alias 上游易变缓冲（worker 可能复用 → 漂移）；
    // 每帧一次归属拷贝（微秒级），换数据稳定 + clamp 旁路可安全用 rawScalars_。
    void updateSpectrum(const vtkSmartPointer<const vtkUnsignedLongLongArray> &spec) {
        if (!rawScalars_)
            rawScalars_ = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
        rawScalars_->DeepCopy(const_cast<vtkUnsignedLongLongArray *>(spec.GetPointer()));
        applyAndRefresh();
    }

    // 最近一帧脱钩快照（Panel 构造时取来做首帧渲染；后续帧走 processed 信号）。
    [[nodiscard]] vtkSmartPointer<vtkImageData> currentImage() const { return displayImage_; }
    [[nodiscard]] IntRangeForSlider &rowParam() { return row_; }
    [[nodiscard]] IntRangeForSlider &colParam() { return col_; }
    [[nodiscard]] Int64RangeForLineEdit &valParam() { return val_; }

signals:
    void processed(vtkSmartPointer<vtkImageData> image); // 裁剪好的快照 Image → Panel 接收后渲染

private:
    void applyAndRefresh() {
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

        // 裁剪 → 产出一份脱钩快照 Image（DeepCopy，独立于本类易变管线）经信号交给 Panel。
        // col/row 塌缩(lower==upper)=该轴全幅：全幅直拷 vtkImage（VOI 不执行），否则跑 VOI 再拷其裁剪输出。
        const bool colFull = col_.lower() == col_.upper();
        const bool rowFull = row_.lower() == row_.upper();
        displayImage_ = vtkSmartPointer<vtkImageData>::New();
        if (colFull && rowFull) {
            displayImage_->DeepCopy(vtkImage);
        } else {
            const int cLo = colFull ? 0 : std::max(0, col_.lower());
            const int cHi = colFull ? cfg_.colMax : std::min(cfg_.colMax, col_.upper());
            const int rLo = rowFull ? 0 : std::max(0, row_.lower());
            const int rHi = rowFull ? cfg_.rowMax : std::min(cfg_.rowMax, row_.upper());
            vtkVOI->SetVOI(cLo, cHi, rLo, rHi, 0, 0);
            vtkVOI->Update();
            displayImage_->DeepCopy(vtkVOI->GetOutput());
        }
        emit processed(displayImage_); // 携带快照 → Panel 自建几何 + 位移 + 渲染
    }

    VTK3DConfig cfg_;
    mutable vtkSmartPointer<vtkUnsignedLongLongArray> rawScalars_; // 自持原始谱（val 范围变时从它重钳）
    vtkSmartPointer<vtkImageData> displayImage_;                   // 最近一帧脱钩快照（信号载荷 + 首帧 getter）

    vtkNew<vtkImageData> vtkImage; // 全幅数据源（clamp 后塞入）
    vtkNew<vtkExtractVOI> vtkVOI;  // 空间裁剪（输入恒 = vtkImage）

    IntRangeForSlider row_, col_;
    Int64RangeForLineEdit val_;
};
