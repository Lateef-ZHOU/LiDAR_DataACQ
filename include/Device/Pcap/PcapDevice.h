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
// PcapDevice.h — 数采的完整设备栈（Params + Conn + Handle + Meta + Device 别名，一文件）：
//   PcapParams → PcapHandle（Handle<PcapParams, PcapConn> 具体类：conn 四口 + RX/TX 两裁决
//   + ARP 学习）→ PcapAcqMeta + PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根）。
// 通用行为在 Handle<> / Device<H,M,R>，本文件具体类很薄故合并一文件。
// NetworkInterfaceInfo + 枚举独立在 PcapProtocol.h（UI 组合框轻量入口，不拖设备栈重依赖）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close。
// ============================================================

// ============================================================
// PcapParams — 连接参数：同一组数值两种解释——连接件读作开卡/过滤材料，协议件读作
// 组包/应答/学习身份。本类即"休眠种子"：只 run()/start() 碰它（connOpen 拷进 conn /
// 重连比较键），policy 取材于 conn、不读 params_。判等全字段（皆重连判据）——学习活值
// 不写回本类，比较键不漂移。
// ============================================================
class PcapParams
{
public:
    // 本机网卡一体：NetworkInterfaceInfo 本就是网卡名 + 本机 MAC 的一对（UI 组合框直接
    // 给出）——host.pcapDeviceName 开卡、host.macAddress 作组包 srcMAC / ARP 应答身份。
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
// ArpState — ARP 学习态一体：deviceMAC 与挂起报文本是一对——学到 MAC 的同时要摘走挂起
// 报文补发，两步若是两个独立原子（store MAC + exchange pending），中间会被 onTX 插入而
// 漏发/错发；绑成一块、由一个 atomic<shared_ptr<const ArpState>> 承载，"学 MAC + 摘挂起"
// 遂是一次 exchange。deviceMAC.isNull() = 对端 MAC 未知；pending.isEmpty() = 无挂起报文。
// ============================================================
struct ArpState
{
    MAC deviceMAC;      // isNull() = 对端 MAC 未知（组包 dstMAC）
    QByteArray pending; // isEmpty() = 无挂起报文（MAC 未解析期暂存，单块覆写）
    ArpState(MAC mac, QByteArray p) : deviceMAC(std::move(mac)), pending(std::move(p)) {}
};

// ============================================================
// PcapConn — 数采连接对象（pcap_t 是 C 不透明类型装不下字段，仿 SerialConn 包一层）。
// 三类数据定型——并发契约写进类型：
//   ① 设备指针 const（拆解知识唯一住删除器 close = pcap_close + delete）；
//   ② 构建器参数 const = 整份 PcapParams（connOpen 一次性拷入，onRX/onTX 取材于
//      conn->params.*，并发读安全）；
//   ③ 运行期变量 = 一个原子槽 arp（载荷 ArpState 一体；指向物 const = "先造好数据、再换
//      指针"，换手永远整块替换）。onRX[worker] exchange 学习、onTX[main] load + CAS 暂存
//      ——原子即同步。
// 新连接新对象：学习态随旧 conn 湮灭、种子由 connOpen 从 params 重播——"断线重连清活值"
// 结构性自动。
// ============================================================
struct PcapConn
{
    pcap_t *const p = nullptr; // ① 设备指针（构造即终身；删除器 close 拆）

    // ② 构建器参数：整体持有一份（不逐字段照抄）——connOpen 拷入，构造后只读。
    const PcapParams params;

    // ③ 运行期变量一体（worker 学 / main 用）：null = 全新未学（对端 MAC 未知、无挂起）。
    // MAC/QByteArray 非平凡、atomic<ArpState> 不成立，故藏在 shared_ptr 后原子换手。
    std::atomic<std::shared_ptr<const ArpState>> arp;

    static void close(PcapConn *c)
    {
        pcap_close(c->p);
        delete c;
    }
};

// ============================================================
// PcapHandle — 数采协议栈具体类：conn 四口（机制）+ RX/TX 两裁决（政策）+ ARP 学习，
// 本官邸零可变成员（学习态全在 conn->arp）。
// BPF 谓词衍生归本类：唯一消费者 = connOpen 的 pcap_compile，组装知识随消费点。
// ARP 探测：onTX 遇对端 MAC 未知即 CAS 暂存报文 + 借 Encode 支发探测（sendto 语义：受理
// 挂起）；Reply 支一次 exchange 学 MAC + 摘挂起，补发借 Reject 机制出线——派生类零自发送。
// 定时补射不设：丢探测靠下次 send 再触发（穷人版自愈即终态）。
// ============================================================
class PcapHandle final : public Handle<PcapParams, PcapConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（模板基类不吃 moc，发射体住具体类）

public:
    using Handle::Handle; // 构造零职责：(statusBar, onData) 直达基类，零联动零自连

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

signals:
    // 连接态信号（moc 兑现的虚派发发射体——基类 run 虚派发即发射 [worker→queued]）。
    void connectionChanged(bool connected) override;

private:
    // ══ 句柄控制层（conn 四口——机制面：与 pcap_t 打交道，不懂协议）══

    // 真连接：开卡 + 装滤 + 把 policy 配置拷进 PcapConn、对端 MAC 种子上架。实现见类外。
    [[nodiscard]] std::shared_ptr<PcapConn> connOpen(const PcapParams &params) override;

    // BPF 谓词衍生（材料 = 过滤四元组；业务组合收拢于此）——"过滤器筛字段、裁决认种类"
    // 的分工：此处申告的字段谓词即字段级筛选的唯一岗，onRX 信任放行结果不重复判：
    //   · target = 本机的 ARP（op 省略 = Request/Reply 合体收——targetIP 同字段天然覆盖
    //     "问本机的 Request"与"答本机的 Reply"双语义）；
    //   · 对端 → 本机的 UDP 流（四字段收方向匹配，以太两址不关心）。
    [[nodiscard]] static Filter buildFilter(const PcapParams &params)
    {
        return ARPPacket::matchARP({}, {}, {}, {}, {}, {}, params.hostIPv4) |
               UDPDatagram::matchUDP({}, {}, params.deviceIPv4, params.hostIPv4, params.devicePort,
                                     params.hostPort);
    }

    // [worker] 阻塞收循环：pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余
    // 负值 = I/O 错 → 重连。conn 由 L 门担保非空，本口自解不判空。pcap_loop 只吃字节-only
    // 回调，遂绑 feed 桥捕获 conn（user 指针装 &feed；conn/sink/feed 皆本栈局部，pcap_loop
    // 全程同步阻塞在此、地址寿命天然覆盖）。
    [[nodiscard]] bool connLoop(std::shared_ptr<PcapConn> conn, Sink sink) override
    {
        // sink 返 true(exit) → 回调内 pcap_breakloop：置标志、本回调跑完后 pcap_loop 查标志
        // 爽退 -2（== clean）。回调内调 breakloop 合法（man page：safe in signal handler ⇒
        // 非阻塞、不中断本回调；"阻塞 read 不唤醒"caveat 只针对跨线程调用）。
        DataCallback feed = [&conn, &sink](const QByteArray &b) {
            if (sink(conn, b))
                pcap_breakloop(conn->p);
        };
        return pcap_loop(conn->p, -1, onPacket, reinterpret_cast<u_char *>(&feed)) == -2;
    }

    // [任意线程] 外部打断原语（判空归此：空 = 未连接 no-op；打给未跑的句柄安全——下次
    // pcap_loop 立即返回 BREAK）。
    void connBreak(std::shared_ptr<PcapConn> h) const override
    {
        if (h)
            pcap_breakloop(h->p);
    }

    // [任意线程] 原始发送原语：完整以太帧原样上线（pcap_sendpacket 与 pcap_loop 并发安全，
    // 直发不 marshal）。判空归此：空 = 未连接，喊话 + 返 false；值传份额保活整个发送期。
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

    // [worker] pcap_loop 回调签名适配：回译 user 为 sink（静态回调与对象解耦），完整以太帧
    // 零拷贝包成视图直交出口（fromRawData 指向 pcap 缓冲，同步处理期间有效）。
    // caplen != len 即截断丢弃（snaplen 裁剪出的"标称长/实收长"双账系 pcap 特有，残帧解析
    // 即垃圾；串口字节流无此双账）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        if (pkthdr->caplen != pkthdr->len)
            return;
        // 视图生而 const：自出生即封写。
        const QByteArray view = QByteArray::fromRawData(
            reinterpret_cast<const char *>(packet), static_cast<int>(pkthdr->caplen));
        (*reinterpret_cast<DataCallback *>(user))(view);
    }

    // ══ 协议决策层（RX/TX 两口——政策面：懂协议，不碰句柄；取材于 conn，不读 params_）══

    // [worker] RX 裁决：switch (kindOf) 只做种类分派——字段级筛选是 BPF 滤器的唯一岗
    // （buildFilter 申告），放行的都是要的，此处不重复判字段。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw, std::shared_ptr<PcapConn> conn) override
    {
        switch (kindOf(raw)) // conn 因果必非空（句柄→loop→dispatch），本口自解不判
        {
        case FrameKind::UDPDatagram:
            // 解码 = 拆 UDP 信封取载荷（bodyView 视图——基类同步上抛，寿命恰好覆盖）。
            return {RXRuling::Decode, false, UDPDatagram(raw).bodyView()};
        case FrameKind::ARPRequest:
            // 被问作答（tpa == 本机由 BPF 预滤担保）= Reject 形态：不上抛、回发应答，
            // 应答身份 = 本机 MAC。
            return {RXRuling::Reject, false, ARPReply(ARPRequest(raw), conn->params.host.macAddress)};
        case FrameKind::ARPReply:
        {
            // 学习 + 补发（sender 二元组即学习项；BPF 已保 target = 本机）：对端匹配就地判。
            // "学 MAC + 摘挂起" = 一次 exchange：换入 {learned, 无挂起}、取出旧的
            // {_, oldPending}——有挂起即就地组包借 Reject 出线，空 = 纯学习支 Drop。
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

    // [主] TX 裁决（组包政策）：payload 上 UDP/IP/以太全信封 Encode 下行。本口要解引用
    // conn 取组包材料，故判空——空 = 未连接，喊话 + Drop。对端 MAC 未知不报败：CAS 暂存
    // payload + 发 ARP 探测（sendto 语义受理挂起；单块覆写只保最新一条；每次 send 重发
    // 探测——丢探测自愈）。CAS 失败 = 期间 onRX 学到 MAC 抢先（s 已更新），直接改走 UDP，
    // payload 不丢。
    [[nodiscard]] TXRuling onTX(const QByteArray &payload, std::shared_ptr<PcapConn> conn) const override
    {
        if (!conn)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return {}; // 未连接：无 conn 可组包
        }
        auto s = conn->arp.load();
        if (s && !s->deviceMAC.isNull()) // 对端 MAC 已知：直接组 UDP
            return {TXRuling::Encode,
                    UDPDatagram(s->deviceMAC, conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4,
                                conn->params.hostPort, conn->params.devicePort, payload)};
        // 未知：CAS 把 payload 暂存进 arp（换入 {未知, payload}）+ 发 ARP 探测。
        const auto stash = std::make_shared<const ArpState>(MAC{}, payload);
        if (conn->arp.compare_exchange_strong(s, stash))
        {
            statusBar_.showMessage("对端 MAC 未知，报文已暂存——已发 ARP 探测");
            return {TXRuling::Encode, ARPRequest(conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4)};
        }
        // CAS 失败：期间 onRX 学到 MAC（s 已被改写成 {learnedMAC, _}）——直接组 UDP，payload 不丢。
        return {TXRuling::Encode,
                UDPDatagram(s->deviceMAC, conn->params.host.macAddress, conn->params.hostIPv4, conn->params.deviceIPv4,
                            conn->params.hostPort, conn->params.devicePort, payload)};
    }
};

// ============================================================
// PcapHandle — inline 实现
// ============================================================

inline std::shared_ptr<PcapConn> PcapHandle::connOpen(const PcapParams &params)
{
    // 三件事：开卡 + 装滤 + 把 policy 配置拷进 conn。句柄一到手即交删除器接管——此后任何
    // 失败路径 return 空，删除器 PcapConn::close 自清 pcap_t。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *raw = pcap_open_live(params.host.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!raw)
        return nullptr; // 开卡失败：无资源可包
    // 整份 params 拷入；arp 原子槽留默认 = 全新未学（聚合初始化只填 p + params 两员——
    // arp 非平凡不可拷贝，恰不能被聚合初始化）。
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
// ProfilePhase / PcapAcqMeta — 数采族级运行词汇（与 SerialMoveMeta 住 SerialDevice.h 同格）。
// 管线词汇 = (QByteArray, PcapAcqMeta) 二元组。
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

// PcapAcqMeta — 一次采集的运行参数 + 出处元数据（唯一事实源：协程创建期填齐、经
// RunAwaiter 上抬 shared<const>；命令/超时时限由官邸 build 口就地衍生，判齐由官邸 onRX 以它
// 为参照）。测试采集只填时长与前三项，world/phase 留空即"不参与风廓线"；world 现取计划
// 预算值。frameTime 创建期留空，由官邸在 onRX 判齐处盖章（帧完成时刻，落盘文件名用）。
struct PcapAcqMeta
{
    int durationSec = 0;              // 采集时长（s）——超时时限是它的衍生物（官邸 expectedDurationMs 算）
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
// 本文件到此为止 = **数采族的机制与词汇**（PcapHandle 连接原语 + PcapAcqMeta 采集意图 +
// ProfilePhase 风廓线相位），不再有族根设备别名。
// 原 `using PcapDevice = Device<PcapHandle, PcapAcqMeta>` 已退役，理由同 SerialDevice.h：
// 模板层按型号规格参数化后，族基 SpecType 只能是族级的，值持有即切片，run 不可能经族基启动。
// 每张卡一个型号夹（收集器 + 规格 + 官邸三件套），官邸 final 直接继承 Device<PcapHandle,
// 自家 Spec>：判齐 / 攒料 / 投帧归收集器，命令 / 时限 / 造斗归规格。两卡同连 = 两个官邸实例
// 并存（各自独立 BPF 过滤）。范本见 hfnlDAQ/HfnlDevice.h。
// ============================================================
