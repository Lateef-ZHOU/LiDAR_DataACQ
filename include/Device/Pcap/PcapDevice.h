#pragma once
#include <memory>
#include <mutex>
#include <pcap.h>
#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapInfo.h" // NetworkInterfaceInfo + availableInterfaces（UI 层轻量入口，独立文件）
#include "Device/Pcap/PcapProtocol.h" // PcapProtocol 协议处理器（RX feed + 出向 buildUDPPacket + formatIPv4）；含 Verdict / Processed
#include "Device/Pcap/PcapTask.h" // 族级具体任务 PcapTask + 出处词汇（ProfilePhase/PcapAcqMeta）

// ============================================================
// PcapDevice.h — 数采 的完整设备栈（Param + Session + Handle + Device，一文件）
//
//   PcapParams（参数） + PcapSession（pcap_t* 同步阻塞会话）
//     → PcapHandle（HandleBase<PcapSession> 薄句柄）
//       → PcapDevice（Device<PcapHandle, PcapTask 族基> 锁骨架 + 状态机 + 型号虚工厂）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的三个具体类因此都很薄——遂
// 合并一文件，减少文件数量。NetworkInterfaceInfo + 枚举独立在 PcapInfo.h（UI 组合框的轻量入口，
// 不必为了一个数据结构拖进本文件后半段的 Task/Device 重依赖）。
// 本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================

// ============================================================
// PcapParams — 数采参数
// ============================================================
struct PcapParams
{
    NetworkInterfaceInfo ifaceInfo;
    quint32 hostIPv4 = 0;
    quint16 hostPort = 0;
    quint32 deviceIPv4 = 0;
    quint16 devicePort = 0;

    bool operator==(const PcapParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && hostIPv4 == o.hostIPv4 && hostPort == o.hostPort && deviceIPv4 == o.deviceIPv4 && devicePort == o.devicePort;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

// ============================================================
// PcapSession — 数采会话（Session<自身, PcapParams, PcapProtocol, NetworkInterfaceInfo>；RAII：create 即开+编 BPF，析构即关）
//
// pcap_t 是 C 不透明结构体，无法继承，由析构做 pcap_close。处理器 / ParamType / create 工厂 /
// 裁决分派全由 Session 模板层携带（PcapProtocol 造 ARP 应答需本机 MAC/IP——ctor 变参转发注入）。
// 本类只供四原语：open / doLoop(sink)（pcap_loop 阻塞收，onPacket 回译 sink 递交）/ doBreakLoop /
// doSend。帧的裁决（IPv4→Accept、ARP→Reject 回送、其余→Drop）全在基类分派。
// ============================================================
class PcapSession final : public Session<PcapSession, PcapParams, PcapProtocol, NetworkInterfaceInfo>
{
public:
    // 轻构造（不碰硬件）：变参尾巴把本机 MAC/IP/端口 + 设备 IP/端口转发给 PcapProtocol 处理器
    // （ARP 应答 + wrap 封 UDP 信封用；对端 MAC 处理器自己从 RX 学）；真连接在
    // open（create 工厂内虚分派）。公开 ctor——常规入口是 create，工厂纪律兜底；无需 friend 授权。
    PcapSession(const PcapParams &params, DataCallback onData)
        : Session(std::move(onData), params.ifaceInfo.macAddress, params.hostIPv4, params.hostPort,
                  params.deviceIPv4, params.devicePort) {}

    // 析构 = 唯一清理点（create 工厂骨架在 Session 模板层）。占用的过滤器一并归还——
    // open 的所有失败路径也走这里（create 工厂 open 失败即销毁半成品会话）。
    ~PcapSession() override
    {
        if (handle_)
            pcap_close(handle_);
        if (!filterKey_.isEmpty())
        {
            std::lock_guard lk(filtersMutex());
            activeFilters().remove(filterKey_);
        }
    }

    // [任意线程] pcap 自带的外部打断原语。（公开虚，无皮；const=可并发调用——pcap_breakloop 自证）
    void breakLoop() const override { pcap_breakloop(handle_); }

    // 设备枚举契约：转发 PcapInfo 的公开自由函数。（虚转发静态——唯一消不掉的转发）
    [[nodiscard]] QList<NetworkInterfaceInfo> available() const override { return PcapInfo::availableInterfaces(); }

private:
    // 真连接：开 pcap 句柄 + 编译 BPF 过滤器。实现见类外。
    [[nodiscard]] bool open(const PcapParams &params) override;

    // [worker] 阻塞收循环。pcap_breakloop 打断 → 返 -2（PCAP_ERROR_BREAK）= clean；其余负值 = I/O 错 → 重连。
    //   pcap 的 user 指针直接装 sink 地址（sink 是本函数栈上实参，pcap_loop 全程同步阻塞在本函数
    //   调用期内，生命周期天然覆盖）；onPacket 回译后直接调用，无需会话本体。
    [[nodiscard]] bool doLoop(const DataCallback &sink) override
    {
        return pcap_loop(handle_, -1, onPacket,
                         reinterpret_cast<u_char *>(const_cast<DataCallback *>(&sink))) == -2;
    }

    // [任意线程] 原始发送原语：一帧**已封好的完整以太帧**原样上线。ARP 应答（Reject 分派直发）
    //   天生完整帧直达这里；命令 payload 走 pacSend→PcapProtocol::wrap 封成 UDP 帧后也落到这里。
    //   pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal。
    bool doSend(const QByteArray &data) const override
    {
        return pcap_sendpacket(handle_, reinterpret_cast<const u_char *>(data.constData()),
                               static_cast<int>(data.size())) == 0;
    }

    // [worker] pcap_loop 回调签名适配：回译 user 为 sink，完整以太帧零拷贝包成 QByteArray 递交。
    //   fromRawData 视图指向 pcap 缓冲；同步处理期间有效（PcapProtocol 上抛前该深拷的都深拷）。
    static void onPacket(u_char *user, const pcap_pkthdr *pkthdr, const u_char *packet)
    {
        const auto &sink = *reinterpret_cast<const DataCallback *>(user);
        if (pkthdr->caplen != pkthdr->len)
            return;
        sink(QByteArray::fromRawData(reinterpret_cast<const char *>(packet),
                                     static_cast<int>(pkthdr->caplen)));
    }

    // ── 并存护栏：同一网卡上完全相同的 BPF 过滤器禁止挂两次 ──
    // pcap 是旁路抓包（不像 socket 绑端口独占）：重复过滤器 = 两个会话各收到同一份包，数据双份
    // 且互相说不清。多卡并存的正确姿势是端口 / 设备 IP 至少一处不同（过滤器随之不同，放行）；
    // 不同网卡互不干涉（键含网卡名）。进程级注册表 + 互斥：open 在各 Handle 的 worker 线程跑，
    // 析构可能落主线程（promote 续命），必须锁。
    [[nodiscard]] static QSet<QString> &activeFilters()
    {
        static QSet<QString> s;
        return s;
    }
    [[nodiscard]] static std::mutex &filtersMutex()
    {
        static std::mutex m;
        return m;
    }
    QString filterKey_;        // 已占用的（网卡|过滤器）键；空 = 未占用（析构据此归还）
    pcap_t *handle_ = nullptr; // RAII：本会话独占，析构关闭
};

// ============================================================
// PcapSession — inline 实现
// ============================================================

inline bool PcapSession::open(const PcapParams &params)
{
    // BPF 过滤串：IP 文本由 PcapProtocol::formatIPv4 给（协议文本知识归协议层），端口纯数字。
    const QString filterStr = QStringLiteral(
                                  "(arp dst host %1 and arp[6:2] = 1) or (dst host %1 and udp dst port %2 and src host %3 and udp src port %4)")
                                  .arg(PcapProtocol::formatIPv4(params.hostIPv4), QString::number(params.hostPort),
                                       PcapProtocol::formatIPv4(params.deviceIPv4), QString::number(params.devicePort));

    // 先占坑再开卡（检查+登记在一把锁内原子完成，两路并发 connect 不会双双通过）；
    // 占坑后任何失败路径由析构归还（filterKey_ 非空即负责）。
    const QString key = params.ifaceInfo.pcapDeviceName + QLatin1Char('|') + filterStr;
    {
        std::lock_guard lk(filtersMutex());
        if (activeFilters().contains(key))
            return false; // 同网卡同过滤器已被占用：拒绝（多卡并存须端口/设备 IP 至少一处不同）
        activeFilters().insert(key);
    }
    filterKey_ = key;

    char errbuf[PCAP_ERRBUF_SIZE];
    handle_ = pcap_open_live(params.ifaceInfo.pcapDeviceName.toLocal8Bit().constData(), 65536, 1, 100, errbuf);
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
    return true;
}

// ============================================================
// PcapHandle — 薄句柄：HandleBase<PcapSession> + 虚信号 + 状态栏装饰
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT

public:
    explicit PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~PcapHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;

private:
    // 装饰钩子（覆写基类私有虚）：只做展示，数据由参数传入——不碰基类状态。
    void onSessionUp(const PcapParams &params) override
    {
        statusBar_.setDAQNetworkStatus(params.ifaceInfo.friendlyName, PcapProtocol::formatIPv4(params.hostIPv4),
                                       QString::number(params.hostPort), PcapProtocol::formatIPv4(params.deviceIPv4),
                                       QString::number(params.devicePort));
    }
    void onSessionDown() override { statusBar_.resetDAQNetworkStatus(); }
};

// ============================================================
// PcapDevice — 数采族根（锁骨架 + 状态机 + 型号虚工厂；抽象）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,T>（状态机） ← PcapDevice ← HfnlDevice / LidarQDevice…
//
// B 方案（继承延伸）的设备侧：`Device<PcapHandle, PcapTask>` 只实例化一次，全部卡共用
// 状态机与提交口；任务已收敛为族级具体类——每张卡一个 final 设备子类，只添四样：虚工厂
// makeAcqTask（命令随卡造好 → 族级任务）+ 收集器工厂 makeResult（Device<H,T> 私有虚的
// 本卡实现，数据怎么收集是各卡自己的事，基类直上 ResultBase——族级 Result 不设）+ 管线
// 入口 consumeFrame（帧汇点 submitFrame 皮下的私有虚——皮交食材，官邸拼自家载体接管线）
// +（将来）停机命令。上层持族基引用驱动，型号耦合止于工厂与管线入口内部。
// 分层章程（2026-07-07）：本夹只出现 Task（全部卡共有的运行参数）与 meta 词汇——不出现
// Result（收集器随卡走，住各型号夹），也不出现处理载体（官邸↔自家管线的词汇）。
// 两卡同连 = 两个子类实例并存（过滤器护栏在 PcapSession::open 把关）。
// 停机命令待硬件支持后在具体子类 override buildStopCommand（见 HfnlDevice 内 TODO）。
// ============================================================
class PcapDevice : public Device<PcapHandle, PcapTask>
{
    Q_OBJECT
    // 注：Q_OBJECT 保留是为 QObject 元对象机制（parent-child / 跨线程 invokeMethod）。
    // 当前没有自定义 signals/slots——result 走 Task 数据通道，断联走 Handle 的 Qt signal。
public:
    using Device::Device;

    // 型号虚工厂：采集任务由具体卡的子类制造——调用方（RUNManager 采集协程 / 模块测试协程）
    // 只说"采多久"，不知道也不需要知道对面是哪张卡。
    [[nodiscard]] virtual std::shared_ptr<PcapTask> makeAcqTask(int durationSec) const = 0;

    // 帧汇点（与虚工厂对偶：工厂"造任务"、汇点"收成果"；**公开非虚，皮下有肉——NVI**）：
    // 完成的采集结果连同出处元数据交回设备。皮只做真正族不变的一步——杀鸡取卵
    //（takeFrame，result 按值交回、调用方手里无残留，受控出口只有 ResultBase 自己开得了），
    // 然后把食材（帧 + meta）原样交私有虚 consumeFrame：拼什么载体、交哪条管线是各卡
    // 自己的事（HfnlDevice → HfnlProcessTask → processor_；别的卡的管线要什么形状随它）。
    // 调用方（采集/测试协程）持族基引用，驱动哪台就投哪台（多卡天然成立，
    // "一份上交（deliver 给协程）、一份虚派发（本口）"）。[主] 协程恢复处调用。
    void submitFrame(std::unique_ptr<const ResultBase> result, PcapAcqMeta meta)
    {
        consumeFrame(ResultBase::takeFrame(std::move(result)), std::move(meta));
    }

private:
    // 私有虚可变点：本卡的处理管线入口——收食材、拼自家载体、交自家管线（子类不参与
    // 皮里的所有权收口，但载体是它与自家管线的词汇，拼装归它）。
    virtual void consumeFrame(std::shared_ptr<const QByteArray> frame, PcapAcqMeta meta) = 0;
};
