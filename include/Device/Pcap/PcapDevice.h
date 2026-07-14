#pragma once
#include <memory>
#include <optional>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"       // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h"       // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapInfo.h"    // 网络词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo + 原始/机器双参数
#include "Device/Pcap/PcapAcqMeta.h" // 采集出处元数据 PcapAcqMeta + ProfilePhase（族级词汇——文件曾名 PcapCollector.h）

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Session + Handle + Device，一文件）
//
//   PcapSessionParams（机器半边：设备名 + 过滤/寻址四元组）
//     + PcapHandleParams（应用半边：对端表 + host，内嵌 ARPEntry 条目） + PcapParams（联合）
//     → PcapSession（连接生命周期主体：Session<PcapParams, pcap_t> + pcap 四原语 + buildFilter 谓词衍生）
//       → PcapHandle（族协议政策宿主：onSink 甄别分派 + send 组包 + 联动转发信号）
//         → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此都很薄——遂合并
// 一文件，减少文件数量。**参数各归其类之前**（2026-07-14 用户令；三十四续联合参数化，
// 三十八续两半边定形：信息可部分重叠、用途不同可以重复）。NetworkInterfaceInfo + 枚举
// 独立在 PcapInfo.h（UI 组合框的轻量入口，不必为了数据结构拖进本文件的设备栈重依赖）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的转发信号。
// ============================================================

// ============================================================
// PcapSessionParams —— 会话**机器参数**（三十八续复活 [用户裁"buildFilter 要的本机 IP/
// 对端 IP/两端 UDP 端口，PcapHandleParams 里没有——PcapParams 里 SessionParams 是需要的，
// 信息可与 HandleParams 部分重叠但用途不同，可以重复"]）：开卡（设备名）+ BPF 过滤
// 四元组（本机/对端 IP + 两端 UDP 端口——buildFilter 的全部材料）。Session 消费面 =
// pcap_open_live + pcap_compile；组包（send 政策）的 IP/端口数值亦取材于此（MAC 归应用
// 半边——链路层身份与网络层数值各司其职）。
// ============================================================
class PcapSessionParams
{
public:
    QString pcapDeviceName;
    IPv4 hostIPv4;
    IPv4 deviceIPv4;
    quint16 hostPort = 0;
    quint16 devicePort = 0;

    bool operator==(const PcapSessionParams &o) const
    {
        return pcapDeviceName == o.pcapDeviceName && hostIPv4 == o.hostIPv4 && deviceIPv4 == o.deviceIPv4 &&
               hostPort == o.hostPort && devicePort == o.devicePort;
    }
    bool operator!=(const PcapSessionParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapHandleParams —— **应用参数**（对齐系统 ARP 表语义：邻居缓存**不含本机**——arpTable
// 只装对端，本机 host 单列）。条目 = 纯 IP↔MAC（端口归机器半边）；本机 MAC 住 host.mac
// （原 ifaceInfo.macAddress 的收编居所）。本类是**配置载体**：连接成功后整包入住
// PcapHandle 自持（optional——arpTable 化连接期活表 [种子 + Reply 学习]，host = 应答
// 身份与组包 srcMAC 的自家来源，不再找 Session 要）。
// ============================================================
class PcapHandleParams
{
public:
    class ARPEntry
    {
    public:
        IPv4 ipv4;
        MAC mac;

        bool operator==(const ARPEntry &o) const { return ipv4 == o.ipv4 && mac == o.mac; }
        bool operator!=(const ARPEntry &o) const { return !operator==(o); }
    };
    QList<ARPEntry> arpTable; // 静态地址簿：对端们（对齐系统 ARP 表——首条 = 当前设备）
    ARPEntry host;            // 本机 IP↔MAC（MAC = 组包 srcMAC / ARP 应答身份）

    bool operator==(const PcapHandleParams &o) const
    {
        return arpTable == o.arpTable && host == o.host;
    }
    bool operator!=(const PcapHandleParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapParams —— **联合连接参数**：机器半边 + 应用半边一包到底（信息可部分重叠 [本机/
// 对端 IP 两边都有]——**用途不同，可以重复** [用户裁]：session 半边=过滤与寻址数值、
// handle 半边=链路层身份表；一致性由 UI 组装时同源填写担保）。Handle::start 整包递
// Session，连接成功携参信号整包回传、政策按半边取材。纯聚合——UI 两半边分别填。
// 判等两半边都看（皆真参数，同为重连判据）。
// ============================================================
class PcapParams
{
public:
    PcapSessionParams session; // 机器半边（开卡 + 过滤四元组；组包的 IP/端口数值同源）
    PcapHandleParams handle;   // 应用半边（地址簿——MAC 身份；ARP 应答与组包链路层取材）

    bool operator==(const PcapParams &o) const { return session == o.session && handle == o.handle; }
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
// .session 过滤四元组衍生（三十八续正材料——衍生物不落地的彻底形态：连落座都不落，
// 现用现衍）。不设虚：模板层无调用点，虚派发无人可派（工厂虚不虚判据 = 消费拓扑）
// ——buildFilter 即"子类实现"的兑现体。
// RX 完整以太帧经 onData_（具体 Handle 注入 sink）直通 PcapHandle::onSink 甄别分派。
// ============================================================
class PcapSession final : public Session<PcapParams, pcap_t>
{
Q_OBJECT // 虚信号覆写需要元对象（moc 支持模板基类的具体派生）

    public : using Session::Session; // (statusBar, onData) 直达基类
    using Session::send;             // 收编被原语重载遮蔽的公共 send(payload)

    ~PcapSession() override { stop(); } // 析构纪律：对象完整期 join（虚原语仍在架）

signals:
    // 虚信号覆写（模板层 protected 纯虚的 moc 兑现——携参信号的参数类型属模板域，非模板
    // 基类给不了真信号，虚派发即发射 [三十五续正名复辟]；参数 = Session 现用联合参数）。
    void connectionChanged(bool connected, const PcapParams &params) override;

private:
    // 真连接：开卡 + 编译 BPF 过滤器（buildFilter 现场衍生——全材料在机器半边）——局部
    // 装配、全部成功才包成 shared_ptr（失败自清纪律由局部变量天然满足）。实现见类外。
    [[nodiscard]] std::shared_ptr<pcap_t> open(const PcapParams &params) override;

    // BPF 谓词衍生（材料 = 机器半边过滤四元组；**全部业务组合收拢于此**——谓词链摊平
    // 范式：帧类谓词纯机制、全字段 any-able，"哪些字段关心"是本调用点的业务申告）——
    // **"Session 筛字段、Handle 认种类"的分工**：此处申告的字段谓词即字段级筛选的唯一岗
    // （onSink 信任放行结果不重复判）：
    //   · target = 本机的 ARP（**op 省略 = Request/Reply 合体收**——三十九续 ARP 学习
    //     启建："Handle 层就是要学习 ARP 的，势必要收 ARPReply"[用户]；targetIP 同字段
    //     天然覆盖"问本机的 Request"与"答本机的 Reply"双语义，省略 op 子句即代 pcap 做的
    //     合并优化）；
    //   · 对端 → 本机的 UDP 流（四字段收方向匹配，以太两址不关心）。
    [[nodiscard]] static Filter buildFilter(const PcapSessionParams &params)
    {
        return ARPPacket::matchARP({}, {}, {}, {}, {}, {}, params.hostIPv4) |
               UDPDatagram::matchUDP({}, {}, params.deviceIPv4, params.hostIPv4, params.devicePort,
                                     params.hostPort);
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
    // 安全，直发不 marshal）。判空归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，
    // 喊话 + 返 false；值传份额保活整个发送期。
    bool send(std::shared_ptr<pcap_t> h, const QByteArray &data) const override
    {
        if (!h)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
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
    // 两件事：开卡 + 装滤（谓词 buildFilter 现场衍生——全材料在机器半边四元组，现用
    // 现衍、衍生物连落座都不落）。局部 h 装配、全部成功才包成 shared_ptr 交出（失败路径
    // 局部自清；删除器 = pcap_close，拆解知识随句柄走）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *h = pcap_open_live(params.session.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!h)
        return nullptr;

    bpf_program fcode{};
    if (pcap_compile(h, &fcode, buildFilter(params.session).toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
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
// 政策 + **ARP 学习表**（三十九续案 1 正式启建——"设置 Handle 层就是要学习 ARP 的"）
//
// ── ARP 表线程模型（用户"旁门左道"定案：**表属主线程**，规避线程冲突不加锁）────
// 表若属 worker 则主线程读不了（除非加锁）；归主后主线程无惧读写（send 组包查表全 [主]），
// worker 的读写需求**全化为事件投递**（invokeMethod → 本 QObject 属地）：
//   · 写表（学习）：worker 备好 Entry 投递；
//   · 读表 + send（应答）：查表与发送本就同属主线程动作——一并投递，无阻塞等待。
// 生灭随联动：connectionChanged(true) 应用半边 optional 整包入住（活表种子 + host 身份
// 一体——**本层维护的一部分，不找 Session 要一遍**）、false 湮灭——连接期活参数。
// （探测 / 定时补射未建——种子表 + Reply 学习先行，全案见档案。）
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT // 转发信号 + 事件投递属地需要元对象（moc 支持模板基类的具体派生）

public:
    // sink 自注入（绑本类私有 onSink——"让子类提供，不用额外加一层虚派发"；闭包捕 this
    // 只存不调，调用在 run 期对象完整）。
    PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData), [this](const QByteArray &raw) { onSink(raw); })
    {
    }

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（sink 绑本类私有函数；stop 内含 session 停机）

    // [仅主] TX 政策口：查学习表组包——payload 上 UDP/IP/以太全信封（构造即完整报文）。
    // 六元组材料**按半边各取各的**：链路层身份从自持 params_（dstMAC = 活表查 deviceIPv4
    // → MAC，srcMAC = host.mac——应用半边是本层维护的一部分，不找 Session 要一遍），IP/
    // 端口数值从机器半边找 Session 快照（与 BPF 过滤同源——"信息重叠用途不同，可以重复"
    // [用户]）。任一半边空 = 未连接（含联动 queued 在飞窗口），静默拒发（未连接喊话归
    // Session::send 原语）；表无对端条目或 MAC 空即拒发——组不出合法目的地就诚实失败
    // （种子 MAC 未配置的 UDP 云台场景待探测机制补射）。
    bool send(const QByteArray &payload) const override
    {
        const auto p = params(); // 机器半边快照（IP/端口数值）
        if (!p || !params_)
            return false;
        const MAC *dst = nullptr;
        for (const auto &e : params_->arpTable)
            if (e.ipv4 == p->session.deviceIPv4)
            {
                dst = &e.mac;
                break;
            }
        if (!dst || dst->isNull() || params_->host.mac.isNull())
        {
            statusBar_.showMessage("ARP 表无对端条目，无法发送数据");
            return false;
        }
        return doSend(UDPDatagram(*dst, params_->host.mac, p->session.hostIPv4, p->session.deviceIPv4,
                                  p->session.hostPort, p->session.devicePort, payload));
    }

signals:
    // 连接态转发信号（UI 装饰接线的通路——session 不出借 [三十七续]，本类是 UI 可达的
    // 最下层 QObject；由下方联动虚 onConnectionChanged 的实现体发射）。
    void connectionChanged(bool connected, const PcapParams &params);

private:
    // [主] 联动虚的本族实现（本槽 queued 落主——属地动作合法）：true 应用半边整包入住
    // （optional 直存 PcapHandleParams——host 身份与活表种子一体）、false 湮灭；转发 UI 照旧。
    void onConnectionChanged(const bool connected, const PcapParams &params) override
    {
        params_ = connected ? std::optional<PcapHandleParams>(params.handle) : std::nullopt;
        emit connectionChanged(connected, params);
    }

    // [主] 学习写表（invokeMethod 事件语境——属地写）：同 IP 更新 MAC、新 IP 追加。
    // 判空归此（解引用者）：断连竞态自愈——投递在飞时断连，执行时表已随 optional 亡即弃。
    void learn(const PcapHandleParams::ARPEntry &entry)
    {
        if (!params_)
            return;
        for (auto &e : params_->arpTable)
            if (e.ipv4 == entry.ipv4)
            {
                e.mac = entry.mac;
                return;
            }
        params_->arpTable.append(entry);
    }

    // [worker] RX 处理（sink 闭包绑定的私有非虚函数）：switch (kindOf) 只做**种类分派**
    // ——"Session 筛字段、Handle 认种类"分工定则：字段级筛选是 BPF 滤器的唯一岗
    // （PcapSession::buildFilter 申告），放行的都是要的，此处不重复判字段。UDP 上抛留本
    // 线程（采集主通路，同步高频）；ARP 双支全**投递主线程**（表属地——查表/组包/send
    // 一并过去，无阻塞等待）。**深拷纪律**：raw 是 fromRawData 视图（寿命 = 本次同步递交
    // 链），投递即异步——入闭包的材料必须先脱离视图（整帧深拷 / mid 读口即深拷）。
    void onSink(const QByteArray &raw)
    {
        switch (kindOf(raw))
        {
        case FrameKind::UDPDatagram:
            // 载荷零拷贝上抛（bodyView 视图寿命 = 本次同步递交链——下游落账即深拷）；
            // 空载荷不设判空分支（消费端自决——Serial 判例）。
            onData_(UDPDatagram(raw).bodyView());
            return;
        case FrameKind::ARPRequest:
            // 被问作答（问到谁、谁作答；tpa==本机由 BPF 预滤担保——不重复判）：应答动作
            // （身份取材 + 组帧 + send）整体投递主线程；req 整帧深拷入闭包（60B 级，廉价）。
            // 身份取材自持 params_——Handle 知道自己 MAC 是多少，不找 Session 要。断连竞态
            // 自愈：投递在飞时断连，执行时 optional 已亡即弃。
            QMetaObject::invokeMethod(this,
                                      [this, req = ARPRequest(QByteArray(raw.constData(), raw.size()))]
                                      {
                                          if (params_)
                                              doSend(ARPReply(req, params_->host.mac));
                                      });
            return;
        case FrameKind::ARPReply:
        {
            // 学习（sender 二元组即学习项；BPF 已保 target = 本机——答我的才进得来）：
            // 读口 mid 即深拷，Entry 在同步语境备好，写表动作投递主线程（"worker 想写表：
            // 准备好 Entry，投递事件"[用户]）。
            const ARPReply reply(raw);
            QMetaObject::invokeMethod(this, [this, e = PcapHandleParams::ARPEntry{reply.senderIP(), reply.senderMAC()}]
                                      { learn(e); });
            return;
        }
        default:
            return; // 种类分派的完备性兜底：不认识的种类 / 结构长度不足 / 垫底帧——drop
        }
    }

    // [仅主] 应用半边自持（"host 也是你维护的一部分，不找 Session 要一遍"[用户]）：
    // optional 空 = 未激活。arpTable = 连接期活表（种子 = 配置对端表 [联动 true 整包入住]、
    // ARPReply 学习更新 [同 IP 换 MAC / 新 IP 追加]、断连随 optional 湮灭）——send 组包
    // dstMAC 唯一来源（表查 by deviceIPv4）；host.mac = ARP 应答身份 + 组包 srcMAC。
    // 与基类 params()（找 Session 要联合参数快照——机器半边取材口）分工互补。
    std::optional<PcapHandleParams> params_;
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
// 公开口 buildCommands / expectedDurationMs（Device::start 就地衍生消费）+ RX 政策 onSink（语义/收集/
// 判齐一站——收集器家族已随删减令处决，缓冲做官邸成员）+ 数据链路钩子 consumeData
// （finishRun 摘出 meta 自动派发——官邸盖帧时刻直投自家处理管线，协程零投帧动作）。
// 两卡同连 = 两个子类实例并存（各会话独立 BPF 过滤；端口/设备 IP 配得不同即互不干涉）；
// 多卡的选卡发生在协程造 meta / 挑设备处。
// ============================================================
using PcapDevice = Device<PcapHandle, PcapAcqMeta>;
