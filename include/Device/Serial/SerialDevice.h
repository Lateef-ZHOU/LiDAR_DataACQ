#pragma once
#include <atomic>
#include <memory>
#include <libserialport.h>
#include <QByteArray>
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
//     → SerialHandle（HandleBase<SerialSession> 薄句柄）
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
// SerialSession — 串口会话（Session<自身, SerialParams, SerialPortInfo>；RAII：create 即开，析构即关）
//
// 持 sp_port*；ParamType / create 工厂由 Session 模板层携带。通路重划（2026-07-12）后本会话
// 不再认识协议处理器——纯 I/O 机器，四原语：open（真连接）/ loop(sink)（阻塞收循环，收到
// 字节交给 sink）/ breakLoop / send（完整帧直发）。
// TODO(通路重划)：成帧（FF/校验和/半帧续帧）与信封（4B 词→7B 帧）待 SerialHandle 接管——
// 过渡态 RX 原样上抛未成帧字节块、TX 裸发 4B 词（无信封）。
// ============================================================
class SerialSession final : public Session<SerialSession, SerialParams, SerialPortInfo>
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

    // 设备枚举契约：转发 SerialInfo 的公开自由函数。（虚转发静态——唯一消不掉的转发）
    [[nodiscard]] QList<SerialPortInfo> available() const override { return SerialInfo::availablePorts(); }

    // [worker] 阻塞收循环（公开 override——去皮存肉后契约直接公开）：read_next 一有数据就经
    //   sink 递交（fromRawData 零拷贝视图，sink 消费端该深拷的都深拷——成帧政策待 SerialHandle
    //   接管，当前直通 Device）；返回 0=超时空转（轮询 break_）；<0=I/O 错 → 重连。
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

    // [任意线程] 原始发送原语（公开——"已封好帧"的合法来源上移 Handle 政策层：经 protected
    //   rawSend 抵达）：完整帧原样上线。与 loop 的 blocking_read 并发安全：串口全双工，读写
    //   各自独立（Windows 上各持一套 OVERLAPPED）。
    //   TODO(通路重划)：当前 SerialHandle::send 政策口裸发 4B 词（Pelco-D 信封待入驻）。
    bool send(const QByteArray &data) const override
    {
        return sp_blocking_write(port_, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

private:
    // 真连接：找端口 → 开 → 配参（参数读 params_，构造期已持有）。失败路径不就地清理——
    // 半成品统一由析构收口。
    [[nodiscard]] bool open() override
    {
        if (sp_get_port_by_name(params_.portInfo.portName.toLocal8Bit().constData(), &port_) != SP_OK)
            return false;
        if (sp_open(port_, SP_MODE_READ_WRITE) != SP_OK)
            return false;
        return sp_set_baudrate(port_, params_.baudRate) == SP_OK && sp_set_bits(port_, params_.dataBits) == SP_OK &&
               sp_set_parity(port_, params_.parity) == SP_OK && sp_set_stopbits(port_, params_.stopBits) == SP_OK &&
               sp_set_flowcontrol(port_, SP_FLOWCONTROL_NONE) == SP_OK;
    }

    static constexpr int kChunkBytes = 256;       // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100;      // read_next 超时 = break_ 轮询周期
    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    sp_port *port_ = nullptr;                // RAII：本会话独占，析构关闭
    mutable std::atomic<bool> break_{false}; // breakLoop(const) → loop 退出（atomic 内同步）
};

// ============================================================
// SerialHandle — 族协议政策宿主：HandleBase<SerialSession> + 虚信号 + 状态栏装饰 + Pelco-D 政策
//（通路重划骨架已接：sink 构造期生成 / send 政策口——成帧与信封本体待入驻）
// ============================================================
class SerialHandle : public HandleBase<SerialSession>
{
    Q_OBJECT

public:
    // 过渡态 sink = onData 拷贝（直通上抛未成帧字节块）。TODO(通路重划)：换成帧政策闭包
    //（捕 this）——FF 定界 / 校验和 / 半帧续帧，缓冲住闭包 = 会话级状态、重连自动清零；
    // 成帧毕经 onData_ 上抛整帧。
    explicit SerialHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, onData, onData)
    {
        // 自家信号连自家槽（PMF + receiver=自身；原 onSessionUp/Down 装饰钩子对删——worker
        // 直调换成 queued 落主线程）。
        connect(this, &SerialHandle::connectionChanged, this, &SerialHandle::onConnectionChanged);
    }

    ~SerialHandle() override { disconnectFromDevice(); }

    using HandleBase::send; // 收编 QList 逐帧皮（override 遮蔽的显式恢复）

    // [主] TX 政策口：过渡态裸发 4B 词。TODO(通路重划)：Pelco-D 信封入驻（4B 词 → 7B 帧：
    // FF + 地址 + 词 + 校验和——SerialProtocol 遗产迁此后协议家族处决）。
    bool send(const QByteArray &cmd) const override { return rawSend(cmd); }

signals:
    // 虚信号（携参）：override HandleBase::connectionChanged 纯虚。moc 生成的 signal body 即
    // 虚实现，HandleBase::run() 的虚调用直接 emit；既有 bool 槽照连不误（Qt 允许槽吃更少实参）。
    void connectionChanged(bool connected, const SerialParams &params) override;

private:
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
