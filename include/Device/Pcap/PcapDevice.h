#pragma once
#include <memory>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapInfo.h" // 网络词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo + 原始/机器双参数
#include "Device/Pcap/PcapAcqMeta.h" // 采集出处元数据 PcapAcqMeta + ProfilePhase（族级词汇——文件曾名 PcapCollector.h）

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Session + Handle + Device，一文件）
//
//   PcapSessionParams（机器参数） + PcapSession（连接生命周期主体：Session<> + pcap 五原语）
//     → PcapHandleParams（原始参数） + PcapHandle（族协议政策宿主：onSink 甄别 + send 组包）
//       → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此都很薄——遂合并
// 一文件，减少文件数量。**参数各归其类之前**（2026-07-14 用户令，自 PcapInfo.h 迁入并随宿主
// 改名：PcapParams → PcapHandleParams——ParamType 契约跟宿主同文件对读）。NetworkInterfaceInfo
// + 枚举独立在 PcapInfo.h（UI 组合框的轻量入口，不必为了一个数据结构拖进本文件的设备栈重
// 依赖）。本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================

// ============================================================
// PcapSessionParams —— 会话**机器参数**（衍生物：PcapHandle::buildSessionParams 每次建连
// 现场衍生，不落地不回流不判等——重连判据用原始参数 PcapHandleParams）。Session 消费面 =
// pcap_open_live（设备名）+ pcap_compile（过滤器）：对 IP / 端口 / MAC 零认知——纯 I/O 机器
// 的参数形态，应用语义止步于 Handle。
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
// PcapSession — 数采连接生命周期主体（Session<PcapSessionParams>；持久对象——连接生灭
// ≠ 对象生灭，pcap_t* 是可再生内部资源：open 建 / close 拆 / 断线重建）
//
// pcap_t 是 C 不透明结构体，五原语围绕它：open（开卡 + 装滤）/ loop（pcap_loop 阻塞收，
// onPacket 回译经基类 onData_ 上抛）/ close（拆资源）/ breakLoop / send（完整帧直发）。
// send·breakLoop [任意线程] 与 close [worker] 的资源竞争由一把小锁自证（临界区 = 一次
// C API，微秒级）；loop 期资源 worker 独占（close 只在 loop 退出后同线程调），不锁。
// **机器参数化**（2026-07-13）：ParamType = PcapSessionParams（设备名 + BPF 过滤器）——由
// PcapHandle::buildSessionParams 静态衍生（UI 摆渡递入 start）。本会话对 IP / 端口 / MAC
// **零认知**。RX 完整以太帧经 onData_（Handle 注入，自带激活门）直通 PcapHandle::onSink
// 甄别分派；TX 完整帧由 PcapHandle::send 查参组包后经 rawSend 抵达本层 send 原语。
// ============================================================
class PcapSession final : public Session<PcapSessionParams>
{
public:
    using Session::Session; // (statusBar, onData) 直达基类

    ~PcapSession() override { stop(); } // 析构纪律：对象完整期 join（虚原语仍在架）

    // [任意线程] pcap 自带的外部打断原语（锁内判资源——打给未 loop 的句柄安全，下次
    // loop 立即返回 BREAK；资源空 = no-op）。
    void breakLoop() const override
    {
        QMutexLocker lock(&m_);
        if (handle_)
            pcap_breakloop(handle_);
    }

    // [任意线程] 原始发送原语：一帧完整以太帧原样上线（pcap_sendpacket 与 pcap_loop 并发
    // 安全，直发不 marshal）。锁内判资源——与 worker close 的窗口自证（资源空 = 未连 false）。
    bool send(const QByteArray &data) const override
    {
        QMutexLocker lock(&m_);
        if (!handle_)
            return false;
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

private:
    // 真连接：开 pcap 句柄 + 编译 BPF 过滤器（局部装配、成功才锁内上架——失败自清纪律
    // 由局部变量天然满足，成员不半开）。实现见类外。
    [[nodiscard]] bool open(const PcapSessionParams &params) override;

    // [worker] 阻塞收循环：pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余
    // 负值 = I/O 错 → 重连。user 指针装 this（loop 全程同步阻塞在本调用期，寿命天然覆盖）。
    [[nodiscard]] bool loop() override
    {
        return pcap_loop(handle_, -1, onPacket, reinterpret_cast<u_char *>(this)) == -2;
    }

    // [worker] 拆资源（幂等：空 = no-op——run 环形收尾会兜底二次调用）。
    void close() override
    {
        QMutexLocker lock(&m_);
        if (handle_)
        {
            pcap_close(handle_);
            handle_ = nullptr;
        }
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

    pcap_t *handle_ = nullptr; // [worker open/close，锁内写] 可再生连接资源
    mutable QMutex m_;         // send/breakLoop [任意] × close/open 上架 [worker] 的资源小锁
};

// ============================================================
// PcapSession — inline 实现
// ============================================================

inline bool PcapSession::open(const PcapSessionParams &params)
{
    // 纯机器两件事：开卡 + 装滤。过滤器是构造完毕的机器参数（谓词链在词汇底座组合——本
    // 会话不认识它拦的是什么，正如不认识收发的字节是什么）。局部 h 装配、全部成功才锁内
    // 上架（失败路径局部自清，handle_ 不半开）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *h = pcap_open_live(params.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!h)
        return false;

    bpf_program fcode{};
    if (pcap_compile(h, &fcode, params.filter.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
    {
        pcap_close(h);
        return false;
    }
    const bool set = pcap_setfilter(h, &fcode) == 0;
    pcap_freecode(&fcode);
    if (!set)
    {
        pcap_close(h);
        return false;
    }
    QMutexLocker lock(&m_);
    handle_ = h;
    return true;
}

// ============================================================
// PcapHandleParams —— **原始参数**（应用语义的唯一事实源：UI 填 → handle().start(p) 激活
// 上架 [参数即激活态]；会话机器参数由 buildSessionParams 静态衍生、UI 摆渡递 session().start
// ——对齐 Device 的 meta → buildCommands，衍生物不落地）。
// 原名 PcapParams，2026-07-14 随迁改名——命名对齐宿主（SessionParams 归 Session、HandleParams
// 归 Handle），各归其类之前。
// deviceMAC 案 2 定案（2026-07-13）：**静态寻址 = 原始套接字模式**——send 组包直读参数自带
// 的 MAC；无 ARP 学习表 / 无探测 / 无补射（现役采集卡不答 ARP，学习机制对其恒为死代码；设计
// 全案存记忆档案，UDP 云台到货按案 1 复活）；MAC 变更触发重连判据属正确语义：MAC 变了即
// 设备换了。
// ============================================================
class PcapHandleParams
{
public:
    NetworkInterfaceInfo ifaceInfo;
    IPv4 hostIPv4;
    quint16 hostPort = 0;
    MAC deviceMAC; // 设备 MAC 静态寻址（不答 ARP 的采集卡必填真值；组包直读，学习机制封存）
    IPv4 deviceIPv4;
    quint16 devicePort = 0;

    bool operator==(const PcapHandleParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && hostIPv4 == o.hostIPv4 && hostPort == o.hostPort &&
               deviceMAC == o.deviceMAC && deviceIPv4 == o.deviceIPv4 && devicePort == o.devicePort;
    }
    bool operator!=(const PcapHandleParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapHandle — 族协议政策宿主：HandleBase<PcapSession, PcapHandleParams>（机器参数 ≠ 原始
// 参数的异型族）+ IP/UDP/ARP 政策
//（2026-07-14 三层分离：QThread 泵/虚信号/装饰槽全部迁出——连接归 Session、装饰归 UI/Dock
// [装饰数据 = UI 自持表单参数，"槽自足"契约延续]；本类只剩双向政策——RX = onSink 甄别分派
// [种类知识]、TX = send 查参组包 [UDP/IP/以太全信封，deviceMAC 静态寻址案 2]；ARP 学习 /
// 探测 / 补射按案 2 未建——现役采集卡不答 ARP，UDP 云台到货按案 1 复活[学习表届时落本类
// 成员]，全案见档案）
// ============================================================
class PcapHandle : public HandleBase<PcapSession, PcapHandleParams>
{
public:
    using HandleBase::HandleBase;

    ~PcapHandle() override { session().stop(); } // 析构纪律：对象完整期 join（onSink 虚仍在架）

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口：查参组包——payload 上 UDP/IP/以太全信封（构造即完整报文），六元组与
    // 静态寻址 deviceMAC 全取激活参数快照（案 2：send 自带 MAC 的原始套接字模式，无表无
    // 探测无补射）。未激活（promote 空）拒发；MAC 未配置拒发——静态寻址无学习可回退，
    // 组不出合法目的地就诚实失败。
    bool send(const QByteArray &payload) const override
    {
        const auto p = params();
        if (!p)
        {
            statusBar_.showMessage("协议层未启动，无法发送数据");
            return false;
        }
        if (p->deviceMAC.isNull())
        {
            statusBar_.showMessage("设备 MAC 未配置，无法发送数据");
            return false;
        }
        return rawSend(UDPDatagram(p->deviceMAC, p->ifaceInfo.macAddress, p->hostIPv4, p->deviceIPv4,
                                   p->hostPort, p->devicePort, payload));
    }

    // [主] 参数衍生口（原私有虚——run 消费者随泵下放消亡，降为公开静态，唯一消费者 = UI
    // 摆渡：session().start(PcapHandle::buildSessionParams(p)) 先连，收 connectionChanged
    // (true) 后 handle().start(p) 激活）：原始参数（应用语义）→ 会话机器参数（设备名 +
    // BPF 过滤器）。**全部业务组合收拢于此**（谓词链摊平范式：帧类谓词纯机制、全字段
    // any-able，"哪些字段关心"是本调用点的业务申告）——**"Session 筛字段、Handle 认种类"
    // 的分工**：此处申告的字段谓词即字段级筛选的唯一岗（onSink 信任放行结果不重复判），
    // onSink 的 kindOf switch 只认种类：
    //   · 问本机的 ARP request（tpa = host，应答支材料；案 2 无学习故 reply 支不放行——比旧
    //     tcpdump 串更精确，案 1 复活时补一句 matchReply）；
    //   · 设备 → 本机的 UDP 流（六元组中四字段收方向匹配，以太两址不关心）。
    // 应用语义（IP / 端口 / 网卡）就此止步——Session 拿到的已是纯机器参数。纯函数。
    [[nodiscard]] static PcapSessionParams buildSessionParams(const PcapHandleParams &params)
    {
        return {params.ifaceInfo.pcapDeviceName,
                ARPRequest::matchRequest({}, {}, {}, {}, {}, params.hostIPv4) |
                    UDPDatagram::matchUDP({}, {}, params.deviceIPv4, params.hostIPv4, params.devicePort,
                                          params.hostPort)};
    }

private:
    // [worker] RX 政策口：switch (kindOf) 只做**种类分派**——"Session 筛字段、Handle 认
    // 种类"分工定则（2026-07-14）：字段级筛选是 BPF 滤器（机器参数）的唯一岗，放行的都是
    // 要的，此处不重复判字段；甄别只认"具体是哪一种"（滤器放行多种帧，种类分派 BPF 给不了）。
    // params = 激活参数快照形参（应答身份取材；promote 已由基类激活门做）。
    void onSink(const QByteArray &raw, const PcapHandleParams &params) override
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
            rawSend(ARPReply(ARPRequest(raw), params.ifaceInfo.macAddress));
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
