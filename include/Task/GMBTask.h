#pragma once
#include <cmath>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal>
#include "Task/TaskBase.h"
#include "Handle/PelcoD.h" // Pelco-D framing（造角度/方向命令帧）
#include "Algorithm/SO3.h" // Actuation（角度目标 / 带符号速度向量，均按轴对位的作动量）

// 「装配约定」（GimbalModel 轴矩阵）现由 GMB 设备持有（见 SerialDevice::kModel），不再钉在此处——
// 下发任务仍收欧拉角（UI/电机母语），角↔朝向换算 / 标定经设备的 kModel 完成。

// ============================================================
// GMBResult 家族 — 云台到位结果（worker 填、主线程接管）
//
// 与 GMBTask 家族对称，按完成判据拆两个子类（取代原 Mode 枚举）：
//   · GMBDirecResult：速度归零（cur ≈ prev）即到位。
//   · GMBAngleResult：速度归零 且 cur ≈ target。
// 公共的字节解析 / 速度归零判据在基类 GMBResult；子类只补各自 checkComplete。
// 角度统一用 Actuation（[0]=水平角 / [1]=俯仰角，按云台轴对位）。
// worker 仅调 feed/isComplete，不再访问 Task。
// ============================================================
class GMBResult : public ResultBase
{
protected:
    GMBResult() { reserve(kSampleBytes); }

    void doFeed(const QByteArray &data) override
    {
        // 来源是 HandleBase fromRawData 的非拥有视图，下一包会覆写 → 必须深拷贝；
        // clear()+append() 复用 reserve 的 32B buffer，无 realloc。
        clear();
        append(data);
    }

    // 速度归零：cur == prev（设备同源同精度，严格 ==）。样本不足即未到位。
    [[nodiscard]] bool velocityZero() const
    {
        if (!hasSample())
            return false;
        const Actuation c = curAngles(), p = prevAngles();
        return c[0] == p[0] && c[1] == p[1];
    }
    [[nodiscard]] Actuation curAngles() const { return {at_(0), at_(1)}; }
    [[nodiscard]] Actuation prevAngles() const { return {at_(2), at_(3)}; }

private:
    // 自身缓冲（继承自 ResultBase→QByteArray）布局 4-double [cur_h, cur_v, prev_h, prev_v]；
    // 由 SerialSession 写入（见其 onFrame）。本类只读自己的样本，不对外解析任意字节。
    static constexpr qsizetype kSampleBytes = 4 * sizeof(double);
    [[nodiscard]] bool hasSample() const { return size() >= kSampleBytes; }
    [[nodiscard]] double at_(const int i) const { return reinterpret_cast<const double *>(constData())[i]; }
};

// 方向模式：速度归零即到位。
class GMBDirecResult final : public GMBResult
{
    [[nodiscard]] bool checkComplete() const override { return velocityZero(); }
};

// 角度模式：速度归零 且 cur 贴近目标姿态。
class GMBAngleResult final : public GMBResult
{
public:
    explicit GMBAngleResult(Actuation target) : target_(std::move(target)) {}

private:
    [[nodiscard]] bool checkComplete() const override
    {
        if (!velocityZero())
            return false;
        const Actuation c = curAngles();
        return std::abs(c[0] - target_[0]) < kAngleTol
            && std::abs(c[1] - target_[1]) < kAngleTol;
    }

    Actuation target_;
    static constexpr double kAngleTol = 0.05; // TODO: 阈值待调
};

Q_DECLARE_METATYPE(GMBResult *)

// ============================================================
// GMBTask — 云台任务族基类（抽象）
//
// 与 DAQTask 不同，GMB 任务天然有两种互不相交形态（按角度定位 /
// 按方向连续运动），各自的参数集和指令字节流完全不重叠。继续做成
// tagged union 就是 if-switch 的反复重写；拆成派生类后 DeviceBase
// 仍按 GMBTask 这一层模板化，运行时虚分派只在 GMB 家族内部使用。
//
// 指令层（命令字 0x4b/0x4d/Direction 等）放派生类自带的 builder；
// framing 层（makeFrame / Longitude2Code）在 PelcoD。
// ============================================================
class GMBTask : public TaskBase<GMBResult>
{
public:
    using ResultType = GMBResult;

    [[nodiscard]] int expectedDurationMs() const override { return 5000; }

    // 家族内部多态：派生类返回各自语义下的 GMBResult。
    // 返回类型固定为 unique_ptr<GMBResult>，可以做成虚函数（不像
    // TaskBase 的 makeResult 那样因 ResultType 各异而无法虚化）。
    [[nodiscard]] virtual std::unique_ptr<GMBResult> makeResult() const = 0;

    // ── 硬件级 Stop 指令（任务中止时由 DeviceBase::finishRun 调用）──
    // GMB 用 PelcoD Stop 帧让云台真正停转；DAQ 暂无硬件层 abort 协议返
    // 空列表（PcapHandle::send 接空 list 是 no-op）。
    [[nodiscard]] static QList<QByteArray> buildStopCommand()
    {
        return {PelcoD::makeFrame(0x00, 0x00)};
    }
};

// ── 按角度定位 ─────────────────────────────────────────
class GMBAngleTask : public GMBTask
{
public:
    // 目标作动量（[0]=水平角 / [1]=俯仰角；2 轴云台无第三分量）。
    explicit GMBAngleTask(Actuation target) : target_(std::move(target)) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {buildLongitude(target_[0]), buildLatitude(target_[1])};
    }

    [[nodiscard]] std::unique_ptr<GMBResult> makeResult() const override
    {
        return std::make_unique<GMBAngleResult>(target_);
    }

private:
    Actuation target_;

    [[nodiscard]] static QByteArray buildLongitude(const double lon)
    {
        const quint16 c = PelcoD::Longitude2Code(lon);
        return PelcoD::makeFrame(0x00, 0x4b, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
    [[nodiscard]] static QByteArray buildLatitude(const double lat)
    {
        const quint16 c = PelcoD::Latitude2Code(lat);
        return PelcoD::makeFrame(0x00, 0x4d, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
};

// ── 按方向连续运动 ─────────────────────────────────────
// 方向用**带符号速度向量** velocity_（Actuation 复用为速率，临时占位——作动方向另有一套理论待定）：
// [0]=方位速度、[1]=俯仰速度，符号即作动方向、绝对值即速度大小。全零 = 停止。buildCommand 由各分量
// 符号合成 Pelco 方向位、绝对值给速度字节。
class GMBDirecTask : public GMBTask
{
public:
    GMBDirecTask() = default; // 默认零速 = 停止
    explicit GMBDirecTask(Actuation velocity) : velocity_(std::move(velocity)) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        const int vh = static_cast<int>(std::lround(velocity_[0]));
        const int vv = static_cast<int>(std::lround(velocity_[1]));
        if (vh == 0 && vv == 0)
            return {buildStop()};
        quint8 dir = 0; // Pelco 方向位由分量符号合成（Right/Left/Up/Down 是互不重叠的位）
        if (vh > 0) dir |= PelcoD::Right; else if (vh < 0) dir |= PelcoD::Left;
        if (vv > 0) dir |= PelcoD::Up;    else if (vv < 0) dir |= PelcoD::Down;
        return {buildRun(dir, static_cast<quint8>(std::abs(vh)), static_cast<quint8>(std::abs(vv)))};
    }

    [[nodiscard]] std::unique_ptr<GMBResult> makeResult() const override
    {
        return std::make_unique<GMBDirecResult>();
    }

private:
    Actuation velocity_{0.0, 0.0}; // [0]=方位速度 [1]=俯仰速度（带符号），默认零速

    [[nodiscard]] static QByteArray buildRun(const quint8 dir, const quint8 h, const quint8 v)
    {
        return PelcoD::makeFrame(0x00, dir, h, v);
    }
    [[nodiscard]] static QByteArray buildStop()
    {
        return PelcoD::makeFrame(0x00, 0x00);
    }
};
