#pragma once
#include <cmath>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal>
#include "Device/TaskBase.h"
#include "Device/Serial/sqafGMB/SerialProtocol.h" // Pelco-D 词典（同夹型号件；build* 取 4B 命令 payload——词不是帧，信封归 wrap）
#include "Algorithm/SO3.h" // Actuation（角度目标 / 带符号速度向量，均按轴对位的作动量）

// 「装配约定」（GimbalModel 轴矩阵）已随官邸模式迁 SqafDevice::kModel（作动范围取常量店 SqafConfig）——
// 下发任务仍收欧拉角（UI/电机母语），角↔朝向换算 / 标定经 kModel 完成。本文件的型号常量
// （到位阈值 / 看门狗时长）经形参结构体 Config 由官邸填发，本层对店零认知。

// ============================================================
// SerialResult 家族 — 云台到位结果（worker 填、主线程接管）
//
// 与 SerialTask 家族对称，按完成判据拆两个子类（取代原 Mode 枚举）：
//   · SerialDirecResult：速度归零（cur ≈ prev）即到位。
//   · SerialAngleResult：速度归零 且 cur ≈ target。
// 公共的字节解析 / 速度归零判据在基类 SerialResult；子类只补各自 checkComplete。
// 角度统一用 Actuation（[0]=水平角 / [1]=俯仰角，按云台轴对位）。
// worker 仅调 feed/isComplete，不再访问 Task。
// ============================================================
class SerialResult : public ResultBase
{
protected:
    SerialResult() { reserve(kSampleBytes); }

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
    // 由 SerialSession 的 SerialProtocol 处理器写入（见其 feed）。本类只读自己的样本，不对外解析任意字节。
    static constexpr qsizetype kSampleBytes = 4 * sizeof(double);
    [[nodiscard]] bool hasSample() const { return size() >= kSampleBytes; }
    [[nodiscard]] double at_(const int i) const { return reinterpret_cast<const double *>(constData())[i]; }
};

// 方向模式：速度归零即到位。
class SerialDirecResult final : public SerialResult
{
    [[nodiscard]] bool checkComplete() const override { return velocityZero(); }
};

// 角度模式：速度归零 且 cur 贴近目标姿态（判差阈值经 SerialAngleTask::makeResult 分发注入）。
class SerialAngleResult final : public SerialResult
{
public:
    SerialAngleResult(Actuation target, const double angleTol)
        : target_(std::move(target)), angleTol_(angleTol) {}

private:
    [[nodiscard]] bool checkComplete() const override
    {
        if (!velocityZero())
            return false;
        const Actuation c = curAngles();
        return std::abs(c[0] - target_[0]) < angleTol_
            && std::abs(c[1] - target_[1]) < angleTol_;
    }

    Actuation target_;
    const double angleTol_; // 到位判差阈值（°；"待调"挂账见常量店注释）
};

Q_DECLARE_METATYPE(SerialResult *)

// ============================================================
// SerialTask — 云台任务族基类（抽象）
//
// 与 HfnlTask 不同，GMB 任务天然有两种互不相交形态（按角度定位 /
// 按方向连续运动），各自的参数集和指令字节流完全不重叠。继续做成
// tagged union 就是 if-switch 的反复重写；拆成派生类后 DeviceBase
// 仍按 SerialTask 这一层模板化，运行时虚分派只在 GMB 家族内部使用。
//
// 命令词典（词汇 build* + 信封 wrap + RX 解析）整本在 SerialProtocol——本层只持**意图**：何时说哪个词、
// 给什么业务量（目标角 / 带符号速度）。buildCommand 从 SerialProtocol::build* 取 4B 命令 payload（词不是
// 帧），经 Handle::send（pacSend）送回 SerialProtocol::wrap 上信封（FF/地址/校验和），全程单向下行。
// ============================================================
class SerialTask : public TaskBase<SerialResult>
{
public:
    using ResultType = SerialResult;

    // 形参结构体：族内两任务共用一张表（官邸 SqafDevice 从常量店 SqafConfig 填好、
    // 经族根虚工厂 makeAngleTask/makeDirecTask 随实例分发）。
    struct Config
    {
        double angleTol;        // 角度到位判差阈值（°；AngleResult 用，Direc 模式不看）
        int expectedDurationMs; // 完成看门狗：单次云台动作的预期时长上限
    };

    // 云台装配模型 kModel 已随官邸模式迁 SqafDevice（「用哪个约定」归设备官邸；作动范围取店）。

    [[nodiscard]] int expectedDurationMs() const override { return cfg_.expectedDurationMs; }

    // 家族内部多态：派生类返回各自语义下的 SerialResult。
    // 返回类型固定为 unique_ptr<SerialResult>，可以做成虚函数（不像
    // TaskBase 的 makeResult 那样因 ResultType 各异而无法虚化）。
    [[nodiscard]] virtual std::unique_ptr<SerialResult> makeResult() const = 0;

    // 中止命令（SerialProtocol::buildStop 让云台真正停转）由设备层 SerialDevice::buildStopCommand 调——
    // Task 只管 buildCommand（运行命令），"如何停这台设备"是设备属性。

protected:
    explicit SerialTask(const Config &cfg) : cfg_(cfg) {}

    const Config cfg_; // 官邸分发来的型号常量（protected 纪律：只放 const 数据）
};

// ── 按角度定位 ─────────────────────────────────────────
class SerialAngleTask : public SerialTask
{
public:
    // 目标作动量（[0]=水平角 / [1]=俯仰角；2 轴云台无第三分量）；Config 由官邸工厂填入。
    SerialAngleTask(const Config &cfg, Actuation target)
        : SerialTask(cfg), target_(std::move(target)) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        return {SerialProtocol::buildLongitude(target_[0]), SerialProtocol::buildLatitude(target_[1])};
    }

    [[nodiscard]] std::unique_ptr<SerialResult> makeResult() const override
    {
        return std::make_unique<SerialAngleResult>(target_, cfg_.angleTol);
    }

private:
    Actuation target_;
};

// ── 按方向连续运动 ─────────────────────────────────────
// 方向用**带符号速度向量** velocity_（Actuation 复用为速率，临时占位——作动方向另有一套理论待定）：
// [0]=方位速度、[1]=俯仰速度，符号即作动方向、绝对值即速度大小。全零 = 停止。buildCommand 由各分量
// 符号合成 Pelco 方向位、绝对值给速度字节。
class SerialDirecTask : public SerialTask
{
public:
    SerialDirecTask(const Config &cfg, Actuation velocity)
        : SerialTask(cfg), velocity_(std::move(velocity)) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        // Actuation→整数速度是本层的速率解释；方向位合成 / 停止判定在词典 SerialProtocol::buildMove。
        const int vh = static_cast<int>(std::lround(velocity_[0]));
        const int vv = static_cast<int>(std::lround(velocity_[1]));
        return {SerialProtocol::buildMove(vh, vv)};
    }

    [[nodiscard]] std::unique_ptr<SerialResult> makeResult() const override
    {
        return std::make_unique<SerialDirecResult>();
    }

private:
    Actuation velocity_{0.0, 0.0}; // [0]=方位速度 [1]=俯仰速度（带符号）
};
