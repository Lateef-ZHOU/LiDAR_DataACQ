#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <QByteArray>
#include <QList>
#include <QThread>
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// 历史曾用 C 风格 `void(*)(void* user, const QByteArray&)` + void* user 装箱：
// Device 把 &onDataStatic + this 传给 Handle，Handle 透传给 Session，Session 触发时
// 回译 user 调 onDataStatic。现改为 std::function——lambda 捕获 this 直接调成员，
// 消除 static 适配函数 + void* 装箱/回译。安全性不变（this 线程归属未变），
// 代码简化。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// ============================================================
// HandleBase.h — 设备句柄的通用模板（多线程异步 I/O 封装）
//
// 层级：
//   SessionT（设备 I/O 会话，各设备形态不一，定义在各自的 Handle 文件里）
//   HandleBase<SessionT, ParamT>           — QThread 异步封装（本文件）
//     → SerialHandle / PcapHandle / SleepHandle  — 具体句柄（各自一文件）
//
// 关键：Session 在 session 这一层不对齐（QSerialPort 事件驱动 / pcap 同步阻塞 /
//   QTimer 定时器，三者签名各异），是经 HandleBase 这一层封装后才对齐成统一的
//   doConnect/doLoop/doSend/doBreakLoop 接口。所以 Session 与其 Handle 同住一
//   文件（Handle 文件夹），Device 层只面对已对齐的 Handle。
//
// HandleBase::run() 为 final，通过所有权传递管理 Session 生命周期：
//   session_ = doConnect()           → 创建会话
//   doLoop(session_)                 → 阻塞循环（数据走 DataCallback 透传给 Session）
//   doDisconnect(std::move(session_))→ 清理会话，session_ 置空
//
// HandleBase 构造时注入 AppStatusBar 引用（protected），派生类可通过
// statusBar_ 向 UI 推送状态信息。数据回调走 C 风格 (fn, user)，
// 因为下游 Session 层（pcap_loop / QSerialPort）本身就要 C 函数指针，
// 透传到底避免虚分派开销 + 中间层包装。连接变更走"虚信号"
// （HandleBase 纯虚 → 派生 Q_OBJECT 用 signals: ... override 接），
// 低频事件可以走 Qt 路径。
// ============================================================

// ============================================================
// HandleBase<SessionT, ParamT> — QThread 子类，封装公共 I/O 接口
// ============================================================
template <typename SessionT, typename ParamT>
class HandleBase : public QThread
{
public:
    using ParamType = ParamT;
    Q_DISABLE_COPY(HandleBase)

public:
    explicit HandleBase(const AppStatusBar &statusBar,
                        DataCallback onData)
        : statusBar_(statusBar), onDataCallback_(std::move(onData))
    {
    }

    ~HandleBase() override { wait(); }

    // const 化是为了让上层 (Device<H,T>) 暴露 const ref 即可
    // 提供完整 API，外部无需再写一层 pass-through。
    // 撒谎的局部：QThread::start() / wait() 与 doBreakLoop 都是非 const，
    // 在入口处一次性 const_cast 自己；mutable 仅落在确实需要写的两个成员上。
    void connectToDevice(const ParamT &params) const
    {
        auto *self = const_cast<HandleBase *>(this);
        if (session_ && this->params(session_) != params)
        {
            self->doBreakLoop(session_);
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
            self->doBreakLoop(session_);
        self->wait();
    }

    [[nodiscard]] bool isOpen() const { return session_ != nullptr; }

    bool send(const QByteArray &data) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return doSend(session_, data);
    }

    bool send(const QList<QByteArray> &commands) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        for (const auto &cmd : commands)
            if (!doSend(session_, cmd))
                return false;
        return true;
    }

    // ── 连接状态变更（"虚信号"风格）──────────────────────
    // 派生类（SerialHandle / PcapHandle / SleepHandle）用 `signals: ... override`
    // 把这个纯虚改成 Qt 信号 —— moc 生成的 signal body 即虚函数实现，
    // 虚分派到那个 body 即触发 emit。HandleBase 不需要 Q_OBJECT，
    // 模板基类也没法 Q_OBJECT。
    //
    // 触发点：HandleBase::run() —— "设备连接成功" 之前发 true，
    //         "设备连接断开" 之后发 false。worker 线程上下文 emit，
    //         Qt 的 AutoConnection 跨线程自动 queued 到接收方。
    //         透明的内部重连周期不上报（连接仍在维持中）。
    virtual void connectionChanged(bool connected) = 0;

protected:
    const AppStatusBar &statusBar_;

    const DataCallback onDataCallback_;

    void run() final
    {
        session_ = doConnect(params_);
        if (!session_)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        connectionChanged(true);
        statusBar_.showMessage("设备连接成功");
        stopRequested_ = false;
        for (int i = 1; session_; ++i)
        {
            if (doLoop(session_) || stopRequested_)
            {
                break;
            }
            statusBar_.showMessage(QString("设备异常断开，尝试第%1次重连...").arg(i));
            doDisconnect(std::move(session_));
            QThread::sleep(1);
            session_ = doConnect(params_);
        }
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false);
        doDisconnect(std::move(session_));
    }

private:
    virtual std::unique_ptr<SessionT> doConnect(const ParamT &params) = 0;

    virtual bool doLoop(const std::unique_ptr<SessionT> &session) = 0;

    virtual void doDisconnect(std::unique_ptr<SessionT> session) = 0;

    virtual ParamT params(const std::unique_ptr<SessionT> &session) const = 0;

    virtual bool doSend(const std::unique_ptr<SessionT> &session, const QByteArray &data) const = 0;

    virtual void doBreakLoop(const std::unique_ptr<SessionT> &session) = 0;

    std::unique_ptr<SessionT> session_;
    // 仅这两个成员需要 mutable：
    //   · params_ 在 const connectToDevice 里被覆写
    //   · stopRequested_ 在 const disconnectFromDevice 里被置 true
    // session_ 只在非 const 的 run() / 构造里写，无需 mutable。
    mutable ParamT params_;
    mutable std::atomic<bool> stopRequested_{false};
};
