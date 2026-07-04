#pragma once
#include <atomic>
#include <memory>
#include <libserialport.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Serial/SerialInfo.h" // SerialPortInfo + availablePorts（UI 层轻量入口，独立文件）
#include "Device/Serial/PelcoD.h" // Pelco-D 协议处理器（RX feed + TX build*，含中止命令 buildStop）；含 Verdict / Processed
#include "Task/GMBTask.h"    // GMBTask / GMBResult

// ============================================================
// SerialDevice.h — 串口 / 云台 的完整设备栈（Param + Session + Handle + Device，一文件）
//
//   GMBParams（参数） + SerialSession（libserialport 同步阻塞会话）
//     → SerialHandle（HandleBase<SerialSession> 薄句柄）
//       → SerialDevice（Device<SerialHandle, GMBTask> 锁骨架 + 状态机）
//
// Session/Handle/Device 三层的通用行为已分别收进 Session<>/HandleBase<>/Device<H,T> 模板层
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的三个具体类因此都很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h）。SerialPortInfo + 枚举独立在 SerialInfo.h
// （UI 组合框的轻量入口，不必为了一个数据结构拖进本文件后半段的 Task/Device 重依赖）。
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
// SerialSession — 串口会话（Session<自身, GMBParams, PelcoD, SerialPortInfo>；RAII：create 即开，析构即关）
//
// 持 sp_port*；处理器 / ParamType / create 工厂 / 裁决分派全由 Session 模板层携带。本类只供四原语：
// open（真连接）/ doLoop(sink)（阻塞收循环，收到字节交给 sink）/ doBreakLoop / doSend。
// Pelco-D 只产生 Accept / Drop（无回送）。
// ============================================================
class SerialSession final : public Session<SerialSession, GMBParams, PelcoD, SerialPortInfo>
{
public:
    // 轻构造（不碰硬件）：真连接在 open（create 工厂内虚分派）。公开 ctor——常规入口是 create，
    // 工厂纪律兜底；无需 friend 授权。
    SerialSession(const GMBParams &, DataCallback onData) : Session(std::move(onData)) {}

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
    // 真连接：找端口 → 开 → 配参。失败路径不就地清理——半成品统一由析构收口。
    [[nodiscard]] bool open(const GMBParams &p) override
    {
        if (sp_get_port_by_name(p.portInfo.portName.toLocal8Bit().constData(), &port_) != SP_OK)
            return false;
        if (sp_open(port_, SP_MODE_READ_WRITE) != SP_OK)
            return false;
        return sp_set_baudrate(port_, p.baudRate) == SP_OK && sp_set_bits(port_, p.dataBits) == SP_OK &&
               sp_set_parity(port_, p.parity) == SP_OK && sp_set_stopbits(port_, p.stopBits) == SP_OK &&
               sp_set_flowcontrol(port_, SP_FLOWCONTROL_NONE) == SP_OK;
    }

    // [worker] 阻塞收循环：read_next 一有数据就经 sink 递交（fromRawData 零拷贝视图，
    //   PelcoD::feed 内部 append 深拷贝续帧）；返回 0=超时空转（轮询 break_）；<0=I/O 错 → 重连。
    [[nodiscard]] bool doLoop(const DataCallback &sink) override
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

    // 设备枚举契约：转发 SerialInfo 的公开自由函数。
    [[nodiscard]] QList<SerialPortInfo> availableDevices() const override { return SerialInfo::availablePorts(); }

    // [任意线程] 置标志，loop 在 ≤kPollMs 内退出（clean）。
    void doBreakLoop() override { break_.store(true, std::memory_order_relaxed); }

    // [任意线程] 原始发送原语：已封好的完整帧原样上线（命令 payload 经 pacSend→PelcoD::wrap 封成
    //   7B 帧后落到这里；Pelco-D 无 Reject，不会有应答帧从分派回送进来）。
    //   与 loop 的 blocking_read 并发安全：串口全双工，读写各自独立（Windows 上各持一套 OVERLAPPED）。
    bool doSend(const QByteArray &data) override
    {
        return sp_blocking_write(port_, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

    static constexpr int kChunkBytes = 256;       // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100;      // read_next 超时 = break_ 轮询周期
    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    sp_port *port_ = nullptr;        // RAII：本会话独占，析构关闭
    std::atomic<bool> break_{false}; // doBreakLoop → doLoop 退出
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
    // 装饰钩子（覆写基类私有虚）：只做展示，数据由参数传入——不碰基类状态。
    void onSessionUp(const GMBParams &params) override { statusBar_.setGMBSerialStatus(params.portInfo.portName); }
    void onSessionDown() override { statusBar_.resetGMBSerialStatus(); }
};

// ============================================================
// SerialDevice — 串口 / 云台（锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,T>（状态机） ← SerialDevice
// 本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================
class SerialDevice : public Device<SerialHandle, GMBTask>
{
    Q_OBJECT

public:
    using Device::Device;

    // ── 云台装配模型（「用哪个约定」的唯一落点；换云台只改这里）──
    // 三个欧拉角不足以定朝向，还需「轴序/内外旋/符号」——本质是一个轴矩阵（GimbalModel）。这套知识属于
    // 物理云台，故由 GMB 设备持有。角↔朝向 / 世界↔云台变换 / 标定全经此 kModel；下发任务仍收欧拉角。
    static const PanTiltModel kModel;

private:
    // ── 设备级中止命令（任务取消时 Device::finishRun 发）：让云台真正停转。
    //   词（4B payload）取自 PelcoD 词典，信封由会话的 PelcoD::wrap 在 pacSend 时上；
    //   非 Plan 命令（预置位 / 查询）同理，UI 直接调 PelcoD::buildPresetting / buildQuery*。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override { return {PelcoD::buildStop()}; }

    // [worker] 实时状态栏更新——独立于 Plan 流程（有无 Task 在跑都刷），每包都跑。
    // AppStatusBar 的 setter 是 signal，自动 hop 到主线程，跨线程安全。
    // 本设备解析自己的数据流：回调缓冲布局 [cur_h, cur_v, prev_h, prev_v]（SerialSession 的 PelcoD 处理器
    // 填），实时显示只取 cur 两轴。谁用谁解析——放在消费方（本 Device），不外摊给会话 / 结果类。
    void onDataReceived(const QByteArray &raw) override
    {
        if (raw.size() < static_cast<qsizetype>(2 * sizeof(double)))
            return;
        const auto *p = reinterpret_cast<const double *>(raw.constData());
        statusBar_.setGMBReceiveStatus({p[0], p[1]}); // Actuation{[0]=水平角, [1]=俯仰角}
    }
};

// 我们这台云台的装配模型：PanTiltModel（轴向/符号由类型固定：pan 绕 -ẑ、tilt 绕 x̂，ENU，R=Rz(-az)·Rx(el)）；
// 此处只给作动范围 pan[0,360)/tilt[0,90]。换同构云台 = 改这一行的范围。
inline const PanTiltModel SerialDevice::kModel{0.0, 360.0, 0.0, 90.0};
