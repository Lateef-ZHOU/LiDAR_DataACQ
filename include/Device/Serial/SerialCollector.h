#pragma once
#include <cmath>
#include <QByteArray>
#include "Device/CollectorBase.h"
#include "Algorithm/SO3.h" // Actuation（角度目标——判到位的语义参数，按轴对位的作动量）

// ============================================================
// SerialCollector 家族 — 云台到位收集器（worker 填、主线程接管）
//
// 本文件曾名 SerialTask.h。2026-07-07 用户裁"删除 Task"+"参数拉模式"：SerialTask 家族
// （Angle/Direc 任务类 + 族基 makeResult 种类多态）消亡——协程只递唯一事实源
// SerialMoveMeta（下方），命令 / 看门狗 / 收集器由官邸 SqafDevice 三私有虚从它现场衍生，
// 种类分派收在三虚实现里。收集器家族保留——判到位**逻辑**（速度归零 / 贴近目标）是数据
// 表达不了的，仍按完成判据拆两个子类：
//   · SerialDirecCollector：速度归零（cur ≈ prev）即到位。
//   · SerialAngleCollector：速度归零 且 cur ≈ target。
// 公共的字节解析 / 速度归零判据在基类 SerialCollector。
// 角度统一用 Actuation（[0]=水平角 / [1]=俯仰角，按云台轴对位）。
// ============================================================
// SerialMoveMeta — 一次云台运动的运行参数（**唯一事实源**，对仗 PcapAcqMeta）：协程只
// 表达意图（哪种运动、什么量值），命令 / 看门狗 / 收集器由官邸 SqafDevice 三私有虚从它
// 现场衍生。两种互不相交形态用 mode 标注——种类分派收在官邸三虚的实现里（判到位**逻辑**
// 仍在下方收集器子类，无 if 复写）。
struct SerialMoveMeta
{
    enum class Mode
    {
        Angle, // 按角度定位：value = 目标作动量（[0]=水平角 [1]=俯仰角）
        Direc, // 按方向连续运动：value = 带符号速度（符号即方向、绝对值即速度，全零=停止）
    };

    Actuation value;
    Mode mode = Mode::Angle;
};

class SerialCollector : public CollectorBase
{
public:
    // 最终回传角（**协程消费口**：co_await 拿到 shared_ptr<const SerialCollector> 后读实测姿态。
    // 2026-07-07 用户点明本族收集器的消费者即协程——未来采集协程可拿此实测角经标定换算
    // 喂 PcapAcqMeta.world，取代 plan 预算值；接机后接线）。公开口自带样本守卫：无样本返
    // 零值（正常交付必有样本——checkComplete 过不了；防的是取消路径半成品被误读）。
    [[nodiscard]] Actuation curAngles() const
    {
        return hasSample() ? Actuation{at_(0), at_(1)} : Actuation{0, 0};
    }

protected:
    SerialCollector() { reserve(kSampleBytes); }

    // 双流选 data（官邸 parseData 折出的角度滑窗快照——本族的消费对象是语义流，raw 占位）。
    // 纯吸收裁决（up/down 空；exit 由基类按 checkComplete 盖章）。
    [[nodiscard]] RxRuling doFeed(const QByteArray & /*raw*/, const QByteArray &data) override
    {
        // 来源是官邸 angle_ 滑窗的 fromRawData 非拥有视图，下一包会覆写 → 必须深拷贝；
        // clear()+append() 复用 reserve 的 32B buffer，无 realloc。
        clear();
        append(data);
        return {};
    }

    // 速度归零：cur == prev（设备同源同精度，严格 ==）。样本不足即未到位。
    [[nodiscard]] bool velocityZero() const
    {
        if (!hasSample())
            return false;
        const Actuation c = curAngles(), p = prevAngles();
        return c[0] == p[0] && c[1] == p[1];
    }
    [[nodiscard]] Actuation prevAngles() const { return {at_(2), at_(3)}; }

private:
    // 自身缓冲（继承自 CollectorBase→QByteArray）布局 4-double [cur_h, cur_v, prev_h, prev_v]；
    // 由官邸 parseData（SqafDevice）折滑窗后产出——快照布局是族级 RX 契约（协议只管成帧，
    // 语义解析在官邸）。本类只读自己的样本，不对外解析任意字节。
    static constexpr qsizetype kSampleBytes = 4 * sizeof(double);
    [[nodiscard]] bool hasSample() const { return size() >= kSampleBytes; }
    [[nodiscard]] double at_(const int i) const { return reinterpret_cast<const double *>(constData())[i]; }
};

// 方向模式：速度归零即到位。
class SerialDirecCollector final : public SerialCollector
{
    [[nodiscard]] bool checkComplete() const override { return velocityZero(); }
};

// 角度模式：速度归零 且 cur 贴近目标姿态（target/判差阈值经官邸 makeCollector 从 meta/宪法注入）。
class SerialAngleCollector final : public SerialCollector
{
public:
    SerialAngleCollector(Actuation target, const double angleTol)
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

    Actuation target_;      // 目标作动量（[0]=水平角 / [1]=俯仰角；2 轴云台无第三分量）
    const double angleTol_; // 到位判差阈值（°；"待调"挂账见常量店注释）
};
