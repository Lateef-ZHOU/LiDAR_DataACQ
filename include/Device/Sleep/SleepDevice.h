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
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 睡眠纯词典（毫秒数↔字节 encodeMs/decodeMs/kDisarm）

// ============================================================
// SleepDevice.h — 伪设备"睡眠"的完整设备栈（Param + Session + Handle + Device，一文件）
//
//   SleepParams（空占位） + SleepSession（condition_variable 截止等待会话）
//     → SleepHandle（HandleBase<SleepSession> 薄句柄：双向直通）
//       → SleepDevice（Device<SleepHandle, int> 锁骨架 + 状态机）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的三个具体类因此都很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h / SerialDevice.h）。伪设备无 UI 枚举需求
// （没有 SleepXxxListForComboBox），故无需像 Pcap/Serial 那样再拆一个轻量 Info 文件。
//
// 核心类比：真实设备「阻塞等硬件回数据」→ 这里「阻塞等截止时刻到点回一帧」。三会话对称的
// 同步阻塞模型下，睡眠自然落成 cv 等待。到点 = 一次"采集"完成，交付实际睡眠时长一帧，
// 触发 DeviceBase 的 feed→complete。无线协议——词典（SleepProtocol::encodeMs/decodeMs）编解
// 等待毫秒数；双向直通即终态（Sleep 是通路重划的零成本受益者，无甄别无成帧无信封）。
// ============================================================

// ============================================================
// SleepParams —— 伪设备空占位参数（HandleBase/Session 的 ParamType 契约需要它）。
// 2026-07-14 自 SleepProtocol.h 迁入——"参数各归宿主类之前"判例（当年住词典文件的理由是
// Protocol<ParamT> 契约签名，随协议家族处决失效）。
// ============================================================
class SleepParams
{
public:
    bool operator==(const SleepParams &) const { return true; }
    bool operator!=(const SleepParams &) const { return false; }
};

// ============================================================
// SleepSession — 截止等待连接主体（Session<SleepParams>；持久对象，open 永不失败）
//
// 无线协议、无连接资源（close = no-op；open = "新连接新状态"复位：break_ / 残留表清零
// ——持久对象跨连接，上次促断标志与旧表不得毒化新连接）。
//   · loop  [worker]   无表 → cv.wait 睡；有表 → wait_until 到点经基类 onData_ 递交、撤表；
//                      被 send/breakLoop 唤醒即回头重审状态。唯一退出路径是 breakLoop → 永远 clean。
//   · send  [任意线程] 起 / 撤表：解出毫秒数，ms ≥ 0 起表（记 interval + 截止时刻），ms < 0 撤表；
//                      互斥保护 + notify，与 loop 天然并发安全（对齐真实会话的"发送由调用方线程直打"）。
// ============================================================
class SleepSession final : public Session<SleepParams>
{
public:
    using Session::Session; // (statusBar, onData) 直达基类

    ~SleepSession() override { stop(); } // 析构纪律：对象完整期 join（虚原语仍在架）

    // [任意线程] 打断等待（公开虚，无皮；const=可并发调用——mutable 成员全在互斥下，内同步故诚实）。
    void breakLoop() const override
    {
        {
            std::lock_guard lk(m_);
            break_ = true;
        }
        cv_.notify_all();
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
    // 伪设备永不失败；兼"新连接新状态"复位点（空占位参数不具名）。
    [[nodiscard]] bool open(const SleepParams &) override
    {
        std::lock_guard lk(m_);
        break_ = false;
        deadline_.reset();
        return true;
    }

    // [worker] 阻塞收循环：无表 → cv.wait 睡；有表 → wait_until 到点经基类 onData_ 递交、
    //   撤表；被 send/breakLoop 唤醒即回头重审状态。唯一退出路径 breakLoop → 永远 clean。
    [[nodiscard]] bool loop() override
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
            onData_(SleepProtocol::encodeMs(ms)); // 到点 = 一次"采集"完成（原样上抛实际时长）
            lk.lock();
        }
        return true;
    }

    void close() override {} // 无连接资源（幂等 no-op）

    // mutable 家族：const（=可并发调用）入口 breakLoop/send 的内同步状态——全部只在 m_ 锁下读写，
    // mutable 不是撒谎而是"位可变、语义线程安全"的正规写法（互斥/条件变量本就惯例 mutable）。
    using Clock = std::chrono::steady_clock;
    mutable std::mutex m_;
    mutable std::condition_variable cv_;
    mutable bool break_ = false;                        // breakLoop → loop 退出（互斥保护；open 复位）
    mutable std::optional<Clock::time_point> deadline_; // 空 = 未起表（open 复位）
    mutable qint32 intervalMs_ = 0;                     // 本次表长（到点回传，物尽其用）
};

// ============================================================
// SleepHandle — 薄句柄：HandleBase<SleepSession>（无状态栏装饰；无线协议无政策——双向
// 直通即终态，不是过渡态。三层分离后本类零信号零槽——虚信号 hack 随 Session QObject 化
// 全线消亡）
// ============================================================
class SleepHandle : public HandleBase<SleepSession>
{
public:
    using HandleBase::HandleBase;

    ~SleepHandle() override { session().stop(); } // 析构纪律：对象完整期 join（onSink 虚仍在架）

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口的"无政策"申告：直发即终态（毫秒数词无信封——契约实现，非转发皮）。
    bool send(const QByteArray &cmd) const override { return rawSend(cmd); }

private:
    // [worker] RX 政策口的"无政策"申告：到点帧原样上抛（无甄别无成帧；空占位参数无材可取）。
    void onSink(const QByteArray &raw, const SleepParams & /*params*/) override { onData_(raw); }
};

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,M>（状态机） ← SleepDevice
// 词典（SleepProtocol）在型号夹 Device/Sleep/stdSleep/——跟真实设备一样的分层（睡眠的
// "协议"含词典故随型号夹；Serial/Pcap 的纯传输协议住族根）。
//
// 伪设备没有 UI 连接入口，构造即自连——三层分离下自连也走标准姿势：session().start()
// 异步起线程（open 永真），connectionChanged(true) 信号（queued 落主线程）驱动
// handle().start()（"上级连接要求下级连接"的时序由信号保证——紧跟着同步调必撞
// isOpen=false）。其余（tryLock/releaseLock/stop/start 运行、看门狗兜底）全部继承自
// Device<SleepHandle, int>——meta 即"等多少毫秒"（一次等待的唯一事实源，命令/看门狗由
// RunAwaiter 经官邸公开 build 口衍生，判齐在官邸 onSink——收到点帧即成品）。
// 薄类真内容 = 自连对称 + 撤表停机命令（build 口与 onSink 留给官邸，本类仍抽象）。
// ============================================================
class SleepDevice : public Device<SleepHandle, int>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent)
    {
        // 构造即自连（信号驱动两级 start——伪设备是"UI 手动同步"的机内特例）。
        connect(&handle().session(), &SessionBase::connectionChanged, this,
                [this](const bool connected)
                {
                    if (connected)
                        handle().start(SleepParams{});
                });
        handle().session().start(SleepParams{});
    }

    // 对称：构造自连 ↔ 析构断联（~SleepHandle 也会兜底停，但显式更清楚——此刻对象完整）。
    ~SleepDevice() override { handle().session().stop(); }

    // 设备级中止命令：撤表（awaiter 取材、随 start 提交落地，取消路径 finishRun 发它把会话
    // 的截止表撤掉——主动知识上交后 Device 只见数据，公开虚随基类声明域走）。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override
    {
        return {SleepProtocol::encodeMs(SleepProtocol::kDisarm)};
    }
};
