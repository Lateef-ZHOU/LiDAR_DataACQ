#pragma once
#include <memory>
#include <QByteArray>
#include <QTimer>
#include "Handle/HandleBase.h"   // HandleBase / DataCallback
#include "Protocol/SleepWire.h"  // 命令线格式（等待毫秒数 ↔ 字节）

// ============================================================
// SleepHandle 文件 — 伪设备"睡眠"的句柄栈（Param + Session + Handle）
//
//   SleepParams（参数，空占位） + SleepSession（QTimer 定时器会话）
//     → SleepHandle（QThread 句柄，跑事件循环让 QTimer 有处可烧）
//
// 核心类比：真实设备「等硬件回数据」→ 这里「QTimer 到点回一帧」。timer 到点
// = 一次"采集"完成，交付 1 字节，触发 DeviceBase 的 feed→complete。Session
// 与 Serial / Pcap 形态各异，经 SleepHandle 封装后对齐。
// ============================================================

// ── 参数：伪设备无真实参数，空结构占位（HandleBase 需要 ParamT）──
struct SleepParams
{
    bool operator==(const SleepParams &) const { return true; }
    bool operator!=(const SleepParams &) const { return false; }
};

// ============================================================
// SleepSession — 等待会话：IS-A QTimer，到点即"回数据"
//
// 高度对齐 SerialSession（IS-A QSerialPort）：两者都是「事件驱动 + exec 阻塞」
// 模型，自身即 worker 线程的事件锚点。SerialSession 监听 readyRead 做帧解析，
// SleepSession 监听 timeout 直接回传——唯一区别是无需任何解析。timer 活在
// worker 线程（doConnect 在 worker 跑），arm 经 invokeMethod 投到该线程。
// ============================================================
class SleepSession : public QTimer
{
    Q_DISABLE_COPY(SleepSession)

public:
    static std::unique_ptr<SleepSession> createSession(const SleepParams &p)
    {
        return std::unique_ptr<SleepSession>(new SleepSession(p));  // 伪设备永不失败
    }

    [[nodiscard]] SleepParams params() const { return params_; }

    // 送命令原语（对齐 SerialSession::rawSend）：解出毫秒数，ms >= 0 起表；
    // ms < 0 撤表。wire 解码归 Session（与 onTimeout 的编码对称）。
    void arm(const QByteArray &cmd)
    {
        const qint32 ms = SleepWire::decodeMs(cmd);
        if (ms < 0)
            stop();
        else
            start(ms);
    }

    // 监听 timeout → 回调（DirectConnection，同线程），对齐 SerialSession::onDataReceived
    QMetaObject::Connection onDataReceived(DataCallback callback, void *user)
    {
        callback_ = callback;
        user_ = user;
        return connect(this, &QTimer::timeout, this, &SleepSession::onTimeout, Qt::DirectConnection);
    }

private:
    explicit SleepSession(const SleepParams &p) : params_(p) { setSingleShot(true); }

    // [worker] 到点 = 一次"采集"完成，回传实际睡眠时长（QTimer::interval，物尽其用）。
    void onTimeout()
    {
        if (callback_)
            callback_(user_, SleepWire::encodeMs(interval()));
    }

    SleepParams params_;
    DataCallback callback_ = nullptr;
    void *user_ = nullptr;
};

// ============================================================
// SleepHandle — QThread 句柄，跑事件循环让 QTimer 有处可烧
//
// 对齐 SerialHandle：doLoop 内 exec()（事件循环），doBreakLoop quit()。
// 不同的是数据源是会话自带的 QTimer，而非外部硬件。
// ============================================================
class SleepHandle : public HandleBase<SleepSession, SleepParams>
{
    Q_OBJECT

public:
    explicit SleepHandle(const AppStatusBar &statusBar,
                         DataCallback onData, void *onDataUser)
        : HandleBase(statusBar, onData, onDataUser)
    {
    }

    ~SleepHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;

private:
    std::unique_ptr<SleepSession> doConnect(const SleepParams &params) override
    {
        return SleepSession::createSession(params);
    }

    SleepParams params(const std::unique_ptr<SleepSession> &s) const override { return s->params(); }

    bool doLoop(const std::unique_ptr<SleepSession> &s) override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        const auto conn = s->onDataReceived(onDataCallback_, onDataUser_);
        const int ret = exec();  // 事件循环：QTimer 在此触发、arm 在此执行
        QObject::disconnect(conn);
        return ret == 0;  // quit() → 0 → 干净退出（非异常断开，不重连）
    }

    void doDisconnect(std::unique_ptr<SleepSession>) override {}
    void doBreakLoop(const std::unique_ptr<SleepSession> & /*s*/) override { quit(); }

    bool doSend(const std::unique_ptr<SleepSession> &s, const QByteArray &data) const override
    {
        // 纯转发（对齐 SerialHandle::doSend 调 rawSend）。arm 必须在会话所在
        // 线程执行；Blocking 确保返回前表已起 / 停。
        QMetaObject::invokeMethod(s.get(), [&] { s->arm(data); }, Qt::BlockingQueuedConnection);
        return true;
    }
};
