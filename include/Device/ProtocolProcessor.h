#pragma once
#include <utility>
#include <QByteArray>
#include <QtGlobal>

// ============================================================
// ProtocolProcessor — 面向「信息流」的常态化协议处理器（基类 + 裁决类型）
//
// 动机：DAQNet / Pelco-D 这类协议，过去逼着 Session 在 onFrame 里自己 switch（EtherType /
//   FrameType）、维护状态（angle_ 滑窗）、自决回送（ARP 应答）——「拿收到的数据做什么」散落
//   在各 Session、由 Session 拍板。这不对：该由**协议**拍板，Session 不该替协议做决定。
//
// 新模型：Session 把收到的字节**原样**喂给自己的协议处理器（proto_.feed(raw)），处理器吃进
//   原始流、吐一个裁决 Processed{verdict, data}，Session 拿到后按 verdict 干净地 switch：
//     · Accept：已解析成上层要的数据 → Session 上抛（callback → Device 状态机）。
//     · Reject：需要回应（ARP 应答等）  → Session 交给自己的回应出口（如 replyARP）。
//     · Drop：  半帧 / 无关 / 攒不够   → Session 什么都不做。
//   Session 退化成「喂数据 + 按裁决 switch」，协议知识（成帧 / 状态 / 应答）全收进处理器。
//   Verdict 三态借 nftables 语汇（Accept/Drop/Reject）：Reject 严格说不算“拒绝”——它的消费者是
//   Session 的 replyARP，data 是处理器**造好的**应答包（非原始数据回传），沿用此名只为对齐直觉。
//
// 基类而非 concept：serial（PelcoD）/ pcap（DAQNet）两个处理器有共享实现——下面 accept/reject/drop
//   三个裁决工厂，让派生 feed 体读成 `return reject(arp);`。有共享实现即升基类（按一贯取舍）。
//   注意基类是**契约载体**，非 runtime 多态载体：各 Session 持有自己**具体**的处理器值成员、
//   静态调 feed（编译期去虚化），vtable 在热路径上并不参与。
// ============================================================
enum class Verdict : quint8
{
    Accept, // 解析成功，data 上抛
    Reject, // 需回应，data 是造好的应答包（Session 交 replyARP 回送）
    Drop,   // 忽略，data 空
};

struct Processed
{
    Verdict verdict = Verdict::Drop;
    QByteArray data;
};

class ProtocolProcessor
{
public:
    virtual ~ProtocolProcessor() = default;

    // RX：吃原始字节流，吐一个裁决。派生类按各自协议实现（成帧 / 分派 / 状态维护全在这里面）。
    [[nodiscard]] virtual Processed feed(const QByteArray &raw) = 0;

    // TX 信封：意图 payload → 完整可上线帧（Pelco-D 上 FF/地址/校验和；DAQNet 上以太/IP/UDP 头）。
    // 封不了（payload 非法 / 对端未知）返空——pacSend 据此返 false。const：上信封是纯查表+拼帧，
    // 不得有状态副作用（协议状态只归 feed 维护）；也因此可与 worker 侧 feed 并发（各会话自证）。
    [[nodiscard]] virtual QByteArray wrap(const QByteArray &payload) const = 0;

protected:
    // 裁决工厂（共享实现）：派生 feed 体用它们收口，读作 `return accept(payload);` / `reject(arp);` / `drop();`。
    [[nodiscard]] static Processed accept(QByteArray data) { return {Verdict::Accept, std::move(data)}; }
    [[nodiscard]] static Processed reject(QByteArray data) { return {Verdict::Reject, std::move(data)}; }
    [[nodiscard]] static Processed drop() { return {Verdict::Drop, {}}; }
};

// ============================================================
// TransparentProcessor — 透明协议（处理器族的 identity 元素）
//
// 无线协议的会话（伪设备 Sleep：数据自产、无需解析）用它保持三会话与处理器模型全对称：
// 一切原样 Accept 上抛。Session<D,P,ProtoT> 模板因此无需为"无协议"开特例。
// ============================================================
class TransparentProcessor final : public ProtocolProcessor
{
public:
    [[nodiscard]] Processed feed(const QByteArray &raw) override { return accept(raw); }
    [[nodiscard]] QByteArray wrap(const QByteArray &payload) const override { return payload; } // 无信封，identity
};
