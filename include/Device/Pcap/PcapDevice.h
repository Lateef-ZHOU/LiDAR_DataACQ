#pragma once
#include <memory>
#include <optional>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapInfo.h" // 网络词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo + 原始/机器双参数
#include "Device/Pcap/PcapAcqMeta.h" // 采集出处元数据 PcapAcqMeta + ProfilePhase（族级词汇——文件曾名 PcapCollector.h）

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Session + Handle + Device，一文件）
//
//   ARPEntry（地址簿条目） + PcapHandleParams（应用半边：对端表 + host） + PcapParams（联合）
//     → PcapSession（连接生命周期主体：Session<PcapParams, pcap_t> + pcap 四原语 + buildFilter 谓词衍生）
//       → PcapHandle（族协议政策宿主：onSink 甄别分派；TX 政策待定盘暂承直通默认）
//         → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此都很薄——遂合并
// 一文件，减少文件数量。**参数各归其类之前**（2026-07-14 用户令；三十四续联合参数化 +
// 三十六续瘦身：机器半边 = 裸设备名 [PcapSessionParams 亡于 filter 现场衍生 + 单字段不
// 立表]，异型族的双参模板轴随之消亡）。NetworkInterfaceInfo + 枚举独立在 PcapInfo.h
// （UI 组合框的轻量入口，不必为了数据结构拖进本文件的设备栈重依赖）。本层对 UI 零认知：
// 按钮接线由 Dock（上层）经 handle() 完成。
// ============================================================

// ============================================================
// ARPEntry —— 地址簿条目（IP ↔ MAC 绑定 + 该地址上的 UDP 服务端口）。名取 ARP 本义
// （IP↔MAC 映射）；端口是工程扩展——本工程的"地址"语义 = 可收发 UDP 的一端，端口与
// 地址同源配置、同条目携带。2026-07-14 三十六续自 PcapInfo.h 迁此（"留在 Info 没啥意义"
// ——唯一消费者是下方参数，各归宿主类之前）；案 1（动态学习）复活时同词汇做学习表条目。
// ============================================================
class ARPEntry
{
public:
    IPv4 ipv4;
    MAC mac;
    quint16 port = 0;

    bool operator==(const ARPEntry &o) const { return ipv4 == o.ipv4 && mac == o.mac && port == o.port; }
    bool operator!=(const ARPEntry &o) const { return !operator==(o); }
};

// ============================================================
// PcapHandleParams —— **应用参数**（三十六续对齐系统 ARP 表语义：邻居缓存**不含本机**——
// arpTable 只装对端，本机三元组 host 单列 [用户备选形态拍板]）。ifaceInfo 消亡：本机 MAC
// 收编 host.mac，pcapDeviceName 是机器参数直升联合包机器半边——hostEntry/deviceEntry
// 查询口随之无事可查（本机即 host、对端即表条目，当前单设备 = arpTable 首条）。
// 案 2 静态寻址不变：组包直读，无学习无探测无补射（现役采集卡不答 ARP；案 1 复活时
// 学习表与 arpTable 同词汇）。内容变更触发重连判据属正确语义：地址簿变了即拓扑变了。
// ============================================================
class PcapHandleParams
{
public:
    QList<ARPEntry> arpTable; // 静态地址簿：对端们（对齐系统 ARP 表——首条 = 当前设备）
    ARPEntry host;            // 本机三元组（IP/MAC/端口——MAC 即原 ifaceInfo.macAddress 的收编居所）

    bool operator==(const PcapHandleParams &o) const
    {
        return arpTable == o.arpTable && host == o.host;
    }
    bool operator!=(const PcapHandleParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapParams —— **联合连接参数**（三十四续，用户裁"Session 前面加一个联合参数类型"）：
// 机器半边 + 应用半边一包到底——Handle::start 整包递 Session（Session 消费 .pcapDeviceName
// 开卡、经 buildFilter 消费 .handle 装滤 [谓词衍生归 Session 子类，三十六续]），连接成功
// 联动激活时 Handle 整包上架、政策只取材 .handle。**纯聚合回归**（三十六续："HandleParams
// 根本推不出 PcapParams"——explicit 衍生构造死 [ifaceInfo 亡后设备名不在应用半边内，
// 推导链断]，UI 两半边分别填、手工聚合即正道）。判等两半边都看（设备名变 = 换卡，
// 与地址簿同为重连判据——机器半边不再是衍生物而是真参数）。
// ============================================================
class PcapParams
{
public:
    QString pcapDeviceName;  // 机器半边（Session 开卡消费；UI 网卡框直填——机器参数直达）
    PcapHandleParams handle; // 应用半边（地址簿——Handle 政策取材；BPF 谓词由 Session 现场衍生）

    bool operator==(const PcapParams &o) const
    {
        return pcapDeviceName == o.pcapDeviceName && handle == o.handle;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapSession — 数采连接生命周期主体（Session<PcapParams, pcap_t>；持久对象——
// 连接生灭 ≠ 对象生灭，pcap_t 是可再生连接句柄：open 产 / 断线重建）
//
// pcap_t 是 C 不透明结构体，四原语围绕它：open（开卡 + 装滤，产 shared_ptr——拆解知识
// = 注入的 &pcap_close 删除器，外来类型给不了析构）/ loop（pcap_loop 阻塞收，onPacket
// 回译经基类 onData_ 上抛）/ breakLoop / send（完整帧直发）。句柄即状态（三十三续）：
// 上下架/promote 保活全在模板层，本类零成员零锁——send·breakLoop [任意线程] 到手的
// 句柄引用已被 promote 续命，与 worker 拆资源零竞态。
// **谓词衍生归本类**（三十六续，用户裁"buildFilter 属于 SessionParams 域——但参数类加
// 成员函数要 ParamsBase 是开倒车，放 Session 让子类实现"）：BPF 谓词的唯一消费者 =
// open 的 pcap_compile，组装知识随消费点住本类（口跟着封装知识走）——open 现场从
// .handle 地址簿衍生，SessionParams 的 filter 字段随之消亡（衍生物不落地的彻底形态：
// 连落座都不落，现用现衍）。不设虚：模板层无调用点，虚派发无人可派（工厂虚不虚判据 =
// 消费拓扑）——buildFilter 即"子类实现"的兑现体。
// RX 完整以太帧经 onData_（具体 Handle 注入 sink）直通 PcapHandle::onSink 甄别分派。
// ============================================================
class PcapSession final : public Session<PcapParams, pcap_t>
{
    Q_OBJECT // 虚信号覆写需要元对象（moc 支持模板基类的具体派生）

public:
    using Session::Session; // (statusBar, onData) 直达基类
    using Session::send;    // 收编被原语重载遮蔽的公共 send(payload)（对仗 Handle 的 QList 皮收编）

    ~PcapSession() override { stop(); } // 析构纪律：对象完整期 join（虚原语仍在架）

signals:
    // 虚信号覆写（模板层 protected 纯虚的 moc 兑现——携参信号的参数类型属模板域，非模板
    // 基类给不了真信号，虚派发即发射 [三十五续正名复辟]；参数 = Session 现用联合参数）。
    void connectionChanged(bool connected, const PcapParams &params) override;

private:
    // 真连接：开卡（机器半边）+ 编译 BPF 过滤器（buildFilter 现场衍生自应用半边）——局部
    // 装配、全部成功才包成 shared_ptr（失败自清纪律由局部变量天然满足）。实现见类外。
    [[nodiscard]] std::shared_ptr<pcap_t> open(const PcapParams &params) override;

    // BPF 谓词衍生（**全部业务组合收拢于此**——谓词链摊平范式：帧类谓词纯机制、全字段
    // any-able，"哪些字段关心"是本调用点的业务申告）——**"Session 筛字段、Handle 认种类"
    // 的分工**：此处申告的字段谓词即字段级筛选的唯一岗（onSink 信任放行结果不重复判）：
    //   · 问本机的 ARP request（tpa = host.ipv4，应答支材料；案 2 无学习故 reply 支不
    //     放行——案 1 复活时补一句 matchReply）；host 未配置（IP 空）则不放行任何 ARP
    //     （应答功能诚实关闭，不做无谓词的泛应答）；
    //   · 每个对端条目 → 本机的 UDP 流（or 链——多对端就绪；四字段收方向匹配，以太两址
    //     不关心）。
    // 逐段 or 从首段起积——Filter 的空串 = 恒真（| 的吸收元），以空为起点累积会塌成恒真。
    [[nodiscard]] static Filter buildFilter(const PcapHandleParams &params)
    {
        const bool hostKnown = !params.host.ipv4.isNull();
        std::optional<Filter> acc;
        const auto join = [&acc](const Filter &clause) { acc = acc ? *acc | clause : clause; };
        if (hostKnown)
            join(ARPRequest::matchRequest({}, {}, {}, {}, {}, params.host.ipv4));
        for (const auto &e : params.arpTable)
            join(UDPDatagram::matchUDP({}, {}, e.ipv4,
                                       hostKnown ? std::optional<IPv4>(params.host.ipv4) : std::nullopt,
                                       e.port,
                                       hostKnown ? std::optional<quint16>(params.host.port) : std::nullopt));
        return acc.value_or(Filter{});
    }

    // [worker] 阻塞收循环：pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余
    // 负值 = I/O 错 → 重连。user 指针装 this（loop 全程同步阻塞在本调用期，寿命天然覆盖）。
    [[nodiscard]] bool loop(std::shared_ptr<pcap_t> h) override
    {
        return pcap_loop(h.get(), -1, onPacket, reinterpret_cast<u_char *>(this)) == -2;
    }

    // [任意线程] pcap 自带的外部打断原语（判空归此：空 = 未连接 no-op；打给未 loop 的句柄
    // 安全——下次 loop 立即返回 BREAK）。
    void breakLoop(std::shared_ptr<pcap_t> h) const override
    {
        if (h)
            pcap_breakloop(h.get());
    }

    // [任意线程] 原始发送原语：一帧完整以太帧原样上线（pcap_sendpacket 与 pcap_loop 并发
    // 安全，直发不 marshal）。判空归此：空 = 未连接返 false；值传份额保活整个发送期。
    bool send(std::shared_ptr<pcap_t> h, const QByteArray &data) const override
    {
        if (!h)
            return false;
        return pcap_sendpacket(h.get(), reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

    // [worker] pcap_loop 回调签名适配：回译 user 为本会话，完整以太帧零拷贝包成 QByteArray
    //   经基类 onData_ 上抛（fromRawData 视图指向 pcap 缓冲，同步处理期间有效——上抛链
    //   消费端该深拷的都深拷）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        const auto *self = reinterpret_cast<const PcapSession *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->onData_(QByteArray::fromRawData(reinterpret_cast<const char *>(packet),
                                              static_cast<int>(pkthdr->caplen)));
    }
};

// ============================================================
// PcapSession — inline 实现
// ============================================================

inline std::shared_ptr<pcap_t> PcapSession::open(const PcapParams &params)
{
    // 两件事：开卡（机器半边）+ 装滤（谓词 buildFilter 现场衍生自应用半边——现用现衍，
    // 衍生物连落座都不落）。局部 h 装配、全部成功才包成 shared_ptr 交出（失败路径局部
    // 自清；删除器 = pcap_close，拆解知识随句柄走）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *h = pcap_open_live(params.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!h)
        return nullptr;

    bpf_program fcode{};
    if (pcap_compile(h, &fcode, buildFilter(params.handle).toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
    {
        pcap_close(h);
        return nullptr;
    }
    const bool set = pcap_setfilter(h, &fcode) == 0;
    pcap_freecode(&fcode);
    if (!set)
    {
        pcap_close(h);
        return nullptr;
    }
    return {h, &pcap_close};
}

// ============================================================
// PcapHandle — 族协议政策宿主：HandleBase<PcapSession>（联合参数 PcapParams）+ IP/UDP/ARP
// 政策
//（三十七续 Handle 无状态化：sink 闭包构造期自注入 [绑私有非虚 onSink——虚派发层免]；
// send 组包回归 [TX 政策纯虚"必须重写，不能原样发出"——材料 params() 找 Session 要]；
// onConnectionChanged 虚派发 = signals: 转发给 UI [session 不出借后装饰接线的新通路]
// 兼未来初始 ARP 表构建钩子；ARP 学习 / 探测 / 补射按案 2 未建——现役采集卡不答 ARP，
// UDP 云台到货按案 1 复活 [学习表届时落本类成员，与 arpTable 同词汇]，全案见档案）
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT // 转发信号需要元对象（moc 支持模板基类的具体派生）

public:
    // sink 自注入（绑本类私有 onSink——"让子类提供，不用额外加一层虚派发"；闭包捕 this
    // 只存不调，调用在 run 期对象完整）。
    PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData), [this](const QByteArray &raw) { onSink(raw); })
    {
    }

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（sink 绑本类私有函数；stop 内含 session 停机）

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口：查地址簿组包——payload 上 UDP/IP/以太全信封（构造即完整报文），
    // 六元组材料 = host 三元组 + arpTable 首条对端（案 2 静态寻址表化形态），取材找
    // Session 要（断连期取材空 = 静默拒发，未连接喊话归 Session::send）。地址簿缺对端或
    // MAC 未配置拒发——静态寻址无学习可回退，组不出合法目的地就诚实失败。
    bool send(const QByteArray &payload) const override
    {
        const auto p = params();
        if (!p)
            return false;
        const ARPEntry &host = p->handle.host;
        if (p->handle.arpTable.isEmpty() || p->handle.arpTable.first().mac.isNull() || host.mac.isNull())
        {
            statusBar_.showMessage("地址簿缺本机或设备条目，无法发送数据");
            return false;
        }
        const ARPEntry &dev = p->handle.arpTable.first();
        return doSend(UDPDatagram(dev.mac, host.mac, host.ipv4, dev.ipv4, host.port, dev.port, payload));
    }

signals:
    // 连接态转发信号（UI 装饰接线的通路——session 不出借 [三十七续]，本类是 UI 可达的
    // 最下层 QObject；由下方联动虚 onConnectionChanged 的实现体发射）。
    void connectionChanged(bool connected, const PcapParams &params);

private:
    // [主] 联动虚的本族实现：转发给 UI（未来案 1 复活时，此处兼构建初始 ARP 学习表——
    // 用户预留的钩子语义）。
    void onConnectionChanged(const bool connected, const PcapParams &params) override
    {
        emit connectionChanged(connected, params);
    }

    // [worker] RX 处理（sink 闭包绑定的私有非虚函数——原纯虚 onSink 的平替，名字沿用）：
    // switch (kindOf) 只做**种类分派**——"Session 筛字段、Handle 认种类"分工定则：字段级
    // 筛选是 BPF 滤器的唯一岗（PcapSession::buildFilter 申告），放行的都是要的，此处不
    // 重复判字段；甄别只认"具体是哪一种"（滤器放行多种帧，种类分派 BPF 给不了）。
    void onSink(const QByteArray &raw) const
    {
        switch (kindOf(raw))
        {
        case FrameKind::UDPDatagram:
            // 载荷零拷贝上抛（bodyView 视图寿命 = 本次同步递交链——下游落账即深拷）；
            // 空载荷不设判空分支（消费端自决——Serial 判例）。
            onData_(UDPDatagram(raw).bodyView());
            return;
        case FrameKind::ARPRequest:
            // 被问作答（问到谁、谁作答）：对端按标准协议栈解析本机 MAC，不应答即失联。
            // tpa==本机由 BPF 预滤担保（matchRequest 的 targetIP 谓词）——不重复判；应答帧
            // 形归词汇（ARPReply 便捷构造 = 请求的镜像——完整帧，doSend 直转正确）；本机
            // MAC 找 Session 要（worker 路径 loop 运行中连接必在，取材必有值——判空为形制）。
            if (const auto p = params())
                doSend(ARPReply(ARPRequest(raw), p->handle.host.mac));
            return;
        default:
            return; // 种类分派的完备性兜底：不认识的种类 / 结构长度不足 / 垫底帧——drop
        }
    }
};

// ============================================================
// PcapDevice — 数采族根 = 模板实例本身（**别名声明，不设类**）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,M>（状态机） ← PcapDevice(=别名) ← HfnlDevice / LidarQDevice…
//
// 2026-07-07 用户裁"完全空的继承级删掉"：族根即 `Device<PcapHandle, PcapAcqMeta>`
// （只实例化一次，全部卡共用状态机 / 锁骨架 / 提交口），别名只为调用面留个族名（daq()
// 出借、RunAwaiter<PcapDevice>）。每张卡一个 final 设备子类直接继承，补四件：主动知识
// 公开口 buildCommands / expectedDurationMs（awaiter 消费）+ RX 政策 onSink（语义/收集/
// 判齐一站——收集器家族已随删减令处决，缓冲做官邸成员）+ 数据链路钩子 consumeData
// （finishRun 摘出 meta 自动派发——官邸盖帧时刻直投自家处理管线，协程零投帧动作）。
// 两卡同连 = 两个子类实例并存（各会话独立 BPF 过滤；端口/设备 IP 配得不同即互不干涉）；
// 多卡的选卡发生在协程造 meta / 挑设备处。
// ============================================================
using PcapDevice = Device<PcapHandle, PcapAcqMeta>;
