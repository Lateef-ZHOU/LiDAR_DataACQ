#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <QByteArray>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include "Device/HandleBase.h" // Handle<> / DataCallback / HandleLike
#include "Device/UniqueFn.h"   // 运行词汇底座：WaitStatus / DoneFn / DeviceLock / RunSpec / Collector / RunState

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

    // 锁兜底。此时协程必已先亡（RUNManager 声明序）→ promote 空 → 静默（促调链上现挂着
    // stop 虚口，本不变量遂比先前吃紧——stop 因此非纯虚，半毁对象上退化空体而非 purecall）。
    ~DeviceBase() override { releaseLock(); }

    // 加锁：canEngage 通过则持有。按值收弱 + move 入槽，全程不保活。
    [[nodiscard]] bool tryLock(std::weak_ptr<DeviceLock> lock);

    // [主] 停止 = 打断口（验锁进门，促发 Aborted）——**签名不依赖 SpecT，故可在锁层立虚**：
    // 在跑件（RunGuard）遂能只认 DeviceBase& 收尾，零类型擦除。start 吃 RunState<SpecT> 做不到，
    // 两口形制不齐恰是语义诚实（同 Handle 四原语判例：能否具名由语义定，不由整齐定）。
    // **非纯虚**（默认空体 = 锁层本无 run 可停）：~DeviceBase 的 releaseLock 促令牌，促调链上
    // 挂着本口，纯虚打在半毁对象上即 purecall 硬崩——判例"析构兜底路径上的虚函数不得纯虚"
    // （同 runChanged 当年定案）。代价 = 派生漏覆写即静默不停机，但硬崩更不可接受。
    virtual void stop(const std::weak_ptr<DeviceLock> &) {}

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
// Device<HandleT, SpecT> — 设备模板层（双钉扣模板口 HandleLike + RunSpecLike）：锁骨架之上
// 住着**一次 run 的全部状态**（看门狗回迁——可靠性是设备内政，不出协程）：
//   · run_ [主]：optional<RunState> 单槽（状态本身 = 完成回调 DoneFn 基类 + 附着规格）——
//     **在岗 ⟺ run 进行中**（闲忙谓词即它），exchange 摘出即注销（回调与规格一件摘净）、
//     促发即交付，无独立注销仪式、无两份账；
//   · collector_ 桩：主装（start/restart 换斗、stop 清桩）、worker 喂 + **判齐 CAS 摘桩**（只
//     清"桩里还是我"，失败 = 已易主不投递——顶替 / 停止的旧斗死在 worker 侧；摘桩止喂，主线
//     程取件零竞态；CAS 一次性 ⇒ 同斗恒至多一次投递）；
//   · watchdog_ [主]：到点 = 本次尝试作废，换新斗 + 重发 + 再起表（restart）。
// 型号知识全在具体 RunSpec / Collector（命令 / 时限归规格、判齐 / 取件归收集器）——设备零型号
// 知识（见 UniqueFn.h）。
//
// 线程纪律：[主] 仅主线程；[worker] 仅 worker 线程（pcap_loop / 阻塞 read，无事件循环）。
// 斗的交接：判齐前 worker 独写（喂料），判齐即 CAS 摘桩——worker 此后不触斗，判齐前的写经
// invokeMethod 队列 happens-before 移交主线程只读取件，斗上全程单写者。表（QTimer）是 [主]
// 资产：worker 判齐后必须投递回主线程停表 + 促发，这一跳无法省。
// ============================================================
template <HandleLike HandleT, RunSpecLike SpecT>
class Device : public DeviceBase
{
    // 收集器型由规格现场衍生（makeCollector 返回型）——CollectorLike 已在 RunSpecLike 门上
    // 钉过，此处纯衍生、不复检；持具体型而非基类 Collector：造斗只能在认识具体规格处发生
    // （makeCollector 非虚——虚无值协变），且 feed 热路径靠 final 去虚化直调。remove_cvref
    // 容规格按"读口 const 返回"惯用法写返回型。
    using CollectorT = std::remove_cvref_t<decltype(std::declval<const SpecT &>().makeCollector())>;

public:
    using ParamType = typename HandleT::ParamType;
    using SpecType = SpecT; // 给 RunAwaiter 定规格形参型

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, dispatch_)
    {
        // connectionChanged(false) 只在主动断开/析构时发（瞬时掉线由 Handle 静默重连、不发
        // false；数据断流卡在重连由看门狗换斗重发兜着）。AutoConnection：worker → 主自动 queued。
        QObject::connect(&handle_, &HandleT::connectionChanged, this, &Device::onConnectionChanged);
        watchdog_.setSingleShot(true);
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::restart);
    }

    // Handle 连断代理：UI 连接按钮 → open、断开按钮 → close（与谓词 isOpen 同族词汇）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // [主] 命令组连发口：逐帧直转 handle_.send、短路失败。空表恒真、零发送（"无命令"
    // 结构性不产生下行）；表内空词由 Handle::onTX 词长裁决，不归本口。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!handle_.send(cmd))
                return false;
        return true;
    }

    // [主] 启动一次 run：锁 + 闲双门 → ① 存 run → ② 装斗 → ③ 发启动 → ④ 起表。
    // 发败不拒（发不出 ≈ 掉线瞬间）：看门狗到点 restart 重发自愈，断联级联 stop 收场。
    [[nodiscard]] bool start(RunState<SpecT> run, const std::weak_ptr<DeviceLock> &lock)
    {
        if (!canEngage(lock) || run_) // 拒收：被占 / 未连 / 正忙
            return false;
        run_.emplace(std::move(run));                                          // ① 存 run
        collector_.store(std::make_shared<CollectorT>(run_->makeCollector())); // ② 装斗
        send(run_->buildStart());                                              // ③ 发启动
        watchdog_.start(run_->timeoutMs());                                    // ④ 起表
        return true;
    }

    // [主] 停止 = 打断口（DeviceBase 虚口的落地）。撤除口径：唯打断路下发停机命令——交付是
    // 自然完成、拒收不是我们的锁段。验锁只 lockMatches 不含 isOpen（断联后拆机必须能走）：他人
    // 锁段一律无视（跨模块 kill 失效）；可反复调用（拆机各拍自幂等）——RunGuard 的"析构即撤单"
    // 正是靠这份幂等，对交付 / 取消 / 拒收回滚三条出路一视同仁。
    void stop(const std::weak_ptr<DeviceLock> &lock) override
    {
        if (!lockMatches(lock)) // 验锁：锁不对不拆机
            return;
        teardown();
    }

private:
    // [主] 拆机核心 = start 的镜像逆序（验证归公有 stop，本口直通——断联级联自断亦走此）。
    // 各拍自幂等（表已停 / 无词可发 / 桩已空 / 槽已空）→ 反复调用无害。促发在末位且状态已
    // 全清——resume 同步再入 start（协程紧接开下一个 run）安全。
    void teardown()
    {
        watchdog_.stop();                             // ① 停表     ← start ④
        if (run_)                                     // ② 停机命令 ← start ③（材料判非需否判：
            send(run_->buildStop());                  //    已拆完 = 无词可发）
        collector_.store({});                         // ③ 去斗     ← start ②
        if (const auto run = std::exchange(run_, {})) // ④ 去 run   ← start ①（摘出即注销）
            (*run)(WaitStatus::Aborted, {});          // 促发（局部 run 持过整调）
    }

    // [主·看门狗到点] 检查状态在岗（run 已结 → 静默，残留自清、表单发不再走）→ 换新斗（顶替：
    // 旧斗死于其 worker CAS 失败；已在飞的旧斗投递不拦——run 未换代，晚到即正当交付）→ 重发
    // 启动命令 → 再起表。超时重试全程不出协程。
    void restart()
    {
        if (!run_)
            return;
        collector_.store(std::make_shared<CollectorT>(run_->makeCollector())); // 换斗
        send(run_->buildStart());
        watchdog_.start(run_->timeoutMs());
    }

    // 层级不变量：加锁的前提是 Handle 已激活。
    [[nodiscard]] bool isOpen() const noexcept override { return handle_.isOpen(); }

    // [主] 断开级联槽：**先打断后解锁**——teardown 直通收本机 run（促发 Aborted，不借道令牌），
    // releaseLock 促令牌收协程当前等待（正等在别处时生效；已随促发收场则令牌亡、静默）。
    // 幂等；connected==true 不动作（Device 不自启 run）。
    void onConnectionChanged(bool connected)
    {
        if (!connected)
        {
            teardown();          // 先打断
            this->releaseLock(); // 后解锁
        }
    }

    // [worker] 裁决派发闭包（注入 handle_ 当其 onData，声明必须先于 handle_）。
    // 喂 + 判齐一口 → CAS 摘桩 → 携斗投递主线程（停表 + 促发必须回主：表是 [主] 资产）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        auto coll = collector_.load();     // 桩促取：空 = idle 丢（CAS 要可写 expected，故非 const）
        if (!coll || !coll->feed(raw))     // 喂 + 判齐一口：false = 未齐继续收
            return;
        // [worker] CAS 摘桩止喂：只清"桩里还是我"——失败 = 桩已易主（停止清桩 / 顶替换斗），本
        // 斗已废、不投递（失败路 expected 已被改写成现桩，绝不可再用）。成功即交付权独占：此后
        // worker 不再触斗（下一包见空桩即 idle），主线程取件零竞态由此奠基。
        if (!collector_.compare_exchange_strong(coll, {}))
            return;
        QMetaObject::invokeMethod(
            this,
            [this, c = std::move(coll)] // 携斗投递：帧源（CAS 一次性 ⇒ 同斗恒至多一次投递）
            {
                // [主] 无需对账：换代必隔事件——Aborted 约定 co_return（被打断的协程不原地开新
                // run），新 run 只能由后续事件发起，队列 FIFO 使在飞投递必先于它出清；故迟到投递
                // 至此 run_ 必已空，交换门即全部仲裁。（若未来编排引入同栈 stop→start，需在此重
                // 立对账。）
                watchdog_.stop();                             // 停表（迟到路表本闲，幂等）
                const QByteArray frame = c->takeFrame();      // 拿出成品（只读取件）
                if (const auto run = std::exchange(run_, {})) // 交换出来，然后发送——迟到投递静默作废
                    (*run)(WaitStatus::Ready, frame);         // 促发：成品按值参数递交
            },
            Qt::QueuedConnection);
    };

    std::optional<RunState<SpecT>> run_; // [主] 当前 run 的状态单槽：在岗 ⟺ run 进行中；exchange 摘出即注销
    std::atomic<std::shared_ptr<CollectorT>> collector_; // 桩：主装 worker 喂、判齐 CAS 摘

    QTimer watchdog_; // [主] 看门狗：单发，到点 restart（换斗重发，不促醒协程）

    // 必须是本类最后一个成员（销毁序即停机序）：~HandleT 自己 stop()（join worker），
    // 声明在最后 = 第一个亡 = worker 先 join，collector_ / dispatch_ 才随后亡——挪动本成员
    // 即重开"worker 还在跑而桩已亡"的 UAF 窗口。
    // （dispatch_ 反过来必须声明在本成员之前：ctor 要把它转交 Handle 当 onData。）
    HandleT handle_;
};

// 具体设备别名（SerialDevice / PcapDevice）连同各自的 Handle 定义在各自的 <XxxDevice.h> 里。
// （迁移中：别名第二实参改具体 XxxSpec，随官邸 Spec 族落地。）
