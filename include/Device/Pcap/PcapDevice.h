#pragma once
#include <atomic>
#include <memory>
#include <optional>
#include <utility>
#include <pcap.h>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include "Algorithm/SO3.h"            // Actuation（PcapAcqMeta::world——本帧世界朝向作动量）
#include "Device/DeviceBase.h"        // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h"        // Handle<> / RXRuling / TXRuling / DataCallback
#include "Device/Pcap/PcapProtocol.h" // 网络协议词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Handle + Device，一文件）
//
//   PcapParams（扁平核心参数——四十二续两半边合一）
//     → PcapHandle（协议栈具体类：Handle<PcapParams, PcapConn> 遗留接口全实现——pcap
//       conn 四口 + buildFilter 谓词衍生 + RX/TX 两裁决 + 信号 moc 兑现；ARP 学习态住 PcapConn）
//       → PcapAcqMeta（运行词汇——二十三裁自 PcapAcqMeta.h 迁入）+ PcapDevice =
//         Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// 连接/协议/运行层的通用行为已分别收进 Handle<>/DeviceCore-Device<H,T>
// （见 HandleBase.h / DeviceBase.h——四十六修三单模板根 Handle<>），本文件里的具体类因此很薄——遂合并
// 一文件。NetworkInterfaceInfo + 枚举独立在 PcapProtocol.h（原 PcapInfo.h，二十一裁改名——
// UI 组合框的轻量入口，不必为了数据结构拖进本文件的设备栈重依赖）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的
// connectionChanged(bool) 信号（虚派发——本类 moc 兑现）。
// ============================================================

// ============================================================
// PcapParams —— 连接参数（四十二续扁平合一：原 PcapSessionParams/PcapHandleParams 两半边
// 处决——onTX 的组包判据暴露"Handle 层有资格知道目标 IP"，两类重叠度就此升至**完全
// 重叠，只是解释方式不同**[用户]：同一组数值，连接件读作开卡/过滤材料、协议件读作
// 组包/应答/学习身份。一份数值两种解释——"信息重叠可以重复"判例随双类退役；ARPEntry/
// arpTable 词汇一并消亡 [单对端模型：学习退化为 deviceMAC_ 活值更新，多对端需求出现时再
// 复活表]）。核心参数先自写——更标准的参数形态待找 PcapProtocol（原 PcapInfo）取经 [用户预留]。
//   开卡 = host.pcapDeviceName；过滤四元组 = 两 IP + 两端口（buildFilter 全材料）；
//   组包六元组 = 两 MAC + 两 IP + 两端口；应答身份 = host.macAddress；学习种子 = deviceMAC
//   （可空——学习活值住 PcapConn::arp 原子槽 [ArpState.deviceMAC]，本原件不漂移 [重连判据]）。
// **本类即"休眠种子"**（2026-07-18）：只 run()/start() 碰它（connOpen 拷进 conn / 重连比较键），
// policy 从此取材于 conn、不读 params_（见 Handle<>::params_ 注 + PcapConn 注）。判等全字段
// （皆真参数，同为重连判据）——学习活值不写回本类，故比较键不漂移。
// ============================================================
class PcapParams
{
public:
    // 本机网卡一体（2026-07-18 用户裁"pcapDeviceName 和 hostMAC 用 NetworkInterface 代替"）：
    // NetworkInterfaceInfo 本就是**网卡名 + 本机 MAC** 的一对（UI 组合框直接给出），无须再拆成两个
    // 扁平字段——`host.pcapDeviceName` 开卡、`host.macAddress` 作组包 srcMAC / ARP 应答身份。
    NetworkInterfaceInfo host;
    IPv4 hostIPv4;          // 本机 IP（过滤 / 组包 srcIP——网卡框不带 IP，仍单列）
    IPv4 deviceIPv4;        // 对端 IP（过滤 / 组包 dstIP / 学习匹配 key）
    MAC deviceMAC;          // 对端 MAC 种子（组包 dstMAC 初值——可空，Reply 学习补/换活值）
    quint16 hostPort = 0;   // 本机 UDP 端口（过滤 / 组包）
    quint16 devicePort = 0; // 对端 UDP 端口（过滤 / 组包）

    bool operator==(const PcapParams &o) const
    {
        // host == 比设备名（NetworkInterfaceInfo 的身份键——同名必同 MAC，本机 MAC 由网卡定）
        return host == o.host && hostIPv4 == o.hostIPv4 && deviceIPv4 == o.deviceIPv4 &&
               deviceMAC == o.deviceMAC && hostPort == o.hostPort && devicePort == o.devicePort;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

// ============================================================
// ArpState — ARP 学习态**一体**（2026-07-18 用户裁"两个原子叠起来就不是原子了，直接把这俩
// 绑起来"）：deviceMAC 与挂起报文本是一对——学到 MAC 的同时要摘走挂起报文补发，这两步若是
// 两个独立原子（store MAC + exchange pending），中间会被 onTX 插入而漏发/错发。绑成一个结构、
// 由一个 `atomic<shared_ptr<const ArpState>>` 承载，"学 MAC + 摘挂起"遂是**一次 exchange**。
//   · deviceMAC.isNull() = 对端 MAC 未知；pending.isEmpty() = 无挂起报文。
//   · 值语义整体持有（藏在 shared_ptr 后，MAC/QByteArray 非平凡也无碍）——换态即换整块。
// ============================================================
struct ArpState
{
    MAC deviceMAC;      // isNull() = 对端 MAC 未知（组包 dstMAC）
    QByteArray pending; // isEmpty() = 无挂起报文（MAC 未解析期暂存，单块覆写）
    ArpState(MAC mac, QByteArray p) : deviceMAC(std::move(mac)), pending(std::move(p)) {}
};

// ============================================================
// PcapConn — 数采连接对象（2026-07-18：pcap_t 是 C 不透明类型、装不下字段，故仿 SerialConn 包
// 一层 struct，把 policy 要的一切都收进来——"handle 子类状态全进 conn、params_ 只留 run 碰"[用户]）
//
// **三类数据定型（2026-07-18 十六裁：设备指针/构建器参数 const、运行期变量原子）**——句柄的
// 并发契约写进类型：前两类构造即终身（const = "并发读安全"的编译期担保，谁想写谁编译不过），
// 可变的只剩原子槽：
//   ① 设备指针（const）：pcap_t*（拆解知识唯一住删除器 close = pcap_close + delete，外来类型
//      给不了析构；const 成员不碍 delete）；
//   ② 构建器参数（const）= 整体一份 PcapParams（connOpen 一次性拷入）：组包/应答要的本机
//      MAC/IP、对端 IP、两端口全在其内——onRX/onTX 取材于 `conn->params.*`，不再读 params_。**不逐
//      字段照抄**（"持有一个 PcapParams 成员不就行了"[用户 2026-07-18]）；
//   ③ 运行期变量 = 一个原子槽 arp（对仗 Device 的 run_）：载荷 ArpState{deviceMAC, pending} 一体
//      （见其注——**两态绑一起才能一次 exchange 原子完成"学 MAC + 摘挂起"**）。onRX[worker]
//      exchange 学习、onTX[main] load + CAS 暂存，**原子即同步**——原 BlockingQueuedConnection
//      阻塞交接连同其环等死锁窗口一并删除。**指向物 const（shared_ptr<const ArpState>）即"先造
//      好数据、再换指针"的申告**[十九裁原则①：他线程要访问的运行态 = 原子指针 + 不可变载荷，
//      换手永远整块替换]。**"conn 原子 + 内部运行态原子"的二级形态在本类降
//      不得**（十六裁用户自陈：主线程要在 arp 缺 MAC 时暂存 payload、worker 要清 pending 存
//      deviceMAC——真两线程的账；Device 侧 collector 去原子化的判据"谁的线程谁的账"在此反向
//      成立。无妨：写 arp 只在 ARP 帧与 send 时，**不是热路径**）。
// 新连接新对象：学习态随旧 conn 湮灭、种子由 connOpen 从 params 重播——"断线重连清活值"
// 结构性自动（原属地联动 onConnectionChanged 遂删）。
// ============================================================
struct PcapConn
{
    pcap_t *const p = nullptr; // ① 设备指针（构造即终身；删除器 close 拆）

    // ② 构建器参数：**整体持有一份 PcapParams**（2026-07-18 用户裁"你不用全部照抄 PcapParams 的成员，
    // 持有一个 PcapParams 成员不就行了"）——connOpen 一次性拷入，const 即构造后只读（组包/应答
    // 取材于此、不读 params_）。原逐字段照抄（hostMAC/hostIPv4/…）纯冗余，一份 params 收口。
    const PcapParams params;

    // ③ 运行期变量一体（原子——worker 学 / main 用）：null = 全新未学（对端 MAC 未知、无挂起）。
    // **MAC/QByteArray 非平凡可拷贝、atomic<ArpState> 不成立**，故藏在 shared_ptr 后原子换手。
    std::atomic<std::shared_ptr<const ArpState>> arp;

    static void close(PcapConn *c)
    {
        pcap_close(c->p);
        delete c;
    }
};

// ============================================================
// PcapHandle — 数采协议栈具体类（四十三续 Session/Handle 合并：原 PcapSession 类消亡，
// **遗留接口全在此实现**——句柄控制层 conn 四口 + 协议决策层 RX/TX 两口，一类收口）
//
// ── 句柄控制层（机制面，原 PcapSession）────
// pcap_t 是 C 不透明结构体，conn 四口围绕它：connOpen（开卡 + 装滤，产 shared_ptr——
// 拆解知识 = 注入的 &pcap_close 删除器，外来类型给不了析构）/ connLoop（pcap_loop 阻塞
// 收，onPacket 回译 user 为 sink 直交字节 [四十六修四：字节出口由基类塞进来——静态回调
// 不碰对象]）/ connBreak / connSend（完整帧直发）。
// 句柄即状态（三十三续）：上下架/promote 保活全在 Handle<> 机件——send·stop
// [任意线程] 到手的句柄引用已被 promote 续命，与 worker 拆资源零竞态。
// **谓词衍生归本类**（三十六续）：BPF 谓词的唯一消费者 = open 的 pcap_compile，组装知识
// 随消费点（口跟着封装知识走）——open 现场从过滤四元组衍生（衍生物连落座都不落）。
//
// ── 协议件（原 PcapHandle）+ ARP 学习──── **本官邸零可变成员**（2026-07-18）
// 双向裁决（四十一续）：onRX 甄别分派 / onTX 组包——动作全在 Handle<>；**取材于 conn**
// （配置 + 学习态全在 PcapConn，见其注——params_ 只留 run 碰）。**探测已建（四十四续 +
// 修正案）**：onTX 遇对端 MAC 未知即**CAS 暂存报文进 conn->arp + 借 Encode 支发 ARP 探测**
// （真实协议栈 sendto 语义——受理挂起）；Reply 支**一次 exchange 学到 MAC + 摘挂起**，补发
// **借 Reject 机制出线**（"把动作标准化，避免自己 send"[用户]——派生类零自发送）。
// **线程模型大简（2026-07-18）**：学习态是 conn 的**一个**原子槽 arp（载荷 ArpState{deviceMAC,
// pending} 一体——两态绑一起才能一次 exchange 原子完成"学 MAC + 摘挂起"，见 ArpState 注），
// onRX[worker] exchange、onTX[main] load+CAS——**原子即同步**，原 BlockingQueuedConnection
// 阻塞交接连同其环等死锁窗口（曾是真机观察点）一并删除；配置是 conn 构造期只读拷贝，并发读安全。
// （定时补射**不设**——2026-07-19 用户定案"不用再考虑"：丢探测靠下次 send 再触发，穷人版
//   自愈即终态，本项销账。）
// ============================================================
class PcapHandle final : public Handle<PcapParams, PcapConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（四十六修三——模板基类不吃 moc，发射体住具体类）

public:
    // 构造零职责（2026-07-18：原"属地联动自连"[ARP 种子初始化槽 onConnectionChanged] 已删——
    // 种子改由 connOpen 从 params 拷入 PcapConn、断连清活值靠新 conn 湮灭，联动无事可做）：
    // (statusBar, onData) 直达基类，与 Serial 同形零联动零自连。
    using Handle::Handle;

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

signals:
    // 连接态信号（moc 兑现的虚派发发射体——基类 run 虚派发即发射 [worker→queued]）：
    // UI 装饰（DAQDock/AppWindow 直连本 PMF）与上方属地联动共同的依据。
    void connectionChanged(bool connected) override;

private:
    // ══ 句柄控制层（conn 四口 [Handle<> 声明]——机制面：与 pcap_t 打交道，不懂协议）══

    // 真连接：开卡 + 编译 BPF 过滤器（buildFilter 现场衍生）+ **把 policy 配置拷进 PcapConn、
    // 对端 MAC 种子上架**——句柄一到手即交删除器接管，失败路径 return 空即自清（四十五续：
    // 拆解知识唯一住删除器）。实现见类外。
    [[nodiscard]] std::shared_ptr<PcapConn> connOpen(const PcapParams &params) override;

    // BPF 谓词衍生（材料 = 过滤四元组；**全部业务组合收拢于此**——谓词链摊平范式：帧类
    // 谓词纯机制、全字段 any-able，"哪些字段关心"是本调用点的业务申告）——**"过滤器筛
    // 字段、裁决认种类"的分工**：此处申告的字段谓词即字段级筛选的唯一岗（onRX 信任
    // 放行结果不重复判）：
    //   · target = 本机的 ARP（**op 省略 = Request/Reply 合体收**——三十九续 ARP 学习
    //     启建："Handle 层就是要学习 ARP 的，势必要收 ARPReply"[用户]；targetIP 同字段
    //     天然覆盖"问本机的 Request"与"答本机的 Reply"双语义，省略 op 子句即代 pcap 做的
    //     合并优化）；
    //   · 对端 → 本机的 UDP 流（四字段收方向匹配，以太两址不关心）。
    [[nodiscard]] static Filter buildFilter(const PcapParams &params)
    {
        return ARPPacket::matchARP({}, {}, {}, {}, {}, {}, params.hostIPv4) |
               UDPDatagram::matchUDP({}, {}, params.deviceIPv4, params.hostIPv4, params.devicePort,
                                     params.hostPort);
    }

    // [worker] 阻塞收循环：pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余
    // 负值 = I/O 错 → 重连。**收 shared_ptr、解自己的 `conn->`**（2026-07-18 全栈裁：调用点不替
    // 下游解引用——run 传 h 原物；conn 由 L 门担保非空，本口不判空）。**sink 收 (conn,bytes)**——
    // pcap_loop 只吃字节-only 回调，遂绑一个 **feed 桥**捕获 conn（每连接一次），user 指针装 &feed、
    // onPacket 仍字节-only（不回译 this——静态回调只触达真正需要的出口；conn/sink/feed 皆本栈局部，
    // pcap_loop 全程同步阻塞在此、地址寿命天然覆盖）。
    [[nodiscard]] bool connLoop(std::shared_ptr<PcapConn> conn, Sink sink) override
    {
        // sink 返 true(exit) → **回调内 pcap_breakloop**：置标志、本回调跑完后 pcap_loop 查标志爽退
        // -2（== clean）。回调内调 breakloop 合法（man page：safe in signal handler ⇒ 非阻塞、不中断
        // 本回调、无残余；"阻塞 read 不唤醒"caveat 只针对跨线程调用，此处同线程回调内不适用）。
        DataCallback feed = [&conn, &sink](const QByteArray &b) {
            if (sink(conn, b))
                pcap_breakloop(conn->p);
        };
        return pcap_loop(conn->p, -1, onPacket, reinterpret_cast<u_char *>(&feed)) == -2;
    }

    // [任意线程] pcap 自带的外部打断原语（判空归此：空 = 未连接 no-op；打给未跑的句柄
    // 安全——下次 pcap_loop 立即返回 BREAK）。
    void connBreak(std::shared_ptr<PcapConn> h) const override
    {
        if (h)
            pcap_breakloop(h->p);
    }

    // [任意线程] 原始发送原语（四十六修五 sendRaw→connSend 改名——句柄控制层统一前缀）：
    // 一帧完整以太帧原样上线（pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal）。
    // 判空归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返 false；值传份额
    // 保活整个发送期。
    [[nodiscard]] bool connSend(std::shared_ptr<PcapConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return pcap_sendpacket(h->p, reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

    // [worker] pcap_loop 回调签名适配：回译 user 为 **sink**（四十六修四——本对象不入
    //   回调，静态回调与对象解耦），完整以太帧零拷贝包成 QByteArray 直交出口（fromRawData
    //   视图指向 pcap 缓冲，同步处理期间有效；裁决链消费端该深拷的都深拷）。
    //   **caplen != len 即截断丢弃**（snaplen 裁剪出的"标称长/实收长"双账——pcap 特有，
    //   残帧解析即垃圾；Serial 字节流无此双账，故其回调零前置判断）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        if (pkthdr->caplen != pkthdr->len)
            return;
        // 生而 const（三十五裁·补："全部加 const 传出，反正也不会修改值"[用户]）：视图自出生即封写。
        const QByteArray view = QByteArray::fromRawData(
            reinterpret_cast<const char *>(packet), static_cast<int>(pkthdr->caplen));
        (*reinterpret_cast<DataCallback *>(user))(view);
    }

    // ══ 协议决策层（RX/TX 两口 [Handle<> 声明]——政策面：懂协议，不碰句柄）+ ARP 学习 ══
    // **两口取材于 conn，不读 params_**（2026-07-18——见 PcapConn 注）：配置（本机 MAC/IP、
    // 对端 IP、端口）是 conn 构造期拷入的只读字段，学习态（对端 MAC、挂起报文）是 conn 的
    // 原子槽。原"属地联动 onConnectionChanged 种子初始化槽"已删（种子改由 connOpen 拷入）。

    // [worker] RX 裁决（裁决归此、动作归基类 [四十一续]）：switch (kindOf) 只做**种类
    // 分派**——字段级筛选是 BPF 滤器的唯一岗（buildFilter 申告），放行的都是要的，此处
    // 不重复判字段。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw, std::shared_ptr<PcapConn> conn) override
    {
        switch (kindOf(raw)) // 解自己收的 conn->（官邸解引用；conn 因果必非空[句柄→loop→dispatch]，本口不判）
        {
        case FrameKind::UDPDatagram:
            // 解码 = 拆 UDP 信封取载荷（bodyView 视图——基类同步上抛，寿命恰好覆盖；
            // 空载荷不设判空分支 [消费端自决——Serial 判例]）。
            return {RXRuling::Decode, false, UDPDatagram(raw).bodyView()};
        case FrameKind::ARPRequest:
            // 被问作答（问到谁、谁作答；tpa==本机由 BPF 预滤担保——不重复判）= Reject 形态：
            // 不上抛、回发应答（基类 worker 当场经 connSend 直发 [十六裁]）。应答身份 = conn->params.host.macAddress（本机 MAC）。
            // （原 hostMAC.isNull() 兜底已删——2026-07-18 用户裁"hostMAC 是必然存在的，在
            //   NetworkInterface 上"：本机 MAC 由网卡枚举而来、构造性非空，给不存在的东西写
            //   防御分支反而掩盖"若真为空则 conn 组织出了 bug"这件事。isNull 若真发生 = 上游 bug，
            //   该修不该防。）
            return {RXRuling::Reject, false, ARPReply(ARPRequest(raw), conn->params.host.macAddress)};
        case FrameKind::ARPReply:
        {
            // 学习 + 补发（sender 二元组即学习项；BPF 已保 target = 本机——答我的才进得来）：
            // 对端匹配就地判（ip == conn->params.deviceIPv4）。**"学 MAC + 摘挂起" = 一次 exchange**
            // （2026-07-18 用户裁"两个原子叠起来不是原子了，直接把这俩绑起来"——原 store(MAC) +
            // exchange(pending) 两步中间会被 onTX 插入而漏发）：原地构造 {learned, 无挂起} 换入、
            // 取出旧的 {_, oldPending}，判 oldPending——有即就地组包返 Reject（基类 worker 当场
            // 经 connSend 直发 [十六裁]，派生类零自发送）。空 = 无挂起，纯学习支即 Drop。
            const ARPReply reply(raw);
            if (reply.senderIP() != conn->params.deviceIPv4)
                return {};
            const MAC mac = reply.senderMAC();
            const auto old = conn->arp.exchange(std::make_shared<const ArpState>(mac, QByteArray{}));
            if (!old || old->pending.isEmpty())
                return {}; // 纯学习，无挂起报文
            return {RXRuling::Reject, false,
                    UDPDatagram(mac, conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4,
                                conn->params.hostPort, conn->params.devicePort, old->pending)};
        }
        default:
            return {}; // 完备性兜底：不认识的种类 / 结构长度不足 / 垫底帧——Drop
        }
    }

    // [主] TX 裁决（组包政策）：payload 上 UDP/IP/以太全信封 Encode 下行。**收 shared_ptr、
    // 谁用谁判空**（2026-07-18 用户裁）：本口要解引用 conn 取组包材料，故本口判空——空 = 未连接，
    // 无 conn 可组包，喊话 + Drop（连接与否本是 connSend 的裁决，但本口先于它要用 conn，故也得判）。
    // 判据 = conn->arp 里的 deviceMAC 是否 null（空 = 对端身份未知）。**未知不报败，暂存 + 探测**
    // （"没 MAC 那你发 ARPRequest 啊，把报文暂存下来"[用户]——sendto 语义：受理挂起，Reply 学习毕
    // 自动补发 [Reject 出线]；单块覆写只保最新一条；每次 send 重发探测——丢探测自愈）。
    // **暂存走 CAS**（把 payload 塞进 arp 的 pending，expected = 刚 load 的 s）：期间被 onRX 学到
    // MAC 抢先则 CAS 失败——s 已更新为 {learnedMAC, _}，直接改走 UDP，payload 不丢（对仗 Device
    // 判齐支的 CAS：写权在两方，靠 atomic<shared_ptr> 那把自旋锁一份账）。
    [[nodiscard]] TXRuling onTX(const QByteArray &payload, std::shared_ptr<PcapConn> conn) const override
    {
        if (!conn)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return {}; // 未连接：无 conn 可组包
        }
        auto s = conn->arp.load();
        if (s && !s->deviceMAC.isNull()) // 对端 MAC 已知：直接组 UDP
            return {TXRuling::Encode, true,
                    UDPDatagram(s->deviceMAC, conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4,
                                conn->params.hostPort, conn->params.devicePort, payload)};
        // 未知：CAS 把 payload 暂存进 arp（换入 {未知, payload}）+ 发 ARP 探测。
        const auto stash = std::make_shared<const ArpState>(MAC{}, payload);
        if (conn->arp.compare_exchange_strong(s, stash))
        {
            statusBar_.showMessage("对端 MAC 未知，报文已暂存——已发 ARP 探测");
            return {TXRuling::Encode, true, ARPRequest(conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4)};
        }
        // CAS 失败：期间 onRX 学到 MAC（s 已被改写成 {learnedMAC, _}）——直接组 UDP，payload 不丢。
        return {TXRuling::Encode, true,
                UDPDatagram(s->deviceMAC, conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4,
                            conn->params.hostPort, conn->params.devicePort, payload)};
    }

    // （原 deviceMAC_ / pending_ 成员已迁 PcapConn::arp 一体原子槽——本官邸从此零可变成员，纯政策。）
};

// ============================================================
// PcapHandle — inline 实现
// ============================================================

inline std::shared_ptr<PcapConn> PcapHandle::connOpen(const PcapParams &params)
{
    // 三件事：开卡 + 装滤（谓词 buildFilter 现场衍生）+ **把 policy 配置拷进 conn**。**句柄一到手
    // 即交删除器接管**（四十五续："删除操作统一用智能指针完成"[用户]——失败自清从纪律变结构：
    // 此后任何失败路径 return 空，删除器 PcapConn::close 自清 pcap_t，原手写 pcap_close 消亡）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *raw = pcap_open_live(params.host.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!raw)
        return nullptr; // 开卡失败：无资源可包
    // 配置**整份 params 拷入 conn**（policy 此后取材于 conn->params）；arp 原子槽默认空（聚合初始化
    // 只填 p + params 两员，arp 非平凡不可拷贝、恰不能被聚合初始化，天然留默认 = 全新未学）。
    auto conn = std::shared_ptr<PcapConn>(new PcapConn{raw, params}, &PcapConn::close);
    if (!params.deviceMAC.isNull()) // 对端 MAC 种子：配置给了就上架 {seed, 无挂起}，没给留空待 ARP 学习
        conn->arp.store(std::make_shared<const ArpState>(params.deviceMAC, QByteArray{}));

    bpf_program fcode{};
    if (pcap_compile(raw, &fcode, buildFilter(params).toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
        return nullptr; // conn 的删除器自清 pcap_t
    const bool set = pcap_setfilter(raw, &fcode) == 0;
    pcap_freecode(&fcode);
    return set ? conn : nullptr;
}

// ============================================================
// ProfilePhase / PcapAcqMeta — 数采族级词汇：采集出处元数据（2026-07-19 二十三裁自
// PcapAcqMeta.h 迁入——"和 serial 那边一样放进 PcapDevice"[用户]：与 SerialMoveMeta 住
// SerialDevice.h 同格，50 行不足以单独成文件；原文件曾名 PcapCollector.h / PcapTask.h，
// 2026-07-14 删减令后只剩 meta 词汇。管线词汇 = (QByteArray, PcapAcqMeta) 二元组 [三十五裁裸值化]）。
// ============================================================

// ProfilePhase — 本帧在「一组风廓线波束」里的位置（决定处理管线的风廓线累积行为）：
//   None   —— 不参与风廓线（单轴采集 / DAQ 测试）：既不入组、也不反演。
//   First  —— 一组的首束：先清空旧累积，再存本帧（开新组）。
//   Middle —— 中间束：直接存。
//   Last   —— 末束：存本帧，随即反演 + 落盘 + 喂风羽图。
enum class ProfilePhase
{
    None,
    First,
    Middle,
    Last
};

// PcapAcqMeta — 一次采集的运行参数 + 出处元数据（**唯一事实源**：协程创建期填齐经
// RunAwaiter 上抬 shared<const>——设备共持兼状态位 [meta 即状态；原"weak 观测"注随
// 2026-07-17 "RunState 里的 MetaT 不能是弱引用"裁作古]，命令/看门狗由 Device::start 经
// 公开 build 口就地衍生 [四十续回迁]、判齐由官邸 onRX 以它为参照；判齐当场由官邸 onRX
// 就地投帧）。测试采集只填时长与前三项，world/phase 留空即"不参与风廓线"；world 现取
// 计划预算值。frameTime 创建期留空，由官邸在 onRX 判齐处盖章（帧完成时刻，落盘文件名用）。
struct PcapAcqMeta
{
    int durationSec = 0;              // 采集时长（s）——看门狗时长是它的衍生物（官邸 expectedDurationMs 算）
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None; // 风廓线组相位
    QDateTime frameTime;              // 帧时刻（创建期空；官邸 onRX 判齐处盖章）

    // ── 落盘路径辅助（HfnlSaver 各 doSave* 共用）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + tag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};

// ============================================================
// PcapDevice — 数采族根 = 模板实例本身（**别名声明，不设类**）
//
//   DeviceBase（锁骨架/非模板） ← DeviceCore<H,M>（状态机件） ← Device<H,M>（编排+看门狗）
//     ← PcapDevice(=别名) ← HfnlDevice / LidarQDevice…
//
// 2026-07-07 用户裁"完全空的继承级删掉"：族根即 `Device<PcapHandle, PcapAcqMeta>`
// （只实例化一次，全部卡共用状态机 / 锁骨架 / 提交口），别名只为调用面留个族名（daq()
// 出借、RunAwaiter<PcapDevice>）。每张卡一个 final 设备子类直接继承，补四件：主动知识
// 公开口 buildStartCommands / expectedDurationMs（Device 的 onPreStart 消费：发命令 + 起重发表）+ RX 政策 onRX（语义/收集/
// 判齐一站——收集器家族已随删减令处决，缓冲做官邸成员；**判齐当场就地投帧**：盖帧时刻 +
// 直投自家处理管线，协程零投帧动作。原数据链路钩子 consumeData 已随之处决）。
// 两卡同连 = 两个子类实例并存（各自独立 BPF 过滤；端口/设备 IP 配得不同即互不干涉）；
// 多卡的选卡发生在协程造 meta / 挑设备处。
// RunT 走默认 QByteArray（2026-07-19 十九裁运行期参数模板化——Hfnl 值语义字节斗；国耀常发流
// 采集卡到站若需**双缓存**，自带 RunT 实例化即可，基类零消费不设限——**上交仍恒 QByteArray**
// [二十裁词汇恒定；三十五裁裸值化]：双缓存只是收集内政，判齐成品照旧 QByteArray 交付）。
// ============================================================
using PcapDevice = Device<PcapHandle, PcapAcqMeta>;
