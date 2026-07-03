#pragma once
#include <atomic>
#include <functional>
#include <QByteArray>
#include <QList>
#include <QThread>
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// Device 把 [this]{onDataStatic(data)} 交给 Handle 构造，Handle 收到线上数据（协议处理器裁决为
// Accept 后）即调它上抛给 Device 状态机。std::function 捕获 this 直接调成员，消除 static 适配 + void* 装箱。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// ============================================================
// HandleBase.h — 设备句柄的通用模板（多线程异步 I/O 封装）
//
// 层级（Session 已并入 Handle）：
//   HandleBase<ParamT>                         — QThread 异步骨架 + 重连循环（本文件）
//     → SerialHandle / PcapHandle / SleepHandle — 各自直接持 I/O 原语（QSerialPort / pcap_t* / QTimer）
//                                                 + 协议处理器（PelcoD / DAQNet），实现 6 个钩子
//
// 从前有一层独立的 Session（QSerialPort / pcap / QTimer 的具体会话），经 HandleBase 的
// doConnect/doLoop/doSend 抹平差异后才对齐。协议处理器把 Session 的 RX 逻辑（成帧 / 状态 / 应答）抽走后，
// Session 只剩「持 I/O 原语 + 薄薄的收发」，已无独立存在价值——遂并入 Handle：Handle 直接持有那个 I/O 原语。
//
// ── 线程模型（关键）─────────────────────────────────────
//   · HandleBase 是 QThread：在主线程创建（主亲和），run() 体在 worker 线程执行。
//   · I/O 原语（QSerialPort / QTimer）在 run()→doConnect 里创建 → 天然 worker 亲和，其事件驱动槽
//     （readyRead / timeout）经 worker 的 exec() 事件循环触发；pcap_t* 非 QObject，pcap_loop 直接阻塞 worker。
//   · 跨线程下发命令（doSend 从主线程调）：以 I/O 原语（worker 亲和）为锚 invokeMethod BlockingQueued
//     marshal 到 worker（pcap 例外——pcap_sendpacket 与 pcap_loop 并发安全，直发不 marshal）。
//   · 连接状态变更走「虚信号」connectionChanged：HandleBase 纯虚 → 派生 Q_OBJECT `signals: ... override`
//     接，moc 生成的 signal body 即虚实现，run() 的虚调用直接 emit（AutoConnection 跨线程自动 queued）。
//
// run() 为 final：doConnect 建 I/O → doLoop 阻塞跑 → 异常断开则 doDisconnect 后重连 → 收尾 doDisconnect。
// I/O 原语的生命周期归各派生 Handle（doConnect 建、doDisconnect 析构）；HandleBase 只调钩子、不持有它。
// ============================================================
template <typename ParamT>
class HandleBase : public QThread
{
public:
    using ParamType = ParamT;
    Q_DISABLE_COPY(HandleBase)

    explicit HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onDataCallback_(std::move(onData))
    {
    }

    ~HandleBase() override { wait(); }

    // const 化是为了让上层 (Device<H,T>) 暴露 const ref 即可提供完整 API，外部无需再写一层 pass-through。
    // 撒谎的局部：QThread::start()/wait() 与 doBreakLoop 都是非 const，在入口处一次性 const_cast 自己；
    // mutable 仅落在确实需要写的两个成员（params_ / stopRequested_）上。
    void connectToDevice(const ParamT &params) const
    {
        auto *self = const_cast<HandleBase *>(this);
        if (isConnected() && params_ != params) // 参数变了 → 拆掉旧连接
        {
            self->doBreakLoop();
            self->wait();
        }
        if (!isConnected())
        {
            params_ = params;
            self->start();
        }
    }

    void disconnectFromDevice() const
    {
        auto *self = const_cast<HandleBase *>(this);
        stopRequested_ = true;
        if (isConnected())
            self->doBreakLoop();
        self->wait();
    }

    [[nodiscard]] bool isOpen() const { return isConnected(); }

    bool send(const QByteArray &data) const
    {
        if (!isConnected())
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return doSend(data);
    }

    bool send(const QList<QByteArray> &commands) const
    {
        if (!isConnected())
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        for (const auto &cmd : commands)
            if (!doSend(cmd))
                return false;
        return true;
    }

    // ── 连接状态变更（"虚信号"风格）── 派生类用 `signals: ... override` 把此纯虚改成 Qt 信号。
    //   触发点：run() —— 连接成功前发 true，断开后发 false；透明的内部重连周期不上报。
    virtual void connectionChanged(bool connected) = 0;

protected:
    const AppStatusBar &statusBar_;
    const DataCallback onDataCallback_;

    // 请求参数：connectToDevice 在主线程写、doConnect/doLoop/doSend 在各自线程读（设一次/连接，稳定）。
    mutable ParamT params_;

    void run() final
    {
        if (!doConnect(params_))
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        connectionChanged(true);
        statusBar_.showMessage("设备连接成功");
        stopRequested_ = false;
        for (int i = 1;; ++i)
        {
            if (doLoop() || stopRequested_) // clean 退出（主动停）或已请求停 → 收工
                break;
            statusBar_.showMessage(QString("设备异常断开，尝试第%1次重连...").arg(i));
            doDisconnect();
            QThread::sleep(1);
            if (!doConnect(params_)) // 重连失败 → 放弃
                break;
        }
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false);
        doDisconnect();
    }

private:
    // ── 6 个钩子（派生 Handle 对自己的 I/O 原语实现；HandleBase 不知道 I/O 具体类型）──
    virtual bool doConnect(const ParamT &params) = 0;     // 建 I/O + 协议处理器，成功即 true
    virtual bool doLoop() = 0;                            // 阻塞跑（exec / pcap_loop），clean 退出即 true
    virtual void doDisconnect() = 0;                      // 析构 I/O 原语（关闭连接）
    virtual void doBreakLoop() = 0;                       // 打断 doLoop（quit / pcap_breakloop）
    [[nodiscard]] virtual bool doSend(const QByteArray &data) const = 0; // 一帧命令上线
    [[nodiscard]] virtual bool isConnected() const = 0;   // I/O 原语是否在（取代旧 session_ != nullptr）

    mutable std::atomic<bool> stopRequested_{false};
};
