#pragma once
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <QByteArray>
#include "Device/SessionBase.h" // SessionBase / DataCallback
#include "Task/SleepWire.h" // 命令线格式（等待毫秒数 ↔ 字节；命令归 Task 层，会话解码用）

// ============================================================
// SleepSession 文件 — 伪设备"睡眠"的会话层（Param + Session）
//
// 核心类比：真实设备「阻塞等硬件回数据」→ 这里「阻塞等截止时刻到点回一帧」。三会话对称的
// 同步阻塞模型下，睡眠自然落成 cv 等待。到点 = 一次"采集"完成，交付实际睡眠时长一帧，
// 触发 DeviceBase 的 feed→complete。无线协议 →"协议"即 TransparentProcessor（identity 元素，
// 原样 Accept），与真实会话共用模板层全套；伪设备无真实枚举（无 availableXxx）。
// ============================================================

// ── 参数：伪设备无真实参数，空结构占位（HandleBase 需要 ParamType）──
struct SleepParams
{
    bool operator==(const SleepParams &) const { return true; }
    bool operator!=(const SleepParams &) const { return false; }
};

// ============================================================
// SleepSession — 截止等待会话（Session<自身, SleepParams, TransparentProcessor>；create 永不失败）
//
// 无线协议，"协议"即透明处理器（identity：一切原样 Accept 上抛）——三会话与处理器模型全对称，
// ParamType / create 工厂 / onFrame 分派照用模板层，不开特例。
//   · loop  [worker]   无表 → cv.wait 睡；有表 → wait_until 到点 onFrame 一帧、撤表；
//                      被 send/breakLoop 唤醒即回头重审状态。唯一退出路径是 breakLoop → 永远 clean。
//   · send  [任意线程] 起 / 撤表：解出毫秒数，ms ≥ 0 起表（记 interval + 截止时刻），ms < 0 撤表；
//                      互斥保护 + notify，与 loop 天然并发安全（对齐真实会话的"发送由调用方线程直打"）。
// ============================================================
class SleepSession final : public Session<SleepSession, SleepParams, TransparentProcessor>
{
private:
    friend Session; // 授权模板层工厂（create）触达私有 ctor / open

    SleepSession(const SleepParams &, DataCallback onData) : Session(std::move(onData)) {}
    [[nodiscard]] bool open(const SleepParams &) { return true; } // 伪设备永不失败

    [[nodiscard]] bool doLoop() override
    {
        std::unique_lock lk(m_);
        while (!break_)
        {
            if (!deadline_)
            {
                cv_.wait(lk); // 无表：睡到被 send / breakLoop 唤醒
                continue;
            }
            if (cv_.wait_until(lk, *deadline_) != std::cv_status::timeout)
                continue; // 中途被唤醒（改表 / 撤表 / 停）：回头重审状态
            if (!deadline_ || Clock::now() < *deadline_)
                continue; // 虚假到点或表已被改：再等
            const qint32 ms = intervalMs_;
            deadline_.reset();
            lk.unlock();
            onFrame(SleepWire::encodeMs(ms)); // 到点 = 一次"采集"完成（透明协议 → Accept 上抛实际时长）
            lk.lock();
        }
        return true; // 唯一退出路径 breakLoop —— 永远 clean，不触发重连
    }

    void doBreakLoop() override
    {
        {
            std::lock_guard lk(m_);
            break_ = true;
        }
        cv_.notify_all();
    }

    // 起 / 撤表（wire 解码与 loop 到点的编码对称）。
    bool doSend(const QByteArray &cmd) override
    {
        const qint32 ms = SleepWire::decodeMs(cmd);
        {
            std::lock_guard lk(m_);
            if (ms < 0)
                deadline_.reset();
            else
            {
                intervalMs_ = ms;
                deadline_ = Clock::now() + std::chrono::milliseconds(ms);
            }
        }
        cv_.notify_all();
        return true;
    }

    using Clock = std::chrono::steady_clock;
    std::mutex m_;
    std::condition_variable cv_;
    bool break_ = false;                          // breakLoop → loop 退出（互斥保护）
    std::optional<Clock::time_point> deadline_;   // 空 = 未起表
    qint32 intervalMs_ = 0;                       // 本次表长（到点回传，物尽其用）
};
