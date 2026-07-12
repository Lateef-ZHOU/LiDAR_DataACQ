#pragma once
#include <utility>
#include <QByteArray>
#include <QtGlobal>

// ============================================================
// TODO(通路重划 2026-07-12)：本文件待处决。用户裁"给 Handle 加职责，打断 Device↔Session 双向
// 穿透"——Session 已解除处理器依赖（proto_/onFrame_/pacSend/ProtoT 出列，步骤一完成）：Verdict
// 跨族裁决词汇失去唯一消费者（Session 分派），Accept/Reject/Drop 从"强找的共性"（Serial 从不
// Reject、Sleep 只会 Accept）退化为各族 Handle 派生类的私有控制流。三具体协议的存活知识
// （Pcap 表+甄别业务、Serial 成帧+信封+长度契约、Sleep 词典）各自收编 Handle 派生类/官邸后，
// 本契约层（ProtocolBase / Protocol<ParamT>）随之删除。下方全部文档为存量沿革，不再更新。
// ============================================================

// ============================================================
// ProtocolBase — 面向「信息流」的常态化协议处理器（裁决词汇 + 共享工厂）
//
// 动机：PcapProtocol / Pelco-D 这类协议，过去逼着 Session 在 onFrame 里自己 switch（EtherType /
//   FrameType）、维护状态（angle_ 滑窗）、自决回送（ARP 应答）——「拿收到的数据做什么」散落
//   在各 Session、由 Session 拍板。这不对：该由**协议**拍板，Session 不该替协议做决定。
//
// 新模型：Session 把收到的字节**原样**喂给自己的协议处理器（proto_.feed(raw, params_)），处理器
//   吃进原始流、吐一个裁决 Processed{verdict, data}，Session 拿到后按 verdict 干净地 switch：
//     · Accept：已解析成上层要的数据 → Session 上抛（callback → Device 状态机）。
//     · Reject：需要回应（ARP 应答等）  → Session 交给自己的回应出口（doSend 直发）。
//     · Drop：  半帧 / 无关 / 攒不够   → Session 什么都不做。
//   Session 退化成「喂数据 + 按裁决 switch」，协议知识（成帧 / 应答）全收进处理器。
//   再分层（2026-07-07）：处理器只管**信封**（成帧/校验/应答），Accept 上抛原始净数据；
//   数据流的**语义**（如 Pelco-D 应答帧型 + 码→角滑窗）归设备层私有虚 parseData（见 DeviceBase）
//   ——传输协议不听懂设备在说什么，正如它不替官邸造词（TX 侧同判）。
//   Verdict 三态借 nftables 语汇（Accept/Drop/Reject）：Reject 严格说不算“拒绝”——它的消费者是
//   Session 的回送路径，data 是处理器**造好的**应答包（非原始数据回传），沿用此名只为对齐直觉。
//
// 双层结构（对仗 DeviceBase←Device<H,T>、SessionBase←Session<>——全栈统一范式）：
//   ProtocolBase（非模板：裁决词汇 + 共享工厂） ← Protocol<ParamT>（模板：feed/wrap 纯虚契约）
//     ← SerialProtocol / PcapProtocol / SleepProtocol（具体）
// 契约住模板层的原因：feed/wrap 的签名带 ParamT（2026-07-07"处理器无状态化"裁决——连接参数
//   是 **Session 的知识**，构造期持有 params_，处理器封帧 / 造应答所需按次递入、不持任何拷贝），
//   参数类型随族走，非模板的 ProtocolBase 给不出统一签名。处理器只许持**协议状态**（如
//   SerialProtocol 的成帧缓冲——那是字节流自己的知识，不是配置）。
//   运行期照旧无多态：处理器是各 Session 的私有具体值成员，对象直调静态绑定；纯虚是给开发者
//   看的契约 + Session 模板层 static_assert 把关（对仗 HandleBase 对 SessionBase 的把关）。
//
// 基类而非 concept：三处理器有共享实现——下面 accept/reject/drop 三个裁决工厂，让派生 feed 体
//   读成 `return reject(arp);`。有共享实现即升基类（按一贯取舍）。
// ============================================================
enum class Verdict : quint8
{
    Accept, // 解析成功，data 上抛
    Reject, // 需回应，data 是造好的应答包（Session 经 doSend 回送）
    Drop,   // 忽略，data 空
};

struct Processed
{
    Verdict verdict = Verdict::Drop;
    QByteArray data;
};

class ProtocolBase
{
protected:
    ProtocolBase() = default;  // 非模板层：只供裁决工厂，不许独立成器
    ~ProtocolBase() = default; // 非虚：从无基类指针持有 / 删除

    // 裁决工厂（共享实现）：派生 feed 体用它们收口，读作 `return accept(payload);` / `reject(arp);` / `drop();`。
    [[nodiscard]] static Processed accept(QByteArray data) { return {Verdict::Accept, std::move(data)}; }
    [[nodiscard]] static Processed reject(QByteArray data) { return {Verdict::Reject, std::move(data)}; }
    [[nodiscard]] static Processed drop() { return {Verdict::Drop, {}}; }
};

// ============================================================
// Protocol<ParamT> — 协议契约层（模板：签名带族参数类型，对仗 Device<H,T> / Session<>）
//
// 两条纯虚即处理器的全部对外口径（Session 模板层唯二调用点 onFrame_/pacSend 各据其一）；
// 连接参数按次递入（const&），处理器不持配置；**协议状态**（字节流自己的知识）可持——
// Serial 的成帧缓冲 buffer_、Pcap 的 ARP 表 arpTable_ 皆是。无配置也无协议状态的
// 实现（Sleep）override 体照常写，无状态由"零数据成员"自证。
// ============================================================
template <typename ParamT>
class Protocol : public ProtocolBase
{
public:
    virtual ~Protocol() = default;

    // RX：吃原始字节流（+ 出借的连接参数——造 ARP 应答等要本机身份），吐一个裁决。
    // 成帧 / 分派 / 协议状态维护全在派生实现里。
    [[nodiscard]] virtual Processed feed(const QByteArray &raw, const ParamT &params) = 0;

    // TX 信封：意图 payload → 完整可上线帧（Pelco-D 上 FF/地址/校验和；Pcap 上以太/IP/UDP 头）。
    // 封不了（payload 非法）返空——pacSend 据此返 false。const：上信封是纯拼帧，不得有状态
    // 副作用（协议状态只归 feed 维护）；也因此可与 worker 侧 feed 并发（各会话自证）。
    [[nodiscard]] virtual QByteArray wrap(const QByteArray &payload, const ParamT &params) const = 0;
};

// 处理器族的 identity 元素（一切原样 Accept / wrap 无信封）现由 SleepProtocol 承担
// （Device/Sleep/stdSleep/SleepProtocol.h：identity 处理器 + 睡眠词典一体）——原通用 TransparentProcessor
// 唯一用户即睡眠会话，已并入；将来出现第二个无线协议会话再拆回通用类。
