#pragma once
#include <cmath>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal>
#include "Task/TaskBase.h"
#include "Protocol/PelcoD.h"
#include "Algorithm/Geometry.h" // Angles（角度目标 / 带符号速度向量，均三数无坐标系含义）

// ============================================================
// Gimbal — 「装配约定」在全工程的唯一落点（收口）
//
// 三个欧拉角不足以确定朝向，需附「轴序/内外旋/符号」约定；底座 Geometry 只提供"给定 model 的"
// 欧拉↔旋转矩阵数学，**究竟用哪个 model 是云台知识**，钉死在这里。下发任务仍收欧拉角（UI/电机母语）；
// 标定时 UI 经此把欧拉读数转旋转矩阵交 Geometry（它全程不碰欧拉、不知约定）。
// 换云台 = 改 kModel（必要时在 Geometry::GimbalModel 增枚举值 + 其数学），下游标定/变换不动。
// ============================================================
namespace Gimbal
{
    inline constexpr Geometry::GimbalModel kModel = Geometry::GimbalModel::Standard;

    [[nodiscard]] inline Geometry::Mat3 toRotation(const Geometry::Angles a) { return Geometry::rotationFromEuler(a, kModel); }
    [[nodiscard]] inline Geometry::Angles toAngles(const Geometry::Mat3 &R) { return Geometry::eulerFromRotation(R, kModel); }
} // namespace Gimbal

// ============================================================
// PTZResult 家族 — 云台到位结果（worker 填、主线程接管）
//
// 与 PTZTask 家族对称，按完成判据拆两个子类（取代原 Mode 枚举）：
//   · PTZDirecResult：速度归零（cur ≈ prev）即到位。
//   · PTZAngleResult：速度归零 且 cur ≈ target。
// 公共的字节解析 / 速度归零判据在基类 PTZResult；子类只补各自 checkComplete。
// 角度统一用 Geometry::Angles（horizontal=水平角 / vertical=俯仰角）。
// worker 仅调 feed/isComplete，不再访问 Task。
// ============================================================
class PTZResult : public ResultBase
{
protected:
    PTZResult() { reserve(kSampleBytes); }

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
        const Geometry::Angles c = curAngles(), p = prevAngles();
        return c.horizontal == p.horizontal && c.vertical == p.vertical;
    }
    [[nodiscard]] Geometry::Angles curAngles() const { return {at_(0), at_(1)}; }
    [[nodiscard]] Geometry::Angles prevAngles() const { return {at_(2), at_(3)}; }

private:
    // 自身缓冲（继承自 ResultBase→QByteArray）布局 4-double [cur_h, cur_v, prev_h, prev_v]；
    // 由 SerialSession 写入（见其 onFrame）。本类只读自己的样本，不对外解析任意字节。
    static constexpr qsizetype kSampleBytes = 4 * sizeof(double);
    [[nodiscard]] bool hasSample() const { return size() >= kSampleBytes; }
    [[nodiscard]] double at_(const int i) const { return reinterpret_cast<const double *>(constData())[i]; }
};

// 方向模式：速度归零即到位。
class PTZDirecResult final : public PTZResult
{
    [[nodiscard]] bool checkComplete() const override { return velocityZero(); }
};

// 角度模式：速度归零 且 cur 贴近目标姿态。
class PTZAngleResult final : public PTZResult
{
public:
    explicit PTZAngleResult(const Geometry::Angles target) : target_(target) {}

private:
    [[nodiscard]] bool checkComplete() const override
    {
        if (!velocityZero())
            return false;
        const Geometry::Angles c = curAngles();
        return std::abs(c.horizontal - target_.horizontal) < kAngleTol
            && std::abs(c.vertical - target_.vertical) < kAngleTol;
    }

    Geometry::Angles target_;
    static constexpr double kAngleTol = 0.05; // TODO: 阈值待调
};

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
        return {PelcoD::makeFrame(0x00, 0x00)};
    }
};

// ── 按角度定位 ─────────────────────────────────────────
class PTZAngleTask : public PTZTask
{
public:
    // 目标姿态（horizontal=水平角 / vertical=俯仰角；2 轴云台 roll 不用）。
    explicit PTZAngleTask(const Geometry::Angles target) : target_(target) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {buildLongitude(target_.horizontal), buildLatitude(target_.vertical)};
    }

    [[nodiscard]] std::unique_ptr<PTZResult> makeResult() const override
    {
        return std::make_unique<PTZAngleResult>(target_);
    }

private:
    Geometry::Angles target_;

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
// 方向用**带符号速度向量** velocity_（Geometry::Angles 复用为速率）标识：horizontal=方位速度、
// vertical=俯仰速度、roll=翻滚速度，符号即作动方向、绝对值即速度大小——数学自洽。2 轴云台无翻滚
// 作动，roll 分量忽略。全零 = 停止。buildCommand 由各分量符号合成 Pelco 方向位、绝对值给速度字节。
class PTZDirecTask : public PTZTask
{
public:
    PTZDirecTask() = default; // 默认零速 = 停止
    explicit PTZDirecTask(const Geometry::Angles velocity) : velocity_(velocity) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        const int vh = static_cast<int>(std::lround(velocity_.horizontal));
        const int vv = static_cast<int>(std::lround(velocity_.vertical));
        if (vh == 0 && vv == 0)
            return {buildStop()};
        quint8 dir = 0; // Pelco 方向位由分量符号合成（Right/Left/Up/Down 是互不重叠的位）
        if (vh > 0) dir |= PelcoD::Right; else if (vh < 0) dir |= PelcoD::Left;
        if (vv > 0) dir |= PelcoD::Up;    else if (vv < 0) dir |= PelcoD::Down;
        return {buildRun(dir, static_cast<quint8>(std::abs(vh)), static_cast<quint8>(std::abs(vv)))};
    }

    [[nodiscard]] std::unique_ptr<PTZResult> makeResult() const override
    {
        return std::make_unique<PTZDirecResult>();
    }

private:
    Geometry::Angles velocity_{0.0, 0.0, 0.0};

    [[nodiscard]] static QByteArray buildRun(const quint8 dir, const quint8 h, const quint8 v)
    {
        return PelcoD::makeFrame(0x00, dir, h, v);
    }
    [[nodiscard]] static QByteArray buildStop()
    {
        return PelcoD::makeFrame(0x00, 0x00);
    }
};
