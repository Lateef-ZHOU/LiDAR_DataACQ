#pragma once
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QVariantMap>
#include <pcap.h>

#include "Device/Base/HandleBase.h"   // Handle<> / RXRuling / TXRuling / DataCallback
#include "Device/Handle/PcapProtocol.h" // 网络协议词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo

// ============================================================
// PcapHandle.h — 以太/IP/UDP 这条**连接机制**（Params + Conn + Handle 一文件）：
//   PcapParams → PcapHandle（Handle<PcapParams, PcapConn> 具体类：conn 四口 + RX/TX 两裁决
//   + ARP 学习）。采集卡族的东西不在本文件、也不在本目录——见族层 Device/DAQ/。
// 本文件里一个 Device 都没有，装的全是 Handle：「Device」专指设备族（GMBDevice / DAQDevice）
// 与官邸。通用行为在 Handle<>（HandleBase.h），本文件具体类很薄故合并一文件。
// NetworkInterfaceInfo + 枚举独立在 PcapProtocol.h（协议词汇独立成头，不拖设备栈重依赖）。
// 本层提供网卡枚举、输入转换及校验；表单状态留在 QML 官邸，连断经 Device 的 open / close。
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
    // 本机网卡一体：NetworkInterfaceInfo 本就是网卡名 + 本机 MAC 的一对（网卡枚举直接
    // 给出）——host.pcapDeviceName 开卡、host.macAddress 作组包 srcMAC / ARP 应答身份。
    NetworkInterfaceInfo host;
    IPv4 hostIPv4;          // 本机 IP（过滤 / 组包 srcIP——网卡框不带 IP，仍单列）
    IPv4 deviceIPv4;        // 对端 IP（过滤 / 组包 dstIP / 学习匹配 key）
    MAC deviceMAC;          // 对端 MAC 种子（组包 dstMAC 初值——可空，Reply 学习补/换活值）
    quint16 hostPort = 0;   // 本机 UDP 端口（过滤 / 组包）
    quint16 devicePort = 0; // 对端 UDP 端口（过滤 / 组包）

    // ── 读取政策：纯开卡材料，**协议件不读**，界面也不给编辑 ──────────
    // 这两个数把"延迟"与"丢包"之间的取舍明码摆出来，**按设备族定**（下面两个成员初值只是
    // 占位：设备连接入口构参时总是显式填入族级常量）：
    //   · readTimeout = 内核定时唤醒间隔（pcap 的 to_ms）。内核攒够 mintocopy 或等到这个
    //     时限才把包交给我们 ⇒ **每个包在内核里要白等 0 ~ readTimeout**，是确定性锯齿而非
    //     随机噪声。100 ms 时铭辰的 100 Hz 上行会 11 个一批交付、盖上几乎相同的时间戳
    //     （实测 113 ms 的团簇 100% 来自它）。
    //   · kernelBufferBytes = 内核环形缓冲的**容量**。它**不参与交付条件**（交付看
    //     mintocopy ‖ 超时，见上），只决定"满之前能藏多深的积压、满之后开始丢"。
    //
    // **两个旋钮是正交的**（用户定）：**降延迟靠更频繁地唤醒，防丢包靠更大的环**，不必互换。
    // ⚠ 别为了降延迟去调小环："调小缓冲 = 把静默延迟换成可见丢包"只在**消费端被限速**、积压
    // 会被长久捂住时才成立；本链的消费端是 worker 线程跑 pcap_loop、没有任何节拍，吞吐远高于
    // 包率，卡顿后的积压是毫秒级排空的——砍环一毫秒延迟都省不下，白挨丢包风险。
    //（"积压是守恒量"那条说的是被事件循环限速的**主线程队列**，别搬到这儿。）
    //
    // **两个数都住族基**（GMBDeviceBase / DAQDeviceBase 的 kPcap*）：由流量形状决定，
    // 与型号无关。云台族"小包恒速"、采集卡族"整帧爆发"，取舍恰好相反。
    // 类型用 chrono 而非 int：两者相邻且都是"一个数"，换成不同类型，写反了编译就不过。
    std::chrono::milliseconds readTimeout{100};
    int kernelBufferBytes = 1 << 20;

    bool operator==(const PcapParams &o) const
    {
        // host == 比设备名（NetworkInterfaceInfo 的身份键——同名必同 MAC，本机 MAC 由网卡定）
        return host == o.host && hostIPv4 == o.hostIPv4 && deviceIPv4 == o.deviceIPv4 &&
               deviceMAC == o.deviceMAC && hostPort == o.hostPort && devicePort == o.devicePort &&
               readTimeout == o.readTimeout && kernelBufferBytes == o.kernelBufferBytes;
    }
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
// PcapConn — 网口连接对象（pcap_t 是 C 不透明类型装不下字段，故包一层：资源 + 删除器一个小类，与 SerialConn 同形）。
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
// PcapHandle — 网口协议栈具体类：conn 四口（机制）+ RX/TX 两裁决（政策）+ ARP 学习，
// 本类零可变成员（学习态全在 conn->arp）。
// BPF 谓词衍生归本类：唯一消费者 = connOpen 的 pcap_compile，组装知识随消费点。
// ARP 探测：onTX 遇对端 MAC 未知即 CAS 暂存报文 + 借 Encode 支发探测（sendto 语义：受理
// 挂起）；Reply 支一次 exchange 学 MAC + 摘挂起，补发借 Reject 机制出线——派生类零自发送。
// 定时补射不设：丢探测靠下次 send 再触发（穷人版自愈即终态）。
// ============================================================
class PcapHandle final : public Handle<PcapParams, PcapConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（模板基类不吃 moc，发射体住具体类）

public:
    using Handle::Handle; // 构造零职责：(onData) 直达基类，零联动零自连

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

    // 选项与下标转换共用同一次枚举；表单只持名称和下标，插拔网卡后需重开程序。
    [[nodiscard]] static QVariantMap connectionParameters(const QString &hostIPv4, const int hostPort,
                                                          const QString &deviceIPv4, const int devicePort,
                                                          const std::optional<QString> &deviceMAC)
    {
        QStringList names, tips;
        for (const auto &n : interfaces()) { names << n.friendlyName; tips << n.description; }
        return {{"networkInterfaceOptions", names}, {"networkInterfaceTips", tips},
                {"networkInterfaceDefault", interfaces().isEmpty() ? -1 : 0},
                {"hostIPv4Default", hostIPv4}, {"hostPortDefault", hostPort},
                {"deviceIPv4Default", deviceIPv4}, {"devicePortDefault", devicePort},
                {"hasDeviceMAC", deviceMAC.has_value()}, {"deviceMACDefault", deviceMAC.value_or(QString{})},
                {"portMin", kPortMin}, {"portMax", kPortMax}};
    }

    // 先验证全部输入，再构造连接快照；失败不触碰正在运行的连接或重连种子。
    [[nodiscard]] std::optional<PcapParams> parseParameters(
        const int interfaceIndex, const QString &hostIP, const int hostPort,
        const QString &deviceIP, const int devicePort, const std::optional<QString> &deviceMAC,
        const std::chrono::milliseconds readTimeout, const int kernelBufferBytes) const
    {
        if (interfaceIndex < 0 || interfaceIndex >= interfaces().size())
        {
            Q_EMIT logMessage(QStringLiteral("未选择有效网卡，连接请求未提交"));
            return std::nullopt;
        }
        bool ok = false;
        const auto host = IPv4::fromString(hostIP, ok);
        if (!ok)
        {
            Q_EMIT logMessage(QStringLiteral("本机 IPv4 无效，连接请求未提交"));
            return std::nullopt;
        }
        const auto device = IPv4::fromString(deviceIP, ok);
        if (!ok)
        {
            Q_EMIT logMessage(QStringLiteral("设备 IPv4 无效，连接请求未提交"));
            return std::nullopt;
        }
        if (hostPort < kPortMin || hostPort > kPortMax || devicePort < kPortMin || devicePort > kPortMax)
        {
            Q_EMIT logMessage(QStringLiteral("UDP 端口超出 0~65535，连接请求未提交"));
            return std::nullopt;
        }
        MAC mac;
        if (deviceMAC)
        {
            mac = MAC::fromString(*deviceMAC, ok);
            if (!ok)
            {
                Q_EMIT logMessage(QStringLiteral("设备 MAC 无效，连接请求未提交"));
                return std::nullopt;
            }
        }
        return PcapParams{interfaces().at(interfaceIndex), host, device, mac,
                          static_cast<quint16>(hostPort), static_cast<quint16>(devicePort),
                          readTimeout, kernelBufferBytes};
    }

    // start 返回的是提交结果；实际连接成功/失败仍由收包线程报告。
    bool start(const PcapParams &params)
    {
        if (Handle::start(params)) return true;
        Q_EMIT logMessage(QStringLiteral("连接线程已在运行，本次请求未提交；更换参数请先断开再连接"));
        return false;
    }

Q_SIGNALS:
    // 连接态信号（moc 兑现的虚派发发射体——基类 run 虚派发即发射 [worker→queued]）。
    void connectionChanged(bool connected) override;
    void logMessage(const QString &text) const final;

private:
    static constexpr int kPortMin = 0;
    static constexpr int kPortMax = 65535;
    [[nodiscard]] static const QList<NetworkInterfaceInfo> &interfaces()
    {
        static const auto list = availableInterfaces();
        return list;
    }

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
        DataCallback feed = [&conn, &sink](const QByteArray &b, const RxTime at) { sink(conn, b, at); };
        return pcap_loop(conn->p, -1, onPacket, reinterpret_cast<u_char *>(&feed)) == -2;
    }

    // [所属线程] stop 调用的打断原语（判空归此：空 = 未连接 no-op；打给未跑的句柄安全——下次
    // pcap_loop 立即返回 BREAK）。
    void connBreak(std::shared_ptr<PcapConn> h) const final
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
            Q_EMIT logMessage("设备未连接，无法发送数据");
            return false;
        }
        if (pcap_sendpacket(h->p, reinterpret_cast<const u_char *>(data.constData()),
                            static_cast<int>(data.size())) != 0)
        {
            Q_EMIT logMessage(QStringLiteral("网口发送失败：%1").arg(QString::fromLocal8Bit(pcap_geterr(h->p))));
            return false;
        }
        return true;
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
        // **内核盖的章**（pkthdr->ts，网卡驱动在收包回调里打的 timeval = 墙钟）：这是本链路上
        // 最靠前的一份观测，比我们在任何一层现盖的都早——中间那些内核缓冲、定时唤醒、线程
        // 调度产生的延迟，从此都被这个戳挡在时间轴之外。
        (*reinterpret_cast<DataCallback *>(user))(
            view, std::chrono::system_clock::from_time_t(pkthdr->ts.tv_sec) +
                      std::chrono::microseconds{pkthdr->ts.tv_usec});
    }


    // ══ 协议决策层（RX/TX 两口——政策面：懂协议，不碰句柄；取材于 conn，不读 params_）══

    // [worker] RX 裁决：switch (kindOf) 只做种类分派——字段级筛选是 BPF 滤器的唯一岗
    // （buildFilter 申告），放行的都是要的，此处不重复判字段。
    // 本族一口即一包，`at` 就是这一包的到达时刻 —— **原样透传**，不加工。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw, const RxTime at, std::shared_ptr<PcapConn> conn) override
    {
        switch (kindOf(raw)) // conn 因果必非空（句柄→loop→dispatch），本口自解不判
        {
        case FrameKind::UDPDatagram:
            // 解码 = 拆 UDP 信封取载荷（bodyView 视图——基类同步上抛，寿命恰好覆盖）。
            return {RXRuling::Decode, UDPDatagram(raw).bodyView(), at};
        case FrameKind::ARPRequest:
            // 被问作答（tpa == 本机由 BPF 预滤担保）= Reject 形态：不上抛、回发应答，
            // 应答身份 = 本机 MAC。
            return {RXRuling::Reject, ARPReply(ARPRequest(raw), conn->params.host.macAddress)};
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
            return {RXRuling::Reject,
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
            Q_EMIT logMessage("设备未连接，无法发送数据");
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
            Q_EMIT logMessage("对端 MAC 未知，报文已暂存，正在探测");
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
    //
    // **用 create / activate 两段式而不用 pcap_open_live**：后者把 to_ms 写死在实参里、**根本不
    // 暴露内核缓冲大小**，全仓所有设备就只能共用一套"100 ms 唤醒 + 1 MB 缓冲"的隐含政策。而
    // 这套政策对两族的代价是反的：采集卡不怕延迟怕丢帧，云台不怕丢一两格怕慢半拍。两段式才有
    // 地方各表各的（见 PcapParams 那两员）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *raw = pcap_create(params.host.pcapDeviceName.toLocal8Bit().constData(), errbuf);
    if (!raw)
        return nullptr; // 开卡失败：无资源可包
    // 整份 params 拷入；arp 原子槽留默认 = 全新未学（聚合初始化只填 p + params 两员——
    // arp 非平凡不可拷贝，恰不能被聚合初始化）。
    // **删除器先于 activate 接管**：pcap_close 对"已 create 未 activate"的句柄同样合法，
    // 所以下面每条失败路径都只管 return 空。
    auto conn = std::shared_ptr<PcapConn>(new PcapConn{raw, params}, &PcapConn::close);
    pcap_set_snaplen(raw, 65536);
    pcap_set_promisc(raw, 1);
    pcap_set_timeout(raw, static_cast<int>(params.readTimeout.count()));
    pcap_set_buffer_size(raw, params.kernelBufferBytes);
    // activate 的正返回值是**警告**不是失败（如网卡不支持混杂模式），只有负值才是开卡不成。
    if (pcap_activate(raw) < 0)
        return nullptr;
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
// 本文件到此为止 = **网口的连接机制**（PcapHandle 四原语 + RX/TX 裁决 + ARP 学习）。
// 既无族根设备别名，也无族级 run 参数：**连接机制与设备族是两根不同的轴**——走同一套
// pcap/UDP 的既有采集卡（DAQ/Hfnl / DAQ/LidarQ）也有云台（GMB/Mczt），采集词汇若挂在连接层上，
// 等于要求一台云台认识落盘会话与风廓线。采集卡族的词汇住族层（Device/DAQ/），
// 各卡独有的运行参数留在自家收集器。
// 每台设备一个型号夹（运行侧 + 官邸）；两卡同连 = 两个官邸实例并存（各自独立 BPF 过滤）。
// ============================================================
