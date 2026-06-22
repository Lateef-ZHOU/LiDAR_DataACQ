#pragma once
#include <cmath>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal>
#include "Task/TaskBase.h"
#include "Protocol/PelcoD.h"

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
class PTZResult : public ResultBase
{
public:
    enum class Mode
    {
        Angle,
        Direc
    };

    // Direc 模式：仅判 cur == prev（速度归零）
    explicit PTZResult(const Mode mode) : mode_(mode)
    {
        reserve(kSampleBytes);
    }
    // Angle 模式：速度归零 + cur ≈ target
    explicit PTZResult(const double targetLon, const double targetLat)
        : mode_(Mode::Angle), targetLon_(targetLon), targetLat_(targetLat)
    {
        reserve(kSampleBytes);
    }

    [[nodiscard]] std::optional<double> actualLongitude() const
    {
        return hasSample() ? std::optional{curLon()} : std::nullopt;
    }
    [[nodiscard]] std::optional<double> actualLatitude() const
    {
        return hasSample() ? std::optional{curLat()} : std::nullopt;
    }

    // ── 字节布局解析（静态，给 Device 常态化 hook 共用）────
    // 完整样本是 4-double 布局 [cur_lon, cur_lat, prev_lon, prev_lat]，
    // 但 PTZ 实时帧每包只需要 cur 那两个；外部（SerialDevice::onDataReceived
    // 之类的常态化 hook）拿到 raw QByteArray 时不应自己写 reinterpret_cast
    // 重抄一遍——所有偏移都集中在这里。成员访问器在 private 段转发。
    //
    // 字节大小检查：hasCurrent 只要求 16 字节；checkComplete 用的 hasSample
    // 仍是 32 字节（要 prev）。
    [[nodiscard]] static bool hasCurrent(const QByteArray &b)
    {
        return b.size() >= static_cast<qsizetype>(2 * sizeof(double));
    }
    [[nodiscard]] static double curLon(const QByteArray &b) { return at_(b, 0); }
    [[nodiscard]] static double curLat(const QByteArray &b) { return at_(b, 1); }

private:
    void doFeed(const QByteArray &data) override
    {
        // 数据来源是 HandleBase 的 fromRawData(angle_, ...) —— 非拥有视图，
        // 下一包会被 HandleBase 覆写。必须深拷贝，不能 COW 共享。
        // clear()+append() 复用 ctor reserve 的 32B buffer，无 realloc。
        clear();
        append(data);
    }

    // 完成判据（速度归零 / Angle 模式还要贴近目标）。实现见类外。
    [[nodiscard]] bool checkComplete() const override;

    // SerialSession 的 4-double 布局：[cur_lon, cur_lat, prev_lon, prev_lat]
    // 命名访问器，调用方无需关心字节偏移；调用前需 hasSample() 保证 size 够。
    // 成员版操作自身字节缓冲（QByteArray 基类）；cur* 转发到上方公开静态版。
    static constexpr qsizetype kSampleBytes = 4 * sizeof(double);
    [[nodiscard]] bool hasSample() const { return size() >= kSampleBytes; }
    [[nodiscard]] double curLon() const { return curLon(static_cast<const QByteArray &>(*this)); }
    [[nodiscard]] double curLat() const { return curLat(static_cast<const QByteArray &>(*this)); }
    [[nodiscard]] double prevLon() const { return at_(*this, 2); }
    [[nodiscard]] double prevLat() const { return at_(*this, 3); }
    [[nodiscard]] static double at_(const QByteArray &b, const int i)
    {
        return reinterpret_cast<const double *>(b.constData())[i];
    }

    Mode mode_;
    double targetLon_ = 0.0;
    double targetLat_ = 0.0;
    // 字节存储继承自 ResultBase → QByteArray：尺寸不够即"还没收到完整样本"。

    // TODO: 阈值待调
    static constexpr double kAngleTol = 0.05;
};

// ============================================================
// PTZResult — inline 实现
// ============================================================

// 完成判据：
//   · Direc 模式：cur ≈ prev（速度 ≈ 0）即到位
//   · Angle 模式：速度 ≈ 0 且 cur ≈ target
// 速度归零判据用严格 ==（设备同源同精度，合法）。
inline bool PTZResult::checkComplete() const
{
    if (!hasSample())
        return false;
    if (curLon() != prevLon())
        return false;
    if (curLat() != prevLat())
        return false;
    if (mode_ == Mode::Direc)
        return true;
    return std::abs(curLon() - targetLon_) < kAngleTol && std::abs(curLat() - targetLat_) < kAngleTol;
}

Q_DECLARE_METATYPE(PTZResult *)

// ============================================================
// PTZTask — 云台任务族基类（抽象）
//
// 与 DAQTask 不同，PTZ 任务天然有两种互不相交形态（按角度定位 /
// 按方向连续运动），各自的参数集和指令字节流完全不重叠。继续做成
// tagged union 就是 if-switch 的反复重写；拆成派生类后 DeviceBase
// 仍按 PTZTask 这一层模板化，运行时虚分派只在 PTZ 家族内部使用。
//
// 指令层（命令字 0x4b/0x4d/Direction 等）放派生类自带的 builder；
// framing 层（makeFrame / Longitude2Code）在 PelcoD。
// ============================================================
class PTZTask : public TaskBase<PTZResult>
{
public:
    using ResultType = PTZResult;

    [[nodiscard]] int expectedDurationMs() const override { return 5000; }

    // 家族内部多态：派生类返回各自语义下的 PTZResult。
    // 返回类型固定为 unique_ptr<PTZResult>，可以做成虚函数（不像
    // TaskBase 的 makeResult 那样因 ResultType 各异而无法虚化）。
    [[nodiscard]] virtual std::unique_ptr<PTZResult> makeResult() const = 0;

    // ── 硬件级 Stop 指令（任务中止时由 DeviceBase::finishRun 调用）──
    // PTZ 用 PelcoD Stop 帧让云台真正停转；DAQ 暂无硬件层 abort 协议返
    // 空列表（PcapHandle::send 接空 list 是 no-op）。
    [[nodiscard]] static QList<QByteArray> buildStopCommand()
    {
        return {PelcoD::makeFrame(0x00, 0x00, 0x00, 0x01)};
    }
};

// ── 按角度定位 ─────────────────────────────────────────
class PTZAngleTask : public PTZTask
{
public:
    double presetLongitude = 0.0;
    double presetLatitude = 0.0;

    PTZAngleTask(const double lon, const double lat)
        : presetLongitude(lon), presetLatitude(lat) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {buildLongitude(presetLongitude), buildLatitude(presetLatitude)};
    }

    [[nodiscard]] std::unique_ptr<PTZResult> makeResult() const override
    {
        return std::make_unique<PTZResult>(presetLongitude, presetLatitude);
    }

private:
    [[nodiscard]] static QByteArray buildLongitude(const double lon)
    {
        const quint16 c = PelcoD::Longitude2Code(lon);
        return PelcoD::makeFrame(0x4b, 0x00, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
    [[nodiscard]] static QByteArray buildLatitude(const double lat)
    {
        const quint16 c = PelcoD::Latitude2Code(lat);
        return PelcoD::makeFrame(0x4d, 0x00, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
};

// ── 按方向连续运动（PelcoD::Stop 即停止指令）─────────────
class PTZDirecTask : public PTZTask
{
public:
    PelcoD::Direction direc = PelcoD::Stop;
    quint8 hSpeed = 0;
    quint8 vSpeed = 0;

    PTZDirecTask() = default;   // 默认 Stop 方向 = 停止指令

    PTZDirecTask(const PelcoD::Direction dir, const int h, const int v)
        : direc(dir),
          hSpeed(static_cast<quint8>(h)), vSpeed(static_cast<quint8>(v)) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {direc == PelcoD::Stop ? buildStop()
                                      : buildRun(direc, hSpeed, vSpeed)};
    }

    [[nodiscard]] std::unique_ptr<PTZResult> makeResult() const override
    {
        return std::make_unique<PTZResult>(PTZResult::Mode::Direc);
    }

private:
    [[nodiscard]] static QByteArray buildRun(const PelcoD::Direction dir,
                                             const quint8 h, const quint8 v)
    {
        return PelcoD::makeFrame(static_cast<quint8>(dir), h, v, 0);
    }
    [[nodiscard]] static QByteArray buildStop()
    {
        return PelcoD::makeFrame(0x00, 0x00, 0x00, 0x01);
    }
};
