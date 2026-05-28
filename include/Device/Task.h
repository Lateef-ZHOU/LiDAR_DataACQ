#pragma once
#include <cmath>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal>
#include "Protocol/PelcoD.h"
#include "AppConfig.h"

// ============================================================
// Task / Result —— 设备 I/O 任务 + 数据回传容器
//
// 命名说明：本文件曾名 RunPlan.h，类名 PTZRunPlan / DAQRunPlan。
// 实际语义是"给单台设备的一次 I/O 任务"，不是多步运行计划，
// 故改名 Task。多步编排在 RUNManager。
//
// PTZTask / DAQTask: 命令模板（值类型，主线程持有 / 移交 Device 后即可丢）
//   · buildCommand()        返回设备应发送的字节序列
//   · expectedDurationMs()  用于 resend 超时
//   · makeResult()          工厂：把"如何判完成"的 criteria 烤入 Result
//
// PTZResult / DAQResult: 数据回传容器
//   · 由 Device 在 worker 线程通过 Task::makeResult() 创建
//   · feed(data) / isComplete() 由 Device 的 accumulate 函数调
//   · 完成后 unique_ptr.release() 释放裸指针交给 Qt 信号
//
// Task 不持有 Result 实例，只有 makeResult() 工厂方法。
// ============================================================

// ============================================================
// PTZResult — 云台到位结果（worker 填、主线程接管）
//
// 完成判据依赖 Task 模式：
//   · Direc 模式：cur ≈ prev（速度 ≈ 0）即认为到位
//   · Angle 模式：速度 ≈ 0 且 cur ≈ target
//
// 判据在构造期由 PTZTask::makeResult() 烤入；
// worker 仅调 feed/isComplete，不再访问 Task。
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
// PTZTask — 云台控制任务模板
//
// 指令层（命令字 0x4b/0x4d/Direction 等）放这；
// framing 层（makeFrame / Longitude2Code）在 PelcoD。
// ============================================================
class PTZTask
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
    PelcoD::Direction direc = PelcoD::Up;
    quint8 hSpeed = 0;
    quint8 vSpeed = 0;
    double presetLongitude = 0.0;
    double presetLatitude = 0.0;

    PTZTask() = default;

    static PTZTask angle(const double lon, const double lat)
    {
        PTZTask t;
        t.mode = Mode::Angle;
        t.presetLongitude = lon;
        t.presetLatitude = lat;
        return t;
    }

    static PTZTask direction(const PelcoD::Direction dir, const int h, const int v)
    {
        PTZTask t;
        t.mode = Mode::Direc;
        t.direc = dir;
        t.hSpeed = static_cast<quint8>(h);
        t.vSpeed = static_cast<quint8>(v);
        return t;
    }

    static PTZTask stop()
    {
        PTZTask t;
        t.mode = Mode::Stop;
        return t;
    }

    [[nodiscard]] QList<QByteArray> buildCommand() const
    {
        switch (mode)
        {
        case Mode::Angle:
            return {buildAngleRunLongitude(presetLongitude),
                    buildAngleRunLatitude(presetLatitude)};
        case Mode::Direc:
            return {buildDirecRun(direc, hSpeed, vSpeed)};
        case Mode::Stop:
            return {buildStop()};
        }
        return {};
    }

    [[nodiscard]] int expectedDurationMs() const { return 5000; }

    [[nodiscard]] std::unique_ptr<PTZResult> makeResult() const
    {
        auto r = std::make_unique<PTZResult>();
        r->setMode(mode == Mode::Angle ? PTZResult::Mode::Angle : PTZResult::Mode::Direc);
        if (mode == Mode::Angle)
            r->setTarget(presetLongitude, presetLatitude);
        return r;
    }

    // ── Task 自用的指令 builders ────────────────────────
    [[nodiscard]] static QByteArray buildAngleRunLongitude(const double lon)
    {
        const quint16 c = PelcoD::Longitude2Code(lon);
        return PelcoD::makeFrame(0x4b, 0x00, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
    [[nodiscard]] static QByteArray buildAngleRunLatitude(const double lat)
    {
        const quint16 c = PelcoD::Latitude2Code(lat);
        return PelcoD::makeFrame(0x4d, 0x00, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
    [[nodiscard]] static QByteArray buildDirecRun(const PelcoD::Direction dir,
                                                   const quint8 hSpeed, const quint8 vSpeed)
    {
        return PelcoD::makeFrame(static_cast<quint8>(dir), hSpeed, vSpeed, 0);
    }
    [[nodiscard]] static QByteArray buildStop()
    {
        return PelcoD::makeFrame(0x00, 0x00, 0x00, 0x01);
    }
};

// ============================================================
// DAQTask — 数采任务模板
// ============================================================
class DAQTask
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

    [[nodiscard]] std::unique_ptr<DAQResult> makeResult() const
    {
        return std::make_unique<DAQResult>();
    }
};
