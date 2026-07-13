#pragma once
#include <atomic>
#include <memory>
#include <numeric>
#include <optional>
#include <libserialport.h>
#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Serial/SerialInfo.h" // SerialPortInfo + SerialParams + availablePorts（UI 层轻量入口，独立文件）
#include "Device/Serial/SerialCollector.h" // SerialCollector 家族（族级收集器——Angle/Direc 判据逻辑）

// ============================================================
// SerialDevice.h — 串口 / 云台 的完整设备栈（Param + Session + Handle + Device，一文件）
//
//   SerialParams（参数） + SerialSession（libserialport 同步阻塞会话）
//     → SerialProcesser（成帧/信封知识载体） + SerialHandle（HandleBase<SerialSession> 政策宿主）
//       → SerialDevice = Device<SerialHandle, SerialCollector>（别名族根：锁骨架 + 状态机，官邸直接继承）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的三个具体类因此都很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h）。SerialPortInfo + 枚举独立在 SerialInfo.h
// （UI 组合框的轻量入口，不必为了一个数据结构拖进本文件后半段的 Task/Device 重依赖）。
// ============================================================

// （SerialParams 已随"处理器无状态化"迁 SerialInfo.h——参数内嵌 Info、同属连接前知识，
//   且 SerialProtocol 的 Protocol<ParamT> 契约签名要认识它，住本文件会环。）

// ============================================================
// SerialSession — 串口会话（Session<自身, SerialParams>；RAII：create 即开，析构即关）
//
// 持 sp_port*；ParamType / create 工厂由 Session 模板层携带。通路重划后本会话是纯 I/O 机器，
// 四原语：open（真连接）/ loop(sink)（阻塞收循环，收到字节交给 sink）/ breakLoop / send
// （完整帧直发）。RX 未成帧字节块经 sink 抵达会话处理器 SerialProcesser 成帧（2026-07-14
// 器化）；TX 完整帧由 SerialHandle::send 上信封后经 rawSend 抵达本层 send 原语。
// ============================================================
class SerialSession final : public Session<SerialSession, SerialParams>
{
public:
    // 轻构造直接继承（收参持参在模板层）；真连接在 open（create 工厂内虚分派）。
    // 公开 ctor——常规入口是 create，工厂纪律兜底；无需 friend 授权。
    using Session::Session;

    // 析构 = 唯一清理点（open 半途失败也归这里：close 对未 open 的端口是无害 no-op → free）。
    ~SerialSession() override
    {
        if (port_)
        {
            sp_close(port_);
            sp_free_port(port_);
        }
    }

    // [任意线程] 置标志，loop 在 ≤kPollMs 内退出（clean）。（公开虚，无皮；const=可并发调用，
    // break_ 是 mutable atomic——内同步故诚实）
    void breakLoop() const override { break_.store(true, std::memory_order_relaxed); }

    // [worker] 阻塞收循环（公开 override——去皮存肉后契约直接公开）：read_next 一有数据就经
    //   sink 递交（fromRawData 零拷贝视图——sink 接线到 SerialProcesser::feed，append 进
    //   缓冲即深拷，视图寿命恰好覆盖）；返回 0=超时空转（轮询 break_）；<0=I/O 错 → 重连。
    [[nodiscard]] bool loop(const DataCallback &sink) override
    {
        QByteArray buf(kChunkBytes, Qt::Uninitialized);
        while (!break_.load(std::memory_order_relaxed))
        {
            const int n = sp_blocking_read_next(port_, buf.data(), kChunkBytes, kPollMs);
            if (n < 0)
                return false;
            if (n > 0)
                sink(QByteArray::fromRawData(buf.constData(), n));
        }
        return true;
    }

    // [任意线程] 原始发送原语（公开——"已封好帧"的合法来源 = SerialHandle::send 信封政策，
    //   经 protected rawSend 抵达）：完整帧原样上线。与 loop 的 blocking_read 并发安全：
    //   串口全双工，读写各自独立（Windows 上各持一套 OVERLAPPED）。
    bool send(const QByteArray &data) const override
    {
        return sp_blocking_write(port_, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

private:
    // 真连接：找端口 → 开 → 配参（参数经 create 实参直达）。失败路径不就地清理——
    // 半成品统一由析构收口。
    [[nodiscard]] bool open(const SerialParams &params) override
    {
        if (sp_get_port_by_name(params.portInfo.portName.toLocal8Bit().constData(), &port_) != SP_OK)
            return false;
        if (sp_open(port_, SP_MODE_READ_WRITE) != SP_OK)
            return false;
        return sp_set_baudrate(port_, params.baudRate) == SP_OK && sp_set_bits(port_, params.dataBits) == SP_OK &&
               sp_set_parity(port_, params.parity) == SP_OK && sp_set_stopbits(port_, params.stopBits) == SP_OK &&
               sp_set_flowcontrol(port_, SP_FLOWCONTROL_NONE) == SP_OK;
    }

    static constexpr int kChunkBytes = 256;       // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100;      // read_next 超时 = break_ 轮询周期
    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    sp_port *port_ = nullptr;                // RAII：本会话独占，析构关闭
    mutable std::atomic<bool> break_{false}; // breakLoop(const) → loop 退出（atomic 内同步）
};

// ============================================================
// SerialProcesser — Serial 族会话处理器 = **Pelco-D 信封知识的完整载体**（ProcesserBase 派生；
// 与会话同生，重连即新造。器与参数同判"各归宿主类之前"）
//
// 原 SerialProtocol 知识整本归此（2026-07-14 器化收编）：RX 成帧（feed + buffer_ +
// tryExtractFrame——**缓冲住器成员 = 会话级状态，重连自动清零**，前案"跨会话残留靠自愈"
// 的妥协随之退役，回归"随会话生灭"原语义）+ TX 信封（makeFrame——消费者 SerialHandle::send）
// + 两条长度契约（FrameSize / CommandSize——SqafDevice 切帧 / 出词取用）。SyncByte 双栖
// （TX 写头 / RX 扫头）随信封知识同住，归属难题消解。
// ============================================================
class SerialProcesser final : public ProcesserBase
{
public:
    explicit SerialProcesser(DataCallback onData) : onData_(std::move(onData)) {}

    // ── 两条公开长度契约（信封的对外全部知识——字节的**含义**不在此列）──
    static constexpr int FrameSize = 7;   // RX 上抛步长（帧定长）：语义消费者按此切帧
    static constexpr int CommandSize = 4; // TX 词汇 payload 定长 {cmd1, cmd2, d1, d2}

    // [worker] RX 成帧：QBuffer 把缓冲伪装成 QIODevice 复用 tryExtractFrame 的 cursor 逻辑
    // 攒帧，成一帧经 onData_ 上抛一帧（下游 parseData 的 FrameSize 步长切帧循环对单帧退化
    // 兼容）；半帧尾巴留缓冲续下次。
    void feed(const QByteArray &chunk) override
    {
        buffer_.append(chunk);
        QBuffer cur(&buffer_);
        cur.open(QIODevice::ReadOnly);
        while (auto frame = tryExtractFrame(&cur))
            onData_(*frame);
        buffer_.remove(0, cur.pos()); // 丢弃已消费前缀，半帧留到下次
    }

    // 7 字节帧 + 校验（TX 信封，消费者 SerialHandle::send）：FF 01 cmd1 cmd2 d1 d2 sum
    // （地址固定 0x01；sum = (0x01+cmd1+cmd2+d1+d2) & 0xff，写 byte6）。
    [[nodiscard]] static QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

private:
    // 成帧 + 完整性校验（消耗字节流）：从 QIODevice 找 sync → peek 余下 6B → 校验和。
    // 成功：消费 7B 返回合法原始帧；坏 sync：消费跳过续扫（垃圾容错——串口噪声本职）；
    // 数据不足：留字节返 nullopt 等下次。
    // read(1) 扫 sync 比 peek(7)+skip 省 6 倍拷贝；成帧后 peek(6)+skip(6) 避免吃了又退。
    [[nodiscard]] static std::optional<QByteArray> tryExtractFrame(QIODevice *dev)
    {
        if (dev->bytesAvailable() < FrameSize)
            return std::nullopt; // 数据不够，连 buffer 都不必构造
        QByteArray buffer(FrameSize, Qt::Uninitialized);
        while (dev->bytesAvailable() >= FrameSize)
        {
            if (dev->read(buffer.data(), 1) != 1)
                return std::nullopt;
            if (static_cast<quint8>(buffer[0]) != SyncByte)
                continue;
            if (dev->peek(buffer.data() + 1, FrameSize - 1) != FrameSize - 1)
                return std::nullopt;
            const auto *p = reinterpret_cast<const unsigned char *>(buffer.constData());
            const auto sum = std::accumulate(p + 1, p + 6, 0u) & 0xff;
            if (p[6] != sum)
                continue;
            dev->skip(FrameSize - 1);
            return buffer;
        }
        return std::nullopt;
    }

    static constexpr quint8 SyncByte = 0xff; // 帧头（TX makeFrame 写 / RX tryExtractFrame 扫——双栖同住）

    const DataCallback onData_; // 上抛出口（Handle 的 onData_ 拷贝注入）
    QByteArray buffer_;         // 跨 read 的帧重组缓冲（会话级状态：随器生灭——重连即清零）
};

// ============================================================
// SerialHandle — 族协议政策宿主：HandleBase<SerialSession> + 虚信号 + 状态栏装饰 + Pelco-D 政策
//（2026-07-14 器化收编：RX 成帧归 SerialProcesser[makeProcesser 每连现造]，TX 信封 send 借
// 器的 makeFrame/CommandSize——信封知识的家在器，Handle 是政策调用面）
// ============================================================
class SerialHandle : public HandleBase<SerialSession>
{
    Q_OBJECT

public:
    explicit SerialHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
        // 自家信号连自家槽（PMF + receiver=自身；原 onSessionUp/Down 装饰钩子对删——worker
        // 直调换成 queued 落主线程）。
        connect(this, &SerialHandle::connectionChanged, this, &SerialHandle::onConnectionChanged);
    }

    ~SerialHandle() override { disconnectFromDevice(); }

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口：4B 词上 Pelco-D 信封成 7B 帧（FF + 地址 + 校验和——信封知识借器）→
    // rawSend 上线。长度不对即 payload 非法——拒发，不猜不补。
    bool send(const QByteArray &cmd) const override
    {
        if (cmd.size() != SerialProcesser::CommandSize)
            return false;
        const auto *p = reinterpret_cast<const quint8 *>(cmd.constData());
        return rawSend(SerialProcesser::makeFrame(p[0], p[1], p[2], p[3]));
    }

signals:
    // 虚信号（携参）：override HandleBase::connectionChanged 纯虚。moc 生成的 signal body 即
    // 虚实现，HandleBase::run() 的虚调用直接 emit；既有 bool 槽照连不误（Qt 允许槽吃更少实参）。
    void connectionChanged(bool connected, const SerialParams &params) override;

private:
    // [worker] RX 政策器工厂（对位 makeCollector）：出口 = onData_ 拷贝注入；成帧缓冲住器
    // 成员，重连即新造清零。
    [[nodiscard]] std::unique_ptr<ProcesserBase> makeProcesser(const SerialParams &) const override
    {
        return std::make_unique<SerialProcesser>(onData_);
    }

    // [worker] 参数虚派发：串口族原始参数即机器参数（端口名 / 波特率本就是 sp_ 词汇）——identity。
    [[nodiscard]] SerialParams buildSessionParams(const SerialParams &params) const override { return params; }

    // [主] 状态栏装饰槽：连接展示串口名，断开复位。
    void onConnectionChanged(const bool connected, const SerialParams &params) const
    {
        if (connected)
            statusBar_.setGMBSerialStatus(params.portInfo.portName);
        else
            statusBar_.resetGMBSerialStatus();
    }
};

// ============================================================
// SerialDevice — 串口 / 云台 族根 = 模板实例本身（**别名声明，不设类**；对齐 Pcap）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,C>（状态机） ← SerialDevice(=别名) ← SqafDevice（型号官邸）
//
// 2026-07-07 用户裁"对齐 hfnl/pcap"+"删除 Task"+"参数拉模式"：族根即
// `Device<SerialHandle, SerialCollector, SerialMoveMeta>`。命令 / 看门狗 / 收集器由官邸
// SqafDevice 三私有虚从唯一事实源 SerialMoveMeta 现场衍生（种类分派 Angle/Direc 收在
// 三虚实现里，判到位逻辑仍在收集器子类）。
// 族名只为调用面留（ptz() 出借、RunAwaiter<SerialDevice>、Locker）。
// 本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================
using SerialDevice = Device<SerialHandle, SerialCollector, SerialMoveMeta>;
