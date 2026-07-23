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
#include "Device/HandleBase.h" // Handle<> / DataCallback

// DeviceLock — 模块级排他令牌类型 = 协程的取消闭包本体（identity = shared_ptr 控制块）。
// 每帧至多一把，名下多台设备 weak 观测同一把；强份额唯一住 promise::cancel_（空 = 未持锁）。
// 放锁 = 令牌自杀：final_suspend cancel_.reset() → 全设备 weak 同时过期即空闲。
// 设备主动扔锁（断联级联 / 析构兜底）经 releaseLock promote 直调令牌，收协程当前的等待。
// 凭据以 weak_ptr<DeviceLock> 流通：存储是弱观测、比对是 owner 恒等，传递本身不保活。
using DeviceLock = std::function<void()>;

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
        (*fn)(); // 令牌即 cancel_：收协程当前的等待；令牌已亡则静默
}

// ============================================================
// Device<HandleT, MetaT, RunT> — 设备模板层：run 状态机 + I/O 通路 + 主动知识三口。
// 命令下发 / 看门狗 / 外围撤除归 RunAwaiter。RunT = 运行期参数类型（官邸申告，默认
// RunOf<MetaT>）；上交词汇恒 QByteArray，不随斗形变。
//
// 线程纪律：[主] 仅主线程；[worker] 仅 worker 线程（pcap_loop / 阻塞 read，无事件循环）。
// 通信非对称：主 → worker 走原子弱桩 run_；worker → 主 invokeMethod 投弱（递交不给 rs 续命）。
// rs 寿命即状态：promote 得活 = 收集中，空/过期 = idle；取消 = 析构（等待器亡 → rs 亡 →
// 桩自动过期，设备零参与）。worker 每包 promote 的局部强份额保活到本包处理完——
// "rs 短暂活过等待器"仅限本 feeding 期，交付侧由主线程自 promote 把门。
// ============================================================

// RunOf<MetaT> — RunState 运行体的默认形。RunT 契约：可从 shared_ptr<const MetaT> 构造；
// 自定义 RunT 归官邸申告。
template <typename MetaT>
struct RunOf
{
    explicit RunOf(std::shared_ptr<const MetaT> m) : meta(std::move(m)) {}
    const std::shared_ptr<const MetaT> meta; // 判齐参照（非空 = 等待器构造期不变量）
    QByteArray buf;                          // [仅 worker] 料斗（跨包累积官邸用；一次成形官邸闲置）
};

template <HandleLike HandleT, typename MetaT, typename RunT = RunOf<MetaT>>
class Device : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using MetaType = MetaT; // 给 RunAwaiter 反查运行参数类型

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, dispatch_)
    {
        // connectionChanged(false) 只在主动断开/析构时发（瞬时掉线由 Handle 静默重连、
        // 不发 false；数据断流卡在重连由看门狗重发兜底）。AutoConnection：worker → 主自动 queued。
        QObject::connect(&handle_, &HandleT::connectionChanged, this, &Device::onConnectionChanged);
    }

    // Handle 连断代理：UI 连接按钮 → open、断开按钮 → close（与谓词 isOpen 同族词汇）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // [主] 命令组连发口：逐帧直转 handle_.send、短路失败。空表恒真、零发送（"无命令"
    // 结构性不产生下行）；表内空词由 Handle::onTX 词长裁决，不归本口。
    // 消费者 = RunAwaiter + 官邸直发口。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!handle_.send(cmd))
                return false;
        return true;
    }

    // 一次 run 的状态，本身即回调：run（worker 数据面）+ resume_（主线程调用面）。
    // 强引用唯一住等待器（创建权亦归它，外部须具名其型故 public），设备只存弱桩。
    struct RunState
    {
        explicit RunState(std::shared_ptr<const MetaT> m) : run(std::move(m)) {}

        // [仅 worker] 运行体（判齐参照 + 料斗）。
        RunT run;

        // [仅主] 续体值槽——等待器启动成功后装填（内容 = 撤除 + 存果 + resume；
        // resume 恰一次由等待器 take 单门担保，不在本槽）。
        std::function<void(const QByteArray)> resume_;

        // [仅主] 交付口一门 = 闭包寿命封条：摘出即闭包物理消失。feeding 窗口里 rs 可短暂
        // 活过等待器，晚到交付 promote 可成功——有门则 exchange 得空短路、零 this 触碰；
        // 无门则执行存槽闭包，首行已解引用死等待器（栈上临时量，捕 this 无 weak 化通路）。
        // 空帧 = 取消/断联/拒收，非空 = 判齐成品。
        void operator()(const QByteArray frame)
        {
            if (const auto f = std::exchange(resume_, nullptr))
                f(frame);
        }
    };

    // [主] 上桩口：RunState 创建权归等待器（make_shared 持强、寿命 = 挂起期），本口只
    // 鉴权 + 存弱桩（传递零保活）。等待器先上桩后发命令——头包零丢窗，发败即析构、桩自动过期。
    [[nodiscard]] bool start(std::weak_ptr<RunState> rs, const std::weak_ptr<DeviceLock> &lock)
    {
        if (!canEngage(lock))
            return false;
        run_.store(std::move(rs));
        return true;
    }

    // 主动知识三口（实现在官邸；纯函数纪律：同 meta 同输出。消费者 = RunAwaiter）。
    [[nodiscard]] virtual QList<QByteArray> buildStartCommands(std::shared_ptr<const MetaT> meta) const = 0;
    // 停机是设备自身属性、不随 run 走，故无 meta 形参。空表 = 无停机协议，结构性不上线。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }
    // 重发节拍 ms（看门狗表长）。
    [[nodiscard]] virtual int expectedDurationMs(std::shared_ptr<const MetaT> meta) const = 0;

private:
    // [跨线程：原子] run 弱桩：promote 得活 = 收集中，空/过期 = idle。写方仅二：
    // start [主] 上桩、dispatch_ 判齐后 [worker] CAS 清桩——只清"桩里还是我"：
    // stop → 放锁 → 新 start 可整段落在 worker 单包 onRX 窗口内，盲 store({}) 会误杀
    // 新 run 的桩（数据全丢 + 看门狗静默 = 永久卡死）；CAS 失败即桩已易主，不动即正确。
    std::atomic<std::weak_ptr<RunState>> run_;

    // 层级不变量：加锁的前提是 Handle 已激活。
    [[nodiscard]] bool isOpen() const noexcept override { return handle_.isOpen(); }

    // [worker] RX 判齐口（官邸懂协议，收集/判齐）：空帧 = 未齐（继续收），非空 = 成品帧。
    // 空判恒 isEmpty（判齐成品必有料，不辨 isNull）。收 rs 原物：官邸解自己的 rs->、
    // 不重复判空（非空由 dispatch_ 的 idle 门 + 构造期不变量担保）。
    [[nodiscard]] virtual QByteArray onRX(const QByteArray &raw, std::shared_ptr<RunState> rs) = 0;

    // [主] 断开级联槽：只剩扔锁——经取消桥收协程当前等待，run 随等待器亡（哪怕在别的设备上）。
    // 幂等；connected==true 不动作（Device 不自启 run）。
    void onConnectionChanged(bool connected)
    {
        if (!connected)
            this->releaseLock();
    }

    // [worker] 裁决派发闭包（注入 handle_ 当其 onData，声明必须先于 handle_）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        const std::shared_ptr<RunState> rs = run_.load().lock(); // promote 观测：空/过期 = idle 丢
        if (!rs)
            return;
        const QByteArray frame = onRX(raw, rs); // 空 = 未齐 / 非空 = 齐
        if (frame.isEmpty())
            return;
        std::weak_ptr<RunState> expected{rs};       // 先摘桩止喂，后投递
        run_.compare_exchange_strong(expected, {}); // 只清"桩里还是我"（见 run_ 注）
        QMetaObject::invokeMethod(
            this, [w = std::weak_ptr<RunState>(rs), frame] // 投弱：等待器亡则主线程 promote 必败静默
            {
                if (const auto live = w.lock())
                    (*live)(frame); // 交付即恢复
            },
            Qt::QueuedConnection);
    };

    // 必须是本类最后一个成员（销毁序即停机序）：~HandleT 自己 stop()（join worker），
    // 声明在最后 = 第一个亡 = worker 先 join，run_ / dispatch_ 才随后亡——挪动本成员
    // 即重开"worker 还在跑而 run_ 已亡"的 UAF 窗口。
    HandleT handle_;
};

// 具体设备别名（SerialDevice / PcapDevice）连同各自的 Handle 定义在各自的 <XxxDevice.h> 里。
