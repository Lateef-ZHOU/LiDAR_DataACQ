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
//   PcapSessionParams（机器半边） + PcapHandleParams（应用半边：网卡 + 地址簿） + PcapParams（联合）
//     → PcapSession（连接生命周期主体：Session<PcapParams, pcap_t> + pcap 四原语）
//       → PcapHandle（族协议政策宿主：start 收口衍生装配 + onSink 甄别 + send 查表组包）
//         → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此都很薄——遂合并
// 一文件，减少文件数量。**参数各归其类之前**（2026-07-14 用户令；三十四续联合参数化：
// PcapParams = 机器半边 + 应用半边一包到底，异型族的双参模板轴随之消亡）。ARPEntry /
// NetworkInterfaceInfo + 枚举独立在 PcapInfo.h（词汇底座与 UI 组合框的轻量入口，不必为了
// 数据结构拖进本文件的设备栈重依赖）。本层对 UI 零认知：按钮接线由 Dock（上层）经 handle() 完成。
// ============================================================

// ============================================================
// PcapSessionParams —— 会话**机器参数**（衍生物：PcapParams 构造期自应用半边一次衍生落座
// [装配即构造]——衍生确定性故不判等，重连判据只看应用半边）。Session 消费面 =
// pcap_open_live（设备名）+ pcap_compile（过滤器）：对 IP / 端口 / MAC 零认知——
// 纯 I/O 机器的参数形态，应用语义止步于 Handle。
// （2026-07-14 自 PcapInfo.h 迁入：参数是宿主类的 ParamType 契约，各归其类之前对读——当年
//   住词汇底座的理由是 Protocol<ParamT> 契约签名，处理器已亡。Filter 谓词仍住 PcapInfo.h
//   帧族——谓词是帧种的第三面，跟帧走不跟参数走。）
// ============================================================
class PcapSessionParams
{
public:
    QString pcapDeviceName;
    Filter filter;
};

// ============================================================
// PcapHandleParams —— **原始参数**（应用语义的唯一事实源，2026-07-14 三十四续瘦身：网卡 +
// 静态地址簿两件）。六元组散字段（host/device 的 IP/MAC/端口四散六字段）收编进
// QList<ARPEntry>：本机条目 = mac 匹配 ifaceInfo.macAddress 者，其余 = 对端（当前单设备 =
// 首个对端条目；多对端就绪——谓词逐条 or、send 语义届时再扩）。案 2 静态寻址不变：组包
// 直读表，无学习无探测无补射（现役采集卡不答 ARP；案 1 复活时学习表与本表同词汇）。
// 表内容变更触发重连判据属正确语义：地址簿变了即对端拓扑变了。
// ============================================================
class PcapHandleParams
{
public:
    NetworkInterfaceInfo ifaceInfo;
    QList<ARPEntry> arpTable; // 静态地址簿（本机 + 对端们；条目含该端 UDP 服务端口）

    // ── 地址簿查询（查自己的表——参数自身的知识；判空归调用者，返回指向自身条目的裸
    // 指针，现场消费寿命自明）──
    // 本机条目 = mac 匹配网卡者。
    [[nodiscard]] const ARPEntry *hostEntry() const
    {
        for (const auto &e : arpTable)
            if (e.mac == ifaceInfo.macAddress)
                return &e;
        return nullptr;
    }

    // 对端条目 = 首个非本机者（当前单设备语义；多对端时消费方需指名寻址，届时再扩）。
    [[nodiscard]] const ARPEntry *deviceEntry() const
    {
        for (const auto &e : arpTable)
            if (e.mac != ifaceInfo.macAddress)
                return &e;
        return nullptr;
    }

    bool operator==(const PcapHandleParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && arpTable == o.arpTable;
    }
    bool operator!=(const PcapHandleParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapParams —— **联合连接参数**（三十四续，用户裁"Session 前面加一个联合参数类型"）：
// 机器半边 + 应用半边一包到底——Handle::start 整包递 Session（Session 只消费 .session、
// 携带不识 .handle——"Handle 的参数让 Session 看见是这种设计的小代价"[用户]），连接成功
// 联动激活时 Handle 整包上架、政策只取材 .handle。**装配即构造**（三十五续，用户裁
// "HandleParams 已经推导不出 SessionParams，唯一的办法是优化 PcapParams 的构造函数"）：
// 应用半边进门，机器半边（设备名 + BPF 谓词）构造期衍生落座——联合包的装配知识住联合包
// 自己的构造函数，衍生物 = 构造期不变量。判等只看应用半边（衍生确定性，重连判据不重复问）。
// ============================================================
class PcapParams
{
public:
    PcapParams() = default; // 缺省态（Session 的 params_ 成员在 start 前的空占位——无连接语义）

    // 装配即构造：机器半边就地衍生（谓词组合见 buildFilter——业务申告收拢于此）。
    explicit PcapParams(PcapHandleParams handleParams)
        : session{handleParams.ifaceInfo.pcapDeviceName, buildFilter(handleParams)},
          handle(std::move(handleParams))
    {
    }

    PcapSessionParams session; // 机器半边（Session 消费面：设备名 + BPF 过滤器）
    PcapHandleParams handle;   // 应用半边（Handle 政策取材：网卡 + 地址簿）

    bool operator==(const PcapParams &o) const { return handle == o.handle; }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }

private:
    // BPF 谓词衍生（**全部业务组合收拢于此**——谓词链摊平范式：帧类谓词纯机制、全字段
    // any-able，"哪些字段关心"是本调用点的业务申告）——**"Session 筛字段、Handle 认种类"
    // 的分工**：此处申告的字段谓词即字段级筛选的唯一岗（onSink 信任放行结果不重复判）：
    //   · 问本机的 ARP request（tpa = 本机条目 IP，应答支材料；案 2 无学习故 reply 支不
    //     放行——案 1 复活时补一句 matchReply）；本机条目缺失则不放行任何 ARP（应答功能
    //     诚实关闭，不做无谓词的泛应答）；
    //   · 每个对端条目 → 本机的 UDP 流（or 链——多对端就绪；四字段收方向匹配，以太两址
    //     不关心）。
    // 逐段 or 从首段起积——Filter 的空串 = 恒真（| 的吸收元），以空为起点累积会塌成恒真。
    [[nodiscard]] static Filter buildFilter(const PcapHandleParams &params)
    {
        const ARPEntry *host = params.hostEntry();
        std::optional<Filter> acc;
        const auto join = [&acc](const Filter &clause) { acc = acc ? *acc | clause : clause; };
        if (host)
            join(ARPRequest::matchRequest({}, {}, {}, {}, {}, host->ipv4));
        for (const auto &e : params.arpTable)
            if (&e != host)
                join(UDPDatagram::matchUDP({}, {}, e.ipv4,
                                           host ? std::optional<IPv4>(host->ipv4) : std::nullopt, e.port,
                                           host ? std::optional<quint16>(host->port) : std::nullopt));
        return acc.value_or(Filter{});
    }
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
// **联合参数化**（三十四续）：ParamType = PcapParams，open 只消费 .session 机器半边
// （设备名 + BPF 过滤器——PcapHandle::start 装配期衍生），.handle 应用半边携带不识
// ——本会话对 IP / 端口 / MAC 的**消费面零认知**如故。RX 完整以太帧经 onData_（Handle
// 注入，自带激活门）直通 PcapHandle::onSink 甄别分派；TX 完整帧由 PcapHandle::send 查表
// 组包后经 rawSend 抵达本层 send 原语。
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
    // 真连接：开 pcap 句柄 + 编译 BPF 过滤器（局部装配、全部成功才包成 shared_ptr——失败
    // 自清纪律由局部变量天然满足）。只消费机器半边。实现见类外。
    [[nodiscard]] std::shared_ptr<pcap_t> open(const PcapParams &params) override;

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
    // 纯机器两件事：开卡 + 装滤（只消费 .session 机器半边——应用半边携带不识）。过滤器
    // 是构造完毕的机器参数（谓词链在词汇底座组合——本会话不认识它拦的是什么，正如不认识
    // 收发的字节是什么）。局部 h 装配、全部成功才包成 shared_ptr 交出（失败路径局部自清；
    // 删除器 = pcap_close，拆解知识随句柄走）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *h = pcap_open_live(params.session.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!h)
        return nullptr;

    bpf_program fcode{};
    if (pcap_compile(h, &fcode, params.session.filter.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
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
//（三十四/三十五续：联动内迁——携参连接信号驱动激活/去激活全在 HandleBase，本类零联动
// 代码；启动收口 start(PcapHandleParams)——经 PcapParams 显式构造装配联合包 [衍生知识住
// 联合包构造函数]，基类联合形态 start 被有意遮蔽 [UI 不该手工组联合包]。本类只剩双向政策
// ——RX = onSink 甄别分派 [种类知识]、TX = send 查地址簿组包 [UDP/IP/以太全信封，案 2
// 静态寻址的表化形态]；ARP 学习 / 探测 / 补射按案 2 未建——现役采集卡不答 ARP，UDP 云台
// 到货按案 1 复活 [学习表届时落本类成员，与 arpTable 同词汇]，全案见档案）
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
public:
    using HandleBase::HandleBase;

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（onSink 虚仍在架；stop 内含 session().stop()）

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] 启动收口（应用参数版；基类联合形态 start(PcapParams) 被本重载**有意遮蔽**——
    // 调用方不该手工组联合包）：装配 = PcapParams 显式构造（机器半边构造期衍生——装配
    // 知识住联合包自己 [三十五续用户裁]），发起连接（激活由基类联动槽随携参信号自动完成）。
    bool start(const PcapHandleParams &params)
    {
        return HandleBase::start(PcapParams(params));
    }

    // [主] TX 政策口：查地址簿组包——payload 上 UDP/IP/以太全信封（构造即完整报文），
    // 六元组材料 = 本机条目（IP/端口）+ 网卡 MAC + 对端条目（IP/MAC/端口）。未激活取材
    // 空 = 静默拒发（联动后激活 ⇔ 连接同步，"未连接"的报错归发送链，不重复喊）；地址簿
    // 缺本机/对端条目或对端 MAC 未配置拒发——静态寻址无学习可回退，组不出合法目的地就
    // 诚实失败。
    bool send(const QByteArray &payload) const override
    {
        const auto p = params();
        if (!p)
            return false;
        const auto *host = p->handle.hostEntry();
        const auto *dev = p->handle.deviceEntry();
        if (!host || !dev || dev->mac.isNull())
        {
            statusBar_.showMessage("地址簿缺本机或设备条目，无法发送数据");
            return false;
        }
        return rawSend(UDPDatagram(dev->mac, p->handle.ifaceInfo.macAddress, host->ipv4, dev->ipv4,
                                   host->port, dev->port, payload));
    }

private:
    // [worker] RX 政策口：switch (kindOf) 只做**种类分派**——"Session 筛字段、Handle 认
    // 种类"分工定则（2026-07-14）：字段级筛选是 BPF 滤器（机器参数）的唯一岗，放行的都是
    // 要的，此处不重复判字段；甄别只认"具体是哪一种"（滤器放行多种帧，种类分派 BPF 给不了）。
    // params = 激活参数快照形参（联合形态，应答身份取材 .handle 半边）。
    void onSink(const QByteArray &raw, const PcapParams &params) override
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
            // tpa==本机由 BPF 预滤担保（matchRequest 的 targetIP 谓词）——不重复判；应答帧形
            // 归词汇（ARPReply 便捷构造 = 请求的镜像）；rawSend 走 worker 路径（loop 运行中
            // 连接必在）。
            rawSend(ARPReply(ARPRequest(raw), params.handle.ifaceInfo.macAddress));
            return;
        default:
            return; // 种类分派的完备性兜底：不认识的种类 / 结构长度不足 / 垫底帧——drop
        }
    }
    // （地址簿查询已成 PcapHandleParams 成员——查自己的表；BPF 谓词衍生已随"装配即构造"
    //   迁 PcapParams 私有件——本类不再持有任何参数衍生知识。）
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
