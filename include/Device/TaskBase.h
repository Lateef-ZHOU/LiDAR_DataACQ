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
// ResultBase — Result 公共契约 + 字节存储 + 完成态冻结
//
// QByteArray 作为字节缓冲的实现细节：
//   · protected 继承：派生类可直接用 size()/constData()/append()/operator= 等，
//     外部看不到 QByteArray API，只看 Result 自己的接口
//
// NVI 模板方法：基类持有 frozen_，派生类只实现"做事 + 判完成"两个算法步骤：
//   feed(data) → bool 完成态：         isComplete():
//     ① frozen_ ? return true            return frozen_   ← O(1) 读
//     ② doFeed(data)
//     ③ checkComplete() → 冻结 → 返回
//
//   "完成"是单调状态（一旦达到永不回退），值得 memo。
//   收益：每次 feed 周期里重的 checkComplete() 只跑一次；外部 isComplete()
//   退化为标志位读；feed 直接返回完成态，调用方一行 if 收完成事件。
//
//   ~ResultBase virtual：多态基类卫生底线（DeviceBase 当前用静态派生类型
//   释放，目前用不到 vtable，但日后被 unique_ptr<ResultBase> 持有不会泄漏）。
// ============================================================
class ResultBase : protected QByteArray
{
public:
    virtual ~ResultBase() = default;

    // 返回值：本次 feed 之后是否进入完成态（含此前已冻结的情况）
    bool feed(const QByteArray &data)
    {
        if (frozen_)
            return true;
        doFeed(data);
        if (checkComplete())
        {
            frozen_ = true;
        }
        return frozen_;
    }

    [[nodiscard]] bool isComplete() const { return frozen_; }

    // 杀鸡取卵：原子地"取字节 + 销毁 Result"。详见下方注释。
    //
    //   · 消费 unique_ptr<ResultBase>：所有权进入函数体；函数返回时局部 unique_ptr
    //     析构，Result 整体灰飞烟灭，调用方手里没有任何残留可以误用 —— 类型系统
    //     直接禁绝"先 take 再访问"的错误。
    //   · 显式 static_cast<QByteArray&> 切片：只搬 QByteArray 子对象；
    //     基类自己的成员函数能看见自己的 protected 基类，转换合法。
    //   · 返回 prvalue → C++17 强制省略拷贝 → 全程零字节拷贝。
    //
    // 典型用法：
    //   auto bytes = ResultBase::takeBytes(std::move(daqResult));   // daqResult 现在已亡
    [[nodiscard]] static QByteArray takeBytes(std::unique_ptr<ResultBase> result)
    {
        return std::move(static_cast<QByteArray &>(*result));
        // result 在此处析构 → 空壳 Result 销毁
    }

protected:
    // 派生类的算法实现 —— 不直接对外暴露，由基类 feed 编排调用
    virtual void doFeed(const QByteArray &data) = 0;
    [[nodiscard]] virtual bool checkComplete() const = 0;

private:
    bool frozen_ = false;
};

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

    [[nodiscard]] bool checkComplete() const override
    {
        if (!hasSample())
            return false;
        // 速度归零：cur 与 prev 完全一致（设备同源同精度，严格 == 是合法判据）
        if (curLon() != prevLon())
            return false;
        if (curLat() != prevLat())
            return false;
        if (mode_ == Mode::Direc)
            return true;
        // Angle 模式：还要贴近目标
        return std::abs(curLon() - targetLon_) < kAngleTol && std::abs(curLat() - targetLat_) < kAngleTol;
    }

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
Q_DECLARE_METATYPE(PTZResult *)

// ============================================================
// DAQResult — 数采原始帧（worker 填、主线程接管）
// ============================================================
class DAQResult : public ResultBase
{
public:
    DAQResult()
    {
        reserve(AppConfig::UDPPacketConfig::allSpecByte);
    }

    // 只读视图：用于 peek（大小、空判等），不夺所有权
    [[nodiscard]] const QByteArray &rawFrame() const { return *this; }

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override
    {
        return size() >= AppConfig::UDPPacketConfig::allSpecByte;
    }
};
Q_DECLARE_METATYPE(DAQResult *)

// ============================================================
// TaskBase — Task 公共契约（"文档式"基类）
//
// 架构上 PTZTask / DAQTask 永远经 DeviceBase<Handle, Task> 模板持有，
// 不存在 unique_ptr<TaskBase> 这种 runtime 多态用法。本基类纯粹是
// 给后续开发者看的接口清单：新增 Task 类型时照着继承就知道至少要
// 实现哪些方法、暴露哪些 typedef。
//
// 派生类还须自带（签名因 ResultType 而异，无法在此声明虚函数）：
//   · using ResultType  = <派生自 ResultBase>
//   · std::unique_ptr<ResultType> makeResult() const
// 这两项由 DeviceBase 的模板代码 duck-type 调用；签名错了会在
// DeviceBase 实例化点报错。
// ============================================================
class TaskBase
{
public:
    virtual ~TaskBase() = default;

    [[nodiscard]] virtual QList<QByteArray> buildCommand() const = 0;
    [[nodiscard]] virtual int expectedDurationMs() const = 0;
};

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
class PTZTask : public TaskBase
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

// ============================================================
// DAQTask — 数采任务模板
// ============================================================
class DAQTask : public TaskBase
{
public:
    using ResultType = DAQResult;

    int durationSec = 1;

    DAQTask() = default;
    explicit DAQTask(const int sec) : durationSec(sec) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        // TODO: DAQ 采集启动包（p0/p1 双包协议）
        return {};
    }

    [[nodiscard]] int expectedDurationMs() const override { return (durationSec + 2) * 1000; }

    [[nodiscard]] std::unique_ptr<DAQResult> makeResult() const
    {
        return std::make_unique<DAQResult>();
    }

    // ── 硬件级 Stop 指令（任务中止时由 DeviceBase::finishRun 调用）──
    // TODO: 数采硬件目前没有 abort 字节协议，先返空。等硬件支持后填充——
    // 它能解决"上一次未完成的采集尾巴混进下次采集"的重入问题。
    [[nodiscard]] static QList<QByteArray> buildStopCommand() { return {}; }
};
