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
// SleepDevice.h — 伪设备"睡眠"的完整设备栈（Param + Handle + Device，一文件）
//
//   SleepParams（空占位） + SleepConn（连接句柄）
//     → SleepHandle（协议栈具体类 [四十三续 Session/Handle 合并]：cv 截止等待四原语 + 双向直通裁决）
//       → SleepDevice（Device<SleepHandle, int> 锁骨架 + 状态机）
//
// 连接件/协议件/运行层的通用行为已分别收进 Session<>/HandleBase<>/DeviceCore-Device<H,T>
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h / SerialDevice.h）。伪设备无 UI 枚举需求
// （没有 SleepXxxListForComboBox），故无需像 Pcap/Serial 那样再拆一个轻量 Info 文件。
//
// 核心类比：真实设备「阻塞等硬件回数据」→ 这里「阻塞等截止时刻到点回一帧」。对称的
// 同步阻塞模型下，睡眠自然落成 cv 等待。到点 = 一次"采集"完成，交付实际睡眠时长一帧。
// 无线协议——词典（SleepProtocol::encodeMs/decodeMs）编解等待毫秒数；双向直通即终态
// （Sleep 是通路重划的零成本受益者，无甄别无成帧无信封）。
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
// SleepConn — 睡眠连接句柄（shared_ptr 载体：促断标志 + 截止表 + 同步原语）。**新连接
// 新对象**：上次促断标志与旧表随旧句柄湮灭，"open 复位点"纪律结构性消亡。无外部资源
// ——默认析构即拆解（原 close no-op 的等价物）。原 mutable 家族正名：状态不再挂 const
// 会话的 this 上，const 原语改非 const 句柄天经地义。
// ============================================================
struct SleepConn
{
    using Clock = std::chrono::steady_clock;

    std::mutex m;
    std::condition_variable cv;
    bool break_ = false;                        // breakLoop → loop 退出（互斥保护）
    std::optional<Clock::time_point> deadline;  // 空 = 未起表
    qint32 intervalMs = 0;                      // 本次表长（到点回传，物尽其用）
};

// ============================================================
// SleepHandle — 睡眠协议栈具体类（四十三续 Session/Handle 合并：原 SleepSession 类消亡，
// **遗留接口全在此实现**——连接件四原语 + 协议件三裁决，一类收口；open 永不失败——
// make_shared 产全新句柄即"连接"）
//
// 无线协议、无外部资源。句柄即状态（三十三续）：上下架/promote 保活全在 Session 模板层，
// 本类零成员——四原语纯句柄操作，三裁决"无政策"申告（双向直通即终态，不是过渡态）。
//   · loop    [worker]   无表 → cv.wait 睡；有表 → wait_until 到点直进 dispatch、撤表；
//                        被 sendRaw/breakLoop 唤醒即回头重审状态。唯一退出路径是 breakLoop → 永远 clean。
//   · sendRaw [任意线程] 起 / 撤表：解出毫秒数，ms ≥ 0 起表（记 interval + 截止时刻），ms < 0 撤表；
//                        互斥保护 + notify，与 loop 天然并发安全（对齐真实会话的"发送由调用方线程直打"）。
// ============================================================
class SleepHandle final : public HandleBase<SleepParams, SleepConn>
{
public:
    using HandleBase::HandleBase; // 构造零职责（(statusBar, onData) 直达基类）

    ~SleepHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

private:
    // ══ 连接件遗留接口（四原语 [Session 声明]）══

    // 伪设备永不失败：全新句柄即全新连接状态（空占位参数不具名）。
    [[nodiscard]] std::shared_ptr<SleepConn> open(const SleepParams &) override
    {
        return std::make_shared<SleepConn>();
    }

    // [worker] 阻塞收循环：无表 → cv.wait 睡；有表 → wait_until 到点直进 dispatch（裁决
    //   派发）、撤表；被 sendRaw/breakLoop 唤醒即回头重审状态。唯一退出路径 breakLoop →
    //   永远 clean。
    [[nodiscard]] bool loop(std::shared_ptr<SleepConn> c) override
    {
        std::unique_lock lk(c->m);
        while (!c->break_)
        {
            if (!c->deadline)
            {
                c->cv.wait(lk); // 无表：睡到被 sendRaw / breakLoop 唤醒
                continue;
            }
            if (c->cv.wait_until(lk, *c->deadline) != std::cv_status::timeout)
                continue; // 中途被唤醒（改表 / 撤表 / 停）：回头重审状态
            if (!c->deadline || SleepConn::Clock::now() < *c->deadline)
                continue; // 虚假到点或表已被改：再等
            const qint32 ms = c->intervalMs;
            c->deadline.reset();
            lk.unlock();
            dispatch(SleepProtocol::encodeMs(ms)); // 到点 = 一次"采集"完成（原样递交实际时长）
            lk.lock();
        }
        return true;
    }

    // [任意线程] 打断等待。判空归此：空 = 未连接 no-op。
    void breakLoop(std::shared_ptr<SleepConn> c) const override
    {
        if (!c)
            return;
        {
            std::lock_guard lk(c->m);
            c->break_ = true;
        }
        c->cv.notify_all();
    }

    // [任意线程] 起 / 撤表原语（四十三续 send→sendRaw 改名；wire 解码与 loop 到点的编码
    // 对称；表状态互斥下改，与 loop 并发安全）。判空归此（谁解引用谁判空，喊话随判断走）：
    // 空 = 未连接，喊话 + 返 false。
    [[nodiscard]] bool sendRaw(std::shared_ptr<SleepConn> c, const QByteArray &cmd) const override
    {
        if (!c)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        const qint32 ms = SleepProtocol::decodeMs(cmd);
        {
            std::lock_guard lk(c->m);
            if (ms < 0)
                c->deadline.reset();
            else
            {
                c->intervalMs = ms;
                c->deadline = SleepConn::Clock::now() + std::chrono::milliseconds(ms);
            }
        }
        c->cv.notify_all();
        return true;
    }

    // ══ 协议件遗留接口（三裁决 [HandleBase 声明]）══

    // [主，自连槽] 联动：无事可做（伪设备无连接期初始化——空体即申告）。
    void onConnectionChanged(bool /*connected*/) override {}

    // [主] TX 裁决（"无政策"申告：直通即处理，Encode 原样 [修正案二]）。
    [[nodiscard]] TxRuling onSend(const QByteArray &cmd) const override
    {
        return {TxRuling::Encode, true, cmd};
    }

    // [worker] RX 裁决（"无政策"申告：到点帧原样 Decode 上抛——无甄别无成帧无取材）。
    [[nodiscard]] RXRuling onSink(const QByteArray &raw) override
    {
        return {RXRuling::Decode, false, raw};
    }
};

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← DeviceCore<H,M>（状态机件） ← Device<H,M>（编排+看门狗）
//     ← SleepDevice
// 词典（SleepProtocol）在型号夹 Device/Sleep/stdSleep/——跟真实设备一样的分层（睡眠的
// "协议"含词典故随型号夹；Serial/Pcap 的纯传输协议住族根）。
//
// 伪设备没有 UI 连接入口，构造即自连——联动内迁（三十四续）后一行 open()：
// 发起连接即全部（Handle 无状态化后激活即连接——三十七续；连断走 Device 代理 open/close
// [四十续，非 const handle() 出借已删]）。其余（tryLock/releaseLock/stop/start 运行、
// 看门狗兜底）全部继承自 Device<SleepHandle, int>——meta 即"等多少毫秒"（一次等待的
// 唯一事实源，命令/看门狗由 Device::start 经官邸公开 build 口就地衍生 [四十续回迁]，
// 判齐在官邸 onSink——收到点帧即成品）。
// 薄类真内容 = 自连对称 + 撤表停机命令（build 口与 onSink 留给官邸，本类仍抽象）。
// ============================================================
class SleepDevice : public Device<SleepHandle, int>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent)
    {
        open(SleepParams{}); // 构造即自连（激活即连接——Handle 无状态）
    }

    // 对称：构造自连 ↔ 析构断联（~SleepHandle 也会兜底停，但显式更清楚——此刻对象完整）。
    ~SleepDevice() override { close(); }

    // 设备级中止命令：撤表（Device::start 衍生落地，取消路径 finishRun 发它把会话
    // 的截止表撤掉——主动知识数据化后取消路径只见数据，公开虚随基类声明域走）。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override
    {
        return {SleepProtocol::encodeMs(SleepProtocol::kDisarm)};
    }
};
