#pragma once
#include <cmath>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QtGlobal>
#include "Device/TaskBase.h"
#include "Algorithm/SO3.h" // Actuation（角度目标——判到位的语义参数，按轴对位的作动量）

// 「装配约定」（GimbalModel 轴矩阵）已随官邸模式迁 SqafDevice::kModel（作动范围取常量店 SqafConfig）——
// 下发任务仍收欧拉角（UI/电机母语），角↔朝向换算 / 标定经 kModel 完成。命令与型号常量
// （到位阈值 / 看门狗时长）由官邸工厂实参填发（词汇表整本在官邸 SqafDevice，本层零认知）。
// 2026-07-07 随"族夹只 Task"章程迁族根 Device/Serial/（对齐 PcapTask）——结果家族留同文件：
// Serial 结果的变化轴是**任务种类**（Angle/Direc）不是型号，故与任务同住族级。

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
public:
    // 最终回传角（**协程消费口**：co_await 拿到 unique_ptr<const SerialResult> 后读实测姿态。
    // 2026-07-07 用户点明本族 Result 的消费者即协程——未来采集协程可拿此实测角经标定换算
    // 喂 PcapAcqMeta.world，取代 plan 预算值；接机后接线）。公开口自带样本守卫：无样本返
    // 零值（正常交付必有样本——checkComplete 过不了；防的是取消路径半成品被误读）。
    [[nodiscard]] Actuation curAngles() const
    {
        return hasSample() ? Actuation{at_(0), at_(1)} : Actuation{0, 0};
    }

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
    [[nodiscard]] Actuation prevAngles() const { return {at_(2), at_(3)}; }

private:
    // 自身缓冲（继承自 ResultBase→QByteArray）布局 4-double [cur_h, cur_v, prev_h, prev_v]；
    // 由官邸 parseData（SqafDevice）折滑窗后产出——快照布局是族级 RX 契约（协议只管成帧，
    // 语义解析在官邸）。本类只读自己的样本，不对外解析任意字节。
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

// （原 Q_DECLARE_METATYPE(SerialResult*) 系化石已删：结果全程 unique_ptr 经 deliver 直调交付，从不排队 marshal。）

// ============================================================
// SerialTask — 云台任务族基类（抽象）
//
// 与 Pcap/Sleep 的族级具体任务不同，GMB 任务天然有两种互不相交形态（按角度定位 /
// 按方向连续运动），各自的完成判据不重叠。继续做成 tagged union 就是
// if-switch 的反复重写；拆成派生类后 DeviceBase 仍按 SerialTask 这一层
// 模板化，运行时虚分派只在 GMB 家族内部使用（设备虚工厂经官邸转询到此）。
//
// 词汇表（build* / 角↔码 / 应答语义）整本在官邸 SqafDevice（传输协议 SerialProtocol 只管
// 信封）：命令在工厂期（makeAngleTask / makeDirecTask）就地造好、作为 TaskBase 构造期
// 数据随任务填发——本族对词汇零认知，只剩「怎么判到位」（makeResult 按种类烤 Result）。
// SerialTask::Config 随命令退化消亡：expectedDurationMs 进 TaskBase 数据、angleTol 只有
// AngleTask 要——单字段不立表，官邸工厂直接实参填发。
// ============================================================
class SerialTask : public TaskBase<SerialResult>
{
public:
    using ResultType = SerialResult;

    // 云台装配模型 kModel 已随官邸模式迁 SqafDevice（「用哪个约定」归设备官邸；作动范围取店）。

    // 家族内部多态（**族内自留**，设备虚工厂 SqafDevice::makeResult 统一转询到此）：
    // 派生类返回各自语义下的 SerialResult——本族结果种类随任务种类走（Angle/Direc），
    // 是任务侧仅存的虚化点；Pcap/Sleep 的任务已零虚函数。
    [[nodiscard]] virtual std::unique_ptr<SerialResult> makeResult() const = 0;

    // 中止命令（停转词 0x00）由官邸 SqafDevice::buildStopCommand 出——
    // Task 只携带运行命令（数据），"如何停这台设备"是设备属性。

protected:
    // 命令 + 看门狗时长直通 TaskBase（官邸工厂填发）；本层无自有数据。
    using TaskBase::TaskBase;
};

// ── 按角度定位 ─────────────────────────────────────────
class SerialAngleTask : public SerialTask
{
public:
    // 命令（定位双包）由官邸从词典造好传入；target / angleTol 是**判到位的语义参数**
    // （makeResult 烤进 SerialAngleResult），不是命令原料——命令已成字节。
    SerialAngleTask(QList<QByteArray> commands, const int expectedDurationMs,
                    Actuation target, const double angleTol)
        : SerialTask(std::move(commands), expectedDurationMs),
          target_(std::move(target)), angleTol_(angleTol) {}

    [[nodiscard]] std::unique_ptr<SerialResult> makeResult() const override
    {
        return std::make_unique<SerialAngleResult>(target_, angleTol_);
    }

private:
    Actuation target_;      // 目标作动量（[0]=水平角 / [1]=俯仰角；2 轴云台无第三分量）
    const double angleTol_; // 到位判差阈值（°）
};

// ── 按方向连续运动 ─────────────────────────────────────
// 速度归零即到位——完成判据不含任务参数，原 velocity_ 成员（只喂 buildCommand）随命令
// 退化整个消亡：速度→方向位/速度字节的合成在官邸工厂（SqafDevice::makeDirecTask）完成。
class SerialDirecTask : public SerialTask
{
public:
    SerialDirecTask(QList<QByteArray> commands, const int expectedDurationMs)
        : SerialTask(std::move(commands), expectedDurationMs) {}

    [[nodiscard]] std::unique_ptr<SerialResult> makeResult() const override
    {
        return std::make_unique<SerialDirecResult>();
    }
};
