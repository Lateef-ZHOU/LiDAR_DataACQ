#pragma once
#include <cmath>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMetaType>
#include <QString>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "PTZ/PTZStaticToolkit.h"
#include "AppConfig.h"

using RawFramePtr = std::shared_ptr<const QByteArray>;
using SpecPtr = vtkSmartPointer<vtkUnsignedLongLongArray>;
using WindVecPtr = std::shared_ptr<const QVector<double>>;

// ============================================================
// RunPlan / Result —— 严格分离的两组类型
//
// RunPlan：纯命令模板（值类型，主线程持有 / 移交给 Device 后即可丢）
//   · buildCommand()      返回设备应发送的字节序列
//   · expectedDurationMs() 用于 resend 超时
//
// Result：纯数据回传容器
//   · 由 Device 在 worker 线程内 std::make_unique 创建
//   · feed(data) / isComplete() 由 Device 的 accumulate 函数调
//   · 完成后 unique_ptr.release() 释放裸指针交给 Qt 信号
//   · 主线程收到后立刻 std::shared_ptr 接管
//
// Plan 与 Result 完全互不引用，无共享字段，无 token，无回填。
// ============================================================

// ============================================================
// PTZResult — 云台到位结果（worker 填、主线程接管）
//
// 完成判据依赖 Plan 模式：
//   · Direc 模式：cur ≈ prev（速度 ≈ 0）即认为到位
//   · Angle 模式：速度 ≈ 0 且 cur ≈ target
//
// 判据在构造期由 PTZRunPlan::makeResult() 烤入；
// worker 仅调 feed/isComplete，不再访问 Plan。
// ============================================================
class PTZResult
{
public:
    enum class Mode { Angle, Direc };

    void setMode(const Mode m) { mode_ = m; }
    void setTarget(const double lon, const double lat)
    {
        targetLon_ = lon;
        targetLat_ = lat;
    }

    std::optional<double> actualLongitude;
    std::optional<double> actualLatitude;

    void feed(const QByteArray &data)
    {
        // SerialSession 已解析为 [cur_lon, cur_lat, prev_lon, prev_lat]（4 doubles）
        if (data.size() < static_cast<int>(4 * sizeof(double)))
            return;
        const auto *d = reinterpret_cast<const double *>(data.constData());
        actualLongitude = d[0];
        actualLatitude = d[1];
        prevLon_ = d[2];
        prevLat_ = d[3];
        hasSample_ = true;
    }

    [[nodiscard]] bool isComplete() const
    {
        if (!hasSample_)
            return false;
        // 速度 ≈ 0：cur ≈ prev
        if (std::abs(*actualLongitude - prevLon_) > kSpeedEps)
            return false;
        if (std::abs(*actualLatitude - prevLat_) > kSpeedEps)
            return false;
        if (mode_ == Mode::Direc)
            return true;
        // Angle 模式：还要贴近目标
        return std::abs(*actualLongitude - targetLon_) < kAngleTol
            && std::abs(*actualLatitude - targetLat_) < kAngleTol;
    }

private:
    Mode mode_ = Mode::Direc;
    double targetLon_ = 0.0;
    double targetLat_ = 0.0;
    double prevLon_ = 0.0;
    double prevLat_ = 0.0;
    bool hasSample_ = false;

    // TODO: 阈值待调
    static constexpr double kSpeedEps = 0.01;
    static constexpr double kAngleTol = 0.05;
};
Q_DECLARE_METATYPE(PTZResult *)

// ============================================================
// DAQResult — 数采原始帧（worker 填、主线程接管）
// ============================================================
class DAQResult
{
public:
    QByteArray rawFrame;

    DAQResult()
    {
        rawFrame.reserve(AppConfig::UDPPacketConfig::allSpecByte);
    }

    void feed(const QByteArray &data)
    {
        if (isComplete())
            return;
        rawFrame.append(data);
    }

    [[nodiscard]] bool isComplete() const
    {
        return rawFrame.size() >= AppConfig::UDPPacketConfig::allSpecByte;
    }
};
Q_DECLARE_METATYPE(DAQResult *)

// ============================================================
// PTZRunPlan — 云台控制命令模板
// ============================================================
class PTZRunPlan
{
public:
    using ResultType = PTZResult;

    enum class Mode
    {
        Angle,
        Direc,
        Stop
    };

    Mode mode = Mode::Stop;
    PTZStaticToolkit::Direction direc = PTZStaticToolkit::Up;
    quint8 hSpeed = 0;
    quint8 vSpeed = 0;
    double presetLongitude = 0.0;
    double presetLatitude = 0.0;

    PTZRunPlan() = default;

    static PTZRunPlan angle(const double lon, const double lat)
    {
        PTZRunPlan p;
        p.mode = Mode::Angle;
        p.presetLongitude = lon;
        p.presetLatitude = lat;
        return p;
    }

    static PTZRunPlan direction(const PTZStaticToolkit::Direction dir, const int h, const int v)
    {
        PTZRunPlan p;
        p.mode = Mode::Direc;
        p.direc = dir;
        p.hSpeed = static_cast<quint8>(h);
        p.vSpeed = static_cast<quint8>(v);
        return p;
    }

    static PTZRunPlan stop()
    {
        PTZRunPlan p;
        p.mode = Mode::Stop;
        return p;
    }

    [[nodiscard]] QList<QByteArray> buildCommand() const
    {
        switch (mode)
        {
        case Mode::Angle:
            return {PTZStaticToolkit::buildAngleRunLongitude(presetLongitude),
                    PTZStaticToolkit::buildAngleRunLatitude(presetLatitude)};
        case Mode::Direc:
            return {PTZStaticToolkit::buildDirecRun(direc, hSpeed, vSpeed)};
        case Mode::Stop:
            return {PTZStaticToolkit::buildStop()};
        }
        return {};
    }

    [[nodiscard]] int expectedDurationMs() const { return 5000; }

    // ── Result 工厂：把"如何判完成"烤进 Result ───────────
    [[nodiscard]] std::unique_ptr<PTZResult> makeResult() const
    {
        auto r = std::make_unique<PTZResult>();
        r->setMode(mode == Mode::Angle ? PTZResult::Mode::Angle : PTZResult::Mode::Direc);
        if (mode == Mode::Angle)
            r->setTarget(presetLongitude, presetLatitude);
        return r;
    }
};

// ============================================================
// DAQRunPlan — 数采命令模板
// ============================================================
class DAQRunPlan
{
public:
    using ResultType = DAQResult;

    int durationSec = 1;

    [[nodiscard]] QList<QByteArray> buildCommand() const
    {
        // TODO: DAQ 采集启动包（p0/p1 双包协议）
        return {};
    }

    [[nodiscard]] int expectedDurationMs() const { return (durationSec + 2) * 1000; }

    // ── Result 工厂：DAQ 无 Plan 依赖，纯空构造 ──────────
    [[nodiscard]] std::unique_ptr<DAQResult> makeResult() const
    {
        return std::make_unique<DAQResult>();
    }
};

// ============================================================
// AxisDataBundle — 旧 DAQResult 重命名版（下游 DataProcessor / DataSaver 用）
//
// TODO: 下一步由 DataProcessor 重新设计；当前仅为兼容，
//       原 DAQResult 的"数据回传"职责已由新的 DAQResult 接管。
// ============================================================
class AxisDataBundle
{
public:
    AxisDataBundle() = default;
    AxisDataBundle(const AxisDataBundle &) = default;
    AxisDataBundle(AxisDataBundle &&) = default;
    AxisDataBundle &operator=(const AxisDataBundle &) = default;
    AxisDataBundle &operator=(AxisDataBundle &&) = default;

    QString sessionName;
    QDateTime sessionTime;
    QDateTime dataTime;
    RawFramePtr rawFrame;
    SpecPtr homSpec, cdlSpec;
    WindVecPtr homWS, homCNR, cdlWS, cdlCNR;
    std::optional<double> actualLongitude;
    std::optional<double> actualLatitude;

    [[nodiscard]] bool dataReady() const { return homWS != nullptr && cdlWS != nullptr; }
    [[nodiscard]] QString timeStr() const { return sessionTime.toString("yyyyMMdd_HHmmss"); }
    [[nodiscard]] QString dateStr() const { return sessionTime.toString("yyyyMMdd"); }
    [[nodiscard]] QString fileStem() const { return timeStr() + "_" + sessionName; }
};
