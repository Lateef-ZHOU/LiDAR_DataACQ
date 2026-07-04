#pragma once
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QList>
#include "Device/ProtocolProcessor.h" // ProtocolProcessor / Verdict / Processed（Session::onFrame 裁决分派用）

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
//   · rawSend(f)  [任意线程] 一帧**已封好的完整帧**原样上线（Reject 应答等会话内务——上层没有
//                 "已封好帧"的合法来源，Handle 层不外泄此口）
//   · pacSend(p)  [任意线程] 意图 payload 经协议处理器上信封后上线（命令下发的唯一上层出口）
// 两口都线程安全、可与 loop 并发（各会话的 doSend 自证）。
// ============================================================
class SessionBase
{
public:
    SessionBase() = default; // 纯虚类建不出实例，构造无需额外防护
    SessionBase(const SessionBase &) = delete;
    SessionBase &operator=(const SessionBase &) = delete;
    virtual ~SessionBase() = default;

    [[nodiscard]] bool loop() { return doLoop(); }
    void breakLoop() { doBreakLoop(); }
    bool rawSend(const QByteArray &frame) { return doSend(frame); }
    bool pacSend(const QByteArray &payload) { return doPacSend(payload); }

private:
    // 私有虚原语：实现「怎么收 / 怎么断 / 怎么发」，不决定「收到之后做什么」。
    // doLoop 由 Session<> 模板层终实现，把私有 onFrame 绑成 sink 参数递给具体会话的收循环——
    // 具体会话无论如何都要有一个"收到字节交给谁"的回调，回调本就该是 lambda 这种形态；
    // sink 是本函数调用期内的局部量，具体会话的循环体在同一次调用栈内用它，生命周期天然覆盖，
    // 不存在悬挂。分派裁决（DROP/回绝/上抛）留在基类，具体会话只管把字节递给 sink。
    // doBreakLoop / doSend（原始发送原语）由具体会话实现；doPacSend 由 Session<> 模板层终实现
    // （proto_.wrap 上信封 → 走 rawSend）——具体会话只有"把字节放上线"一个发送原语，不知信封。
    [[nodiscard]] virtual bool doLoop() = 0;
    virtual void doBreakLoop() = 0;
    virtual bool doSend(const QByteArray &data) = 0;
    virtual bool doPacSend(const QByteArray &payload) = 0;
};

// ============================================================
// Session<Derived, ParamT, ProtoT> — 会话模板层（对仗 Device<HandleT, PlanT>）
//
// 吸走具体会话的全部同构件，且全部**私有**（具体会话摸不到回调与处理器）：
//   · ParamType 导出——HandleBase<SessionT> 经此取参数类型；
//   · 协议处理器值成员 proto_（私有；ctor 变参转发其构造实参——如 DAQNet 要本机 MAC/IP，
//     无线协议的伪设备给 SleepWire——identity 处理器 + 词典一体）；
//   · 上行回调 onData_（私有；Accept 出口，具体会话无法绕过处理器直接上抛）；
//   · doLoop() final 把私有 onFrame 绑成 sink 参数，递给具体会话的收循环原语 doLoop(sink)——
//     具体会话本就需要"收到字节交给谁"的回调，回调形态本就是 lambda；sink 是 doLoop() 调用期内
//     的局部量，具体会话的收循环体在同一次调用栈内使用它，生命周期天然被覆盖，不悬挂。
//     裁决分派（DROP / 回绝 / 上抛）留在 sink 背后的 onFrame，具体会话只管把字节递给 sink；
//   · 设备枚举契约：私有纯虚 availableDevices()——具体会话实现即转发自己的公开静态
//     （枚举先于实例存在，静态是真入口；纯虚是编译器逼齐的契约）；
//   · create 工厂骨架（CRTP）：make_unique<Derived>（轻构造，不碰硬件）→ open(params)（私有纯虚，
//     经本层口径虚分派到具体会话，真连接）→ 失败即回收返 nullptr。全程不触达 Derived 私产，
//     无需 friend；失败路径的资源统一交 ~Derived 收口（析构是唯一清理点）。
//
// 具体会话只剩：公开 ctor（轻构造；常规入口是 create，工厂纪律兜底）+ 公开枚举静态 +
// 私有 open/doLoop(sink)/doBreakLoop/doSend 四原语 + I/O 原语成员。
// ============================================================
template <typename Derived, typename ParamT, typename ProtoT, typename InfoT = ParamT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;

    // 工厂骨架：轻构造 → 真连接；任一步失败返 nullptr（半成品由 ~Derived 收口，不逃出本函数）。
    [[nodiscard]] static std::unique_ptr<Derived> create(const ParamT &params, DataCallback onData)
    {
        auto s = std::make_unique<Derived>(params, std::move(onData));
        Session &raw = *s; // 上溯到本层口径：open 在本层私有可及，虚分派落到具体会话的私有 override
        if (!raw.open(params))
            return nullptr;
        return s;
    }

    // 设备枚举（NVI 入口）：转发私有纯虚——具体会话实现即转发自己的公开静态。
    [[nodiscard]] QList<InfoT> available() const { return availableDevices(); }

    // 变参尾巴转发给 proto_ 构造（PelcoD/Transparent 无参；DAQNet 要 MAC/IP）。
    // 公有：本类仍是抽象类（四原语未实现），建不出实例，无需额外防护。
    template <typename... ProtoArgs>
    explicit Session(DataCallback onData, ProtoArgs &&...protoArgs)
        : onData_(std::move(onData)), proto_(std::forward<ProtoArgs>(protoArgs)...)
    {
    }

private:
    // 终实现基类收循环入口：把私有 onFrame 绑成 sink，以参数递给具体会话的收循环原语。
    [[nodiscard]] bool doLoop() final
    {
        return doLoop([this](const QByteArray &raw) { onFrame(raw); });
    }

    // 终实现封装发送：意图 payload → 处理器上信封 → 原始发送。封不了（payload 非法 / 对端未知）
    // 即失败，不半截上线。与 doLoop() final 对仗：模板层管协议，具体会话只管 I/O。
    bool doPacSend(const QByteArray &payload) final
    {
        const QByteArray frame = proto_.wrap(payload);
        return !frame.isEmpty() && rawSend(frame);
    }

    // ── 具体会话的私有虚原语（严格实现，不参与裁决决策）──
    // 真连接（create 经本层口径虚分派；失败路径不就地清理，统一交析构收口）。
    [[nodiscard]] virtual bool open(const ParamT &params) = 0;
    // 阻塞收循环：凡收到的原始字节一律经 sink 递交——唯一提交通道；循环怎么转（轮询 / 阻塞 API /
    // cv 等待）由具体会话自定，sink 只在调用期内使用，不外泄。
    [[nodiscard]] virtual bool doLoop(const DataCallback &sink) = 0;
    // 设备枚举（契约：转发本类型的公开静态）。
    [[nodiscard]] virtual QList<InfoT> availableDevices() const = 0;

    // [worker] 裁决分派：原始数据 → 喂私有处理器 → Accept 上抛 / Reject 回送 / Drop 忽略。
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
            rawSend(r.data); // 回送即发送（处理器造好的**完整应答帧**原样上线，不再过信封）
            break;
        case Verdict::Drop:
            break;
        }
    }

    const DataCallback onData_; // 上行出口（具体会话不可见——无法绕过处理器上抛）
    ProtoT proto_;              // 本会话的协议处理器（具体会话不可见——协议知识全在 feed 里）
};
