#pragma once
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include "Protocol/ProtocolProcessor.h" // ProtocolProcessor / Verdict / Processed（Session::onFrame 裁决分派用）

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// Device 把 [this]{onDataStatic(data)} 交给 Handle 构造，Handle 在每次建会话时转交给 Session；
// 协议处理器裁决为 Accept 后 Session 经它上抛给 Device 状态机。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// ============================================================
// SessionBase.h — 会话层双层结构（镜像 DeviceBase.h 的 DeviceBase + Device<H,T> 同文件布局）
//
//   SessionBase（非模板：NVI 契约，无状态）
//     ← Session<Derived, ParamT, ProtoT>（模板：回调/处理器私有 + 分派 + 工厂骨架，本文件）
//       ← SerialSession / PcapSession / SleepSession（具体，各住 Device/{Serial,Pcap,Sleep}/）
// 三层基类全景：SessionBase ← HandleBase<SessionT>（HandleBase.h） ← DeviceBase / Device<H,T>（DeviceBase.h）。
//
// ── NVI 纪律（全栈基类统一）─────────────────────────────
// 公开 API 一律非虚；可变点一律**私有虚**（派生可 override 私有虚——访问控制只管调用不管覆写，
// ResultBase::doFeed 同款）；protected 域只放 const 数据（本层无）与数据提交漏斗（ctor / onFrame），
// 不放任何可变状态、不放任何决策钩子——派生类只供数据 / 实现原语，不参与行为决策。
//
// RAII 机制器：create 成功即连接已建立，析构即连接关闭——「会话在 = 连接在」，
// isOpen 由 Handle 层的 session_ 指针非空表达，无需单独状态。
//
// ── 同步阻塞模型（三会话对称）───────────────────────────
//   · SerialSession : sp_blocking_read_next 轮询阻塞（libserialport）
//   · PcapSession   : pcap_loop 阻塞
//   · SleepSession  : condition_variable 截止等待
// worker 线程无任何 Qt 事件循环；发送（命令 / Reject 应答）由调用方线程直接打到 I/O 原语上
// （各会话自证并发安全）。
// ============================================================

// ============================================================
// SessionBase — 非模板基类：同步阻塞契约（NVI：公开非虚入口 → 私有虚原语）
//
//   · loop()      [worker]   阻塞收循环；true=干净退出（breakLoop 所致），false=I/O 异常（触发重连）
//   · breakLoop() [任意线程] 打断 loop（线程安全）
//   · send(data)  [任意线程] 一帧**原样**上线（线程安全、可与 loop 并发；命令下发与 Reject 应答共用出口）
// ============================================================
class SessionBase
{
public:
    SessionBase(const SessionBase &) = delete;
    SessionBase &operator=(const SessionBase &) = delete;
    virtual ~SessionBase() = default;

    [[nodiscard]] bool loop() { return doLoop(); }
    void breakLoop() { doBreakLoop(); }
    bool send(const QByteArray &data) { return doSend(data); }

protected:
    SessionBase() = default;

private:
    // 私有虚原语：具体会话实现「怎么收 / 怎么断 / 怎么发」，不决定「收到之后做什么」。
    [[nodiscard]] virtual bool doLoop() = 0;
    virtual void doBreakLoop() = 0;
    virtual bool doSend(const QByteArray &data) = 0;
};

// ============================================================
// Session<Derived, ParamT, ProtoT> — 会话模板层（对仗 Device<HandleT, PlanT>）
//
// 吸走具体会话的全部同构件，且全部**私有**（具体会话摸不到回调与处理器）：
//   · ParamType 导出——HandleBase<SessionT> 经此取参数类型；
//   · 协议处理器值成员 proto_（私有；ctor 变参转发其构造实参——如 DAQNet 要本机 MAC/IP，
//     无线协议的伪设备给 TransparentProcessor）；
//   · 上行回调 onData_（私有；Accept 出口，具体会话无法绕过处理器直接上抛）；
//   · onFrame(raw) 数据提交漏斗（protected 非虚）：具体会话只递交原始字节，喂谁 / 上抛还是回送
//     / 丢弃全由本层裁决——「这段字节什么意思」的多态在 proto_.feed，分派单一实现；
//   · create 工厂骨架（CRTP）：new Derived(params, cb)（轻构造，不碰硬件）→ open(params)（真连接）
//     → 失败即回收返 nullptr。未 open 成功的对象绝不逃出 create，对外 RAII 不变式不破；
//     失败路径的资源统一交 Derived 析构收口（析构是唯一清理点）。
//
// 具体会话只剩：私有 ctor + 私有 open + 私有 doLoop/doBreakLoop/doSend + I/O 原语成员 +
// 设备枚举静态，并以一行 `friend Session;` 授权本工厂触达私有构造（对仗 moc 的"每派生类一行"）。
// ============================================================
template <typename Derived, typename ParamT, typename ProtoT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;

    // 工厂骨架：轻构造 → 真连接；任一步失败返 nullptr（半成品由 ~Derived 收口，不逃出本函数）。
    [[nodiscard]] static std::unique_ptr<Derived> create(const ParamT &params, DataCallback onData)
    {
        auto s = std::unique_ptr<Derived>(new Derived(params, std::move(onData)));
        if (!s->open(params))
            return nullptr;
        return s;
    }

protected:
    // 变参尾巴转发给 proto_ 构造（PelcoD/Transparent 无参；DAQNet 要 MAC/IP）。
    template <typename... ProtoArgs>
    explicit Session(DataCallback onData, ProtoArgs &&...protoArgs)
        : onData_(std::move(onData)), proto_(std::forward<ProtoArgs>(protoArgs)...)
    {
    }

    // [worker] 数据提交漏斗（非虚）：原始数据 → 喂私有处理器 → 按裁决分派。
    void onFrame(const QByteArray &raw)
    {
        const Processed r = proto_.feed(raw);
        switch (r.verdict)
        {
        case Verdict::Accept:
            if (onData_)
                onData_(r.data); // 上抛给 Device 状态机
            break;
        case Verdict::Reject:
            send(r.data); // 回送即发送（处理器造好的应答帧原样上线）
            break;
        case Verdict::Drop:
            break;
        }
    }

private:
    const DataCallback onData_; // 上行出口（具体会话不可见——无法绕过处理器上抛）
    ProtoT proto_;              // 本会话的协议处理器（具体会话不可见——协议知识全在 feed 里）
};
