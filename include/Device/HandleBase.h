#pragma once
#include <atomic>
#include <memory>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QThread>
#include "Device/SessionBase.h" // SessionBase / DataCallback
#include "Widgets/AppStatusBar.h"

// ============================================================
// HandleBase<SessionT> — QThread 异步骨架：建会话 / 跑循环 / 重连 / 收发转发（设备栈基类三部曲之二）
//
//   SessionBase（SessionBase.h） ← HandleBase<SessionT>（本文件） ← DeviceBase / Device<H,T>（DeviceBase.h）
//
// 与 Device 层完全同构：DeviceBase ← Device<HandleT> ← 具体设备（传具体 Handle 实参），
//                      SessionBase ← HandleBase<SessionT> ← 具体句柄（传具体 Session 实参）。
//
// 完全泛型——具体 I/O 知识全在 SessionT（就像 Device<HandleT> 的设备知识全在 HandleT）：
//   run() = SessionT::create(params_, callback) → session_->loop() → 异常断开则重连 → 收尾。
// 具体 Handle 只剩两件事：① 虚信号 connectionChanged（moc 需要 Q_OBJECT，模板给不了）；
// ② 状态栏装饰钩子 onSessionUp/Down（各设备展示字段不同）。
//
// ── NVI 纪律（全栈基类统一）─────────────────────────────
// protected 域只放 const 数据（statusBar_，装饰钩子的唯一合法出口）；可变状态（params_ / session_ /
// stopRequested_ / onDataCallback_）全私有；两个装饰钩子是**私有虚**，onSessionUp 所需的参数以
// const& 传入（参数传递取代状态共享）——派生类只做展示，不参与任何行为决策。
//
// 线程模型：HandleBase 是 QThread（主线程创建），run() 体在 worker 执行；session_ 由 run()
// 在 worker 侧建/析构。发送不 marshal——session->send 由调用方线程直打（会话自证并发安全）。
//
// 连接状态变更走「虚信号」connectionChanged：HandleBase **私有纯虚** → 派生 Q_OBJECT 用
// `signals: ... override` 接（覆写私有虚合法——访问控制只管调用不管覆写），moc 生成的 signal
// body 即虚函数实现，run() 的虚调用直接 emit（AutoConnection 跨线程自动 queued）；对外可连接的
// 是派生类的公开信号，基类私有化只封"当普通函数调"的口子。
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

    // 发送 = pacSend（意图 payload 经协议处理器上信封后上线）。上层（Device/Task/UI）手里只有
    // 词汇 payload，没有"已封好帧"的合法来源——rawSend 是会话内务（Reject 回送），本层不外泄。
    bool send(const QByteArray &payload) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return session_->pacSend(payload);
    }

    bool send(const QList<QByteArray> &commands) const
    {
        if (!session_)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        for (const auto &cmd : commands)
            if (!session_->pacSend(cmd))
                return false;
        return true;
    }

protected:
    // 唯一 protected 成员：const 引用（装饰钩子 / 派生类展示的合法出口）。
    const AppStatusBar &statusBar_;

private:
    // ── 私有虚可变点：派生类只做展示 / 发信号，不参与行为决策 ──
    // 虚信号（派生 signals: override 接，moc 生成体即实现）。
    virtual void connectionChanged(bool connected) = 0;
    // 状态栏装饰钩子：每轮 loop 进/出时调（含重连轮）。Up 所需数据以参数传入，默认无装饰。
    virtual void onSessionUp(const ParamType & /*params*/) {}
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
            onSessionUp(params_);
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

    const DataCallback onDataCallback_; // 上行回调（建会话时转交；派生类不可见）
    // 请求参数：connectToDevice 在主线程写（仅未连时）、run 在 worker 读（每次建会话），设一次/连接。
    mutable ParamType params_;
    std::unique_ptr<SessionT> session_; // [worker 建/析构]；主线程经 isOpen/send 观测（连接期内稳定）
    mutable std::atomic<bool> stopRequested_{false};
};
