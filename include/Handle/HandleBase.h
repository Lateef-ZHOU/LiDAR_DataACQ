#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QThread>
#include "Widgets/AppStatusBar.h"
#include "Protocol/ProtocolProcessor.h" // ProtocolProcessor / Verdict / Processed（SessionBase::onFrame 用）

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// Device 把 [this]{onDataStatic(data)} 交给 Handle 构造，Handle 在每次建会话时转交给 Session；
// 协议处理器裁决为 Accept 后 Session 经它上抛给 Device 状态机。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// ============================================================
// HandleBase.h — 会话契约 + 设备句柄模板（镜像 DeviceBase.h 的 DeviceBase + Device<H,T> 布局）
//
//   SessionBase（RAII 会话基类，非模板）        —— 本文件
//   HandleBase<SessionT>（QThread 异步骨架，模板）—— 本文件
//     → SerialHandle / PcapHandle / SleepHandle  —— 各自文件，传具体 Session 实参
//
// 与 Device 层完全同构：DeviceBase ← Device<HandleT> ← 具体设备（传具体 Handle 实参），
//                      SessionBase ← HandleBase<SessionT> ← 具体句柄（传具体 Session 实参）。
//
// ── 同步阻塞模型（三会话对称）───────────────────────────
// 弃 QSerialPort（事件驱动）改 libserialport（同步阻塞）后，三个会话模型对齐：
//   · SerialSession : sp_blocking_read_next 轮询阻塞
//   · PcapSession   : pcap_loop 阻塞
//   · SleepSession  : condition_variable 截止等待
// worker 线程不再有任何 Qt 事件循环（无 exec/quit/moveToThread/invokeMethod-marshal）；
// 发送（命令 / Reject 应答）全部由调用方线程直接打到 I/O 原语上（各会话自证并发安全）。
// ============================================================

// ============================================================
// SessionBase — RAII 会话基类：生命周期 = 设备连接
//
// RAII 机制器：create 成功即连接已建立，析构即连接关闭——「会话在 = 连接在」，
// isOpen 由 Handle 层的 session_ 指针非空表达，无需单独状态。
//
// 契约（同步阻塞三件套）+ 共享实现（裁决分派 onFrame / 上抛 upThrow）：
//   · loop()      [worker]   阻塞收循环；true=干净退出（breakLoop 所致），false=I/O 异常（触发重连）
//   · breakLoop() [任意线程] 打断 loop（线程安全）
//   · send(data)  [任意线程] 一帧**原样**上线（线程安全、可与 loop 并发；命令下发与 Reject 应答共用出口）
// 派生类另须提供静态工厂：static std::unique_ptr<XxxSession> create(const ParamType&, DataCallback)
// （失败返 nullptr）与 using ParamType = ...；静态成员进不了虚契约，由 HandleBase 模板层强制。
// ============================================================
class SessionBase
{
public:
    SessionBase(const SessionBase &) = delete;
    SessionBase &operator=(const SessionBase &) = delete;
    virtual ~SessionBase() = default;

    [[nodiscard]] virtual bool loop() = 0;
    virtual void breakLoop() = 0;
    virtual bool send(const QByteArray &data) = 0;

protected:
    explicit SessionBase(DataCallback onData) : onData_(std::move(onData)) {}

    // [worker] 共享实现：收到的原始数据 → 喂协议处理器 → 按裁决分派。
    //   「这段字节什么意思」的 per-protocol 多态在 proc.feed（PelcoD / DAQNet 各自 override），
    //   分派本身单一实现：Accept 上抛 / Reject 回送（回送即发送，复用 send）/ Drop 忽略。
    void onFrame(ProtocolProcessor &proc, const QByteArray &raw)
    {
        const Processed r = proc.feed(raw);
        switch (r.verdict)
        {
        case Verdict::Accept:
            upThrow(r.data);
            break;
        case Verdict::Reject:
            send(r.data);
            break;
        case Verdict::Drop:
            break;
        }
    }

    // [worker] 直接上抛（onFrame 的 Accept 出口；无线协议的伪设备——Sleep——也直调）。
    void upThrow(const QByteArray &data) const
    {
        if (onData_)
            onData_(data);
    }

private:
    const DataCallback onData_;
};

// ============================================================
// HandleBase<SessionT> — QThread 异步骨架：建会话 / 跑循环 / 重连 / 收发转发
//
// 完全泛型——具体 I/O 知识全在 SessionT（就像 Device<HandleT> 的设备知识全在 HandleT）：
//   run() = SessionT::create(params_, callback) → session_->loop() → 异常断开则重连 → 收尾。
// 具体 Handle 只剩两件事：① 虚信号 connectionChanged（moc 需要 Q_OBJECT，模板给不了）；
// ② 状态栏装饰钩子 onSessionUp/Down（各设备展示字段不同）。
//
// 线程模型：HandleBase 是 QThread（主线程创建），run() 体在 worker 执行；session_ 由 run()
// 在 worker 侧建/析构。发送不 marshal——session->send 由调用方线程直打（会话自证并发安全）。
//
// 连接状态变更走「虚信号」connectionChanged：HandleBase 纯虚 → 派生 Q_OBJECT 用
// `signals: ... override` 接，moc 生成的 signal body 即虚函数实现，run() 的虚调用直接 emit
// （AutoConnection 跨线程自动 queued）。
// ============================================================
template <typename SessionT>
class HandleBase : public QThread
{
public:
    using ParamType = typename SessionT::ParamType;
    Q_DISABLE_COPY(HandleBase)

    static_assert(std::is_base_of_v<SessionBase, SessionT> || sizeof(SessionT) == 0,
                  "SessionT 必须派生自 SessionBase（RAII 会话契约）");

    explicit HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onDataCallback_(std::move(onData))
    {
    }

    ~HandleBase() override { wait(); }

    // const 化是为了让上层 (Device<H,T>) 暴露 const ref 即可提供完整 API，外部无需再写一层 pass-through。
    // 撒谎的局部：QThread::start()/wait() 非 const，在入口处一次性 const_cast 自己；
    // mutable 仅落在确实需要写的两个成员（params_ / stopRequested_）上。
    void connectToDevice(const ParamType &params) const
    {
        auto *self = const_cast<HandleBase *>(this);
        if (session_ && params_ != params) // 参数变了 → 拆掉旧连接（breakLoop 即 clean 退出，run 收尾）
        {
            session_->breakLoop();
            self->wait();
        }
        if (!session_)
        {
            params_ = params;
            self->start();
        }
    }

    void disconnectFromDevice() const
    {
        auto *self = const_cast<HandleBase *>(this);
        stopRequested_ = true;
        if (session_)
            session_->breakLoop();
        self->wait();
    }

    // 会话在 = 连接在（RAII：生命周期即连接）
    [[nodiscard]] bool isOpen() const { return session_ != nullptr; }

    bool send(const QByteArray &data) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return session_->send(data);
    }

    bool send(const QList<QByteArray> &commands) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        for (const auto &cmd : commands)
            if (!session_->send(cmd))
                return false;
        return true;
    }

    virtual void connectionChanged(bool connected) = 0;

protected:
    const AppStatusBar &statusBar_;
    const DataCallback onDataCallback_;

    // 请求参数：connectToDevice 在主线程写（仅未连时）、run 在 worker 读（每次建会话），设一次/连接。
    mutable ParamType params_;

    // 状态栏装饰钩子：每轮 loop 进/出时调（含重连轮）。各设备展示字段不同，默认无。
    virtual void onSessionUp() {}
    virtual void onSessionDown() {}

    void run() final
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return;
        }
        session_ = SessionT::create(params_, onDataCallback_);
        if (!session_)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        connectionChanged(true);
        statusBar_.showMessage("设备连接成功");
        stopRequested_ = false;
        for (int i = 1;; ++i)
        {
            onSessionUp();
            const bool clean = session_->loop();
            onSessionDown();
            if (clean || stopRequested_)
                break;
            statusBar_.showMessage(QString("设备异常断开，尝试第%1次重连...").arg(i));
            session_.reset(); // RAII：析构即关旧连接
            QThread::sleep(1);
            if (stopRequested_) // 重连间隙里外部要求停 → 别再连回去
                break;
            session_ = SessionT::create(params_, onDataCallback_);
            if (!session_)
                break;
        }
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false);
        session_.reset();
    }

private:
    std::unique_ptr<SessionT> session_; // [worker 建/析构]；主线程经 isOpen/send 观测（连接期内稳定）
    mutable std::atomic<bool> stopRequested_{false};
};
