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
// SleepSession — 截止等待连接主体（Session<SleepParams, SleepConn>；持久对象，open 永不
// 失败——make_shared 产全新句柄即"连接"）
//
// 无线协议、无外部资源。句柄即状态（三十三续）：上下架/promote 保活全在模板层，本类
// 零成员——四原语纯句柄操作。
//   · loop  [worker]   无表 → cv.wait 睡；有表 → wait_until 到点经基类 onData_ 递交、撤表；
//                      被 send/breakLoop 唤醒即回头重审状态。唯一退出路径是 breakLoop → 永远 clean。
//   · send  [任意线程] 起 / 撤表：解出毫秒数，ms ≥ 0 起表（记 interval + 截止时刻），ms < 0 撤表；
//                      互斥保护 + notify，与 loop 天然并发安全（对齐真实会话的"发送由调用方线程直打"）。
// ============================================================
class SleepSession final : public Session<SleepParams, SleepConn>
{
    Q_OBJECT // 虚信号覆写需要元对象（moc 支持模板基类的具体派生）

public:
    using Session::Session; // (statusBar, onData) 直达基类
    using Session::send;    // 收编被原语重载遮蔽的公共 send(payload)（对仗 Handle 的 QList 皮收编）

    ~SleepSession() override { stop(); } // 析构纪律：对象完整期 join（虚原语仍在架）

signals:
    // 虚信号覆写（模板层 protected 纯虚的 moc 兑现——携参信号的参数类型属模板域，非模板
    // 基类给不了真信号，虚派发即发射 [三十五续正名复辟]；空占位参数纯凑形制）。
    void connectionChanged(bool connected, const SleepParams &params) override;

private:
    // 伪设备永不失败：全新句柄即全新连接状态（空占位参数不具名）。
    [[nodiscard]] std::shared_ptr<SleepConn> open(const SleepParams &) override
    {
        return std::make_shared<SleepConn>();
    }

    // [worker] 阻塞收循环：无表 → cv.wait 睡；有表 → wait_until 到点经基类 onData_ 递交、
    //   撤表；被 send/breakLoop 唤醒即回头重审状态。唯一退出路径 breakLoop → 永远 clean。
    [[nodiscard]] bool loop(std::shared_ptr<SleepConn> c) override
    {
        std::unique_lock lk(c->m);
        while (!c->break_)
        {
            if (!c->deadline)
            {
                c->cv.wait(lk); // 无表：睡到被 send / breakLoop 唤醒
                continue;
            }
            if (c->cv.wait_until(lk, *c->deadline) != std::cv_status::timeout)
                continue; // 中途被唤醒（改表 / 撤表 / 停）：回头重审状态
            if (!c->deadline || SleepConn::Clock::now() < *c->deadline)
                continue; // 虚假到点或表已被改：再等
            const qint32 ms = c->intervalMs;
            c->deadline.reset();
            lk.unlock();
            onData_(SleepProtocol::encodeMs(ms)); // 到点 = 一次"采集"完成（原样上抛实际时长）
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

    // [任意线程] 起 / 撤表（wire 解码与 loop 到点的编码对称；表状态互斥下改，与 loop 并发
    // 安全）。判空归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返 false。
    bool send(std::shared_ptr<SleepConn> c, const QByteArray &cmd) const override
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
};

// ============================================================
// SleepHandle — 薄句柄：HandleBase<SleepSession>（无状态栏装饰；无线协议无政策——双向
// 直通即终态，不是过渡态。三层分离后本类零信号零槽——虚信号 hack 随 Session QObject 化
// 全线消亡）
// ============================================================
class SleepHandle : public HandleBase<SleepSession>
{
public:
    // sink 自注入（绑本类私有 onSink——"让子类提供，不用额外加一层虚派发"）。
    SleepHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData), [this](const QByteArray &raw) { onSink(raw); })
    {
    }

    ~SleepHandle() override { stop(); } // 析构纪律：对象完整期 join（sink 绑本类私有函数；stop 内含 session 停机）

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口（纯虚的本族实现——"协议层要处理"的无线协议申告：直通即处理）。
    bool send(const QByteArray &cmd) const override { return doSend(cmd); }

private:
    // [主] 联动虚的本族实现：无事可做（伪设备无 UI 装饰、无连接期初始化——空体即申告）。
    void onConnectionChanged(bool /*connected*/, const SleepParams & /*params*/) override {}

    // [worker] RX 处理（sink 闭包绑定的私有非虚函数）："无政策"申告——到点帧原样上抛
    // （无甄别无成帧无取材）。
    void onSink(const QByteArray &raw) const { onData_(raw); }
};

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,M>（状态机） ← SleepDevice
// 词典（SleepProtocol）在型号夹 Device/Sleep/stdSleep/——跟真实设备一样的分层（睡眠的
// "协议"含词典故随型号夹；Serial/Pcap 的纯传输协议住族根）。
//
// 伪设备没有 UI 连接入口，构造即自连——联动内迁（三十四续）后一行 handle().start()：
// 发起连接即全部（Handle 无状态化后激活即连接——三十七续；原本类
// connect + 两级 start 的信号驱动样板整体收编基类）。其余（tryLock/releaseLock/stop/
// start 运行、看门狗兜底）全部继承自 Device<SleepHandle, int>——meta 即"等多少毫秒"
// （一次等待的唯一事实源，命令/看门狗由 RunAwaiter 经官邸公开 build 口衍生，判齐在官邸
// onSink——收到点帧即成品）。
// 薄类真内容 = 自连对称 + 撤表停机命令（build 口与 onSink 留给官邸，本类仍抽象）。
// ============================================================
class SleepDevice : public Device<SleepHandle, int>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent)
    {
        handle().start(SleepParams{}); // 构造即自连（激活即连接——Handle 无状态）
    }

    // 对称：构造自连 ↔ 析构断联（~SleepHandle 也会兜底停，但显式更清楚——此刻对象完整）。
    ~SleepDevice() override { handle().stop(); }

    // 设备级中止命令：撤表（awaiter 取材、随 start 提交落地，取消路径 finishRun 发它把会话
    // 的截止表撤掉——主动知识上交后 Device 只见数据，公开虚随基类声明域走）。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override
    {
        return {SleepProtocol::encodeMs(SleepProtocol::kDisarm)};
    }
};
