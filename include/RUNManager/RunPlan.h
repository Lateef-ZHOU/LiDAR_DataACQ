#pragma once
#include <QDateTime>
#include <QString>
#include <QVector>
#include <memory>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PLTStaticToolkit.h"

using VtkUInt64ArrayPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
using DoubleVecPtr = std::shared_ptr<const QVector<double>>;

// ============================================================
// AxisPlan — 单轴数据容器
//
// 预置角度（构建时填入），实际角度（PTZ 到位后回填），
// 数据（DAQ 采集完成后由 DataProcessor 填入）。
// ============================================================
struct AxisPlan {
    // ── 预置角度 ──────────────────────────────────────────
    double presetLongitude = 0.0;
    double presetLatitude = 0.0;

    // ── 实际角度（PTZ 回填）──────────────────────────────
    double actualLongitude = 0.0;
    double actualLatitude = 0.0;

    // 兼容旧代码
    void setActualPosition(double lon, double lat) { actualLongitude = lon; actualLatitude = lat; }

    // ── 采集数据（DataProcessor 回填）────────────────────
    std::shared_ptr<const QByteArray> rawFrame;
    VtkUInt64ArrayPtr homSpec;
    VtkUInt64ArrayPtr cdlSpec;
    DoubleVecPtr homWS;
    DoubleVecPtr homCNR;
    DoubleVecPtr cdlWS;
    DoubleVecPtr cdlCNR;
    QDateTime dataTime;

    // ── 便捷 ──────────────────────────────────────────────
    [[nodiscard]] bool dataReady() const { return homWS != nullptr && cdlWS != nullptr; }
};

// ============================================================
// RunPlan — 运行计划（在 RUNManager / PTZ / DAQ 间"踢皮球"）
//
// 定轴采集含 1 个 AxisPlan，四轴采集含 4 个。
// 持有会话元数据、风廓结果、轴计数。
// 被 shared_ptr<RunPlan> 贯穿整个运行流程。
// ============================================================
struct RunPlan {
    enum Mode { FixedAxis, ManualFourAxis, OffsetFourAxis, DAQTest, PTZAngleTest, PTZDirecTest };

    // ── 会话 ──────────────────────────────────────────────
    Mode mode = FixedAxis;
    QString sessionName;
    QDateTime sessionTime;
    int durationSec = 1;
    bool isLoop = false;
    bool saveData = true;

    // ── 轴计划 ────────────────────────────────────────────
    QVector<AxisPlan> axes;
    int currentAxis = 0;

    // ── 风廓结果 ──────────────────────────────────────────
    QList<PLTStaticToolkit::WindProfileInput> homWindPoints;
    QList<PLTStaticToolkit::WindProfileInput> cdlWindPoints;
    std::shared_ptr<PLTStaticToolkit::WindProfileResult> homProfile;
    std::shared_ptr<PLTStaticToolkit::WindProfileResult> cdlProfile;

    // ── 方法 ──────────────────────────────────────────────

    /// 当前轴计数 +1，返回是否已满（所有轴完成）→ 调用方据此决定是否继续
    [[nodiscard]] bool Count() { return ++currentAxis >= axes.size(); }

    /// 是否所有轴已完成
    [[nodiscard]] bool isComplete() const { return currentAxis >= axes.size(); }

    /// 当前轴引用
    [[nodiscard]] AxisPlan &current() { return axes[currentAxis]; }
    [[nodiscard]] const AxisPlan &current() const { return axes[currentAxis]; }

    /// 会话时间字符串 "yyyyMMdd_HHmmss"
    [[nodiscard]] QString timeStr() const { return sessionTime.toString("yyyyMMdd_HHmmss"); }

    /// 日期字符串 "yyyyMMdd"
    [[nodiscard]] QString dateStr() const { return sessionTime.toString("yyyyMMdd"); }

    /// fileStem 用于保存 "yyyyMMdd_HHmmss_SessionName"
    [[nodiscard]] QString fileStem() const { return timeStr() + "_" + sessionName; }

    /// 为固定轴模式构造单轴计划
    static std::shared_ptr<RunPlan> makeFixedAxis(double hAngle, double vAngle, int durationSec);

    /// 为手动四轴构造四轴计划
    static std::shared_ptr<RunPlan> makeManualFourAxis(double h1, double h2, double h3, double h4,
                                                        double vAngle, int durationSec);

    /// 为偏移四轴构造四轴计划（offset + 0°/90°/180°/270°）
    static std::shared_ptr<RunPlan> makeOffsetFourAxis(double offset, double vAngle, int durationSec);

    /// 为 DAQ 测试构造单轴计划
    static std::shared_ptr<RunPlan> makeDAQTest(bool saveDataFlag, int durationSec,
                                                 double longitude, double latitude);

    /// 为 PTZ 角度测试构造单轴计划
    static std::shared_ptr<RunPlan> makePTZAngleTest(double longitude, double latitude);

    /// 为 PTZ 方向测试构造单轴计划（hSpeed/vSpeed 暂存于额外字段）
    static std::shared_ptr<RunPlan> makePTZDirecTest(int hSpeed, int vSpeed);

    // PTZ 方向测试额外数据
    int ptzHSpeed = 0;
    int ptzVSpeed = 0;
};
