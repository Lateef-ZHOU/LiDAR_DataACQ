#pragma once
#include <atomic>
#include <memory>
#include <libserialport.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/SessionBase.h" // SessionBase / DataCallback
#include "Protocol/PelcoD.h" // Pelco-D 协议处理器（RX feed + TX build*）；含 Verdict / Processed

// ============================================================
// SerialSession 文件 — 串口 / 云台 的会话层（Info + Param + Session）
//
// 弃 QSerialPort（事件驱动，与 pcap 的阻塞模型不对版）改 libserialport（同步阻塞）：
// 三会话模型对称，worker 无事件循环，发送由调用方线程直打（全双工并发安全）。
// 设备枚举（availablePorts）是会话域知识，收在本层；UI 组合框从下往上取。
// ============================================================

// ------------------------------------------------------------
// SerialPortInfo —— 串口设备信息（对仗 Pcap 侧 NetworkInterfaceInfo：名字为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
struct SerialPortInfo
{
    QString portName;    // "COM3"——sp_get_port_by_name 的入参（身份键）
    QString description; // 设备描述（如 "USB-SERIAL CH340"）

    bool operator==(const SerialPortInfo &o) const { return portName == o.portName; }
    bool operator!=(const SerialPortInfo &o) const { return portName != o.portName; }
};

// ============================================================
// GMBParams — 云台串口参数（libserialport 词汇：裸 int + sp_parity）
//
// 持整个 SerialPortInfo（对仗 DAQParams 持 NetworkInterfaceInfo）：枚举给出的设备信息
// 原样入参，身份比较由 info 自己定义（按 portName）。
// ============================================================
struct GMBParams
{
    SerialPortInfo portInfo;
    int baudRate = 9600;
    int dataBits = 8;
    int stopBits = 1; // libserialport 只收 1/2（无 1.5）
    sp_parity parity = SP_PARITY_NONE;

    bool operator==(const GMBParams &o) const
    {
        return portInfo == o.portInfo && baudRate == o.baudRate && dataBits == o.dataBits && stopBits == o.stopBits &&
               parity == o.parity;
    }

    bool operator!=(const GMBParams &o) const { return !operator==(o); }
};

// ============================================================
// SerialSession — 串口会话（Session<自身, GMBParams, PelcoD>；RAII：create 即开串口，析构即关）
//
// 持 sp_port*；PelcoD 处理器 / ParamType / create 工厂 / onFrame 分派全由 Session 模板层携带。
// loop 里 sp_blocking_read_next 有数据即回（无数据 ≤kPollMs 一轮，顺带轮询 break_ 标志——串口
// 没有 pcap_breakloop 同款的外部打断原语，轮询兜底）；收到的字节**原样**交 onFrame。
// Pelco-D 只产生 Accept / Drop（无回送）。
// ============================================================
class SerialSession final : public Session<SerialSession, GMBParams, PelcoD>
{
public:
    // 设备枚举（会话域知识，对仗 PcapSession::availableInterfaces）：sp_list_ports 列全部串口，
    // 逐个取 name + description 折进 info；列表用完即还（sp_free_port_list）。
    [[nodiscard]] static QList<SerialPortInfo> availablePorts()
    {
        QList<SerialPortInfo> infos;
        sp_port **ports = nullptr;
        if (sp_list_ports(&ports) != SP_OK)
            return infos;
        for (int i = 0; ports[i] != nullptr; ++i)
        {
            infos.append({QString::fromLocal8Bit(sp_get_port_name(ports[i])),
                          QString::fromLocal8Bit(sp_get_port_description(ports[i]))});
        }
        sp_free_port_list(ports);
        return infos;
    }

    // 析构 = 唯一清理点（open 半途失败也归这里：close 对未 open 的端口是无害 no-op → free）。
    ~SerialSession() override
    {
        if (port_)
        {
            sp_close(port_);
            sp_free_port(port_);
        }
    }

private:
    friend Session; // 授权模板层工厂（create）触达私有 ctor / open

    // [worker] 阻塞收循环：read_next 一有数据就返回（fromRawData 零拷贝视图交 onFrame，
    //   PelcoD::feed 内部 append 深拷贝续帧）；返回 0=超时空转（轮询 break_）；<0=I/O 错 → 重连。
    [[nodiscard]] bool doLoop() override
    {
        QByteArray buf(kChunkBytes, Qt::Uninitialized);
        while (!break_.load(std::memory_order_relaxed))
        {
            const int n = sp_blocking_read_next(port_, buf.data(), kChunkBytes, kPollMs);
            if (n < 0)
                return false;
            if (n > 0)
                onFrame(QByteArray::fromRawData(buf.constData(), n));
        }
        return true;
    }

    // [任意线程] 置标志，loop 在 ≤kPollMs 内退出（clean）。
    void doBreakLoop() override { break_.store(true, std::memory_order_relaxed); }

    // [任意线程] 一帧原样上线（命令下发原语；Pelco-D 无 Reject，不会从 onFrame 进来）。
    //   与 loop 的 blocking_read 并发安全：串口全双工，读写各自独立（Windows 上各持一套 OVERLAPPED）。
    bool doSend(const QByteArray &data) override
    {
        return sp_blocking_write(port_, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

    // 轻构造（不碰硬件）：真连接在 open。
    SerialSession(const GMBParams &, DataCallback onData) : Session(std::move(onData)) {}

    // 真连接：找端口 → 开 → 配参。失败路径不就地清理——半成品统一由析构收口。
    [[nodiscard]] bool open(const GMBParams &p)
    {
        if (sp_get_port_by_name(p.portInfo.portName.toLocal8Bit().constData(), &port_) != SP_OK)
            return false;
        if (sp_open(port_, SP_MODE_READ_WRITE) != SP_OK)
            return false;
        return sp_set_baudrate(port_, p.baudRate) == SP_OK && sp_set_bits(port_, p.dataBits) == SP_OK &&
               sp_set_parity(port_, p.parity) == SP_OK && sp_set_stopbits(port_, p.stopBits) == SP_OK &&
               sp_set_flowcontrol(port_, SP_FLOWCONTROL_NONE) == SP_OK;
    }

    static constexpr int kChunkBytes = 256;       // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100;      // read_next 超时 = break_ 轮询周期
    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    sp_port *port_ = nullptr;        // RAII：本会话独占，析构关闭
    std::atomic<bool> break_{false}; // breakLoop → loop 退出
};
