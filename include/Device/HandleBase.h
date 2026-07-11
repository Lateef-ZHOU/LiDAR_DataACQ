#pragma once
#include <atomic>
#include <memory>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QThread>
#include "Device/SessionBase.h" // SessionBase / DataCallback
#include "Widgets/AppStatusBar.h"

// ============================================================
// HandleBase<SessionT> — QThread 异步骨架：建会话 / 跑循环 / 重连 / 收发转发（设备栈基类三部曲之二）
//
//   SessionBase（SessionBase.h） ← HandleBase<SessionT>（本文件） ← DeviceBase / Device<H,T>（DeviceBase.h）
//
// 与 Device 层完全同构：DeviceBase ← Device<HandleT> ← 具体设备（传具体 Handle 实参），
//                      SessionBase ← HandleBase<SessionT> ← 具体句柄（传具体 Session 实参）。
//
// 完全泛型——具体 I/O 知识全在 SessionT（就像 Device<HandleT> 的设备知识全在 HandleT）：
//   run() = SessionT::create(params_, callback) → session_->loop() → 异常断开则重连 → 收尾。
// 具体 Handle 只剩两件事：① 虚信号 connectionChanged（moc 需要 Q_OBJECT，模板给不了）；
// ② 状态栏装饰钩子 onSessionUp/Down（各设备展示字段不同）。
//
// ── NVI 纪律（全栈基类统一）─────────────────────────────
// protected 域只放 const 数据（statusBar_，装饰钩子的唯一合法出口）；可变状态（params_ / session_ /
// stopRequested_ / onDataCallback_）全私有；两个装饰钩子是**私有虚**，onSessionUp 所需的参数以
// const& 传入（参数传递取代状态共享）——派生类只做展示，不参与任何行为决策。
//
// ── 线程纪律（严格遵守，对齐 Device 层标记法）───────────
//   · 主线程函数：connectToDevice / disconnectFromDevice / isOpen / send —— 标记 [主]
//   · worker 线程函数：run() 及其调的 onSessionUp/Down、connectionChanged —— 标记 [worker]
//   · session_ 是跨线程**数据**（worker 建/毁，主线程要用）：数据寿命只能靠 refcount 续命
//     ——**唯一强引用在 run() 栈上（worker 即所有者），成员只存 atomic<weak_ptr> 观测口**
//     （与 Device 的 collector_ 同理：原子保指针完整、智能指针保活），主线程 lock()
//     promote 出局部强引用再用：worker
//     中途 reset 也只是放掉所有权，会话对象活到主线程用完（析构因此可能落在主线程：
//     sp_close/pcap_close/cv 均无线程亲和，安全）。weak 的关键红利：强引用亡则自动过期，
//     isOpen 的真值**结构导出**，不靠"reset 前先 store(nullptr)"的顺序纪律。原 unique_ptr
//     版本 send 与 run() 尾部 reset 之间是裸 TOCTOU→UAF，已修。原子非 lock-free（带小锁），
//     但只在连/断/发送触碰——热路径 worker 用 run() 的局部强引用，零原子操作。
//     观测口**指向 const**（用户裁决：const=可并发调用的入口白名单）：pacSend/breakLoop 已
//     const 化（内部 mutable+同步自证，如 SleepSession 的表状态在互斥下改），主线程经 const
//     视图只够到并发安全子集；loop() 非 const=worker 专属，编译期挡住。
//   · params_：仅线程**未跑**时由主线程写（isRunning 门卫），worker 跑动期间独占读——
//     堵住重连间隙（session 已 reset、线程未亡）主线程写 params_ 的数据竞争窗口。
//
// 连接状态变更走「虚信号」connectionChanged：HandleBase **私有纯虚** → 派生 Q_OBJECT 用
// `signals: ... override` 接（覆写私有虚合法——访问控制只管调用不管覆写），moc 生成的 signal
// body 即虚函数实现，run() 的虚调用直接 emit（AutoConnection 跨线程自动 queued）；对外可连接的
// 是派生类的公开信号，基类私有化只封"当普通函数调"的口子。
// ============================================================
template <typename SessionT>
class HandleBase : public QThread
{
public:
    using ParamType = typename SessionT::ParamType;
    Q_DISABLE_COPY(HandleBase)

    static_assert(std::is_base_of_v<SessionBase, SessionT> || sizeof(SessionT) == 0,
                  "SessionT 必须派生自 SessionBase（RAII 会话契约）");

    explicit HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onDataCallback_(std::move(onData))
    {
    }

    ~HandleBase() override { wait(); }

    // [主] const 化是为了让上层 (Device<H,T>) 暴露 const ref 即可提供完整 API，外部无需再写一层 pass-through。
    // 撒谎的局部：QThread::start()/wait() 非 const，在入口处一次性 const_cast 自己；
    // mutable 仅落在确实需要写的两个成员（params_ / stopRequested_）上。
    void connectToDevice(const ParamType &params) const
    {
        auto *self = const_cast<HandleBase *>(this);
        if (const auto s = session_.load().lock(); s && params_ != params) // 参数变了 → 拆掉旧连接（breakLoop 即 clean 退出，run 收尾）
        {
            s->breakLoop(); // promote 出的局部强引用：worker 中途 reset 也不悬空
            self->wait();
        }
        // 门卫：线程跑动期间（含重连间隙的 session 空窗）params_ 归 worker 独占读，主线程不得写。
        // 空窗期点连接 = no-op（线程本就活着，start() 对运行中线程也是 no-op），用户稍后再点即可。
        if (self->isRunning() || session_.load().lock())
            return;
        params_ = params;
        self->start();
    }

    // [主] 请求停机：置标志 + 打断当前会话（promote 防 worker 并发 reset）+ join。
    void disconnectFromDevice() const
    {
        auto *self = const_cast<HandleBase *>(this);
        stopRequested_ = true;
        if (const auto s = session_.load().lock())
            s->breakLoop();
        self->wait();
    }

    // [主] 会话在 = 连接在（RAII：生命周期即连接）。promote 失败 = worker 强引用已亡 = 未连——
    // 真值由 weak 过期结构导出，无需 worker 显式清口。
    [[nodiscard]] bool isOpen() const { return session_.load().lock() != nullptr; }

    // [主] 发送 = pacSend（意图 payload 经协议处理器上信封后上线）。上层（Device/Task/UI）手里只有
    // 词汇 payload，没有"已封好帧"的合法来源——完整帧直发（doSend）是会话私有内务（Reject 回送）。
    // lock-promote：发送前把 weak 提成局部强引用，撑过整个发送期——worker 此间 reset/重连
    // 不构成 UAF（会话对象延至本函数返回后才析构）；promote 失败即未连。
    bool send(const QByteArray &payload) const
    {
        const auto s = session_.load().lock();
        if (!s)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return s->pacSend(payload);
    }

    bool send(const QList<QByteArray> &commands) const
    {
        const auto s = session_.load().lock();
        if (!s)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        for (const auto &cmd : commands)
            if (!s->pacSend(cmd))
                return false;
        return true;
    }

protected:
    // 唯一 protected 成员：const 引用（装饰钩子 / 派生类展示的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // ── 私有虚可变点：派生类只做展示 / 发信号，不参与行为决策 ──
    // [worker] 虚信号（派生 signals: override 接，moc 生成体即实现；AutoConnection 自动 queued 到主线程）。
    virtual void connectionChanged(bool connected) = 0;
    // [worker] 状态栏装饰钩子：每轮 loop 进/出时调（含重连轮）。Up 所需数据以参数传入，默认无装饰
    // （AppStatusBar 的 setter 是 signal，跨线程自动 hop，安全）。
    virtual void onSessionUp(const ParamType & /*params*/) {}
    virtual void onSessionDown() {}

    // [worker] 会话的建/毁全在本函数：**唯一强引用是栈上局部 s**（worker 即所有者，热路径零原子
    // 操作），session_ 只存 weak 观测。s.reset() 放掉所有权即弃——weak 自动过期，主线程侧"未连"
    // 真值结构导出，无需显式清口；主线程恰在 promote 期内时，会话对象由其局部强引用续命到用完
    // ——数据寿命由 refcount 管，这正是 unique_ptr 版做不到的。
    void run() final
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return;
        }
        std::shared_ptr<SessionT> s = SessionT::create(params_, onDataCallback_);
        if (!s)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        session_.store(s);
        connectionChanged(true);
        statusBar_.showMessage("设备连接成功");
        stopRequested_ = false;
        for (int i = 1;; ++i)
        {
            onSessionUp(params_);
            const bool clean = s->loop();
            onSessionDown();
            if (clean || stopRequested_)
                break;
            statusBar_.showMessage(QString("设备异常断开，尝试第%1次重连...").arg(i));
            s.reset(); // RAII：放掉所有权即关旧连接（weak 随之过期，isOpen 立即失联，无需显式清口）
            QThread::sleep(1);
            if (stopRequested_) // 重连间隙里外部要求停 → 别再连回去
                break;
            s = SessionT::create(params_, onDataCallback_);
            if (!s)
                break;
            session_.store(s);
        }
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false);
    } // s 出栈 → 会话析构、weak 过期（残留的过期 weak 无害）

    const DataCallback onDataCallback_; // [worker 读，ctor 定] 上行回调（建会话时转交；派生类不可见）
    // [主写（仅线程未跑时，isRunning 门卫）/ worker 读] 请求参数：设一次/连接，worker 跑动期间独占读。
    mutable ParamType params_;
    // [worker store / 主 load().lock() promote] 会话观测口：**唯一强引用在 run() 栈上**（worker 即
    // 所有者），此处只 weak 观测——对仗 Device 的 cachedMeta_（Awaiter 持 shared、设备 weak 观测）。
    // 过期=未连（真值结构导出）。atomic 非 lock-free，但只在连/断/发送触碰；worker 不回读此口。
    // **指向 const**：观测口的 const 程度 = 观测者（主线程）的权限——promote 出的 const 视图只够到
    // 会话的 const（=自证并发安全）入口 pacSend/breakLoop，worker 专属的 loop()（非 const）连编译
    // 都过不去，线程标记升编译期强制。无需 mutable：写只在非 const 的 run()，主线程入口全是 load。
    std::atomic<std::weak_ptr<const SessionT>> session_;
    mutable std::atomic<bool> stopRequested_{false}; // [主写 / worker 读]
};
