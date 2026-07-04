#pragma once
#include <atomic>
#include <memory>
#include <libserialport.h>
#include <QByteArray>
#include <QString>
#include "Handle/HandleBase.h" // SessionBase / HandleBase / DataCallback
#include "Params/ListForComboBox.h" // SerialPortInfo（对仗 PcapHandle 之于 NetworkInterfaceInfo）
#include "Protocol/PelcoD.h" // Pelco-D 协议处理器（RX feed + TX build*）；含 Verdict / Processed

// ============================================================
// SerialHandle 文件 — 串口 / 云台 的句柄栈（Param + Session + Handle）
//
//   GMBParams（参数） + SerialSession（libserialport 同步阻塞会话，RAII）
//     → SerialHandle（HandleBase<SerialSession>，薄：虚信号 + 状态栏装饰）
//
// 弃 QSerialPort（事件驱动，与 pcap 的阻塞模型不对版）改 libserialport（同步阻塞）：
// 三会话模型对称，worker 无事件循环，发送由调用方线程直打（全双工并发安全）。
// ============================================================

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
// SerialSession — 串口会话（RAII：create 即开串口，析构即关；同步阻塞）
//
// 持 sp_port* + PelcoD 处理器。loop 里 sp_blocking_read_next 有数据即回（无数据 ≤kPollMs 一轮，
// 顺带轮询 break_ 标志——串口没有 pcap_breakloop 同款的外部打断原语，轮询兜底）；收到的字节
// **原样**交基类 onFrame（喂 proto_ → 裁决分派）。Pelco-D 只产生 Accept / Drop（无回送）。
// ============================================================
class SerialSession final : public SessionBase
{
public:
    using ParamType = GMBParams;

    // 开串口 + 配参；任一步失败即回收返 nullptr（连接失败）。
    static std::unique_ptr<SerialSession> create(const GMBParams &p, DataCallback onData)
    {
        sp_port *port = nullptr;
        if (sp_get_port_by_name(p.portInfo.portName.toLocal8Bit().constData(), &port) != SP_OK)
            return nullptr;
        if (sp_open(port, SP_MODE_READ_WRITE) != SP_OK)
        {
            sp_free_port(port);
            return nullptr;
        }
        if (sp_set_baudrate(port, p.baudRate) != SP_OK || sp_set_bits(port, p.dataBits) != SP_OK ||
            sp_set_parity(port, p.parity) != SP_OK || sp_set_stopbits(port, p.stopBits) != SP_OK ||
            sp_set_flowcontrol(port, SP_FLOWCONTROL_NONE) != SP_OK)
        {
            sp_close(port);
            sp_free_port(port);
            return nullptr;
        }
        return std::unique_ptr<SerialSession>(new SerialSession(port, std::move(onData)));
    }

    ~SerialSession() override
    {
        sp_close(port_);
        sp_free_port(port_);
    }

    // [worker] 阻塞收循环：read_next 一有数据就返回（fromRawData 零拷贝视图交 onFrame，
    //   PelcoD::feed 内部 append 深拷贝续帧）；返回 0=超时空转（轮询 break_）；<0=I/O 错 → 重连。
    [[nodiscard]] bool loop() override
    {
        QByteArray buf(kChunkBytes, Qt::Uninitialized);
        while (!break_.load(std::memory_order_relaxed))
        {
            const int n = sp_blocking_read_next(port_, buf.data(), kChunkBytes, kPollMs);
            if (n < 0)
                return false;
            if (n > 0)
                onFrame(proto_, QByteArray::fromRawData(buf.constData(), n));
        }
        return true;
    }

    // [任意线程] 置标志，loop 在 ≤kPollMs 内退出（clean）。
    void breakLoop() override { break_.store(true, std::memory_order_relaxed); }

    // [任意线程] 一帧原样上线（命令下发出口；Pelco-D 无 Reject，不会从 onFrame 进来）。
    //   与 loop 的 blocking_read 并发安全：串口全双工，读写各自独立（Windows 上各持一套 OVERLAPPED）。
    bool send(const QByteArray &data) override
    {
        return sp_blocking_write(port_, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

private:
    SerialSession(sp_port *port, DataCallback onData) : SessionBase(std::move(onData)), port_(port) {}

    static constexpr int kChunkBytes = 256;       // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100;      // read_next 超时 = break_ 轮询周期
    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    sp_port *port_;                  // RAII：本会话独占，析构关闭
    PelcoD proto_;                   // Pelco-D 处理器（TX 静态 build* + RX feed）
    std::atomic<bool> break_{false}; // breakLoop → loop 退出
};

// ============================================================
// SerialHandle — 薄句柄：HandleBase<SerialSession> + 虚信号 + 状态栏装饰
// ============================================================
class SerialHandle : public HandleBase<SerialSession>
{
    Q_OBJECT

public:
    explicit SerialHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~SerialHandle() override { disconnectFromDevice(); }

signals:
    // 虚信号：override HandleBase::connectionChanged 纯虚。moc 生成的 signal body 即虚实现，
    // HandleBase::run() 的虚调用直接 emit。
    void connectionChanged(bool connected) override;

private:
    void onSessionUp() override { statusBar_.setGMBSerialStatus(params_.portInfo.portName); }
    void onSessionDown() override { statusBar_.resetGMBSerialStatus(); }
};
