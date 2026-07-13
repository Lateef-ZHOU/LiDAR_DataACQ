#pragma once
#include <algorithm>
#include <memory>
#include <vector>
#include <QByteArray>
#include <QCoreApplication>
#include "Device/ProtocolBase.h"
#include "Device/Pcap/PcapInfo.h" // 网络词汇底座（值对象 + 帧类型全族 + 甄别口 kindOf）+ PcapParams（连接参数——feed/wrap 按次借，本类不持）

// ============================================================
// TODO(通路重划 2026-07-12)：本类已被 Session 解除挂载（proto_ 出列）——feed/wrap 现无调用者，
// buildARPRequest 已内联 PcapSession::open。存活知识待迁 PcapHandle（族协议政策宿主）：
//   · 甄别 switch 业务（feed 体）→ 派生类现场生成的 sink（会话级闭包，重连自动清零）；
//   · 查表组包（wrap/effectiveMAC）→ send 拦截 [仅主]（无表可发探测+定时补射——send-miss
//     挂账的宿主终于出现：Handle 是主线程 QObject，有钟）；
//   · ARP 表 → Handle 普通成员 [仅主]（learn 投递 invokeMethod(this,...)——context 即宿主，
//     析构自动丢弃排队事件，shared_ptr 续命机制随属地宿主简化）；**连接期语义定案**
//     （2026-07-13 用户虑"放 Handle 变常驻期、与 connect 联动不优雅"）：不回 Session——回去
//     即"worker 写/主读"跨线程共享复活（本页第三代属地成果尽弃）；联动点=自家携参信号
//     connectionChanged(true) 槽内清表（事件队列 FIFO：清表后于前一连接的一切学习投递、先于
//     本连接的一切学习投递——结构性保证无需同步）；sink 只写不读表（Request 支不查表、Reply
//     支纯学习、UDP 支无关），主线程独占读写成立。
// 2026-07-13 骨架轮补注：HandleBase 通路已断（sink 构造期生成 + send 政策口 + rawSend 原语 +
// buildSessionParams 参数虚派发——Session 已机器参数化，对应用语义零认知）。
// **案 2 定案（同日）：ARP 学习机制整体封存**——现役采集卡不答 ARP，学习表 / 探测 / 补射 /
// 生效序对其恒为死代码；deviceMAC 回归 PcapParams（静态寻址 = 原始套接字模式，send 组包直读
// 参数自带 MAC），同日骨架轮的 setDeviceMAC 旁门随之撤销。本文件自此为**封存蓝本**（无人
// include 不碍编译）：learn 属地投递 / lookup / effectiveMAC 生效序 / 复位铃清表 / 建连探测 /
// 定时补射——UDP 云台（答 ARP 的设备）到货按案 1 复活，届时按本页三代演化直接编入 PcapHandle。
// 仍存活待迁：feed 甄别 switch 的业务形状（sink 政策蓝本——应答支保留、学习支按案 2 裁）与
// wrap 查参组包（send 政策蓝本）。迁毕本文件删除。
// 2026-07-14 补注：PcapParams 已随迁 PcapDevice.h 并改名 **PcapHandleParams**（参数各归宿主
// 类之前）——本蓝本内的 PcapParams 字样编入时按新名读。
// ============================================================

// ============================================================
// PcapProtocol — IP/UDP/ARP 传输层协议处理器（裁决 + ARP 表 + 身份映射）
//
// 本类曾名 DAQNet。2026-07-12 帧的基本行为（甄别 / 读口 / 组包）随数据归 PcapInfo.h 帧对象
// 之后，本类不再认识任何字节与偏移，只剩三件事（对称 SerialProtocol）：
//   · RX（feed）：pcap 已交付完整以太帧，PcapSession 把它**原样** feed 进来 → switch (kindOf)
//     甄别分派（帧种即枚举——线上分用键的复合读出，case 即业务）。帧怎么读、应答什么形状
//     全是词汇（帧对象）的知识，本类只做**裁决**（Accept / Reject / Drop 的归类）与**身份
//     映射**（params 里谁是本机、谁是设备）。
//   · TX（wrap）：意图 payload（设备命令）→ 完整 UDP 帧；目的 MAC 走生效序（查表 ?: 配置）。
//   · ARP 表 arpTable_（IP→MAC 学习表；协议状态——"字节流自己的知识"，SerialProtocol::
//     buffer_ 判例）。**主线程属地**（2026-07-12 用户裁"映射表属于主线程，更新表要投递事
//     件"）：表内容只在主线程读写——wrap→effectiveMAC[仅主] 直读，feed[worker] 不亲手改表，
//     学习项投递主线程事件队列落账；同一属地内读写天然串行，同步原语整体消亡（第三代形态：
//     mutex（低级被裁）→ atomic 不可变快照 → **属地 + 投递**——能消除共享就不同步共享）。
//     学习项压配置：活网络的自证 > 人的假设。
// ============================================================
class PcapProtocol final : public Protocol<PcapParams>
{
public:
    // ── RX [worker]：完整以太帧原样喂入 → switch 甄别分派（帧种即枚举，case 即业务；收编口
    // 的类型担保 = case 标签）。ARP 两支同以 targetIP==本机 为门（BPF 的 arp dst host 已预滤，
    // 协议自证不依赖滤器）：问到本机 → 造应答回送（问到谁谁作答，镜像知识归词汇 ARPReply）；
    // 答给本机 → 学习项投递主线程落账（产物是协议状态不是数据，裁决仍 Drop）。UDP 载荷零拷贝
    // 上抛（bodyView 视图寿命 = 本次同步递交链，与 PcapSession::onPacket 的 fromRawData 同一
    // 契约——收集器落账即深拷）；空载荷不设判空分支（Serial 判例：产出空不空由收集器自决）。
    [[nodiscard]] Processed feed(const QByteArray &raw, const PcapParams &params) override
    {
        switch (kindOf(raw))
        {
        case FrameKind::UDPDatagram:
            return accept(UDPDatagram(raw).bodyView());
        case FrameKind::ARPRequest:
        {
            const ARPRequest request(raw);
            return request.targetIP() == params.hostIPv4
                       ? reject(ARPReply(request, params.ifaceInfo.macAddress))
                       : drop();
        }
        case FrameKind::ARPReply:
        {
            const ARPReply reply(raw);
            if (reply.targetIP() == params.hostIPv4)
                learn(reply.senderIP(), reply.senderMAC());
            return drop();
        }
        default:
            return drop(); // Unknown：不认识的种类 / 结构长度不足
        }
    }

    // ── TX 信封 [仅主]：设备命令 payload → 完整 UDP 帧（六元组即会话参数本身，按次借用；目的
    // MAC 走生效序 effectiveMAC——直读主线程属地的表：pacSend 的全部调用面（UI/看门狗/协程）
    // 本就在主线程，属地即并发自证）。目的 MAC 未知（未配置且未学到）返空，pacSend 据此失败。
    // 组包 = 构造 UDPDatagram（种类字段各分支自盖）——**构造即完整报文**（返回即隐式收窄到
    // 基类，CoW 浅拷零字节复制）。（send-miss 主动补射 = TX Verdict 词汇页，待新设备到货落地。）
    [[nodiscard]] QByteArray wrap(const QByteArray &payload, const PcapParams &params) const override
    {
        const MAC dst = effectiveMAC(params);
        if (dst.isNull())
            return {}; // 目的 MAC 未知（未配置且未学到）：拒发，pacSend 据此失败
        return UDPDatagram(dst, params.ifaceInfo.macAddress, params.hostIPv4, params.deviceIPv4,
                           params.hostPort, params.devicePort, payload);
    }

    // ── 连接期 ARP 探测帧（PcapSession::open 尾部 fire-and-forget 直发）：问设备 IP 的 MAC。
    // 请求的形状归词汇（ARPRequest 类型本身），本函数只做身份映射：本机 = 问方、设备 = 所问；
    // 应答回流 feed 学习（投递主线程落账）。不答 ARP 的设备（采集卡）石沉大海零伤害——静态
    // 表项照常生效。
    [[nodiscard]] static QByteArray buildARPRequest(const PcapParams &params)
    {
        return ARPRequest(params.ifaceInfo.macAddress, params.hostIPv4, params.deviceIPv4);
    }

private:
    // ── ARP 表（协议状态："字节流自己的知识"，主线程属地）────
    // 属地纪律：表内容只在主线程读写。读者 = wrap→effectiveMAC[仅主]；写者 = feed[worker]
    // 投递的事件（qApp 队列，主线程执行）——同一属地内读写天然串行，无锁无原子（对齐
    // cachedMeta_/onDone_ 的 [仅主] 纪律；前代 atomic 不可变快照随共享消除退休）。
    // 寿命：事件闭包按值持表 shared_ptr 与深拷的表项（mid 产物自有内存，与 pcap 缓冲无关）
    // ——会话中途亡，排队事件安全落在 refcount 续命的表上（落进没人再读的表，无害）。
    // 表随会话生灭 = 免费过期语义。
    class ARPEntry
    {
    public:
        IPv4 ipv4;
        MAC mac;
    };
    using ARPTable = std::vector<ARPEntry>;

    // 记表 [worker 发起 / 主线程落账]：学习项投递主线程事件队列——已有表项覆盖（设备重启 /
    // 换网卡换 MAC 即刷新）/ 无则追加。投递不是择时（事件即到即办，不设钟）——"处理器有权
    // 指挥、无权择时"宪法无恙。
    void learn(const IPv4 &ipv4, const MAC &mac) const
    {
        QMetaObject::invokeMethod(
            qApp,
            [table = arpTable_, ipv4, mac]
            {
                if (const auto it = std::ranges::find(*table, ipv4, &ARPEntry::ipv4); it != table->end())
                    it->mac = mac;
                else
                    table->push_back({ipv4, mac});
            },
            Qt::QueuedConnection);
    }

    // 查表 [仅主]：属地直读（feed 不查表——学习项只进不出，唯一读者是 wrap→effectiveMAC）。
    [[nodiscard]] MAC lookup(const IPv4 &ipv4) const
    {
        const auto it = std::ranges::find(*arpTable_, ipv4, &ARPEntry::ipv4);
        return it != arpTable_->end() ? it->mac : MAC{};
    }

    // 生效 MAC [仅主]（学习项压配置：活网络的自证 > 人的假设）。配置槽 = 静态表项——不答 ARP
    // 的设备（采集卡）全靠它；isNull = 未知，由封包守卫按"未知"拒发。
    [[nodiscard]] MAC effectiveMAC(const PcapParams &params) const
    {
        const MAC learned = lookup(params.deviceIPv4);
        return learned.isNull() ? params.deviceMAC : learned;
    }

    // 主线程属地的表。指针 const = 构造期定死永不重指（worker 只拷贝它发起投递——拷贝无写、
    // 无竞争）；内容 [仅主]。恒有实体（空表一小块，不为"从不学习的设备"设空指针分支）。
    const std::shared_ptr<ARPTable> arpTable_ = std::make_shared<ARPTable>();
};
