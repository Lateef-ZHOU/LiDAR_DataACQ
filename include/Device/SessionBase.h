#pragma once
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// 通路重划终态：loop 的 sink 实参 = HandleBase::run 的 **RX 裁决执行站点**——字节递交
// 响应器（ProcesserBase 派生，Handle 派生类工厂每次建连现场制造——Pcap 甄别 / Serial 成帧
// / Sleep 直通）feed 换取 RxRuling 裁决，站点执行动作：up 经 onData_（Device 注入的上抛
// 出口）交流水线 / down 原语直发 / exit 断连。2026-07-14 器化→响应器统一收官。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// ============================================================
// SessionBase.h — 会话层双层结构（镜像 DeviceBase.h 的 DeviceBase + Device<H,T> 同文件布局）
//
//   SessionBase（非模板：同步阻塞契约，无状态）
//     ← Session<Derived, ParamT>（模板：连接参数 + 工厂骨架，本文件）
//       ← SerialSession / PcapSession / SleepSession（具体，各住 Device/{Serial,Pcap,Sleep}/）
// 三层基类全景：SessionBase ← HandleBase<SessionT>（HandleBase.h） ← DeviceBase / Device<H,C,M>（DeviceBase.h）。
//
// ── 通路重划（2026-07-12 用户裁"给 Handle 加职责，打断 Device↔Session 的双向穿透"）────
// 本层裁剪已完成（步骤一）：**协议处理器依赖整体解除**——proto_ 值成员 / onFrame_ 裁决分派 /
// pacSend 信封发送 / ProtoT 模板轴 / Protocol static_assert 全数出列，Session 还原为纯 I/O
// 机器（RAII 连接 + 阻塞收循环 + 完整帧直发）。裁决（Accept/Reject/Drop）与信封（wrap）的
// 新宿主 = Handle 派生类（族协议政策代表：有执行上下文、有钟、有属地），Verdict 跨族裁决
// 词汇随"各族自主"消亡（Serial 从不 Reject、Sleep 只会 Accept——强找的共性不再强找）。
// 2026-07-14 政策入驻收官：RX 甄别/成帧、TX 组包/信封全数落 Handle 派生类；协议家族处决
// （ProtocolBase / PcapProtocol / SerialProtocol 删除，SleepProtocol 退化纯词典），Verdict
// 裁决词汇随唯一消费者消亡。
//
// ── NVI 纪律（全栈基类统一，修正案：纯皮不留）───────────
// 公开非虚入口只在**皮下有肉**时保留（create 的工厂骨架）；纯转发皮一律废——loop 原二段式
// （公开 final 皮 + 私有虚 doLoop）随 onFrame_ 之死去皮存肉：sink 不再由本层注入、皮下无肉，
// doLoop 改名 loop 直接公开（同判 doSend→send：Reject 直调消亡后本层再无私有消费者，
// "契约声明跟消费者走"——消费者上移 Handle 层，声明随之公开）。内部原语只剩 open（create
// 骨架的虚分派点，仍私有）；protected 域只放 const 数据（params_）；派生类只供 I/O 原语，
// 不参与行为决策。
//
// RAII 机制器：create 成功即连接已建立，析构即连接关闭——「会话在 = 连接在」，
// isOpen 由 Handle 层的 session_ 指针非空表达，无需单独状态。
//
// ── 同步阻塞模型（三会话对称）───────────────────────────
//   · SerialSession : sp_blocking_read_next 轮询阻塞（libserialport）
//   · PcapSession   : pcap_loop 阻塞
//   · SleepSession  : condition_variable 截止等待
// worker 线程无任何 Qt 事件循环；发送由调用方线程直接打到 I/O 原语上（各会话自证并发安全）。
// ============================================================

// ============================================================
// SessionBase — 非模板基类：同步阻塞契约（公开纯虚，无皮）
//
//   · loop(sink)  [worker]   阻塞收循环；凡收到的字节一律经 sink 递交（唯一提交通道；回调
//                 loop 期传入——会话零回调成员，sink 寿命=调用期，盖过整个循环不悬挂）；
//                 true=干净退出（breakLoop 所致），false=I/O 异常（触发重连）。
//   · send(frame) [任意线程] 完整帧直发原语（公开——通路重划后"已封好帧"的合法来源=Handle
//                 派生类政策层；session 对象只有 Handle 层拿得到（session_ 私有 weak），
//                 公开的实际暴露面结构性收窄）。
//   · breakLoop() [任意线程] 打断 loop（线程安全）。
// 三原语具体会话直接公开 override，无中间层。
// ============================================================
class SessionBase
{
public:
    SessionBase() = default; // 纯虚类建不出实例，构造无需额外防护
    SessionBase(const SessionBase &) = delete;
    SessionBase &operator=(const SessionBase &) = delete;
    virtual ~SessionBase() = default;

    // const = 可并发调用（内部自证同步）：主线程经 Handle 的 weak_ptr<const SessionT> promote 出
    // const 视图，只能调 const 入口（send / breakLoop / available）——loop 是 worker 专属故
    // 非 const，主线程连编译都过不去，[主]/[worker] 标记升级成编译期强制。注意这层 const 是
    // **入口白名单**而非数据不可变：C 侧不透明指针（sp_port*/pcap_t*）编译器本就看不穿。
    [[nodiscard]] virtual bool loop(const DataCallback &sink) = 0;
    virtual bool send(const QByteArray &frame) const = 0;
    virtual void breakLoop() const = 0;
};

// ============================================================
// Session<Derived, ParamT> — 会话模板层（对仗 Device<HandleT, ...>）
//
// 吸走具体会话的同构件：
//   · ParamType 导出——HandleBase 模板第二参的默认值经此取（同型族原始参数即会话参数；异型
//     族如 Pcap 的会话参数是 Handle 虚派发 buildSessionParams 衍生的**机器参数**——2026-07-13
//     机器参数化：Session 对应用语义零认知，衍生物每次建连现场造、不落地）；
//   · 会话参数 params_（**private 存档**——2026-07-14 open 参数化后读取面归零，protected
//     直读随之收回，见成员注释）；
//   · create 工厂骨架（CRTP）：make_unique<Derived>（轻构造：收参持参，不碰硬件）→
//     open(params)（私有纯虚，实参即 create 所收——参数经实参链直达，不回读成员）→ 失败即
//     回收返 nullptr。全程不触达 Derived 私产，无需 friend；失败路径的资源统一交 ~Derived
//     收口（析构是唯一清理点）。
//
// （原第三模板轴 ProtoT 及 proto_ / onFrame_ / pacSend / 契约 static_assert 已随通路重划
// 出列——见文首。**原设备枚举契约 available() 及 InfoT 模板轴 2026-07-14 处决**：枚举先于
// 会话存在，现役消费通路 = UI 组合框直调 PcapInfo / SerialInfo 公开自由函数，虚成员全族零
// 调用者——"虚转发静态是唯一消不掉的转发"实为无人走的转发；设备信息不再是 Session 该操心
// 的，枚举职责归 Handle 属地（族政策宿主），设备栈内出现消费者时在 Handle 开口。）
// 具体会话只剩：ctor 继承（一行 `using Session::Session;`）+ 公开 loop / send / breakLoop
// override + 私有 open + I/O 原语成员。
// ============================================================
template <typename Derived, typename ParamT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;

    // 工厂骨架：轻构造 → 真连接；任一步失败返 nullptr（半成品由 ~Derived 收口，不逃出本函数）。
    [[nodiscard]] static std::unique_ptr<Derived> create(const ParamT &params)
    {
        auto s = std::make_unique<Derived>(params);
        Session &raw = *s;     // 上溯到本层口径：open 在本层私有可及，虚分派落到具体会话的私有 override
        if (!raw.open(params)) // 参数经实参直达（成员 params_ 仅存档，不回读）
            return nullptr;
        return s;
    }

    // 构造即持参存档。公有：本类仍是抽象类（原语未实现），建不出实例；具体会话一行 using 继承。
    explicit Session(ParamT params) : params_(std::move(params)) {}

private:
    // 真连接（实参 = create 所收连接参数；失败路径不就地清理，统一交析构收口）。
    [[nodiscard]] virtual bool open(const ParamT &params) = 0;

    // [private 存档] 会话参数：构造期收下即持有（构造契约——给你下发的参数不许丢），但
    // 2026-07-14 open 参数化后**读取面归零**（open 走实参、loop/send 不碰参数）——原 protected
    // 直读收回；是否连持有一起撤，待有定论再动。
    const ParamT params_;
};
