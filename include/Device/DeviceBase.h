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
#include "Device/RunBase.h"    // 运行词汇底座：DoneFn / DeviceLock / RunSpec / Collector / RunState

// 锁令牌 DeviceLock（小类住 RunBase.h：持等待器现造的取消 lambda，operator() = 调它 = 打断当前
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
    [[nodiscard]] bool tryLock(std::weak_ptr<const DeviceLock> lock);

    // [主] 停止 = 打断口（验锁进门，交空斗促发 = 没成）——**签名不依赖 SpecT，故可在锁层立虚**：
    // 在跑件（RunItem）遂能只认 DeviceBase * 收尾，零类型擦除。start 吃 RunState<SpecT> 做不到，
    // 两口形制不齐恰是语义诚实（同 Handle 四原语判例：能否具名由语义定，不由整齐定）。
    // start 侧的对称手段是**构造期模板擦除**（RunItem，见本文件尾：模板 ctor 把 (DeviceT &,
    // SpecT) 收进无名闭包，出口只剩 DeviceBase *）。两种擦除手段不同源是语义使然：虚口是**设备
    // 自己的能力**（谁都能停我），闭包擦除是**下单件的建造术**（把型号收进一次性的启动闭包）。
    // **非纯虚**（默认空体 = 锁层本无 run 可停）：~DeviceBase 的 releaseLock 促令牌，促调链上
    // 挂着本口，纯虚打在半毁对象上即 purecall 硬崩——判例"析构兜底路径上的虚函数不得纯虚"
    // （同 runChanged 当年定案）。代价 = 派生漏覆写即静默不停机，但硬崩更不可接受。
    virtual void stop(const std::weak_ptr<const DeviceLock> &) {}

protected:
    // 归还锁（无验证）：设备自己扔锁时走它（断开级联 / ~DeviceBase 兜底）。
    void releaseLock() noexcept;

    // 唯一 protected 数据成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

    // 锁谓词：空闲（expired 即空闲——持有者猝死的兜底）或 owner 恒等。
    // C++20 无 owner_equal，双 owner_before 否定即标准拼写；空 weak 无控制块：
    // 空闲槽对任何来者恒过（expired 短路），活槽对空来者恒拒（owner 必不等）。
    [[nodiscard]] bool lockMatches(const std::weak_ptr<const DeviceLock> &p) const noexcept
    {
        return lock_.expired() || (!lock_.owner_before(p) && !p.owner_before(lock_));
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与 Device::start 用。
    [[nodiscard]] bool canEngage(const std::weak_ptr<const DeviceLock> &p) const noexcept
    {
        return lockMatches(p) && isOpen();
    }

private:
    // 下级就绪谓词，模板层实现（→ handle_.isOpen）。层级不变量：上级加锁的前提是下级已激活。
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    // 弱锁（identity 鉴权；绝不对外泄露）。**const 指向物是设计**：本层只需比对身份与摇铃，
    // 换弹权归协程（唯一持非 const 份额者），故这里 promote 出来也换不了弹——见 DeviceLock 类注。
    std::weak_ptr<const DeviceLock> lock_;
};

inline bool DeviceBase::tryLock(std::weak_ptr<const DeviceLock> lock)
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
        fn->ring(); // 摇令牌即取消：收协程当前的等待；令牌已亡则静默
}

// ============================================================
// Device<HandleT, SpecT> — 设备模板层（双钉扣模板口 HandleLike + RunSpecLike）：锁骨架之上
// 住着**一次 run 的全部状态**（看门狗回迁——可靠性是设备内政，不出协程）：
//   · run_ [主]：optional<RunState> 单槽（状态本身 = 完成回调 DoneFn 基类 + 附着规格）——
//     **在岗 ⟺ run 进行中**（闲忙谓词即它），exchange 摘出即注销（回调与规格一件摘净）、
//     促发即交付，无独立注销仪式、无两份账；
//   · collector_ 桩：主装（start/restart 换斗、stop 清桩）、worker 喂 + **判齐 CAS 摘桩**（只
//     清"桩里还是我"，失败 = 已易主不投递——顶替 / 停止的旧斗死在 worker 侧；摘桩止喂，主线
//     程只读零竞态；CAS 一次性 ⇒ 同斗恒至多一次投递）；
//   · watchdog_ [主]：到点 = 本次尝试作废，换新斗 + 重发 + 再起表（restart）。
// 型号知识全在具体 RunSpec / Collector（命令 / 时限归规格、判齐 / 攒料归收集器）——设备零型号
// 知识（见 RunBase.h）；**成品形制亦然**：交付递的是斗份额本身，成品什么形制、怎么取，归具
// 体收集器自定读口与使用端，机制层不认识任何成品类型。
//
// 线程纪律：[主] 仅主线程；[worker] 仅 worker 线程（pcap_loop / 阻塞 read，无事件循环）。
// 斗的交接：判齐前 worker 独写（喂料），判齐即 CAS 摘桩——worker 此后不触斗，判齐前的写经
// invokeMethod 队列 happens-before 移交主线程只读，斗上全程单写者。表（QTimer）是 [主]
// 资产：worker 判齐后必须投递回主线程停表 + 促发，这一跳无法省。
// ============================================================
template <HandleLike HandleT, RunSpecLike SpecT>
class Device : public DeviceBase
{
    // 收集器型直接取自规格公布的别名（规格继承 RunSpec<收集器型> 时即钉死，见 RunBase.h）——
    // 无需 decltype 反推，也无需在此复检"是不是 Collector 后续"：那是 RunSpec 模板头的事。
    // 持具体型而非基类 Collector：造斗只能在认识具体规格处发生，且 feed 热路径靠 final 去虚化
    // 直调（makeCollector 虽是虚口，此处经 SpecT 值对象直调，非多态派发）。
    using CollectorT = typename SpecT::CollectorType;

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
    [[nodiscard]] bool start(RunState<SpecT> run, const std::weak_ptr<const DeviceLock> &lock)
    {
        if (!canEngage(lock) || run_) // 拒收：被占 / 未连 / 正忙
            return false;
        run_.emplace(std::move(run)); // ① 存 run
        restart();                    // ②③④ 装斗 + 发启动 + 起表（与看门狗到点同一套动作）
        return true;
    }

    // [主] 停止 = 打断口（DeviceBase 虚口的落地）。撤除口径：唯打断路下发停机命令——交付是
    // 自然完成、拒收不是我们的锁段。验锁只 lockMatches 不含 isOpen（断联后拆机必须能走）：他人
    // 锁段一律无视（跨模块 kill 失效）；可反复调用（拆机各拍自幂等）——RunItem 的"撤单"
    // 正是靠这份幂等，对交付 / 取消 / 拒收回滚三条出路一视同仁。
    void stop(const std::weak_ptr<const DeviceLock> &lock) override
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
            send(run_->spec.buildStop());             //    已拆完 = 无词可发）
        collector_.store({});                         // ③ 去斗     ← start ②
        if (const auto run = takeRun())   // ④ 去 run   ← start ①（摘出即注销）
            run->done({});                // 促发：**空斗 = 没成**（局部 run 持过整调）
    }

    // [主] 摘 run = 注销（两员一件摘净）：在岗则交出，不在岗则交空。
    // **不用 std::exchange**：那要求 optional 可赋值，而规格按两态封门纪律常是态①（const /
    // 引用成员把两扇赋值门自动焊死——HfnlSpec 持 const meta + 处理器引用即是），机制层不该
    // 反过来逼型号侧开赋值门。移动构造 + reset 只要求"可移动构造"，态① 恰恰满足。
    // 陷阱：**被移走的 optional 仍是 engaged 的**（移动的是里面的值，不是在岗位），故 reset()
    // 不可省——它才是"注销"这一拍。
    [[nodiscard]] std::optional<RunState<SpecT>> takeRun()
    {
        if (!run_)
            return {};
        std::optional<RunState<SpecT>> out(std::move(*run_));
        run_.reset();
        return out;
    }

    // [主·看门狗到点] 检查状态在岗（run 已结 → 静默，残留自清、表单发不再走）→ 换新斗（顶替：
    // 旧斗死于其 worker CAS 失败；已在飞的旧斗投递不拦——run 未换代，晚到即正当交付）→ 重发
    // 启动命令 → 再起表。超时重试全程不出协程。
    void restart()
    {
        if (!run_)
            return;
        collector_.store(std::make_shared<CollectorT>(run_->spec.makeCollector())); // 换斗
        send(run_->spec.buildStart());
        // 起表——**非正时限即不设表**（NoWatchdogMs，见 RunBase.h）：结构上没有终点的 run
        // （连续运动）不存在"卡住"，起了表只会周期性停机重发。不起表 ⇒ restart 不再被触发，
        // 本次 run 的唯一出路是取消 / 断联级联，正是那类 run 的语义。
        if (const int ms = run_->spec.timeoutMs(); ms > 0)
            watchdog_.start(ms);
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

    // [worker] **常态化进料挂钩**（NVI 可变点：私有虚，默认空体）——与 run 无关，流上每一口
    // 都过，**有没有斗都照跑**。设立理由：斗只在 run 期间存在（`collector_` 空则下面一行就
    // 返回），而某些型号侧需求是常态的——云台的实时角度回显就是：它不该只在采集期间才有。
    // 那类需求从前寄生在收集器里（SqafCollector 曾持状态栏、在 feed 里刷），既是层序倒置，
    // 也让"常态"实际上变成了"仅 run 期间"。
    // **与 onCollected 是两个灶**：本口是"每一口都看一眼"的旁路观察（型号侧自备所需的少量
    // 状态），onCollected 是"斗收齐了"的成品消费——同一份数据各处理各的，互不借道。
    // 住模板层而非 DeviceBase：签名虽不吃 SpecT，但 dispatch_ 在本层，而**私有虚不可被派生
    // 类调用**（NVI 的可变点全私有虚，见纪律）——放 DeviceBase 就得开成 protected 虚，那既
    // 破 NVI 也破"protected 只放 const 数据"。同层声明同层调用，两条纪律都不必让步。
    virtual void onStream(const QByteArray &) {}

    // **[主]** 交付当场的**型号侧消费挂钩**（NVI 可变点：私有虚，默认空体——多数型号无就地
    // 消费需求）。收集器是"一次尝试的数据侧"，**不该认识型号的消费者**（处理器 / 落盘 / 图表
    // 那些）——那是上层的事；斗只管攒料判齐，收齐了由本层派发给官邸，官邸再去喂自己的消费者。
    // 层序遂是"官邸喂处理器"，不是"处理器被塞进斗里"。
    // 递的是**份额不是引用**（代客解引用禁令：判空 / 取材全归官邸自解，同 Handle::onRX 的形制）。
    //
    // **两件一起递：斗 + 本 run 的规格**（2026-09-05）。分工是"参数归规格、产物归收集器"：
    // 落盘会话标签 / 风廓线相位那些是 **per-run 参数**，一次 run 只有一份，住 const 的规格里；
    // 帧时刻、帧字节那些是 **per-attempt 产物**，随斗生随斗亡。从前两者被焊进一个 AcqMeta，
    // 由规格值拷进每一只斗当乘客带下来——那份 meta 在 feed 里**一个字段都不被读**，纯属过路，
    // 且为了给 frameTime 盖章还逼得整个"参数对象"不能是 const。拆开后斗只装自己产出的东西。
    //
    // **线程 [主]，且排在 CAS 摘桩与 takeRun 之后**（本口曾在 [worker]、排在 CAS 之前）。改因
    // 有二：① 规格住 run_（[主] 成员），worker 读它是数据竞态；② 旧位置使**迟到斗照样被消费
    // 一次**——看门狗换斗后旧斗晚到时，同一 phase 的波束会被处理器**重复累积**，若那帧是
    // Last 就触发两次反演、两次落盘、两列风羽。挪到 takeRun 之后即"只消费交付得出去的帧"，
    // 那条重复随之消失。**代价（刻意接受）**：看门狗换斗时晚到的那一帧真数据被丢弃。
    // 与 onStream 遂**不再同线程**：那口仍是 [worker] 常态旁路，本口是 [主] 成品消费。
    virtual void onCollected(const std::shared_ptr<const CollectorT> &, const SpecT &) {}

    // [worker] 裁决派发闭包（注入 handle_ 当其 onData，声明必须先于 handle_）。
    // 常态旁路 → 喂 + 判齐一口 → CAS 摘桩 → 携斗投递主线程（停表 + 型号侧消费 + 促发全在
    // 主线程：表是 [主] 资产，规格也住 [主] 的 run_）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        onStream(raw);                     // ① 常态旁路：先于闲忙门，无斗也照跑
        auto coll = collector_.load();     // 桩促取：空 = idle 丢（CAS 要可写 expected，故非 const）
        if (!coll || !coll->feed(raw))     // 喂 + 判齐一口：false = 未齐继续收
            return;
        // [worker] CAS 摘桩止喂：只清"桩里还是我"——失败 = 桩已易主（停止清桩 / 顶替换斗），本
        // 斗已废、不投递（失败路 expected 已被改写成现桩，绝不可再用）。成功即交付权独占：此后
        // worker 不再触斗（下一包见空桩即 idle），份额上行后使用端只读零竞态由此奠基。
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
                watchdog_.stop();               // 停表（迟到路表本闲，幂等）
                if (const auto run = takeRun()) // 摘出来，然后消费+发送——迟到投递静默作废
                {
                    // 先消费后促发：done 会**同步**恢复协程，协程可能就地开下一个 run；先把
                    // 本帧交给型号侧，帧的处理遂恒排在下一个 run 之前。run 是局部 optional，
                    // 两调期间规格必活（促发后本作用域即散，官邸若要留须自拷，见其 onCollected）。
                    onCollected(c, run->spec); // 型号侧消费：斗份额 + 本 run 的规格
                    run->done(c);              // 促发：**斗份额**原物递交（零解引用）
                }
            },
            Qt::QueuedConnection);
    };

    std::optional<RunState<SpecT>> run_; // [主] 当前 run 的状态单槽：在岗 ⟺ run 进行中；takeRun 摘出即注销
    std::atomic<std::shared_ptr<CollectorT>> collector_; // 桩：主装 worker 喂、判齐 CAS 摘

    QTimer watchdog_; // [主] 看门狗：单发，到点 restart（换斗重发，不促醒协程）

    // 必须是本类最后一个成员（销毁序即停机序）：~HandleT 自己 stop()（join worker），
    // 声明在最后 = 第一个亡 = worker 先 join，collector_ / dispatch_ 才随后亡——挪动本成员
    // 即重开"worker 还在跑而桩已亡"的 UAF 窗口。
    // （dispatch_ 反过来必须声明在本成员之前：ctor 要把它转交 Handle 当 onData。）
    HandleT handle_;
};

// 具体设备（官邸 final 子类 HfnlDevice / SqafDevice）连同各自的 Handle / 族级词汇定义在
// 各自的 <XxxDevice.h> 里；族根别名已退役（模板层按型号规格参数化，族基不可用于启动 run）。

// ============================================================
// RunItem — 一次 run 的**句柄**，**由协程体自己具名持有**（不再住等待器肚子里）：
//   RunItem run{daq, daq.makeSpec(meta)};            // ① 装订：型号在此，就地擦除
//   if (!co_await RunAwaiter(run)) co_return false;  // ② 启动 + 等待（令牌在此）
//   if (auto c = std::dynamic_pointer_cast<const XxxCollector>(run.result())) ... // ③ 按名取材
// **本件是一枚纯粹的类型擦除件**——没有政策、没有状态机、没有标志位，两个公开动作都是转发：
//   · **start**：模板 ctor 把 (DeviceT &, SpecT) 收进无名闭包，出口只剩非模板词汇
//     （DoneFn / weak lock）。收不收由设备定，本件不预判、不记录；
//   · **stop**：无条件照办。**"该不该停"不归本件**，那是编排层的政策（见 ~RunAwaiter：
//     无账者才叫停）。
// 外加**一个寄存槽**（result_）：它**语义上不属于本件**，是编排层的账——挂在这儿的唯一理由
// 是不想再开一份与名单平行的结果表（那正是四十九裁刚删掉的形状）。本件只提供**存放处与
// 出入口**（store / result），对槽里的东西零读、零判、零依赖，连存都不是它主动干的：
// 存的是账主（等待器的铃），读的、判的、按它决定停不停的也都是账主。
// 为什么装订与启动分两拍：启动要两样东西，而它们**在两个时刻才齐**——型号只有构造期的调用点
// 有，令牌只有挂起期的 promise 有。本件的闭包就是把型号从前一刻搬到后一刻的载体。
// **住协程帧带来的三件好处**（原先住 vector<optional<RunItem>> 时都不成立）：
//   · 等待器遂收同质名单（RunItem &...），拍平变参那套（对数 /2、成对交替钉扣、完美转发、
//     index_sequence 展开）**整套消失**——它与 TryLock 从此同形；
//   · 铃不必再捕等待器：名单（帧上具名局部量的地址表）以 shared 份额在等待器与诸铃间共持，
//     本体**活得比一切铃久**，铃 promote 到就地遍历判齐；
//     "本器正在析构"的 detached_ 防护随之无的放矢（析构的是等待器，不是诸单）；
//   · 结果按名取，不再靠"下单序 = 结果序"对号入座。
// **独占一次设备运行期**：四扇门（拷贝 / 移动 × 构造 / 赋值）全 delete——具名局部量本就不搬家。
// **不自带 RAII**：启动权只在 RunAwaiter 手上（start 仅由其 onSuspend 调），而它的析构必定逐单
// 过一遍（它是 co_await 全表达式的临时量，析构必早于协程的下一条语句）——每一单都有人管。再加
// 一层析构兜底反而有害：已交付的单会在作用域退出时被再停一次，那一停若撞上协程刚起的新 run
// 就是**停错对象**。
// ============================================================
class RunItem final
{
public:

    // 装订：设备与规格同在此刻收进两支闭包，出口只剩非模板词汇。两支**同形**——都捕设备、都在
    // 调用期收令牌，差别只在 start_ 另捕了规格（它的型只有此处认得，故只能捕获、不能当形参：
    // 形参表必须是非模板词汇）并多收一个完成回调。完成回调与令牌此刻皆未知，故延迟到 start
    // 才合铸 RunState。
    // 注：stop 本是 DeviceBase 的虚口（不吃 SpecT，无须擦除），故 stop_ 严格说是层转发皮，
    // 存个 DeviceBase& 直调亦可；留着是为两口读起来是一对。捕的是构造期就有的设备引用，单指针
    // 捕获走 std::function 的小对象缓冲，不额外分配。
    template <typename DeviceT>
    RunItem(DeviceT &dev, typename DeviceT::SpecType spec)
        : start_([&dev, spec = std::move(spec)](DoneFn done, const std::weak_ptr<const DeviceLock> &lock)
                 { return dev.start({spec, std::move(done)}, lock); }), // 规格**拷贝**下发：闭包可重入
          stop_([&dev](const std::weak_ptr<const DeviceLock> &lock) { dev.stop(lock); })
    {
    }

    RunItem(const RunItem &) = delete;
    RunItem(RunItem &&) = delete;
    RunItem &operator=(const RunItem &) = delete;
    RunItem &operator=(RunItem &&) = delete;

    // 撤单 [主]：摘出在跑权 + 停机。**幂等由 exchange 结构化**，不倚赖 Device::stop 自身的
    // 幂等（虽然它也幂等）。两个调用点，主次分明：
    //   · ~RunAwaiter —— **正路**："谁发出去的谁收"（启动是它调的）。且它是 co_await 全表达式
    //     的临时量、析构必早于协程的下一条语句 ⇒ 保住"设备停机先于协程下一步"这条时序；
    //   · ~RunItem —— **兜底**：本件从未被 await（或 await 完仍留在作用域里）时的最终收口。
    // **兜底路上恒无活铃**，故析构顺序无须操心：诸单是协程帧上的具名局部量，逆序析构，若它们
    // 在作用域退出时"还在跑"，先亡者的铃会去遍历名单读后亡者的账——而后亡者尚在，**但先亡者
    // 稍后就成了别人的悬空读**。这条路走不到，因为 ~RunAwaiter 在 co_await 全表达式结束时就
    // 把全员撤了，**而那一刻诸单个个健在**（它们不归等待器所有）；等作用域退出，各单 dev_ 早
    // 已为空、revoke 全是 no-op，一支铃都不会响。撤单归等待器这条安排遂不只是"谁发出去的谁
    // 收"的对称美学，它同时是这条不变量的守卫——别把它挪进 ~RunItem。
    // 撤单：**判据是账，不是标志位**——有 result 必已收场（设备交付即自行拆机），无 result 则
    // "可能还在跑、也可能早停了"，一律再停一次。这是一笔自觉的取舍：**热路径**（正常交付）一个
    // if 就走完；**冷路径**多停一次的代价只是 Device 再做一遍判断，而它本就幂等、验锁、防重入。
    // 用降低冷路径判断精度，换掉一个需要处处同步的在跑标志位。
    //   · 未启动 / 已被拒 → lock_ 是空 → 设备侧"活槽对空来者恒拒"，no-op；
    //   · 在跑 → 真令牌 → 验锁通过 → 拆机；
    //   · 设备被别人锁着 → owner 不等 → 拒收（跨模块 kill 天然失效）；
    //   · 已停但没数据（打断 / 断联）→ 再停一次，各拍自幂等。
    // **不拿 lock_ 当判据**：令牌可以是空的——无锁启动（设备空闲时 lockMatches 靠 expired 短路
    // 放行）是测试场景要保留的能力，而空令牌区分不出"没启动"与"启动了但没锁"。
    // exchange 掉令牌是**唯一**的额外动作，且不是判据：它保证同一枚令牌不被出示第二次。否则
    // 一个被打断（result 恒空）的单会反复出示真令牌，万一它比同设备上的下一单晚死，就会把
    // 那单**停错**——逆序析构使之在正常写法下不可达，但一个 exchange 就能让它结构性不成立。
    // 停机 [主]：**无条件、听令即办**——"该不该停"是编排层的政策，不归本件（见 ~RunAwaiter：
    // 无账者才叫停）。本件只保证两件事：真停得了，且各拍自幂等（Device::stop 验锁 + 防重入）。
    // 令牌由**叫停者出示**（本件不留存：一帧一枚的东西归收到它的等待器持，每单各存一份既
    // 冗余、又逼 start 去写一次成员）。未启动 / 已被拒时照样安全——设备侧验锁自会拒收或空转
    // （Device::stop 幂等 + 防重入）。
    void stop(const std::weak_ptr<const DeviceLock> &lock) const { stop_(lock); }

    // 启动 [主]：**与 stop 对称——一句转发，零判断、零记账**。返回是否收下（false = 拒收：
    // 被占 / 未连 / 正忙），收不收由设备定，本件不预判也不留痕。
    // **无"一次性"门**：那本是为防"二次调用递进一个 moved-from 的规格"，而规格现已改为**拷贝**
    // 下发（见 ctor），闭包遂可重入——重复 await 同一单只是再启一次，成不成照旧归设备的闲忙门
    // 裁决。代价是规格陪本件活到析构、每次启动多一次拷贝，皆可忽略（小值类，COW 字段浅拷）。
    // 回调**原样透传**，本件不包装、不加料：它连份额都不碰一下。曾给它套过一层"顺手把份额
    // 投进寄存槽"的皮，那是把槽当成了本件的账——槽是编排层的（见下），**账主自己写自己的账**
    // 才对，本件插手反倒多此一举。
    [[nodiscard]] bool start(DoneFn done, const std::weak_ptr<const DeviceLock> &lock)
    {
        return start_(std::move(done), lock);
    }

    // 递份额原物（判空 / 下行转型 / 取材归使用端）。
    // 寄存槽的存 / 取两口。**槽里的东西不属于本件**：那是编排层的账，挂这儿只为免掉一份与名单
    // 平行的结果表。本件对它零读、零判、零依赖——只提供存放处与出入口：
    //   · store [主]：账主（等待器的铃）把设备交来的份额存进来；
    //   · result [主]：出借给协程面——等待器据以判齐与决定停不停，使用端据以按名取材（下行
    //     转型到具体收集器自取）。本件自己两口都不调。
    void store(std::shared_ptr<const Collector> c) { result_ = std::move(c); }
    [[nodiscard]] const std::shared_ptr<const Collector> &result() const noexcept { return result_; }

private:
    // 两支擦除闭包，**构造期定死、终身不换手**（const 再钉一道；四扇门本已 delete）。
    // start_ 是**唯一**能把"具体设备型 + 具体规格型"运到非模板签名后面的载体：Device::start 吃
    // RunState<SpecT>，做不成 DeviceBase 虚口；而 RunSpec 自今日模板化（吃收集器型）后连共同
    // 基类都没有，"虚口收 RunSpecBase& 再下行转型"那条路也断了。stop_ 则是对称的一支。
    // **不存令牌**：那是一帧一枚的东西，归收到它的等待器持（每单各存一份既冗余，又逼 start
    // 去写一次成员，本件也就不再是"构造后不变"了）。叫停时由叫停者出示。
    const std::function<bool(DoneFn, const std::weak_ptr<const DeviceLock> &)> start_;
    const std::function<void(const std::weak_ptr<const DeviceLock> &)> stop_;
    // [仅主] **编排层的账，寄存于此**（语义上不属本件；挂这儿只为免掉一份平行结果表）。
    // 写者 = 等待器的铃经 store（设备交付 / 打断两路同形）；出生态空 = 没成。
    std::shared_ptr<const Collector> result_;
};
