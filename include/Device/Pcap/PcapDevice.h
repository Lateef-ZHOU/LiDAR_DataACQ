#pragma once
#include <memory>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"       // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h"       // HandleBase / SessionBase / DataCallback / RXRuling / TxRuling
#include "Device/Pcap/PcapInfo.h"    // 网络词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo
#include "Device/Pcap/PcapAcqMeta.h" // 采集出处元数据 PcapAcqMeta + ProfilePhase（族级词汇——文件曾名 PcapCollector.h）

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Handle + Device，一文件）
//
//   PcapParams（扁平核心参数——四十二续两半边合一）
//     → PcapHandle（协议栈具体类 [四十三续 Session/Handle 合并]：HandleBase<PcapParams,
//       pcap_t> 遗留接口全实现——pcap 四原语 + buildFilter 谓词衍生 + 双向裁决 + ARP 学习）
//       → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// 连接件/协议件/运行层的通用行为已分别收进 Session<>/HandleBase<>/DeviceCore-Device<H,T>
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此很薄——遂合并
// 一文件。NetworkInterfaceInfo + 枚举独立在 PcapInfo.h（UI 组合框的轻量入口，不必为了
// 数据结构拖进本文件的设备栈重依赖）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的
// SessionBase 真信号 connectionChanged(bool)。
// ============================================================

// ============================================================
// PcapParams —— 连接参数（四十二续扁平合一：原 PcapSessionParams/PcapHandleParams 两半边
// 处决——onSend 的组包判据暴露"Handle 层有资格知道目标 IP"，两类重叠度就此升至**完全
// 重叠，只是解释方式不同**[用户]：同一组数值，连接件读作开卡/过滤材料、协议件读作
// 组包/应答/学习身份。一份数值两种解释——"信息重叠可以重复"判例随双类退役；ARPEntry/
// arpTable 词汇一并消亡 [单对端模型：学习退化为 deviceMAC_ 活值更新，多对端需求出现时再
// 复活表]）。核心参数先自写——更标准的参数形态待找 PcapInfo 取经 [用户预留]。
//   开卡 = pcapDeviceName；过滤四元组 = 两 IP + 两端口（buildFilter 全材料）；
//   组包六元组 = 两 MAC + 两 IP + 两端口；应答身份 = hostMAC；学习种子 = deviceMAC
//   （可空——学习活值住 PcapHandle::deviceMAC_，本原件不漂移 [重连判据]）。
// 四十三续合并后单份存储（Session::params_ 即政策取材处——运行期零写多读、任意线程
// 读安全）。判等全字段（皆真参数，同为重连判据）。
// ============================================================
class PcapParams
{
public:
    QString pcapDeviceName; // 开卡（pcap_open_live）
    IPv4 hostIPv4;          // 本机 IP（过滤 / 组包 srcIP）
    MAC hostMAC;            // 本机 MAC（组包 srcMAC / ARP 应答身份）
    IPv4 deviceIPv4;        // 对端 IP（过滤 / 组包 dstIP / 学习匹配 key）
    MAC deviceMAC;          // 对端 MAC 种子（组包 dstMAC 初值——可空，Reply 学习补/换活值）
    quint16 hostPort = 0;   // 本机 UDP 端口（过滤 / 组包）
    quint16 devicePort = 0; // 对端 UDP 端口（过滤 / 组包）

    bool operator==(const PcapParams &o) const
    {
        return pcapDeviceName == o.pcapDeviceName && hostIPv4 == o.hostIPv4 && hostMAC == o.hostMAC &&
               deviceIPv4 == o.deviceIPv4 && deviceMAC == o.deviceMAC && hostPort == o.hostPort &&
               devicePort == o.devicePort;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapHandle — 数采协议栈具体类（四十三续 Session/Handle 合并：原 PcapSession 类消亡，
// **遗留接口全在此实现**——连接件四原语 + 协议件三裁决，一类收口）
//
// ── 连接件（原 PcapSession）────
// pcap_t 是 C 不透明结构体，四原语围绕它：open（开卡 + 装滤，产 shared_ptr——拆解知识
// = 注入的 &pcap_close 删除器，外来类型给不了析构）/ loop（pcap_loop 阻塞收，onPacket
// 回译直进 dispatch [裁决派发——sink 闭包死]）/ breakLoop / sendRaw（完整帧直发）。
// 句柄即状态（三十三续）：上下架/promote 保活全在 Session 模板层——doSend·breakLoop
// [任意线程] 到手的句柄引用已被 promote 续命，与 worker 拆资源零竞态。
// **谓词衍生归本类**（三十六续）：BPF 谓词的唯一消费者 = open 的 pcap_compile，组装知识
// 随消费点（口跟着封装知识走）——open 现场从过滤四元组衍生（衍生物连落座都不落）。
//
// ── 协议件（原 PcapHandle）+ ARP 学习────
// 双向裁决（四十一续）：onSink 甄别分派 / onSend 组包——动作全在 HandleBase。学习活值
// deviceMAC_ [仅主]（"状态全在派生类里，且和 Session 同步"[用户]——联动 true 以
// params_.deviceMAC 种子初始化、false 清；四十二续表退化单字段）。线程模型：活值属主
// 线程零锁（worker 写需求 = 备好学习项投递 learn）；params_ 取材**直读**（四十三续合并
// 红利：运行期零写多读、任意线程安全——ARPRequest 应答的阻塞查询税与环等死锁窗口
// 一并消亡）。（探测 / 定时补射未建——种子 + Reply 学习先行，全案见档案。）
// ============================================================
class PcapHandle final : public HandleBase<PcapParams, pcap_t>
{
public:
    using HandleBase::HandleBase; // 构造零职责（(statusBar, onData) 直达基类）

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

private:
    // ══ 连接件遗留接口（四原语 [Session 声明]）══

    // 真连接：开卡 + 编译 BPF 过滤器（buildFilter 现场衍生——材料 = 过滤四元组）——局部
    // 装配、全部成功才包成 shared_ptr（失败自清纪律由局部变量天然满足）。实现见类外。
    [[nodiscard]] std::shared_ptr<pcap_t> open(const PcapParams &params) override;

    // BPF 谓词衍生（材料 = 过滤四元组；**全部业务组合收拢于此**——谓词链摊平范式：帧类
    // 谓词纯机制、全字段 any-able，"哪些字段关心"是本调用点的业务申告）——**"过滤器筛
    // 字段、裁决认种类"的分工**：此处申告的字段谓词即字段级筛选的唯一岗（onSink 信任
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

    // [任意线程] 原始发送原语（四十三续 send→sendRaw 改名——同名重载集判例退役）：一帧
    // 完整以太帧原样上线（pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal）。判空
    // 归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返 false；值传份额保活
    // 整个发送期。
    [[nodiscard]] bool sendRaw(std::shared_ptr<pcap_t> h, const QByteArray &data) const override
    {
        if (!h)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return pcap_sendpacket(h.get(), reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

    // [worker] pcap_loop 回调签名适配：回译 user 为本对象，完整以太帧零拷贝包成 QByteArray
    //   直进 dispatch（裁决派发——fromRawData 视图指向 pcap 缓冲，同步处理期间有效；
    //   裁决链消费端该深拷的都深拷）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        auto *self = reinterpret_cast<PcapHandle *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        self->dispatch(QByteArray::fromRawData(reinterpret_cast<const char *>(packet),
                                               static_cast<int>(pkthdr->caplen)));
    }

    // ══ 协议件遗留接口（三裁决 [HandleBase 声明]）+ ARP 学习══

    // [主，自连槽 queued 落主] 联动（"每次接收到 connectionChanged true 信号时，初始化
    // ARP 表即可"[用户]——表已退化单活值）：true 以 params_ 种子初始化、false 清。
    void onConnectionChanged(const bool connected) override
    {
        deviceMAC_ = connected ? params_.deviceMAC : MAC{};
    }

    // [主] 学习写活值（invokeMethod 事件语境——deviceMAC_ 属地写）：对端 IP 匹配则更新
    // （单对端模型——"新 IP 追加"无消费者；多对端需求出现时再复活表）。断连竞态自愈：
    // 投递在飞时断连，执行时 isOpen 已假即弃（断连期 params_ 语义无效值，不比不写）。
    void learn(const IPv4 &ip, const MAC &mac)
    {
        if (isOpen() && ip == params_.deviceIPv4)
            deviceMAC_ = mac;
    }

    // [worker] RX 裁决（裁决归此、动作归基类 dispatch [四十一续]）：switch (kindOf) 只做
    // **种类分派**——字段级筛选是 BPF 滤器的唯一岗（buildFilter 申告），放行的都是要的，
    // 此处不重复判字段。
    [[nodiscard]] RXRuling onSink(const QByteArray &raw) override
    {
        switch (kindOf(raw))
        {
        case FrameKind::UDPDatagram:
            // 解码 = 拆 UDP 信封取载荷（bodyView 视图——基类同步上抛，寿命恰好覆盖；
            // 空载荷不设判空分支 [消费端自决——Serial 判例]）。
            return {RXRuling::Decode, false, UDPDatagram(raw).bodyView()};
        case FrameKind::ARPRequest:
            // 被问作答（问到谁、谁作答；tpa==本机由 BPF 预滤担保——不重复判）= Reject
            // 形态：不上抛、回发应答（基类投递主线程 doSend）。应答身份 = params_.hostMAC
            // **直读**（四十三续合并红利：params_ 运行期零写多读、任意线程安全——原
            // invokeMethod 阻塞查询税与其环等死锁窗口一并消亡）；身份未配即 Drop。应答帧
            // 同步组好即自持（TX 构造即报文）。
            if (params_.hostMAC.isNull())
                return {};
            return {RXRuling::Reject, false, ARPReply(ARPRequest(raw), params_.hostMAC)};
        case FrameKind::ARPReply:
        {
            // 学习（sender 二元组即学习项；BPF 已保 target = 本机——答我的才进得来）：
            // 读口 mid 即深拷，学习项在同步语境备好，写活值动作投递主线程（"worker 想写：
            // 准备好材料，投递事件"[用户]）——纯副作用支，对基类即 Drop。
            const ARPReply reply(raw);
            QMetaObject::invokeMethod(this, [this, ip = reply.senderIP(), mac = reply.senderMAC()]
                                      { learn(ip, mac); });
            return {};
        }
        default:
            return {}; // 完备性兜底：不认识的种类 / 结构长度不足 / 垫底帧——Drop
        }
    }

    // [主] TX 裁决（组包政策）：payload 上 UDP/IP/以太全信封 Encode 下行（构造即完整
    // 报文）。六元组全材料直读（params_ + 学习活值 deviceMAC_——四十二续扁平、四十三续
    // 单份存储）。未连接 / 身份不全（deviceMAC_ 种子未配且未学到）→ Drop 报败（喊话随
    // 判断走；UDP 云台场景待探测机制补射）。
    [[nodiscard]] TxRuling onSend(const QByteArray &payload) const override
    {
        if (!isOpen())
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return {};
        }
        if (deviceMAC_.isNull() || params_.hostMAC.isNull())
        {
            statusBar_.showMessage("对端 MAC 未知，无法发送数据");
            return {};
        }
        return {TxRuling::Encode, true,
                UDPDatagram(deviceMAC_, params_.hostMAC, params_.hostIPv4, params_.deviceIPv4,
                            params_.hostPort, params_.devicePort, payload)};
    }

    // [仅主] ARP 学习活值（组包 dstMAC 的现值——"状态和 Session 同步"[用户]：联动 true
    // 以 params_.deviceMAC 种子初始化、Reply 学习补/换、false 清；原件 params_.deviceMAC
    // 不漂移 [重连判据用原件]）。
    MAC deviceMAC_;
};

// ============================================================
// PcapHandle — inline 实现
// ============================================================

inline std::shared_ptr<pcap_t> PcapHandle::open(const PcapParams &params)
{
    // 两件事：开卡 + 装滤（谓词 buildFilter 现场衍生——全材料在过滤四元组，现用
    // 现衍、衍生物连落座都不落）。局部 h 装配、全部成功才包成 shared_ptr 交出（失败路径
    // 局部自清；删除器 = pcap_close，拆解知识随句柄走）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *h = pcap_open_live(params.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!h)
        return nullptr;

    bpf_program fcode{};
    if (pcap_compile(h, &fcode, buildFilter(params).toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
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
// 两卡同连 = 两个子类实例并存（各自独立 BPF 过滤；端口/设备 IP 配得不同即互不干涉）；
// 多卡的选卡发生在协程造 meta / 挑设备处。
// ============================================================
using PcapDevice = Device<PcapHandle, PcapAcqMeta>;
