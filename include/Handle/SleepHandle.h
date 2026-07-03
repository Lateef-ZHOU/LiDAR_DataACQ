#pragma once
#include <memory>
#include <QByteArray>
#include <QMetaObject>
#include <QTimer>
#include "Handle/HandleBase.h"   // HandleBase / DataCallback
#include "Task/SleepWire.h" // 命令线格式（等待毫秒数 ↔ 字节；命令归 Task 层，会话解码用）

// ============================================================
// SleepHandle 文件 — 伪设备"睡眠"的句柄（Param + Handle，Session 已并入）
//
//   SleepParams（空占位） + SleepHandle（QThread 句柄，直接持 QTimer）
//
// 核心类比：真实设备「等硬件回数据」→ 这里「QTimer 到点回一帧」。timer 到点 = 一次"采集"完成，交付
// 1 帧（实际睡眠时长），触发 DeviceBase 的 feed→complete。伪设备无线协议、无处理器，onTimeout 直接回传。
// QTimer 由 doConnect 在 worker 创建 → worker 亲和、作事件锚点（高度对齐 SerialHandle 的 QSerialPort）。
// ============================================================

// ── 参数：伪设备无真实参数，空结构占位（HandleBase 需要 ParamT）──
struct SleepParams
{
    bool operator==(const SleepParams &) const { return true; }
    bool operator!=(const SleepParams &) const { return false; }
};

// ============================================================
// SleepHandle — QThread 句柄，跑事件循环让 QTimer 有处可烧
//
// 对齐 SerialHandle：doLoop 内 exec()（事件循环），doBreakLoop quit()。不同的是数据源是自持的 QTimer
// 而非外部硬件，且无协议处理器（睡眠无线协议）。
// ============================================================
class SleepHandle : public HandleBase<SleepParams>
{
    Q_OBJECT

public:
    explicit SleepHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~SleepHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;

private:
    // [worker] 建 QTimer（本 worker 线程 → 事件锚点）、单次触发。伪设备永不失败。
    bool doConnect(const SleepParams &) override
    {
        auto timer = std::make_unique<QTimer>();
        timer->setSingleShot(true);
        timer_ = std::move(timer);
        return true;
    }

    // [worker] timeout → onTimeout（DirectConnection，同 worker 线程）；exec() 让 QTimer 有事件循环可烧。
    bool doLoop() override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        const auto conn = connect(timer_.get(), &QTimer::timeout, this, &SleepHandle::onTimeout, Qt::DirectConnection);
        const int ret = exec(); // 事件循环：QTimer 在此触发、arm 在此执行
        disconnect(conn);
        return ret == 0; // quit() → 0 → 干净退出（非异常断开，不重连）
    }

    void doDisconnect() override { timer_.reset(); }
    void doBreakLoop() override { quit(); }

    // [主] 送命令：marshal 到 worker（timer_ 亲和）起/撤表；Blocking 确保返回前表已起/停。
    [[nodiscard]] bool doSend(const QByteArray &data) const override
    {
        QMetaObject::invokeMethod(timer_.get(), [this, &data] { arm(data); }, Qt::BlockingQueuedConnection);
        return true;
    }

    [[nodiscard]] bool isConnected() const override { return timer_ != nullptr; }

    // [worker] 起/撤表：解出毫秒数，ms >= 0 起表；ms < 0 撤表（wire 解码与 onTimeout 编码对称）。
    void arm(const QByteArray &cmd) const
    {
        const qint32 ms = SleepWire::decodeMs(cmd);
        if (ms < 0)
            timer_->stop();
        else
            timer_->start(ms);
    }

    // [worker] 到点 = 一次"采集"完成，回传实际睡眠时长（QTimer::interval，物尽其用）。
    void onTimeout()
    {
        if (onDataCallback_)
            onDataCallback_(SleepWire::encodeMs(timer_->interval()));
    }

    std::unique_ptr<QTimer> timer_; // [worker 建/用/析构] 事件锚点
};
