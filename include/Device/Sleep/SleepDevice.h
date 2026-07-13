#pragma once
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <QByteArray>
#include <QList>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Sleep/stdSleep/SleepCollector.h" // SleepCollector（型号层：虚拟设备的"型号"即标准库）
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 睡眠词典（毫秒数↔字节 encodeMs/decodeMs/kDisarm；identity 处理器已随通路重划出列待删）

// ============================================================
// SleepDevice.h — 伪设备"睡眠"的完整设备栈（Param + Session + Handle + Device，一文件）
//
//   SleepParams（空占位） + SleepSession（condition_variable 截止等待会话）
//     → SleepHandle（HandleBase<SleepSession> 薄句柄）
//       → SleepDevice（Device<SleepHandle, SleepCollector> 锁骨架 + 状态机）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的三个具体类因此都很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h / SerialDevice.h）。伪设备无 UI 枚举需求
// （没有 SleepXxxListForComboBox），故无需像 Pcap/Serial 那样再拆一个轻量 Info 文件。
//
// 核心类比：真实设备「阻塞等硬件回数据」→ 这里「阻塞等截止时刻到点回一帧」。三会话对称的
// 同步阻塞模型下，睡眠自然落成 cv 等待。到点 = 一次"采集"完成，交付实际睡眠时长一帧，
// 触发 DeviceBase 的 feed→complete。无线协议——词典（SleepProtocol::encodeMs/decodeMs）编解
// 等待毫秒数；identity 处理器随通路重划出列（到点帧本就原样上抛，Sleep 是重划的零成本受益者）。
// ============================================================

// （SleepParams 空占位住 SleepProtocol.h——Sleep 族无 Info 文件，随词典同住。沿革注：当年为
//   Protocol<ParamT> 契约签名迁入；通路重划后处理器出列，位置不动。）

// ============================================================
// SleepSession — 截止等待会话（Session<自身, SleepParams>；create 永不失败）
//
// 无线协议——通路重划（2026-07-12）后与三族同列纯 I/O 机器（identity 处理器随裁剪出列，
// 本会话零改动受益：到点帧本就原样上抛）。ParamType / create 工厂照用模板层，不开特例。
//   · loop  [worker]   无表 → cv.wait 睡；有表 → wait_until 到点经 sink 递交、撤表；
//                      被 send/breakLoop 唤醒即回头重审状态。唯一退出路径是 breakLoop → 永远 clean。
//   · send  [任意线程] 起 / 撤表：解出毫秒数，ms ≥ 0 起表（记 interval + 截止时刻），ms < 0 撤表；
//                      互斥保护 + notify，与 loop 天然并发安全（对齐真实会话的"发送由调用方线程直打"）。
// ============================================================
class SleepSession final : public Session<SleepSession, SleepParams> // InfoT 走默认 = SleepParams
{
public:
    // 轻构造直接继承（收参持参在模板层——空占位参数照持，不开特例）；公开 ctor——常规入口是
    // create，工厂纪律兜底；无需 friend 授权。
    using Session::Session;

    // [任意线程] 打断等待（公开虚，无皮；const=可并发调用——mutable 成员全在互斥下，内同步故诚实）。
    void breakLoop() const override
    {
        {
            std::lock_guard lk(m_);
            break_ = true;
        }
        cv_.notify_all();
    }

    // 设备枚举契约：伪设备不经真实端点连接，无可枚举。
    [[nodiscard]] QList<SleepParams> available() const override { return {}; }

    // [worker] 阻塞收循环（公开 override——去皮存肉后契约直接公开）：无表 → cv.wait 睡；有表 →
    //   wait_until 到点经 sink 递交、撤表；被 send/breakLoop 唤醒即回头重审状态。
    //   唯一退出路径是 breakLoop → 永远 clean（返 true）。
    [[nodiscard]] bool loop(const DataCallback &sink) override
    {
        std::unique_lock lk(m_);
        while (!break_)
        {
            if (!deadline_)
            {
                cv_.wait(lk); // 无表：睡到被 send / breakLoop 唤醒
                continue;
            }
            if (cv_.wait_until(lk, *deadline_) != std::cv_status::timeout)
                continue; // 中途被唤醒（改表 / 撤表 / 停）：回头重审状态
            if (!deadline_ || Clock::now() < *deadline_)
                continue; // 虚假到点或表已被改：再等
            const qint32 ms = intervalMs_;
            deadline_.reset();
            lk.unlock();
            sink(SleepProtocol::encodeMs(ms)); // 到点 = 一次"采集"完成（原样上抛实际时长——sink 直通）
            lk.lock();
        }
        return true;
    }

    // 起 / 撤表（公开直发口；wire 解码与 loop 到点的编码对称；const=可并发调用——表状态在
    //   互斥下改，内同步）。
    bool send(const QByteArray &cmd) const override
    {
        const qint32 ms = SleepProtocol::decodeMs(cmd);
        {
            std::lock_guard lk(m_);
            if (ms < 0)
                deadline_.reset();
            else
            {
                intervalMs_ = ms;
                deadline_ = Clock::now() + std::chrono::milliseconds(ms);
            }
        }
        cv_.notify_all();
        return true;
    }

private:
    [[nodiscard]] bool open() override { return true; } // 伪设备永不失败

    // mutable 家族：const（=可并发调用）入口 breakLoop/send 的内同步状态——全部只在 m_ 锁下读写，
    // mutable 不是撒谎而是"位可变、语义线程安全"的正规写法（互斥/条件变量本就惯例 mutable）。
    using Clock = std::chrono::steady_clock;
    mutable std::mutex m_;
    mutable std::condition_variable cv_;
    mutable bool break_ = false;                        // breakLoop → loop 退出（互斥保护）
    mutable std::optional<Clock::time_point> deadline_; // 空 = 未起表
    mutable qint32 intervalMs_ = 0;                     // 本次表长（到点回传，物尽其用）
};

// ============================================================
// SleepHandle — 薄句柄：HandleBase<SleepSession> + 虚信号（无状态栏装饰；无线协议无政策——
// 通路重划骨架下 sink/send 双双直通**即终态**，不是过渡态）
// ============================================================
class SleepHandle : public HandleBase<SleepSession>
{
    Q_OBJECT

public:
    // sink = onData 拷贝：直通即终态（到点帧本就原样上抛，无甄别无成帧）。
    explicit SleepHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, onData, onData)
    {
    }

    ~SleepHandle() override { disconnectFromDevice(); }

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口的"无政策"申告：直发即终态（毫秒数词无信封——契约实现，非转发皮）。
    bool send(const QByteArray &cmd) const override { return rawSend(cmd); }

signals:
    // 虚信号（携参——伪设备无装饰无连接期状态，无自连槽；参数为空占位纯走形式）。
    void connectionChanged(bool connected, const SleepParams &params) override;

private:
    // [worker] 参数虚派发：伪设备空占位参数——identity。
    [[nodiscard]] SleepParams buildSessionParams(const SleepParams &params) const override { return params; }
};

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,C>（状态机） ← SleepDevice
// 收集器（SleepCollector）与协议全典（identity 处理器 + 毫秒数词典）在型号夹
// Device/Sleep/stdSleep/—— 跟真实设备一样的分层（睡眠的"协议"含词典故随型号夹；
// Serial/Pcap 的纯传输协议住族根）。
//
// 伪设备没有 UI 连接入口，构造即自连（永远 isOpen），这样协程随时能
// submitRun。其余（tryLock/releaseLock/cancel/submitRun、断联处理）
// 全部继承自 Device<SleepHandle, SleepCollector, int>——meta 即"等多少毫秒"（一次等待
// 的唯一事实源，命令/看门狗/收集器由官邸 StdSleepDevice 三私有虚现场衍生）。
// 薄类真内容 = 自连对称 + 撤表停机命令（三虚留给官邸，本类仍抽象）。
// ============================================================
class SleepDevice : public Device<SleepHandle, SleepCollector, int>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent)
    {
        handle().connectToDevice(SleepParams{});  // 构造即自连
    }

    // 对称：构造自连 ↔ 析构断联。（~SleepHandle 也会兜底断，但显式更清楚，
    // 且此刻对象完整、handleConnChanged 仍落到本层。）
    ~SleepDevice() override { handle().disconnectFromDevice(); }

private:
    // 设备级中止命令：撤表（finishRun(nullptr) 发它把会话的截止表撤掉）。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override
    {
        return {SleepProtocol::encodeMs(SleepProtocol::kDisarm)};
    }
};
