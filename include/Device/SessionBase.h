#pragma once
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
#include <QByteArray>
#include <QList>
#include "Device/ProtocolBase.h" // Protocol<ParamT> / Verdict / Processed（Session::onFrame_ 裁决分派用）

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// Device 把成员 lambda onData_（私有虚 parseData 解语义 → 收集器流水线）交给 Handle 构造，
// Handle 在每次建会话时转交给 Session；协议处理器裁决为 Accept 后 Session 经它上抛给 Device。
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
// ── NVI 纪律（全栈基类统一，修正案：纯皮不留）───────────
// 公开非虚入口只在**皮下有肉**时保留（loop 的 sink 绑定、pacSend 的信封+守卫）；纯转发皮一律废，
// 虚函数直接公开（breakLoop / available）——唯一消不掉的转发是「派生虚 override 转发公开静态」
// （available→availablePorts：多态入口本身即那层转发）。其余纪律不变：内部原语仍私有虚
// （doLoop(sink)/doSend/open——派生可 override 私有虚，访问控制只管调用不管覆写）；protected 域
// 只放 const 数据（本层无）；派生类只供数据 / 实现原语，不参与行为决策。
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
// SessionBase — 非模板基类：同步阻塞契约（公开纯虚，无皮）
//
//   · loop()      [worker]   阻塞收循环；true=干净退出（breakLoop 所致），false=I/O 异常（触发重连）。
//                 终实现在 Session<> 模板层（loop() final 把成员 lambda onFrame_ 作 sink 递给具体
//                 会话的收循环原语 doLoop(sink)——注入 sink 即那层的肉，二段式保留在模板层）。
//   · breakLoop() [任意线程] 打断 loop（线程安全）：具体会话直接公开 override，无中间层。
// 发送不在本层：pacSend（意图 payload → 信封 → 上线，唯一公开发送口）绑着协议处理器，落在
// Session<> 模板层做**实体**；完整帧直发（doSend 原语）是会话内务（Reject 回送用），不公开——
// 上层没有"已封好帧"的合法来源，也就不该有薄转发替它站台。
// ============================================================
class SessionBase
{
public:
    SessionBase() = default; // 纯虚类建不出实例，构造无需额外防护
    SessionBase(const SessionBase &) = delete;
    SessionBase &operator=(const SessionBase &) = delete;
    virtual ~SessionBase() = default;

    // const = 可并发调用（内部自证同步）：主线程经 Handle 的 weak_ptr<const SessionT> promote 出
    // const 视图，只能调 const 入口（breakLoop / pacSend / available）——loop 是 worker 专属故
    // 非 const，主线程连编译都过不去，[主]/[worker] 标记升级成编译期强制。注意这层 const 是
    // **入口白名单**而非数据不可变：C 侧不透明指针（sp_port*/pcap_t*）编译器本就看不穿。
    [[nodiscard]] virtual bool loop() = 0;
    virtual void breakLoop() const = 0;
};

// ============================================================
// Session<Derived, ParamT, ProtoT> — 会话模板层（对仗 Device<HandleT, PlanT>）
//
// 吸走具体会话的全部同构件（回调与处理器私有，具体会话摸不到）：
//   · ParamType 导出——HandleBase<SessionT> 经此取参数类型；
//   · 连接参数 params_（**protected const**：构造期收下即持有——参数是 Session 的连接知识，
//     给你下发的参数不许丢。具体会话 open/doLoop 同域直读；协议处理器封帧/造应答按次递入
//     （feed/wrap 的 ParamT 形参），不复制到任何别处）；
//   · 协议处理器值成员 proto_（私有；**默认构造**——处理器无配置状态，只许有协议状态如成帧缓冲，
//     原变参转发尾巴随"处理器无状态化"裁决消亡）。ProtoT 须派生自 Protocol<ParamT>（契约层，
//     static_assert 把关——对仗 HandleBase 对 SessionBase 的把关），feed/wrap 调的是契约口径，
//     具体值成员对象直调静态绑定（运行期无多态）；
//   · 上行回调 onData_（私有；Accept 出口，具体会话无法绕过处理器直接上抛）；
//   · loop() final（公开）：把成员 lambda onFrame_ 作 sink 递给具体会话的收循环原语
//     doLoop(sink)——具体会话本就需要"收到字节交给谁"的回调，回调形态本就是 lambda，裁决分派
//     直接住在 lambda 体里（对齐 Device::onData_ 范式：定义点在类内，闭包体直接可及私有成员，
//     "绑成 sink 的薄转发"消亡）；成员寿命=会话寿命，盖过 doLoop 的整个调用期，不悬挂。
//     裁决分派（DROP / 回绝 / 上抛）在 onFrame_ 体内，具体会话只管把字节递给 sink；
//   · 设备枚举契约：公开纯虚 available()——具体会话公开 override 即转发自己的公开静态
//     （枚举先于实例存在，静态是真入口；纯虚是编译器逼齐的契约；「虚转发静态」是唯一消不掉的转发，
//     多态入口本身即那层转发，故虚函数直接公开、不再套皮）；
//   · create 工厂骨架（CRTP）：make_unique<Derived>（轻构造：收参持参，不碰硬件）→ open()（私有
//     纯虚，读 params_ 真连接——参数构造期已持有，不再递第二遍）→ 失败即回收返 nullptr。全程
//     不触达 Derived 私产，无需 friend；失败路径的资源统一交 ~Derived 收口（析构是唯一清理点）。
//
// 具体会话只剩：ctor 继承（一行 `using Session::Session;`）+ 公开 breakLoop/available
// override + 私有 open/doLoop(sink)/doSend 原语 + I/O 原语成员。
// ============================================================
template <typename Derived, typename ParamT, typename ProtoT, typename InfoT = ParamT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;

    static_assert(std::is_base_of_v<Protocol<ParamT>, ProtoT>,
                  "ProtoT 必须派生自 Protocol<ParamT>（协议契约层：feed/wrap 签名带族参数类型）");

    // 工厂骨架：轻构造 → 真连接；任一步失败返 nullptr（半成品由 ~Derived 收口，不逃出本函数）。
    [[nodiscard]] static std::unique_ptr<Derived> create(const ParamT &params, DataCallback onData)
    {
        auto s = std::make_unique<Derived>(params, std::move(onData));
        Session &raw = *s; // 上溯到本层口径：open 在本层私有可及，虚分派落到具体会话的私有 override
        if (!raw.open())   // 参数构造期已持有（params_），open 直读，不递第二遍
            return nullptr;
        return s;
    }

    // 设备枚举契约（公开纯虚，无皮）：具体会话公开 override 即转发自己的公开静态。
    [[nodiscard]] virtual QList<InfoT> available() const = 0;

    // [worker] 终实现基类收循环（公开 final）：把成员 lambda onFrame_ 作 sink 递给具体会话的
    // 收循环原语 doLoop(sink)——注入"字节交给谁"即本层的肉，裁决分派在 onFrame_ 体内。
    [[nodiscard]] bool loop() final { return doLoop(onFrame_); }

    // [任意线程] 封装发送——唯一公开发送口（实体非转发：上信封 + 守卫）：意图 payload → 处理器
    // wrap 上信封（连接参数按次出借）→ doSend 上线。封不了（payload 非法）即失败，不半截上线。
    // const = 可并发调用（wrap 无状态 + doSend 各会话自证）。
    bool pacSend(const QByteArray &payload) const
    {
        const QByteArray frame = proto_.wrap(payload, params_);
        return !frame.isEmpty() && doSend(frame);
    }

    // 构造即持参：参数是 Session 的连接知识，收下就不丢——open 读它连接、proto_ 按次借它封帧/
    // 造应答。公有：本类仍是抽象类（四原语未实现），建不出实例；具体会话一行 using 继承。
    Session(ParamT params, DataCallback onData) : params_(std::move(params)), onData_(std::move(onData)) {}

protected:
    // protected 只放 const 数据（NVI 纪律白名单，对仗 HandleBase::statusBar_）：具体会话的
    // open/doLoop 同域直读，会话存续期内参数不变（换参数 = 拆旧建新，HandleBase 把关）。
    const ParamT params_;

private:
    // ── 具体会话的私有虚原语（严格实现，不参与裁决决策）──
    // 真连接（读 params_；create 经本层口径虚分派；失败路径不就地清理，统一交析构收口）。
    [[nodiscard]] virtual bool open() = 0;
    // 阻塞收循环：凡收到的原始字节一律经 sink 递交——唯一提交通道；循环怎么转（轮询 / 阻塞 API /
    // cv 等待）由具体会话自定，sink 只在调用期内使用，不外泄。
    [[nodiscard]] virtual bool doLoop(const DataCallback &sink) = 0;
    // [任意线程] 原始发送原语：一帧已封好的完整帧原样上线（const=可并发调用，各会话自证——
    // 需内部状态的会话如 Sleep 用 mutable+互斥，诚实因内同步）。
    // 声明在本层而非 SessionBase：消费者只有本层的 pacSend 与 onFrame_(Reject)，契约跟消费者走。
    virtual bool doSend(const QByteArray &frame) const = 0;

    const DataCallback onData_; // 上行出口（具体会话不可见——无法绕过处理器上抛）
    ProtoT proto_;              // 本会话的协议处理器（具体会话不可见——协议知识全在 feed 里）

    // [worker] 裁决分派（成员 lambda，对齐 Device::onData_ 范式——原具名函数 onFrame + loop()
    // 里的绑定 lambda 两层并一层）：原始数据 → 喂私有处理器（连接参数按次出借——造 ARP 应答等
    // 要本机身份）→ Accept 上抛 / Reject 回送 / Drop 忽略。闭包只捕获 this，初始化不依赖
    // 声明序（proto_/params_/onData_ 都在调用期才触达）。
    const DataCallback onFrame_ = [this](const QByteArray &raw)
    {
        const Processed r = proto_.feed(raw, params_);
        switch (r.verdict)
        {
        case Verdict::Accept:
            if (onData_)
                onData_(r.data); // 上抛给 Device 状态机
            break;
        case Verdict::Reject:
            doSend(r.data); // 回送即发送（处理器造好的**完整应答帧**直发原语，不再过信封）
            break;
        case Verdict::Drop:
            break;
        }
    };
};
