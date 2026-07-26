#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>
#include <QByteArray>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include "Device/HandleBase.h" // Handle<> / DataCallback / HandleLike
#include "Device/UniqueFn.h"   // 运行词汇底座：WakeFn / RunSpec / Collector / RunWake / RunWakeLike / DeviceLock

// 锁令牌 DeviceLock（小类住 UniqueFn.h：持等待器现造的取消 lambda，operator() = 调它 = 打断当前
// 挂起的等待）：每帧至多一把，名下多台设备 weak 观测同一把；强份额唯一住 promise::lock_（空 = 未
// 持锁）。放锁 = 令牌自杀：final_suspend lock_.reset() → 全设备 weak 同时过期即空闲。
// 设备主动扔锁（断联级联 / 析构兜底）经 releaseLock promote 促调令牌，收协程当前的等待。
// 凭据以 weak_ptr<DeviceLock> 流通：存储是弱观测、比对是 owner 恒等，传递本身不保活。

// DeviceBase — 设备非模板基类：锁层骨架 + identity 鉴权。
// 模板无关的锁职责收在这；"下级是否就绪"以私有虚 isOpen 下放模板层。
// 承载 QObject（invokeMethod / connect 靠它），无自有信号故不需 Q_OBJECT。
// 鉴权口径：lockMatches(p) = 空闲 OR 锁匹配，叠加 isOpen = canEngage——
// 空闲时任何锁（含 null）都过；被 A 占用时 B（或 null）过不了，跨模块 kill 天然失效。
class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 锁兜底（零虚调用）。此时协程必已先亡（RUNManager 声明序）→ promote 空 → 静默。
    ~DeviceBase() override { releaseLock(); }

    // 加锁：canEngage 通过则持有。按值收弱 + move 入槽，全程不保活。
    [[nodiscard]] bool tryLock(std::weak_ptr<DeviceLock> lock);

protected:
    // 归还锁（无验证）：设备自己扔锁时走它（断开级联 / ~DeviceBase 兜底）。
    void releaseLock() noexcept;

    // 唯一 protected 数据成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

    // 锁谓词：空闲（expired 即空闲——持有者猝死的兜底）或 owner 恒等。
    // C++20 无 owner_equal，双 owner_before 否定即标准拼写；空 weak 无控制块：
    // 空闲槽对任何来者恒过（expired 短路），活槽对空来者恒拒（owner 必不等）。
    [[nodiscard]] bool lockMatches(const std::weak_ptr<DeviceLock> &p) const noexcept
    {
        return lock_.expired() || (!lock_.owner_before(p) && !p.owner_before(lock_));
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与 Device::start 用。
    [[nodiscard]] bool canEngage(const std::weak_ptr<DeviceLock> &p) const noexcept
    {
        return lockMatches(p) && isOpen();
    }

private:
    // 下级就绪谓词，模板层实现（→ handle_.isOpen）。层级不变量：上级加锁的前提是下级已激活。
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    std::weak_ptr<DeviceLock> lock_; // 弱锁（identity 鉴权；绝不对外泄露）
};

inline bool DeviceBase::tryLock(std::weak_ptr<DeviceLock> lock)
{
    if (!canEngage(lock))
        return false;
    lock_ = std::move(lock);
    return true;
}

inline void DeviceBase::releaseLock() noexcept
{
    const auto lock = std::exchange(lock_, {}); // 摘出即防重入
    if (const auto fn = lock.lock())
        (*fn)(); // 调令牌即取消：收协程当前的等待；令牌已亡则静默
}

// ============================================================
// Device<HandleT, RunWakeT> — 设备模板层（双钉扣模板口 HandleLike + RunWakeLike）：锁骨架
// 之上只剩 run 弱桩 + I/O 通路。型号知识全在具体 RunSpec / Collector（命令 / 时限归规格、判齐 /
// 掏帧归收集器，经 RunWake 静态直达）——设备零型号知识（见 UniqueFn.h）。
//
// 线程纪律：[主] 仅主线程；[worker] 仅 worker 线程（pcap_loop / 阻塞 read，无事件循环）。
// 通信非对称：主 → worker 走原子弱桩 run_；worker → 主 invokeMethod 投弱——在主线程掏帧
// （RunWake 的 collector 可见，takeFrame 摘桩后归主线程独占）经派发 (*it)(Ready, frame) 塞回
// 等待器。wake 寿命即状态：promote 得活 = 收集中，空/过期 = idle；取消 = 析构（等待器亡 →
// wake 亡 → 桩自动过期，设备零参与）。
// ============================================================
template <HandleLike HandleT, RunWakeLike RunWakeT>
class Device : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using RunWakeType = RunWakeT; // 设备导出运行态句柄型（RunAwaiter 静态校验其 spec 收集器型匹配）

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, dispatch_)
    {
        // connectionChanged(false) 只在主动断开/析构时发（瞬时掉线由 Handle 静默重连、
        // 不发 false；数据断流卡在重连由等待器超时 + 协程重来一轮兜底）。AutoConnection：worker → 主自动 queued。
        QObject::connect(&handle_, &HandleT::connectionChanged, this, &Device::onConnectionChanged);
    }

    // Handle 连断代理：UI 连接按钮 → open、断开按钮 → close（与谓词 isOpen 同族词汇）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // [主] 命令组连发口：逐帧直转 handle_.send、短路失败。空表恒真、零发送（"无命令"
    // 结构性不产生下行）；表内空词由 Handle::onTX 词长裁决，不归本口。
    // 消费者 = RunAwaiter（spec 的 buildStart/buildStop 衍生物）+ 官邸直发口。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!handle_.send(cmd))
                return false;
        return true;
    }

    // [主] 上桩口：RunWake 创建权归等待器（make_shared 持强、寿命 = 挂起期），本口只鉴权 +
    // 存弱桩（传递零保活）。等待器先上桩后发命令——头包零丢窗，发败即析构、桩自动过期。
    [[nodiscard]] bool start(std::weak_ptr<RunWakeT> wake, const std::weak_ptr<DeviceLock> &lock)
    {
        if (!canEngage(lock))
            return false;
        run_.store(std::move(wake));
        return true;
    }

private:
    // [跨线程：原子] run 弱桩：promote 得活 = 收集中，空/过期 = idle。写方仅二：
    // start [主] 上桩、dispatch_ 判齐后 [worker] CAS 清桩——只清"桩里还是我"：
    // stop → 放锁 → 新 start 可整段落在 worker 单包窗口内，盲 store({}) 会误杀新 run 的
    // 桩；CAS 失败即桩已易主，不动即正确（本 run 被顶替，投递亦随之免——见 dispatch_）。
    std::atomic<std::weak_ptr<RunWakeT>> run_;

    // 层级不变量：加锁的前提是 Handle 已激活。
    [[nodiscard]] bool isOpen() const noexcept override { return handle_.isOpen(); }

    // [主] 断开级联槽：只剩扔锁——经取消桥收协程当前等待，run 随等待器亡（哪怕在别的设备上）。
    // 幂等；connected==true 不动作（Device 不自启 run）。
    void onConnectionChanged(bool connected)
    {
        if (!connected)
            this->releaseLock();
    }

    // [worker] 裁决派发闭包（注入 handle_ 当其 onData，声明必须先于 handle_）。
    // 先销强后投递：强份额囚于块内、块尾即销——投递可见时 worker 份额必已归零，旧 rs 的
    // 死期与等待器份额严格同步（晚到促调 promote 必败）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        std::weak_ptr<RunWakeT> expected = run_.load(); // 弱桩一取两用：促升源 + CAS expected
        {
            const std::shared_ptr<RunWakeT> rw = expected.lock(); // promote 观测：空/过期 = idle 丢
            if (!rw)
                return;
            if (!rw->feed(raw)) // 喂 + 判齐（非虚直调，热路径返简单 bool）：false = 未齐继续收
                return;
        } // ← 块尾销强：份额不过投递点
        if (!run_.compare_exchange_strong(expected, {})) // 摘桩止喂，只清"桩里还是我"（见 run_ 注）
            return; // 失败 = 桩已易主（本 run 被顶替）：不投递——CAS 失败已把 expected 改写成新桩，绝不可再用
        QMetaObject::invokeMethod(
            this, [w = std::move(expected)] // 投弱：主线程掏帧 + 派发（摘桩后 collector 归主线程独占）
            {
                if (const auto live = w.lock())
                {
                    auto frame = live->takeFrame();                          // [主] 掏成品（摘桩后独占）
                    (*live)(WaitStatus::Ready, std::move(frame));            // 到货 + 唤醒（one-shot 门在派发 lambda）
                }
            },
            Qt::QueuedConnection);
    };

    // 必须是本类最后一个成员（销毁序即停机序）：~HandleT 自己 stop()（join worker），
    // 声明在最后 = 第一个亡 = worker 先 join，run_ / dispatch_ 才随后亡——挪动本成员
    // 即重开"worker 还在跑而 run_ 已亡"的 UAF 窗口。
    // （dispatch_ 反过来必须声明在本成员之前：ctor 要把它转交 Handle 当 onData。）
    HandleT handle_;
};

// 具体设备别名（SerialDevice / PcapDevice）连同各自的 Handle 定义在各自的 <XxxDevice.h> 里。
// （迁移中：别名第二实参改具体 RunWake<XxxSpec>，随官邸 Spec 族落地。）
