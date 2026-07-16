#pragma once
#include <memory>
#include <utility>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"       // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h"       // Handle<> / RXRuling / TXRuling / DataCallback
#include "Device/Pcap/PcapInfo.h"    // 网络词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo
#include "Device/Pcap/PcapAcqMeta.h" // 采集出处元数据 PcapAcqMeta + ProfilePhase（族级词汇——文件曾名 PcapCollector.h）

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Handle + Device，一文件）
//
//   PcapParams（扁平核心参数——四十二续两半边合一）
//     → PcapHandle（协议栈具体类：Handle<PcapParams, pcap_t> 遗留接口全实现——pcap
//       conn 四口 + buildFilter 谓词衍生 + RX/TX 两裁决 + 信号 moc 兑现 + 属地联动/ARP 学习）
//       → PcapDevice = Device<PcapHandle, PcapAcqMeta>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// 连接/协议/运行层的通用行为已分别收进 Handle<>/DeviceCore-Device<H,T>
// （见 HandleBase.h / DeviceBase.h——四十六修三单模板根 Handle<>），本文件里的具体类因此很薄——遂合并
// 一文件。NetworkInterfaceInfo + 枚举独立在 PcapInfo.h（UI 组合框的轻量入口，不必为了
// 数据结构拖进本文件的设备栈重依赖）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的
// connectionChanged(bool) 信号（虚派发——本类 moc 兑现）。
// ============================================================

// ============================================================
// PcapParams —— 连接参数（四十二续扁平合一：原 PcapSessionParams/PcapHandleParams 两半边
// 处决——onTX 的组包判据暴露"Handle 层有资格知道目标 IP"，两类重叠度就此升至**完全
// 重叠，只是解释方式不同**[用户]：同一组数值，连接件读作开卡/过滤材料、协议件读作
// 组包/应答/学习身份。一份数值两种解释——"信息重叠可以重复"判例随双类退役；ARPEntry/
// arpTable 词汇一并消亡 [单对端模型：学习退化为 deviceMAC_ 活值更新，多对端需求出现时再
// 复活表]）。核心参数先自写——更标准的参数形态待找 PcapInfo 取经 [用户预留]。
//   开卡 = pcapDeviceName；过滤四元组 = 两 IP + 两端口（buildFilter 全材料）；
//   组包六元组 = 两 MAC + 两 IP + 两端口；应答身份 = hostMAC；学习种子 = deviceMAC
//   （可空——学习活值住 PcapHandle::deviceMAC_，本原件不漂移 [重连判据]）。
// 四十三续合并后单份存储（Handle<>::params_ 即政策取材处——运行期零写多读、任意线程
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
// ── 协议件（原 PcapHandle）+ ARP 学习────
// 双向裁决（四十一续）：onRX 甄别分派 / onTX 组包——动作全在 Handle<>。学习活值
// deviceMAC_ + 挂起报文 pending_ [皆仅主]（"状态全在派生类里，且和 Session 同步"[用户]
// ——联动即初始化/清）。**探测已建（四十四续 + 修正案）**：onTX 遇对端 MAC 未知即
// **暂存报文（单槽覆写）+ 借 Encode 支发 ARP 探测**（真实协议栈 sendto 语义——受理
// 挂起）；Reply 支阻塞交接 {写活值 + 摘挂起}，补发**借 Reject 机制出线**（"把动作标准
// 化，就是为了避免自己 send，从而让代码风险变高"[用户]——派生类零自发送）。线程模型：
// 属地状态全 [仅主]，worker 写/摘需求 = invokeMethod（阻塞交接的环等死锁窗口见 Reply
// 支注——四十一续用户知情拍板的真机观察点，随本修正案复活）；params_ 取材**直读**
// （线程安全模型见 Handle<>::params_ 注——worker 侧机制担保，主线程侧靠紧密操作推理
// [机制化挂账]）。（定时补射未建——丢探测靠下次 send 再触发，穷人版自愈。）
// ============================================================
class PcapHandle final : public Handle<PcapParams, pcap_t>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（四十六修三——模板基类不吃 moc，发射体住具体类）

public:
    // 构造 = 基类直达 + **属地联动自连**（四十六修三联动属地化：信号是基类虚派发点，
    // 联动是本类内政——PMF + receiver = this，~this 自动断连；AutoConnection——worker
    // 发射对主线程接收方自动 queued，联动动作恒落 [主]）。
    PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : Handle(statusBar, std::move(onData))
    {
        connect(this, &PcapHandle::connectionChanged, this, &PcapHandle::onConnectionChanged);
    }

    ~PcapHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

signals:
    // 连接态信号（moc 兑现的虚派发发射体——基类 run 虚派发即发射 [worker→queued]）：
    // UI 装饰（DAQDock/AppWindow 直连本 PMF）与上方属地联动共同的依据。
    void connectionChanged(bool connected) override;

private:
    // ══ 句柄控制层（conn 四口 [Handle<> 声明]——机制面：与 pcap_t 打交道，不懂协议）══

    // 真连接：开卡 + 编译 BPF 过滤器（buildFilter 现场衍生——材料 = 过滤四元组）——句柄
    // 一到手即交删除器接管，失败路径 return 空即自清（四十五续：拆解知识唯一住删除器，
    // 手拷贝拆解代码禁绝）。实现见类外。
    [[nodiscard]] std::shared_ptr<pcap_t> connOpen(const PcapParams &params) override;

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
    // 负值 = I/O 错 → 重连。**两实参皆基类 run 备好**（四十六修四）：conn 引用即非空
    // 担保（原 h.get() 的无检查解引用消亡——"解引用要检查！！！"[用户]），sink = 字节
    // 出口。user 指针装 &sink（**不再回译 this**——静态回调只触达真正需要的出口；sink
    // 是本调用的形参，pcap_loop 全程同步阻塞在此，地址寿命天然覆盖）。
    [[nodiscard]] bool connLoop(pcap_t &conn, DataCallback sink) override
    {
        return pcap_loop(&conn, -1, onPacket, reinterpret_cast<u_char *>(&sink)) == -2;
    }

    // [任意线程] pcap 自带的外部打断原语（判空归此：空 = 未连接 no-op；打给未跑的句柄
    // 安全——下次 pcap_loop 立即返回 BREAK）。
    void connBreak(std::shared_ptr<pcap_t> h) const override
    {
        if (h)
            pcap_breakloop(h.get());
    }

    // [任意线程] 原始发送原语（四十六修五 sendRaw→connSend 改名——句柄控制层统一前缀）：
    // 一帧完整以太帧原样上线（pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal）。
    // 判空归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返 false；值传份额
    // 保活整个发送期。
    [[nodiscard]] bool connSend(std::shared_ptr<pcap_t> h, const QByteArray &data) const override
    {
        if (!h)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return pcap_sendpacket(h.get(), reinterpret_cast<const u_char *>(data.constData()),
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
        (*reinterpret_cast<DataCallback *>(user))(QByteArray::fromRawData(
            reinterpret_cast<const char *>(packet), static_cast<int>(pkthdr->caplen)));
    }

    // ══ 协议决策层（RX/TX 两口 [Handle<> 声明]——政策面：懂协议，不碰句柄）+ 属地联动
    //    + ARP 学习══

    // [主，自连槽 queued 落主] 属地联动（四十六修三：不再是基类纯虚——本类自连自家
    // 信号的私有槽，"每次接收到 connectionChanged true 信号时，初始化 ARP 表即可"
    // [用户]——表已退化单活值）：true 以 params_ 种子初始化、false 清；挂起缓存随联动
    // 清（false = 连接亡缓存亡；true = 新连接新账——断线重连的 true 可不经 false 直达
    // [run 环形重连成功即发射]，旧挂起不跨连接补发，数据断流由设备层看门狗兜底）。
    void onConnectionChanged(const bool connected)
    {
        deviceMAC_ = connected ? params_.deviceMAC : MAC{};
        pending_.clear();
    }

    // [worker] RX 裁决（裁决归此、动作归基类 [四十一续]）：switch (kindOf) 只做**种类
    // 分派**——字段级筛选是 BPF 滤器的唯一岗（buildFilter 申告），放行的都是要的，此处
    // 不重复判字段。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw) override
    {
        switch (kindOf(raw))
        {
        case FrameKind::UDPDatagram:
            // 解码 = 拆 UDP 信封取载荷（bodyView 视图——基类同步上抛，寿命恰好覆盖；
            // 空载荷不设判空分支 [消费端自决——Serial 判例]）。
            return {RXRuling::Decode, false, UDPDatagram(raw).bodyView()};
        case FrameKind::ARPRequest:
            // 被问作答（问到谁、谁作答；tpa==本机由 BPF 预滤担保——不重复判）= Reject
            // 形态：不上抛、回发应答（基类投递主线程发送）。应答身份 = params_.hostMAC
            // **直读**（四十三续合并红利：params_ 运行期零写多读、任意线程安全——原
            // invokeMethod 阻塞查询税与其环等死锁窗口一并消亡）；身份未配即 Drop。应答帧
            // 同步组好即自持（TX 构造即报文）。
            if (params_.hostMAC.isNull())
                return {};
            return {RXRuling::Reject, false, ARPReply(ARPRequest(raw), params_.hostMAC)};
        case FrameKind::ARPReply:
        {
            // 学习 + 补发（sender 二元组即学习项；BPF 已保 target = 本机——答我的才进
            // 得来）：对端匹配判断就地（四十四续 learn 皮删——ip == params_.deviceIPv4
            // 是 worker 自己的活 [params_ 直读]；isOpen 判亦删："没打开的话 worker 线程
            // 自己都不存在"[用户]）。**阻塞交接 + Reject 出线**（修正案："把动作标准化，
            // 就是为了避免自己 send，从而让代码风险变高"——自调 send 被裁）：
            // BlockingQueuedConnection 投主线程一站 {写活值 + 摘挂起}（属地状态 [仅主]
            // 的互斥交接；引用捕获局部的寿命由阻塞担保），摘得报文即在本同步语境组包
            // （学习项 mac 在手 + params_ 直读，不必等活值落座）返 Reject——基类投递
            // 主线程发送，动作标准归一。空 = 无挂起，纯学习支即 Drop。
            // **环等死锁窗口**（真机观察点——四十一续用户知情拍板的先例随阻塞复活）：
            // stop 的 wait() 不泵事件 × worker 阻塞等主线程事件循环——ARP 应答分钟级
            // 低频，撞停机的窗口极窄。
            const ARPReply reply(raw);
            if (reply.senderIP() != params_.deviceIPv4)
                return {};
            const MAC mac = reply.senderMAC();
            QByteArray pending;
            QMetaObject::invokeMethod(this, [this, mac, &pending]
                                      {
                                          deviceMAC_ = mac;
                                          pending = std::exchange(pending_, {});
                                      },
                                      Qt::BlockingQueuedConnection);
            if (pending.isEmpty())
                return {};
            return {RXRuling::Reject, false,
                    UDPDatagram(mac, params_.hostMAC, params_.hostIPv4, params_.deviceIPv4,
                                params_.hostPort, params_.devicePort, pending)};
        }
        default:
            return {}; // 完备性兜底：不认识的种类 / 结构长度不足 / 垫底帧——Drop
        }
    }

    // [主] TX 裁决（组包政策）：payload 上 UDP/IP/以太全信封 Encode 下行（构造即完整
    // 报文），六元组材料直读（params_ + 学习活值 deviceMAC_）。**连接与否不归此口操心**
    // （四十四续用户裁"不是你该操心的，send 会自己判断"——未连接的判空与喊话在 connSend
    // [谁解引用谁判空]）。判据只剩 deviceMAC_（种子 + 学习更新后的现值，空 = 对端身份
    // 未知——hostMAC 判亦删：本机身份来自网卡枚举，构造性非空）。**未知不报败，缓存 +
    // 探测**（"没 MAC 那你发 ARPRequest 啊，然后把报文暂存下来"[用户]——真实协议栈
    // sendto 语义：受理挂起，Reply 学习毕自动补发 [Reject 出线]；缓存**单槽覆写**只保
    // 最新一条 [修正案]；探测帧借 Encode 支上线，send 返回值 = 探测实发结果；每次 send
    // 都重发探测——丢探测自愈，定时补射未建期的穷人版）。
    [[nodiscard]] TXRuling onTX(const QByteArray &payload) const override
    {
        if (deviceMAC_.isNull())
        {
            pending_ = payload;
            statusBar_.showMessage("对端 MAC 未知，报文已暂存——已发 ARP 探测");
            return {TXRuling::Encode, true,
                    ARPRequest(params_.hostMAC, params_.hostIPv4, params_.deviceIPv4)};
        }
        return {TXRuling::Encode, true,
                UDPDatagram(deviceMAC_, params_.hostMAC, params_.hostIPv4, params_.deviceIPv4,
                            params_.hostPort, params_.devicePort, payload)};
    }

    // [仅主] ARP 学习活值（组包 dstMAC 的现值——"状态和 Session 同步"[用户]：联动 true
    // 以 params_.deviceMAC 种子初始化、Reply 学习补/换、false 清；原件 params_.deviceMAC
    // 不漂移 [重连判据用原件]）。
    MAC deviceMAC_;

    // [仅主] MAC 未解析期的挂起报文（四十四续探测启建，修正案定形**单槽覆写**）：onTX
    // 空 MAC 分支暂存（只保最新一条——"缓存过多，到时候把历史记录全吐出来，可能会和
    // 上层的失败重传发生干涉"[用户]：旧挂起让位、上层重传自会再来，恰与 Reject 单帧
    // 载荷兼容）、Reply 支阻塞摘出即清、联动清。mutable 对齐 stopGate_ 先例：TX 调用面
    // 全 const（官邸 const 直发口 + handle() 出借只剩 const 面 [四十续定案]），本缓存是
    // **递送机件**不是逻辑状态（对外语义"已受理"不因缓存与否而变）。
    mutable QByteArray pending_;
};

// ============================================================
// PcapHandle — inline 实现
// ============================================================

inline std::shared_ptr<pcap_t> PcapHandle::connOpen(const PcapParams &params)
{
    // 两件事：开卡 + 装滤（谓词 buildFilter 现场衍生——全材料在过滤四元组，现用现衍、
    // 衍生物连落座都不落）。**句柄一到手即交删除器接管**（四十五续："删除操作统一用
    // 智能指针完成，不要自己拷贝代码实现"[用户]——失败自清从纪律变结构：此后任何失败
    // 路径 return 空，删除器 pcap_close 自清，原两处手写 pcap_close 消亡）。
    char errbuf[PCAP_ERRBUF_SIZE];
    pcap_t *raw = pcap_open_live(params.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!raw)
        return nullptr; // 空指针不包（shared_ptr 对 null 也会调删除器——pcap_close 不受理空）
    std::shared_ptr<pcap_t> h(raw, &pcap_close);

    bpf_program fcode{};
    if (pcap_compile(raw, &fcode, buildFilter(params).toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
        return nullptr;
    const bool set = pcap_setfilter(raw, &fcode) == 0;
    pcap_freecode(&fcode);
    return set ? h : nullptr;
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
// 公开口 buildCommands（暂无消费者——TODO）/ expectedDurationMs（Device::start 衍生上表）+ RX 政策 onRX（语义/收集/
// 判齐一站——收集器家族已随删减令处决，缓冲做官邸成员）+ 数据链路钩子 consumeData
// （finishRun 摘出 meta 自动派发——官邸盖帧时刻直投自家处理管线，协程零投帧动作）。
// 两卡同连 = 两个子类实例并存（各自独立 BPF 过滤；端口/设备 IP 配得不同即互不干涉）；
// 多卡的选卡发生在协程造 meta / 挑设备处。
// ============================================================
using PcapDevice = Device<PcapHandle, PcapAcqMeta>;
