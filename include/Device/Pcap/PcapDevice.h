#pragma once
#include <memory>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapInfo.h" // 网络词汇底座（帧族 + 甄别口 + Filter 谓词）+ NetworkInterfaceInfo + 原始/机器双参数
#include "Device/Pcap/PcapCollector.h" // 族级交付词汇 PcapCollector + 采集出处元数据 PcapAcqMeta

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Params + Session + Handle + Device，一文件）
//
//   PcapSessionParams（机器参数） + PcapSession（pcap_t* 同步阻塞会话）
//     → PcapHandleParams（原始参数） + PcapHandle（HandleBase<PcapSession, PcapHandleParams> 政策宿主）
//       → PcapDevice = Device<PcapHandle, PcapCollector>（别名族根：锁骨架 + 状态机，型号子类直接继承）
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
// PcapSession — 数采会话（Session<自身, PcapSessionParams, NetworkInterfaceInfo>；RAII：
// create 即开 + 装滤，析构即关）
//
// pcap_t 是 C 不透明结构体，无法继承，由析构做 pcap_close。ParamType / create 工厂由 Session
// 模板层携带。通路重划后本会话是**纯 I/O 机器**，四原语：open / loop(sink)（pcap_loop 阻塞收，
// onPacket 回译 sink 递交）/ breakLoop / send（完整帧直发）。
// **机器参数化**（2026-07-13）：ParamType = PcapSessionParams（设备名 + BPF 过滤器）——由
// PcapHandle::buildSessionParams 从原始参数现场衍生。本会话对 IP / 端口 / MAC **零认知**：
// BPF 串在词汇底座（Filter 谓词链）构造完毕递入，open 只开卡装滤；原 open 尾的 ARP 探测
// 随案 2（静态寻址）出列——探测是 ARP 政策不是 I/O，机器参数下亦无从取材（应用语义三参
// 已不在场），蓝本封存 PcapProtocol.h。
// TODO(通路重划)：过渡态 RX 原样上抛完整以太帧（含 ARP！）——甄别 / 应答待 PcapHandle sink
// 接管；TX 裸发 payload——查参组包待 PcapHandle send 接管。
// ============================================================
class PcapSession final : public Session<PcapSession, PcapSessionParams, NetworkInterfaceInfo>
{
public:
    // 轻构造直接继承（收参持参在模板层）；真连接在 open（create 工厂内虚分派）。
    // 公开 ctor——常规入口是 create，工厂纪律兜底；无需 friend 授权。
    using Session::Session;

    // 析构 = 唯一清理点（create 工厂骨架在 Session 模板层）——open 的所有失败路径也走这里
    // （create 工厂 open 失败即销毁半成品会话）。
    ~PcapSession() override
    {
        if (handle_)
            pcap_close(handle_);
    }

    // [任意线程] pcap 自带的外部打断原语。（公开虚，无皮；const=可并发调用——pcap_breakloop 自证）
    void breakLoop() const override { pcap_breakloop(handle_); }

    // 设备枚举契约：转发 PcapInfo 的公开自由函数。（虚转发静态——唯一消不掉的转发）
    [[nodiscard]] QList<NetworkInterfaceInfo> available() const override { return PcapInfo::availableInterfaces(); }

    // [worker] 阻塞收循环（公开 override——去皮存肉后契约直接公开）。pcap_breakloop 打断 →
    //   返 -2（PCAP_ERROR_BREAK）= clean；其余负值 = I/O 错 → 重连。pcap 的 user 指针直接装
    //   sink 地址（sink 是本函数栈上实参，pcap_loop 全程同步阻塞在本函数调用期内，生命周期
    //   天然覆盖）；onPacket 回译后直接调用，无需会话本体。
    [[nodiscard]] bool loop(const DataCallback &sink) override
    {
        return pcap_loop(handle_, -1, onPacket,
                         reinterpret_cast<u_char *>(const_cast<DataCallback *>(&sink))) == -2;
    }

    // [任意线程] 原始发送原语（公开——"已封好帧"的合法来源上移 Handle 政策层：经 protected
    //   rawSend 抵达）：一帧完整以太帧原样上线。pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal。
    //   TODO(通路重划)：当前 PcapHandle::send 政策口裸发 payload（查表组包待入驻）。
    bool send(const QByteArray &data) const override
    {
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

private:
    // 真连接：开 pcap 句柄 + 编译 BPF 过滤器（参数读 params_，构造期已持有）。实现见类外。
    [[nodiscard]] bool open() override;

    // [worker] pcap_loop 回调签名适配：回译 user 为 sink，完整以太帧零拷贝包成 QByteArray 递交。
    //   fromRawData 视图指向 pcap 缓冲；同步处理期间有效（sink 消费端该深拷的都深拷——裁决
    //   政策待 PcapHandle 接管，当前直通 Device）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        const auto &sink = *reinterpret_cast<const DataCallback *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        sink(QByteArray::fromRawData(reinterpret_cast<const char *>(packet),
                                     static_cast<int>(pkthdr->caplen)));
    }

    pcap_t *handle_ = nullptr; // RAII：本会话独占，析构关闭
};

// ============================================================
// PcapSession — inline 实现
// ============================================================

inline bool PcapSession::open()
{
    // 纯机器两件事：开卡 + 装滤。过滤器是构造完毕的机器参数（谓词链在词汇底座组合、Handle
    // 虚派发递入——本会话不认识它拦的是什么，正如不认识收发的字节是什么）。
    // （原"同网卡同过滤器禁双开"护栏已删——pcap 旁路抓包无独占语义，同 IP 同端口配两台设备
    //   属于局域网本身已废的配置错误，结局就是同一份包拷贝进两个会话，不设进程级注册表拦它。）
    char errbuf[PCAP_ERRBUF_SIZE];
    handle_ = pcap_open_live(params_.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!handle_)
        return false;

    bpf_program fcode{};
    if (pcap_compile(handle_, &fcode, params_.filter.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
    {
        pcap_close(handle_);
        handle_ = nullptr;
        return false;
    }
    if (pcap_setfilter(handle_, &fcode) < 0)
    {
        pcap_freecode(&fcode);
        pcap_close(handle_);
        handle_ = nullptr;
        return false;
    }
    pcap_freecode(&fcode);
    return true;
}

// ============================================================
// PcapHandleParams —— **原始参数**（应用语义的唯一事实源：UI 填 → connectToDevice → Handle
// 持有并派生消费；会话机器参数由 buildSessionParams 现场衍生——参数拉模式下沉 Handle–Session
// 边界，对齐 Device 的 meta → buildCommands，衍生物不落地）。
// 原名 PcapParams，2026-07-14 随迁改名——命名对齐宿主（SessionParams 归 Session、HandleParams
// 归 Handle），各归其类之前。
// deviceMAC 案 2 定案（2026-07-13）：**静态寻址 = 原始套接字模式**——send 组包直读参数自带
// 的 MAC；无 ARP 学习表 / 无探测 / 无补射（现役采集卡不答 ARP，学习机制对其恒为死代码，全套
// 封存 PcapProtocol.h 蓝本，UDP 云台到货按案 1 复活）；MAC 变更触发重连判据属正确语义：MAC
// 变了即设备换了。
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
// 参数的异型族）+ 虚信号 + 状态栏装饰 + IP/UDP/ARP 政策
//（通路重划骨架已接：sink 构造期生成 / send 政策口 / buildSessionParams 参数虚派发——甄别与
// 组包政策本体待入驻；ARP 学习机制按案 2 封存，deviceMAC 静态寻址随原始参数直达组包点）
// ============================================================
class PcapHandle : public HandleBase<PcapSession, PcapHandleParams>
{
    Q_OBJECT

public:
    // 过渡态 sink = onData 拷贝（直通上抛，含 ARP 帧！）。TODO(通路重划)：换政策闭包（捕 this）
    // ——switch (kindOf)：UDP → bodyView 零拷贝上抛 onData_ / ARPRequest 问本机 → rawSend 应答
    // （被问作答：对端按标准协议栈解析本机 MAC 时不应答即失联）/ 其余（含 ARPReply）drop
    // （案 2 无学习——蓝本封存 PcapProtocol.h）。
    explicit PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, onData, onData)
    {
        // 自家信号连自家槽（PMF + receiver=自身；原 onSessionUp/Down 装饰钩子对删——worker
        // 直调换成 queued 落主线程）。
        connect(this, &PcapHandle::connectionChanged, this, &PcapHandle::onConnectionChanged);
    }

    ~PcapHandle() override { disconnectFromDevice(); }

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口：过渡态裸发 payload。TODO(通路重划)：查参组包——UDPDatagram 六元组就地
    // 构造，寻址全取原始参数（deviceMAC 静态寻址案 2：send 自带 MAC 的原始套接字模式，无表
    // 无探测无补射）；组包需读 params_（基类私有）——protected 读口随政策入驻一并立
    // （无消费者不提前开口）。
    bool send(const QByteArray &payload) const override { return rawSend(payload); }

signals:
    // 虚信号（携参——参数即装饰数据源；既有 bool 槽照连不误：Qt 允许槽吃更少实参）。
    void connectionChanged(bool connected, const PcapHandleParams &params) override;

private:
    // [worker] 参数虚派发：原始参数（应用语义）→ 会话机器参数（设备名 + BPF 过滤器；衍生物
    // 每次建连现场衍生不落地）。**全部业务组合收拢于此**（谓词链摊平范式：帧类谓词纯机制、
    // 全字段 any-able，"哪些字段关心"是本调用点的业务申告）——恰是 kindOf 甄别的镜像书写
    // （内核预滤 ⊆ 用户态甄别）：
    //   · 问本机的 ARP request（tpa = host，应答支材料；案 2 无学习故 reply 支不放行——比旧
    //     tcpdump 串更精确，案 1 复活时补一句 matchReply）；
    //   · 设备 → 本机的 UDP 流（六元组中四字段收方向匹配，以太两址不关心）。
    // 应用语义（IP / 端口 / 网卡）就此止步——Session 拿到的已是纯机器参数。纯函数（worker 调）。
    [[nodiscard]] PcapSessionParams buildSessionParams(const PcapHandleParams &params) const override
    {
        return {params.ifaceInfo.pcapDeviceName,
                ARPRequest::matchRequest({}, {}, {}, {}, {}, params.hostIPv4) |
                    UDPDatagram::matchUDP({}, {}, params.deviceIPv4, params.hostIPv4, params.devicePort,
                                          params.hostPort)};
    }

    // [主] 状态栏装饰槽：连接展示网络六元组，断开复位。
    void onConnectionChanged(const bool connected, const PcapHandleParams &params) const
    {
        if (connected)
            statusBar_.setDAQNetworkStatus(params.ifaceInfo.friendlyName, params.hostIPv4.toString(),
                                           QString::number(params.hostPort), params.deviceIPv4.toString(),
                                           QString::number(params.devicePort));
        else
            statusBar_.resetDAQNetworkStatus();
    }
};

// ============================================================
// PcapDevice — 数采族根 = 模板实例本身（**别名声明，不设类**）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,C>（状态机） ← PcapDevice(=别名) ← HfnlDevice / LidarQDevice…
//
// 2026-07-07 用户裁"完全空的继承级删掉"：族根即 `Device<PcapHandle, PcapCollector,
// PcapAcqMeta>`（只实例化一次，全部卡共用状态机 / 锁骨架 / 提交口），别名只为调用面留个
// 族名（daq() 出借、RunAwaiter<PcapDevice>）。同日"删除 Task"+"参数拉模式"后每张卡一个
// final 设备子类直接继承，只添四私有虚：buildCommands / expectedDurationMs / makeCollector
// （从唯一事实源 PcapAcqMeta 现场衍生命令 / 看门狗 / 判齐容器）+ 数据链路钩子 consumeData
// （finishRun 摘出 meta 自动派发——官邸盖帧时刻直投自家处理管线，协程零投帧动作）。
// 两卡同连 = 两个子类实例并存（各会话独立 BPF 过滤；端口/设备 IP 配得不同即互不干涉）；
// 多卡的选卡发生在协程造 meta / 挑设备处。
// ============================================================
using PcapDevice = Device<PcapHandle, PcapCollector, PcapAcqMeta>;
