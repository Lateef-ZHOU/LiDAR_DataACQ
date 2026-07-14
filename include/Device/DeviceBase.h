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
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback / FramePtr

// ============================================================
// DeviceLock — 模块级排他令牌（纯 identity 令牌，非 QObject）
//
// 没有任何按设备区分的状态——单一类型即可。每次 run 由协程内的 Locker 现场 new 一把
// （非持久复用），名下多台设备的弱引用都指向同一把（单轴 = GMB + DAQ + sleep 共享）。
// 锁的唯一强引用在 Locker：协程出口 ~Locker 释放，锁随之死，所有 weak 过期。
// 禁拷贝，object identity 即权限。
//
// **取消桥已随断联连坐一并处决**（2026-07-14 三层分离：Session 断线重连内政化、对上
// 透明——"设备断联 → 经锁唤醒挂起协程"的唯一真实触发源消失，registerSuspend /
// requestCancel / onCancel_ 死代码化删除）。协程取消只剩两源：手动 stop（RUNManager 持
// DeviceCoro，直接 DeviceCoro::cancel → promise.cancel）+ 看门狗超时（Device 层看门狗
// [四十续内迁]）——数据断流（断线/手动 close()）统一由超时兜底收场。
// ============================================================
class DeviceLock
{
public:
    DeviceLock() = default;
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
};

using DeviceLockPtr = std::shared_ptr<DeviceLock>;

// ============================================================
// DeviceBase — 设备非模板基类：锁层骨架（NVI）+ identity 鉴权
//
// 把"不碰模板"的锁 / 取消职责收成一条直线基类——取代旧的 ICancellable 旁支 +
// 独立的 DeviceManager 层。加锁 / 放锁 / 取消的逻辑（lockMatches 判定 + lock_
// 增删）是模板无关的，落在这；唯独触及设备模板的两件事——"下级是否就绪"与"停当前
// 任务"——以虚钩子（私有 deviceIsOpen / 公开纯虚 stop）下放给模板层 Device<H,M>
// 实现（覆写可留私有——访问控制只管调用不管覆写）。tryLock / releaseLock 有真骨架故
// 保持公开非虚；stop（原名 cancel，随三层四口形制统一改名）直接公开纯虚。
//
// ── NVI 纪律（全栈基类统一）──：protected 域只放 const 数据（statusBar_）；锁谓词与 lock_
// 全私有，以 friend 白名单仅授权框架中层 Device<H,M>（friend 不随继承传递——具体设备摸不到）。
//
// 协程 promise 持一个 DeviceBase*（"当前正在跑的设备"），手动 stopAcq 时 dev->stop()
// （公开纯虚直分派到模板层私有 override 的 finishRun(nullptr)）。断联触发源已随三层分离
// 处决（Session 重连内政化、对上透明——数据断流由看门狗超时兜底）。
//
// QObject：本基类即承载 QObject，使 QObject ← DeviceBase ← Device<H,M> 成一条直线
// （Device 的 invokeMethod / connect 都靠它）。本层无自有 signals/slots，不需 Q_OBJECT。
//
// 鉴权——对外只有两种口径，共用锁谓词 lockMatches(p)=空闲 OR 锁匹配：
//   ① 严格（tryLock / Device::start）= lockMatches + 下级就绪(deviceIsOpen→handle.isStarted)
//   ② 宽松（release / stop）          = lockMatches（不查就绪，收尾清理也要能跑）
//   · 空闲时任何锁（含 null）都过 lockMatches —— release/stop 是 no-op，无害。
//   · 设备被 A 占用时 B（或 null）过不了 —— 跨模块 kill 天然失效。
// ============================================================
template <typename HandleT, typename MetaT> class Device; // 前向声明：friend 白名单用

class DeviceBase : public QObject
{
public:
    explicit DeviceBase(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), statusBar_(statusBar) {}

    // 加锁（严格口径：lockMatches + 设备已连）。实现见类外。
    [[nodiscard]] bool tryLock(const DeviceLockPtr &lock);

    // 归还锁（三段式，与 finishRun 对称）。实现见类外。
    void releaseLock(const DeviceLockPtr &lock) noexcept;

    // 停当前 run / 取消挂起协程（公开纯虚，无皮；四口词汇——Device 的 stop 对位 Session/
    // Handle 的 stop。Device<H,M> 私有 override 成 finishRun(nullptr)，调用方持 DeviceBase*，
    // 访问控制只看静态类型，私有 override 不挡道）。
    virtual void stop() noexcept = 0;

    // （成果的处理/保存链路在模板层 Device<H,M>：finishRun 摘出 meta 后经私有虚
    //   consumeData 自动派发子类管线——协程零投帧动作。）

protected:
    // 唯一 protected 成员：const 引用（子类实时反馈的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // 框架中层白名单：锁谓词 / lock_ 仅 Device<H,M> 可触（friend 不随继承传递——具体设备摸不到）。
    template <typename H, typename M> friend class Device;

    // ── 私有虚可变点：由模板层 Device<H,M> 实现 ──
    [[nodiscard]] virtual bool deviceIsOpen() const noexcept = 0; // → handle().isStarted()（层级不变量：上级 start 判下级就绪）

    // 锁谓词：自身未加锁（空闲）或锁匹配。release / stop 直接用。
    [[nodiscard]] bool lockMatches(const DeviceLockPtr &p) const noexcept
    {
        return lock_.expired() || lock_.lock() == p;
    }
    // 严格谓词：锁验证 + 下级就绪。tryLock 与中层 Device::start 用。
    [[nodiscard]] bool canEngage(const DeviceLockPtr &p) const noexcept
    {
        return lockMatches(p) && deviceIsOpen();
    }

    std::weak_ptr<DeviceLock> lock_; // 本设备的弱锁（identity 鉴权；绝不对外泄露）
};

// ============================================================
// DeviceBase — inline 实现
// ============================================================

// 加锁 ── 严格口径：canEngage（lockMatches + deviceIsOpen）通过则持有锁。
// 失败（设备被他人占用 / 未连接）即返 false，不改变状态。
inline bool DeviceBase::tryLock(const DeviceLockPtr &lock)
{
    if (!canEngage(lock))
        return false;
    lock_ = lock;
    return true;
}

// 归还锁 ── ① 宽松口径 lockMatches 校验（不查就绪——收尾清理也要能跑）；② clearLock
// 清本设备锁态。唯一调用方 = ~Locker（协程出口，此刻协程已被唤醒/取消）。
// （原第三段"经锁 requestCancel 通知"随取消桥处决删除——断联触发源消失后它对 ~Locker
//   路径恒为 no-op 仪式，纯死代码。）
inline void DeviceBase::releaseLock(const DeviceLockPtr &lock) noexcept
{
    if (!lockMatches(lock))
        return;
    lock_.reset(); // clearLock：清本设备锁态
}

// ============================================================
// DeviceCore<HandleT, MetaT> — 设备模板层·下半：run 状态机件 + I/O 通路（垂直分工小分层）
//
// 四十续（2026-07-15）看门狗内迁拆分：原 Device 一分为二——本类持 run 状态机碎片
// （startRun / finishRun / clearRun 收 protected 域，供上半组装）与 I/O 通路（handle_ /
// onData_ / 官邸虚 onSink / consumeData），上半 Device<H,M> 补编排（鉴权 start + 主动知识
// build 三口 + 看门狗 QTimer）。**这俩类更像一个类**——继承只表达简单的垂直分工（小分
// 层），与 NVI 的大分层（跨模块契约）不同 [用户裁]；protected 碎片即"层内私有"，NVI
// "protected 只放 const 数据"纪律于小分层内不适用（碎片函数正是给上半的装配件）。
// finishRun 是唯一虚碎片：收 run 必须捎带停表而表住上半——本层判齐 hop 动态分派上去。
//
// ── 一次运行 = shared<const MetaT>（唯一事实源，兼状态位）+ one-shot 恢复器
//    （原 RunState 已拆散："meta + 回调"再包一层就是变相的 Task——2026-07-07 处决）──
//   · meta 以 **shared_ptr<const MetaT>** 接收：Awaiter 持唯一 shared（存活信号），本层
//     cachedMeta_ 只 weak 观测——Awaiter 亡则 weak 过期，promote 失败即静默丢弃，机制上
//     不碰已亡协程。命令由上半 start 从 build 口现场衍生传入（本层零主动知识——commands
//     即发即弃、stopCommands 落地到取消路径）。**收集/判齐是官邸虚函数 onSink 的职责**
//     （删减令：收集器家族整体处决——判齐逻辑与收集缓冲直接做官邸虚函数与成员，交付
//     载荷 = FramePtr [官邸判齐产物上抬 shared<const>]）。
//   · 恢复器 onDone_ 是**单槽成员**（[仅主]：startRun 装、clearRun 摘出即清）——RunAwaiter
//     就地成形的类型擦除 lambda（捕获等待器与续体），且自带 **one-shot 半程特效**：闭包内
//     执行一次 h.resume 即 exchange 丢弃 h，幂等是闭包自身性质，不依赖调用方纪律（设备侧
//     clearRun 的 exchange 摘出是第二道，双保险）。恢复逻辑走不出机制层。
//
// ── 线程纪律（严格遵守）──────────────────────────────
//   · 主线程函数 / 成员：仅主线程使用       — 标记 [主]
//   · worker 线程函数 / 成员：仅 worker 线程 — 标记 [worker]
//
// ── 线程通信非对称 ─────────────────────────────────────
//   worker → 主：invokeMethod（主是 Qt 事件循环，随便投）
//   主 → worker：atomic<weak_ptr<const MetaT>>（worker 是 pcap_loop / 阻塞 read / cv 等待，
//                一律无事件循环，只能靠原子上/下架改变流水线行为）
//   推论：**meta 即状态**（观测口过期/空 = idle 丢包，promote 得 = 收集中——原"收集器即
//        状态"的直接继任：收集器对象亡后，状态载体回到唯一事实源自身）。worker 每包
//        promote 出局部强引用递官邸 onSink（判齐参照就是 meta——target/时长皆在其身），
//        Awaiter 持股保活到 resume 完成，喂入期主线程换/清架不构成 UAF。代价 = 每包一次
//        原子 promote + refcount ±1（MSVC atomic<weak_ptr> 自旋锁），纳秒级——测不出。
//        onDone_ / stopCommands_ 全 [仅主]，worker 不可及；官邸收集缓冲 [仅 worker]，
//        跨 run 残留由 run 身份戳自清（见官邸 onSink——原"新鲜容器上架"的等价物）。
//
// ── 数据流（两态：cachedMeta_ 空=idle / 在架=收集中；本层 onData_ 与 HandleBase::run 的
//    sink 同构——收到字节直通派生类 onSink 政策）────────────────
//   主线程（上半 start 鉴权 + 衍生）→ startRun：meta 原子上架 + 发启动命令
//   worker 拿到包 → onData_ promote meta（空=idle 丢包，stop 路径 clearRun 亦下架）→ 官邸
//   虚 onSink(raw, meta)：语义解析/累积/判齐全在官邸体内（缓冲做官邸成员）——返回空 =
//   未完成继续收；返回非空 = 判齐成品 → 当场下架（后续包立即静默）+ 上抬 FramePtr hop 回
//   主线程 finishRun（虚——上半停表后落回本层碎片）
//   finishRun (主) → clearRun（下架 + 摘出恢复器与停机命令）→ onDone → consumeData
//   看门狗超时（上半 Device 的 QTimer）→ finishRun(nullptr)，与取消同形
//
// ── 上抛通道 ─────────────────────────────
//   运行成果 → 走 one-shot 恢复器：Awaiter 提交时装入单槽 onDone_，finishRun 经 clearRun
//   摘出后调——恢复器向等待器提交数据并恢复协程（用一次即丢弃续体）。
//   （原"设备断联"通道随三层分离处决：Session 断线重连内政化、对上透明——本层不再连
//   任何信号；数据断流的在飞 run 由看门狗超时兜底取消。）
//
// ── 基类虚钩子 ──：实现 DeviceBase 的私有虚 deviceIsOpen（→ handle_.isStarted，层级不变
//   量：上级 start 判下级就绪）。公开纯虚 stop **不在本层落地**——收 run 要停表而表在
//   上半（本层遂为抽象件，上下半合体才是完整设备）。releaseLock 纯还锁，不碰任务层。
// ============================================================
template <typename HandleT, typename MetaT>
class DeviceCore : public DeviceBase
{
public:
    using ParamType = typename HandleT::ParamType;
    using MetaType = MetaT; // 给 RunAwaiter / 上半反查运行参数类型（一次运行的唯一事实源）
    // 恢复器形状（RunAwaiter 就地成形 one-shot lambda 装入）：帧进、协程醒。
    // 载荷 FramePtr（shared<const>）：官邸 onSink 判齐成品上抬——数据链路钩子 consumeData
    // （子类管线）与协程**共享**，谁后释放都安全。空 = 取消/断联/超时。
    using DoneFn = std::function<void(FramePtr)>;

    explicit DeviceCore(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DeviceBase(statusBar, parent), handle_(statusBar, onData_)
    {
    }

    // 析构纪律：经 Handle 联合断开停 Session 的 I/O worker 并 join（幂等：停机票 + breakLoop
    // + wait；session 不出借 [三十七续]，联合断开即唯一停机通道）。必须在本层成员析构之前
    // join：否则仍在跑的 worker 线程可能回调 onData_/sink 闭包，对半毁对象取成员（UAF）。
    // **run 态兜底收口已前移上半 ~Device**（finishRun + 清锁——那时本层还完整、连接仍在
    // 架，停机命令真发得出去 [原"先 join 后兜底"次序下停机命令必然发进已断连接]）；本层
    // 析构只管自家成员期安全（handle_ 成员析构时的 ~具体Handle 二次 stop 幂等）。
    ~DeviceCore() override { handle_.stop(); }

    // Handle 出借只剩 const 面（官邸发指令 handle().send 皆 const；UI 装饰接线连 handle()
    // 的转发信号——connect 的 sender 本就收 const*）。**非 const 版已删**（四十续用户令：
    // 收紧语义倒逼走正规路子）：外部触达 Handle 的突变面只剩连接/断开——经下方 open/close
    // 代理。
    [[nodiscard]] const HandleT &handle() const { return handle_; }

    // Handle 连断代理（"目前的架构已经很科学了，容许出现 Device 给 Handle 的代理"[用户]）：
    // UI 连接按钮 → open(联合参数)、断开按钮 → close()——与谓词 deviceIsOpen（→
    // handle.isStarted）同族词汇，避开本层四口 start/stop（运行语义）。返回值 = Handle::
    // start 门卫的诚实反馈（连接结果本身经 Handle 转发信号异步回报 UI）。
    bool open(const ParamType &params) { return handle_.start(params); }
    void close() { handle_.stop(); }

    // [主] 命令组连发（连发语义只在顶层立口 [三十九续："底层提供连发，上级就要逐一支
    // 持"]）：逐帧过 Handle send 政策、短路失败。消费者 = 上半 start 启动命令 / finishRun
    // 停机命令（发送失败不回滚 run——看门狗兜底）。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!handle_.send(cmd))
                return false;
        return true;
    }

protected:
    // ══ run 状态机碎片 [主]（四十续："startRun / clearRun / finishRun 拆分放进 protected
    // 域，继承类通过这些碎片重新实现"——供上半 Device 组装，protected 即层内私有）══

    // 碎片① 启动一次 run。同一时刻只有一个 run 在飞（单调度）——正在飞时调，旧 run 被
    // 静默顶替（官邸缓冲的旧残留由 run 身份戳自清——见官邸 onSink）。双重就绪检查（上半
    // start 入口 canEngage 已过一道，这里设备层兜底）：避免鉴权通过、协议层恰被停掉的
    // 窗口。一次性动作：meta 原子上架即换态 + 装恢复器/停机命令 + 发启动命令。
    [[nodiscard]] bool startRun(std::shared_ptr<const MetaT> meta, const QList<QByteArray> &commands,
                                QList<QByteArray> stopCommands, DoneFn onDone)
    {
        if (!meta)
        {
            statusBar_.showMessage("运行参数为空，无法启动");
            return false;
        }
        if (!handle_.isStarted())
        {
            statusBar_.showMessage("协议层未启动，无法启动运行计划");
            return false;
        }
        onDone_ = std::move(onDone);
        stopCommands_ = std::move(stopCommands);
        cachedMeta_.store(meta); // meta 上架即换态（meta 即状态：worker promote 得 = 收集中）
        send(commands);          // 启动命令（上半衍生传入——即发即弃）
        return true;
    }

    // 碎片② 本轮 run 收尾（**唯一虚碎片**——收 run 必须捎带停表而表住上半：本层判齐
    //   hop 与上半的取消/超时/析构兜底全打本口，运行期动态分派到上半 override [停表 +
    //   调回本层实体]）——两段式：① clearRun 清自身状态机并摘出 {meta, 恢复器, 停机命令}；
    //   ② 成果先过数据链路钩子 consumeData（meta 摘出后仍发光发热：子类的处理/保存管线
    //   由它打通），再经恢复器闪回协程（one-shot lambda 同步 resume）。
    //
    // 调用路径：worker 站点判齐 → hop → finishRun(frame) 自然完成；其余（stop 外部取消 /
    //   看门狗超时 / ~Device 兜底）→ finishRun(nullptr)。
    //   releaseLock 不进这条路——锁层与停机解耦（锁态兜底在 ~Device 与本口并肩收口）。
    //
    // 为何拆两段（关键）：恢复器同步 resume，DAQ 测试这类循环协程会在 resume 里
    //   立刻 co_await 下一个 run → 同设备 startRun 重建 cachedMeta_/onDone_/stopCommands_。
    //   若清状态与 fire 同处一函数，正确性就只能靠"清在前、fire 在最后一句"的纪律
    //   护着（fire 后再碰任何成员都会损坏 resume 期间重建的新状态）。拆出 clearRun：
    //   它一手包办全部成员清理、返回摘出物；finishRun 之后手里只剩局部量，
    //   只消费它们——"清在前"成结构事实（clearRun 已返回）、"fire 不碰成员"成结构事实
    //   （够不到 this）。纪律 → 机制。
    //
    //   · result == nullptr（取消/超时）推摘出的 stopCommands（上半衍生、startRun 落地的
    //     设备级中止命令——数据成员非虚调用：~Device 兜底路径上官邸已半毁，原
    //     buildStopCommand 虚调用会退化到默认空丢失官邸停机词汇，数据化后摘出照发，
    //     停机命令保真——主动知识数据化的意外红利）。
    //   · **先 onDone 后 consumeData**（用户定序）：onDone 同步 resume 协程，跑到下一次
    //     co_await 挂起才返回——协程先把下一段任务发出去（如云台指令上线），重活
    //     consumeData（管线投递）趁挂起期间做，提高事件循环效率。resume 期间同设备
    //     startRun 重建的是状态机成员，consumeData 只碰子类管线成员（私有状态机对子类
    //     不可见，访问控制保证），两者不相扰。
    //   · consumeData **不判空直传指针**（用户原则：由最终解引用者判空，传一次判一次
    //     效率极低）；两个消费者共享成果、互不知晓；恢复器 one-shot，谁重复调都幂等。
    virtual void finishRun(FramePtr result)
    {
        auto [meta, onDone, stopCommands] = clearRun();
        if (!result)
            send(stopCommands); // 摘出的中止命令数据（取消/断联/超时路径；空表 = 本层连发口零次循环 no-op）
        if (onDone)
            onDone(result);
        consumeData(result, meta); // 数据链路钩子：帧 + meta 指针原样交子类管线
    }

    // 碎片③ 停状态机并摘出 {meta, 恢复器, 停机命令}：promote cachedMeta_（摘出的 meta 交
    //   finishRun 的数据链路继续发光发热——处理/保存都以它为出处）、下架观测（=回 idle，
    //   worker 下一包 promote 失败即丢；正喂着的那包由 worker 局部强引用保活到 ret）、
    //   exchange 摘出 onDone_ 与 stopCommands_（成员即清空）。返回后设备已彻底 idle——后续
    //   resume 里同设备 startRun 写入的全新状态，本调用链不会再碰（手里只剩返回的局部量）。
    //   幂等：连续调用安全（store 空 / exchange 都幂等，第二次返回空组）。
    //   "有 run 在飞"的真值 = 摘出的恢复器非空。
    //   [[nodiscard]]：摘出的恢复器必须被调用，否则协程永远挂起——禁止悄悄丢弃。
    [[nodiscard]] std::tuple<std::shared_ptr<const MetaT>, DoneFn, QList<QByteArray>> clearRun()
    {
        auto meta = cachedMeta_.load().lock(); // 先 promote 后清——摘出的 meta 供数据链路消费
        cachedMeta_.store({});
        return {std::move(meta), std::exchange(onDone_, nullptr), std::exchange(stopCommands_, {})};
    }

private:
    // 层级不变量：Device 运行的前提是 Handle 已激活（上级 start 判下级就绪；DeviceBase
    // 私有虚——覆写私有虚合法，锁骨架经此够到模板层）。
    [[nodiscard]] bool deviceIsOpen() const noexcept override { return handle_.isStarted(); }

    // [worker] RX 政策口（私有纯虚——官邸实现；对仗 Handle 层的 onSink，"onData/onSink
    //   方式推广到 Device 层"）：**语义解析 + 收集 + 判齐一站消化**（原 parseData 虚 +
    //   Collector 家族的职责合并——收集缓冲/滑窗做官邸成员 [仅 worker]，判齐参照就是形参
    //   meta [target/时长皆在其身]）。返回空 = 未完成继续收；返回非空 = 判齐成品（站点上抬
    //   FramePtr hop 交付）。跨 run 残留自清纪律：官邸以 meta 对象地址做 run 身份戳（同 run
    //   同对象、新 run 新 make_shared），首包见新戳即清自家缓冲——原"新鲜容器上架"的等价物。
    //   与 TX 侧对望：传输协议只管信封（Handle 层 onSink/send），字节到设备这层才有语义。
    [[nodiscard]] virtual QByteArray onSink(const QByteArray &raw, const MetaT &meta) = 0;

    // [主] 数据链路钩子（finishRun 摘出 meta 后的第二春：成果 + 出处交子类管线处理/保存，
    //   与交协程的恢复器**共享**帧——FramePtr 本就是 shared<const>）。
    //   指针原样传递不判空（机制层不替消费者做判断——由最终解引用者自判：取消路径成果
    //   为空、空闲兜底两者皆空）。默认无管线丢弃（Serial/Sleep 不覆写）；HfnlDevice
    //   覆写=自判 + 盖帧时刻直投 processor。协程 resume 之后才被调（见 finishRun 定序）。
    virtual void consumeData(const FramePtr & /*frame*/,
                             const std::shared_ptr<const MetaT> & /*meta*/) {}

    // [worker] 会话上行回调（成员 lambda：定义点在类内，闭包体直接可及私有成员与虚碎片——
    //   不再经成员函数转发层，链路一眼见底。与 HandleBase 的 sink 同构：收到字节直通
    //   派生类 onSink 政策）：promote meta（meta 即状态——空 = idle 丢包，stop 路径 clearRun
    //   亦下架；局部强引用保活整包处理期，Awaiter 持股续命到 resume 完成）→ 官邸虚 onSink
    //   消化（解析/累积/判齐）→ 非空产出 = 判齐成品：当场下架（后续包立即静默）+ 上抬
    //   FramePtr hop 回主线程收尾（finishRun 虚分派——上半停表后落回本层碎片）。
    //   超时/取消收场与本包判齐赛跑的极端窗口：本包判齐的成品照常交付，二次 finishRun 由
    //   摘出物皆空 + one-shot 恢复器闭环。
    //   **声明必须先于 handle_**（成员按声明序初始化，ctor 把成品转交 Handle）。
    const DataCallback onData_ = [this](const QByteArray &raw)
    {
        const auto meta = cachedMeta_.load().lock();
        if (!meta)
            return; // idle：无 run 在飞（meta 即状态）
        if (QByteArray frame = onSink(raw, *meta); !frame.isEmpty())
        {
            cachedMeta_.store({}); // 先下架再 hop：已判齐 run 不再受喂
            QMetaObject::invokeMethod(
                this,
                [this, f = std::make_shared<const QByteArray>(std::move(frame))]() mutable
                { finishRun(std::move(f)); },
                Qt::QueuedConnection);
        }
    };

    HandleT handle_;

    // [跨线程：原子] meta 观测口兼状态机（空/过期=idle、在架=收集中——"meta 即状态"，原
    // collector_ 原子槽的直接继任）：主线程 startRun 上架、clearRun 下架；worker 每包
    // promote 局部强引用（判齐参照 + 保活），判齐自行下架。weak 双重红利：Awaiter 亡则
    // 自动过期（不碰已亡协程）+ 状态真值结构导出。MSVC atomic 自旋锁实现（非 lock-free），
    // 每包代价一次 promote + refcount ±1，纳秒级——测不出。
    std::atomic<std::weak_ptr<const MetaT>> cachedMeta_;
    DoneFn onDone_; // [仅主] one-shot 恢复器单槽（startRun 装、clearRun 摘出即清）
    // [仅主] 设备级中止命令落地（上半 start 衍生随 startRun 入、clearRun 摘出——取消路径
    // 消费）：主动知识唯一落地项——数据成员非虚调用，~Device 兜底路径（官邸已半毁）照发
    // 保真。
    QList<QByteArray> stopCommands_;
};

// ============================================================
// Device<HandleT, MetaT> — 设备模板层·上半：编排 + 看门狗 + 主动知识（族根名义所在——
// 别名 SerialDevice/PcapDevice/SleepDevice 与官邸继承面皆指本类）
//
// 四十续看门狗内迁（"给 Device 继承一个类……重新实现 startRun 和 stopRun，通过这些碎片
// 函数；buildStart 和 buildStop 也弄到继承类里"[用户]）：主动知识（启动/停机命令、看门狗
// 时长）的衍生与消费全回设备层——start 三参瘦身（awaiter 只递 meta + 恢复器 + 锁，随之
// 瘦成纯桥接，见 DeviceCoro.h），build 三口本层就地衍生（虚 = 族基通路，官邸实现照旧），
// 看门狗 QTimer 常驻本层成员（PMF 自连；原 awaiter 自持"寿命 ⊆ 挂起期"的自停红利改由
// finishRun 每次收 run 必停表兑现——超时/判齐/取消/析构全汇唯一虚碎片，迟到 fire 结构
// 不可能）。与下半 DeviceCore 更像一个类（垂直分工小分层）：本层无自有状态机，全部动作
// 经 protected 碎片组装——
//   start     = canEngage 鉴权 + build 衍生 + startRun 碎片 + 看门狗上表
//   finishRun = 停表 + 下半碎片（override：判齐 hop / 取消 / 超时 / 析构全汇于此）
//   stop      = finishRun(nullptr)（DeviceBase 公开纯虚在本层落地——调用方持 DeviceBase*）
// ============================================================
template <typename HandleT, typename MetaT>
class Device : public DeviceCore<HandleT, MetaT>
{
public:
    using Core = DeviceCore<HandleT, MetaT>;
    using ParamType = typename Core::ParamType;
    using MetaType = MetaT;
    using DoneFn = typename Core::DoneFn;

    explicit Device(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Core(statusBar, parent)
    {
        watchdog_.setSingleShot(true);
        // PMF + receiver=this（自操作槽纪律）：超时与取消同形收 run；this 亡连接亡。
        QObject::connect(&watchdog_, &QTimer::timeout, this, &Device::onWatchdogTimeout);
    }

    ~Device() override
    {
        // 兜底收口两件套（"finishRun 了为何不 releaseLock——这俩是同等的"[用户]）：
        // ① finishRun(nullptr) 收 run——"任务在飞时强销协程"（唯一路径 ~RUNManager：协程
        //    成员先于设备析构，coro-teardown 只 reset 锁不停设备）遗留的运行态在此收口：
        //    停表 + 下架 meta 静默 worker + 摘出停机命令照发。本析构体内本层还完整（虚分派
        //    落自家 override，watchdog_ 在架）、连接仍未断（handle 停机推迟到 ~DeviceCore）
        //    ——停机命令真发得出去；停机命令是数据成员，官邸已半毁也照发保真（虚调用
        //    buildStopCommand 在此会退化到默认空）。空闲设备调它是 no-op（摘出物皆空）。
        // ② 清锁态——与收 run 同等的兜底（releaseLock 的自家形态：identity 校验对自己
        //    恒真，径直 reset；正常路径锁仍归 ~Locker 释放，此处只兜设备先亡的残局）。
        finishRun(nullptr);
        this->lock_.reset();
    }

    // ── 下发运行（四口之 start——"Device 连接" = 一次 run 的存续，高层协议处理即采集
    // 过程；对位 Session.start(params)/Handle.start(params)，各层 start 各带各的参数）──
    // 三参瘦身（四十续：主动知识回迁本层，awaiter 不再衍生/代持）。严格口径：canEngage
    // （lockMatches + 下级就绪 [handle.isStarted]；lock 为空即裸路径）。meta 判空归本层
    // （下方 build 衍生要解引用——谁解引用谁判空）；衍生次序局部量顺序化（严禁实参位置
    // std::move(meta) 与 *meta 共存——实参求值序不定）。startRun 碎片过则上表，看门狗
    // 时长 = expectedDurationMs(meta)（超时打 finishRun(nullptr)，重试权归协程体）。
    [[nodiscard]] bool start(std::shared_ptr<const MetaT> meta, DoneFn onDone, const DeviceLockPtr &lock)
    {
        if (!this->canEngage(lock) || !meta)
            return false;
        const int durationMs = expectedDurationMs(*meta);
        const QList<QByteArray> commands = buildCommands(*meta);
        if (!this->startRun(std::move(meta), commands, buildStopCommand(), std::move(onDone)))
            return false;
        watchdog_.start(durationMs);
        return true;
    }

    // ── 主动知识公开口（四十续回迁："buildStart 和 buildStop 弄到继承类里"[用户]——唯一
    //    消费者 = 上方 start 就地衍生；虚 = 族基通路 [实现在官邸]；纯函数纪律不变：同 meta
    //    同输出）──
    // 一次运行的启动命令（start 衍生递碎片，即发即弃）。
    [[nodiscard]] virtual QList<QByteArray> buildCommands(const MetaT &meta) const = 0;
    // 完成看门狗时长 ms（start 衍生上表）。
    [[nodiscard]] virtual int expectedDurationMs(const MetaT &meta) const = 0;
    // 设备级中止命令（start 衍生递碎片落地，取消路径 finishRun 发它；默认无——DAQ 无
    // abort 协议）。"如何停这台设备"是设备自身属性，不随 run 走（故无 meta 形参）。
    [[nodiscard]] virtual QList<QByteArray> buildStopCommand() const { return {}; }

private:
    // DeviceBase 公开纯虚的落地（调用方持 DeviceBase*，私有 override 不挡道——访问控制
    // 只看静态类型）：外部取消 = 收 run，与超时同形。
    void stop() noexcept override { finishRun(nullptr); }

    // 唯一虚碎片的上半实现：停表 + 下半碎片。判齐 hop（下半 onData_ 虚分派）/ stop 取消 /
    // 看门狗超时 / ~Device 兜底全汇于此——表常驻本层，每次收 run 必停，迟到 fire 结构
    // 不可能（对齐原 awaiter 自持表"寿命 ⊆ 挂起期"的自停红利）。
    void finishRun(FramePtr result) override
    {
        watchdog_.stop();
        Core::finishRun(std::move(result));
    }

    // [主] 看门狗超时（PMF 自连槽）：与取消同形收 run（发停机命令 + 恢复器闪空——协程侧
    // 超时与取消不分辨，文案合并"超时 / 失败 / 取消"；重试权归协程体——超时重试 = 协程
    // 重新 co_await 全新 run）。幂等：判齐/取消已收场的迟到语义不存在（finishRun 必停表），
    // 防御上打进空状态机也是 no-op（摘出物皆空 + one-shot 恢复器双保险）。
    void onWatchdogTimeout() { finishRun(nullptr); }

    // [仅主] 完成看门狗（四十续内迁：原 awaiter 自持——现常驻本层成员）：单发；start 上
    // 表（时长 = expectedDurationMs(meta)）、finishRun 停表。
    QTimer watchdog_;
};

// 具体设备（SerialDevice / PcapDevice / SleepDevice）连同各自的 Session / Handle
// 定义在各自的 <XxxDevice.h> 里——Session 形态不对齐，经 Device 二次封装才对齐。

// ============================================================
// Locker — per-run 锁的所有者 + 一组设备的 RAII 加锁/释放（层级在 Device/DeviceLock 之上）
//
// 协程顶部 `Locker locker(ptz_, daq_, sleep_);`：构造即现场 new 一把 DeviceLock（本 run
// 独有，不复用持久锁），再逐台 tryLock（&& 折叠，任一失败短路）；operator bool 报是否
// 全部加锁成功，协程一行 `if (!locker) co_return` 即可。锁的唯一强引用在本对象，设备
// 以 weak 观测、promise 以 weak 观测——与 Device 之于 Task 对称。
//
// 析构逐台 releaseLock(lock) 后锁随本对象一起亡，所有 weak 过期：未获 / 他占的设备谓词
// 不匹配，不会误伤别的模块，部分加锁失败时也能安全收尾。任何出口（早退 / 失败 / 取消 /
// 协程帧销毁）都自动释放并销毁锁。
//
// 取锁句柄：协程把 locker.lock() 传给 RunAwaiter（→ Device::start 鉴权）。锁不外泄给
// RUNManager——手动 stop 走 DeviceCoro::cancel（取消桥已随断联连坐处决，promise 不再登记锁）。
// ============================================================
template <typename... Devs>
class Locker
{
public:
    explicit Locker(Devs &...devs)
        : lock_(std::make_shared<DeviceLock>()), devs_(devs...)
    {
        ok_ = std::apply([this](Devs &...d)
                         { return (d.tryLock(lock_) && ...); }, devs_);
    }

    ~Locker()
    {
        std::apply([this](Devs &...d)
                   { (d.releaseLock(lock_), ...); }, devs_);
    }

    // 全部设备加锁成功才为 true；任一失败即 false（已加的那几台由析构释放）。
    explicit operator bool() const noexcept { return ok_; }

    // 传给 RunAwaiter 的锁句柄（Device::start 鉴权）。
    [[nodiscard]] const DeviceLockPtr &lock() const noexcept { return lock_; }

    Locker(const Locker &) = delete;
    Locker &operator=(const Locker &) = delete;

private:
    DeviceLockPtr lock_; // 本 run 独有，唯一强引用；设备 / promise 皆 weak 观测
    std::tuple<Devs &...> devs_;
    bool ok_ = false;
};
