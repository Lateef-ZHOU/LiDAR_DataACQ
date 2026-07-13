#pragma once
#include <memory>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapInfo.h" // 网络词汇底座（帧族 + 甄别口）+ NetworkInterfaceInfo + PcapParams（open 探测直用 ARPRequest）
#include "Device/Pcap/PcapCollector.h" // 族级交付词汇 PcapCollector + 采集出处元数据 PcapAcqMeta

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Param + Session + Handle + Device，一文件）
//
//   PcapParams（参数） + PcapSession（pcap_t* 同步阻塞会话）
//     → PcapHandle（HandleBase<PcapSession> 薄句柄）
//       → PcapDevice = Device<PcapHandle, PcapCollector>（别名族根：锁骨架 + 状态机，型号子类直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的三个具体类因此都很薄——遂
// 合并一文件，减少文件数量。NetworkInterfaceInfo + 枚举独立在 PcapInfo.h（UI 组合框的轻量入口，
// 不必为了一个数据结构拖进本文件后半段的 Task/Device 重依赖）。
// 本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================

// （PcapParams 住 PcapInfo.h——参数内嵌 Info、同属连接前知识。沿革注：当年为 Protocol<ParamT>
//   契约签名迁出；通路重划后处理器已从 Session 出列，位置不回迁。）

// ============================================================
// PcapSession — 数采会话（Session<自身, PcapParams, NetworkInterfaceInfo>；RAII：create 即开+编 BPF，析构即关）
//
// pcap_t 是 C 不透明结构体，无法继承，由析构做 pcap_close。ParamType / create 工厂由 Session
// 模板层携带。通路重划（2026-07-12）后本会话不再认识协议处理器——纯 I/O 机器，四原语：
// open / loop(sink)（pcap_loop 阻塞收，onPacket 回译 sink 递交）/ breakLoop / send（完整帧直发）。
// TODO(通路重划)：裁决（甄别/应答/记表）与信封（查表组包）待 PcapHandle 接管——过渡态
// RX 原样上抛完整以太帧（含 ARP！）、TX 裸发 payload；ARP 探测暂留 open 尾（时机归生命周期
// 所有者），身份映射三参就地写（原 PcapProtocol::buildARPRequest 的内联）。
// ============================================================
class PcapSession final : public Session<PcapSession, PcapParams, NetworkInterfaceInfo>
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
    // BPF 过滤串：IP 文本由值对象自述（IPv4::toString——字面量词汇的唯一实现点），端口纯数字。
    // ARP 分支只放"冲本机来的"（tpa=%1）——问本机的请求（应答器）与答本机的应答（记表），
    // 恰与 feed 的两条 ARP 业务同门（都以 target IP=本机为判），opcode 细分在 feed。
    const QString filterStr = QStringLiteral(
                                  "(arp dst host %1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
                                  .arg(params_.hostIPv4.toString(), QString::number(params_.hostPort),
                                       params_.deviceIPv4.toString(), QString::number(params_.devicePort));

    // （原"同网卡同过滤器禁双开"护栏已删——pcap 旁路抓包无独占语义，同 IP 同端口配两台设备
    //   属于局域网本身已废的配置错误，结局就是同一份包拷贝进两个会话，不设进程级注册表拦它。）
    char errbuf[PCAP_ERRBUF_SIZE];
    handle_ = pcap_open_live(params_.ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
    if (!handle_)
        return false;

    bpf_program fcode{};
    if (pcap_compile(handle_, &fcode, filterStr.toLocal8Bit().constData(), 1, PCAP_NETMASK_UNKNOWN) < 0)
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

    // 连接期 ARP 探测（无条件 fire-and-forget——帧形归词汇 ARPRequest、时机归生命周期所有者
    // open；身份映射三参就地写：本机 = 问方、设备 = 所问——原 PcapProtocol::buildARPRequest
    // 一行的内联，通路重划解除对处理器的最后依赖）。
    // TODO(通路重划)：应答的学习/记表待 PcapHandle sink 接管（过渡态原样上抛 Device）；探测的
    // 政策归宿随 ARP 政策上移一并再定。发送结果不碍连接成功（探测是预热不是握手）；内核自
    // pcap 激活起已按 BPF 缓存，loop 稍后起跑不丢应答。
    send(ARPRequest(params_.ifaceInfo.macAddress, params_.hostIPv4, params_.deviceIPv4));
    return true;
}

// ============================================================
// PcapHandle — 族协议政策宿主：HandleBase<PcapSession> + 虚信号 + 状态栏装饰 + IP/UDP/ARP 政策
//（通路重划骨架已接：sink 构造期生成 / send 政策口 / deviceMAC 静态表项落户——政策本体待入驻）
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT

public:
    // 过渡态 sink = onData 拷贝（直通上抛，含 ARP 帧！）。TODO(通路重划)：换政策闭包（捕 this）
    // ——switch (kindOf)：UDP → bodyView 零拷贝上抛 onData_ / ARPRequest 问本机 → rawSend 应答 /
    // ARPReply 答本机 → invokeMethod(this) 投学习项 [仅主] 落表（sink 只写不读表）/ 其余 drop。
    explicit PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, onData, onData)
    {
        // 自家信号连自家槽（PMF + receiver=自身；原 onSessionUp/Down 装饰钩子对删——worker
        // 直调换成 queued 落主线程）。TODO(通路重划)：ARP 学习表入驻后本槽兼作复位铃（connected
        // =true 清表——FIFO 保证清表居前后连接学习投递之间）。
        connect(this, &PcapHandle::connectionChanged, this, &PcapHandle::onConnectionChanged);
    }

    ~PcapHandle() override { disconnectFromDevice(); }

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口：过渡态裸发 payload。TODO(通路重划)：查 ARP 表组包（UDPDatagram 六元组
    // 就地构造，目的 MAC 生效序 = 学习项 > deviceMAC_ 静态项）；无表 → rawSend 探测 + 定时补射
    // （send-miss 挂账的宿主：本类是主线程 QObject，有钟）。
    bool send(const QByteArray &payload) const override { return rawSend(payload); }

    // [主] ARP 静态表项注入（连接前 UI 配置，与会话参数分账——PcapParams 已不含 MAC 政策）。
    // const 化对齐 connectToDevice：上层 handle() 出借 const ref 即全 API。
    void setDeviceMAC(const MAC &mac) const { deviceMAC_ = mac; }

signals:
    // 虚信号（携参——参数即装饰数据源；既有 bool 槽照连不误：Qt 允许槽吃更少实参）。
    void connectionChanged(bool connected, const PcapParams &params) override;

private:
    // [主] 状态栏装饰槽：连接展示网络六元组，断开复位。
    void onConnectionChanged(const bool connected, const PcapParams &params) const
    {
        if (connected)
            statusBar_.setDAQNetworkStatus(params.ifaceInfo.friendlyName, params.hostIPv4.toString(),
                                           QString::number(params.hostPort), params.deviceIPv4.toString(),
                                           QString::number(params.devicePort));
        else
            statusBar_.resetDAQNetworkStatus();
    }

    // [仅主] ARP 静态映射表项（isNull=未配置：答 ARP 的设备靠 open 探测 + RX 学习补全；不答
    // ARP 的采集卡必填真值）。UI 写（setDeviceMAC）、send 政策读（生效序回退）——调用面全在
    // 主线程，属地即并发自证。TODO(通路重划)：ARP 学习表（IP→MAC）随政策入驻同住本类 [仅主]。
    mutable MAC deviceMAC_;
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
