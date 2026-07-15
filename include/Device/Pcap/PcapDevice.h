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
//   PcapParams（扁平核心参数——四十二续两半边合一）
//     → PcapSession（连接生命周期主体：Session<PcapParams, pcap_t> + pcap 四原语 + buildFilter 谓词衍生）
//       → PcapHandle（族协议政策宿主：onSink/onSend 双向裁决 + ARP 学习 + 联动转发信号）
//         → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此都很薄——遂合并
// 一文件，减少文件数量。NetworkInterfaceInfo + 枚举独立在 PcapInfo.h（UI 组合框的轻量
// 入口，不必为了数据结构拖进本文件的设备栈重依赖）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的转发信号。
// ============================================================

// ============================================================
// PcapParams —— 连接参数（四十二续扁平合一：原 PcapSessionParams/PcapHandleParams 两半边
// 处决——onSend 的组包判据暴露"Handle 层有资格知道目标 IP"，两类重叠度就此升至**完全
// 重叠，只是解释方式不同**[用户]：同一组数值，Session 读作开卡/过滤材料、Handle 读作
// 组包/应答/学习身份。一份数值两种解释——"信息重叠可以重复"判例随双类退役；ARPEntry/
// arpTable 词汇一并消亡 [单对端模型：学习退化为 deviceMAC 字段更新，多对端需求出现时再
// 复活表]）。核心参数先自写——更标准的参数形态待找 PcapInfo 取经 [用户预留]。
//   开卡 = pcapDeviceName；过滤四元组 = 两 IP + 两端口（buildFilter 全材料）；
//   组包六元组 = 两 MAC + 两 IP + 两端口；应答身份 = hostMAC；学习位 = deviceMAC
//   （连接期活字段——种子可空，Reply 学习补/换，见 PcapHandle::learn）。
// Handle::start 整包递 Session，连接成功携参信号整包回传、Handle 自持活份。判等全字段
// （皆真参数，同为重连判据）。
// ============================================================
class PcapParams
{
public:
    QString pcapDeviceName; // 开卡（pcap_open_live）
    IPv4 hostIPv4;          // 本机 IP（过滤 / 组包 srcIP）
    MAC hostMAC;            // 本机 MAC（组包 srcMAC / ARP 应答身份）
    IPv4 deviceIPv4;        // 对端 IP（过滤 / 组包 dstIP / 学习匹配 key）
    MAC deviceMAC;          // 对端 MAC（组包 dstMAC——种子可空，Reply 学习补/换 [活字段]）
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
// 过滤四元组衍生（衍生物不落地的彻底形态：连落座都不落，现用现衍；参数扁平合一后
// 本类读的是同一份 PcapParams 的机器解释面 [开卡 + 过滤]）。不设虚：模板层无调用点，
// 虚派发无人可派（工厂虚不虚判据 = 消费拓扑）——buildFilter 即"子类实现"的兑现体。
// RX 完整以太帧经 onData_（HandleBase 自持的裁决派发闭包）直通 PcapHandle::onSink 裁决。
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
    // 真连接：开卡 + 编译 BPF 过滤器（buildFilter 现场衍生——材料 = 过滤四元组）——局部
    // 装配、全部成功才包成 shared_ptr（失败自清纪律由局部变量天然满足）。实现见类外。
    [[nodiscard]] std::shared_ptr<pcap_t> open(const PcapParams &params) override;

    // BPF 谓词衍生（材料 = 过滤四元组；**全部业务组合收拢于此**——谓词链摊平
    // 范式：帧类谓词纯机制、全字段 any-able，"哪些字段关心"是本调用点的业务申告）——
    // **"Session 筛字段、Handle 认种类"的分工**：此处申告的字段谓词即字段级筛选的唯一岗
    // （onSink 信任放行结果不重复判）：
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
// PcapHandle — 族协议政策宿主：HandleBase<PcapSession> + IP/UDP/ARP 政策 + **ARP 学习**
// （三十九续案 1 启建——"设置 Handle 层就是要学习 ARP 的"；四十二续参数扁平后学习退化
// 为 deviceMAC 字段更新）
//
// ── 活参数线程模型（用户"旁门左道"定案：**params_ 属主线程**，规避线程冲突不加锁）────
// 属 worker 则主线程读不了（除非加锁）；归主后主线程无惧读写（onSend 组包直读全 [主]），
// worker 的读写需求**全化为事件投递**（invokeMethod → 本 QObject 属地）：
//   · 写（学习）：worker 备好学习项投递 learn；
//   · 读（应答身份）：invokeMethod 阻塞等待主线程查询返回（"params_ 是主线程的"）。
// 生灭随联动：connectionChanged(true) 连接参数 optional 整包入住（**本层维护的一部分，
// 不找 Session 要一遍**——活字段 = deviceMAC）、false 湮灭——连接期活参数。
// （探测 / 定时补射未建——种子 + Reply 学习先行，全案见档案。）
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT // 转发信号 + 事件投递属地需要元对象（moc 支持模板基类的具体派生）

public:
    using HandleBase::HandleBase; // 构造零职责（sink 注入死于四十一续裁决器——闭包归基类自持）

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（sink 绑本类私有函数；stop 内含 session 停机）

signals:
    // 连接态转发信号（UI 装饰接线的通路——session 不出借 [三十七续]，本类是 UI 可达的
    // 最下层 QObject；由下方联动虚 onConnectionChanged 的实现体发射）。
    void connectionChanged(bool connected, const PcapParams &params);

private:
    // [主] 联动虚的本族实现（本槽 queued 落主——属地动作合法）：true 连接参数整包入住
    // （optional 直存——组包/应答/学习全材料，deviceMAC 即活字段）、false 湮灭；转发 UI 照旧。
    void onConnectionChanged(const bool connected, const PcapParams &params) override
    {
        params_ = connected ? std::optional<PcapParams>(params) : std::nullopt;
        emit connectionChanged(connected, params);
    }

    // [主] 学习写参（invokeMethod 事件语境——属地写）：对端 IP 匹配则更新对端 MAC
    // （四十二续单对端模型——arpTable 词汇随参数扁平消亡，"新 IP 追加"无消费者；多对端
    // 需求出现时再复活表）。判空归此（解引用者）：断连竞态自愈——投递在飞时断连，执行
    // 时参数已随 optional 亡即弃；异 IP 应答静默忽略（BPF 只保 target = 本机，sender 不限）。
    void learn(const IPv4 &ip, const MAC &mac)
    {
        if (params_ && ip == params_->deviceIPv4)
            params_->deviceMAC = mac;
    }

    // [worker] RX 裁决（基类纯虚的本族实现——裁决归此、动作归基类 dispatch [四十一续]）：
    // switch (kindOf) 只做**种类分派**——"Session 筛字段、Handle 认种类"分工定则：字段级
    // 筛选是 BPF 滤器的唯一岗（PcapSession::buildFilter 申告），放行的都是要的，此处不
    // 重复判字段。
    [[nodiscard]] RXRuling onSink(const QByteArray &raw) override
    {
        switch (kindOf(raw))
        {
        case FrameKind::UDPDatagram:
            // 解码 = 拆 UDP 信封取载荷（bodyView 视图——基类同步上抛，寿命恰好覆盖；
            // 空载荷不设判空分支 [消费端自决——Serial 判例]）。
            return {RXRuling::Decode, false, UDPDatagram(raw).bodyView()};
        case FrameKind::ARPRequest:
        {
            // 被问作答（问到谁、谁作答；tpa==本机由 BPF 预滤担保——不重复判）= Reject
            // 形态：不上抛、回发应答（基类投递主线程 doSend）。应答身份 hostMAC 住自持
            // params_ [仅主]——"留着此刻用"[用户]，invokeMethod **阻塞等待主线程查询
            // 返回**（params_ 是主线程的）。应答帧同步组好即自持（TX 构造即报文）。
            // 断连竞态自愈：查询返回空身份（optional 已亡）即 Drop。
            MAC mac;
            QMetaObject::invokeMethod(
                this, [this] { return params_ ? params_->hostMAC : MAC{}; },
                Qt::BlockingQueuedConnection, &mac);
            if (mac.isNull())
                return {};
            return {RXRuling::Reject, false, ARPReply(ARPRequest(raw), mac)};
        }
        case FrameKind::ARPReply:
        {
            // 学习（sender 二元组即学习项；BPF 已保 target = 本机——答我的才进得来）：
            // 读口 mid 即深拷，学习项在同步语境备好，写参动作投递主线程（"worker 想写：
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

    // [主] TX 裁决（基类纯虚的本族实现——组包政策）：payload 上 UDP/IP/以太全信封
    // Encode 下行（构造即完整报文）。六元组**全材料自持 params_ 扁平直读**（四十二续
    // ——正是本口的组包判据暴露"Handle 层有资格知道目标 IP"，促成参数合一）。未连接
    // （optional 空，含联动 queued 在飞窗口）/ 身份不全（deviceMAC 种子未配且未学到）
    // → Drop 报败（喊话随判断走；UDP 云台场景待探测机制补射）。
    [[nodiscard]] TxRuling onSend(const QByteArray &payload) const override
    {
        if (!params_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return {};
        }
        if (params_->deviceMAC.isNull() || params_->hostMAC.isNull())
        {
            statusBar_.showMessage("对端 MAC 未知，无法发送数据");
            return {};
        }
        return {TxRuling::Encode, true,
                UDPDatagram(params_->deviceMAC, params_->hostMAC, params_->hostIPv4,
                            params_->deviceIPv4, params_->hostPort, params_->devicePort, payload)};
    }

    // [仅主] 连接参数自持（"你维护的一部分，不找 Session 要一遍"[用户]）：optional 空 =
    // 未激活；整包 = 组包/应答/学习全材料（四十二续扁平——Session 另持一份同型原件作
    // 机器解释 [开卡/过滤]，一份数值两种解释、各自持有互不相扰）。deviceMAC 是唯一活
    // 字段（种子可空，ARPReply 学习补/换，断连随 optional 湮灭）；hostMAC = ARP 应答
    // 身份 + 组包 srcMAC。
    std::optional<PcapParams> params_;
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
