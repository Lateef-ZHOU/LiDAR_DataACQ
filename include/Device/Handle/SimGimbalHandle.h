#pragma once
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <QByteArray>

#include "Algorithm/Sim/GimbalMotion.h" // 电机：梯形速度曲线的运动模型
#include "Device/Base/HandleBase.h"      // Handle<ParamT, ConnT> 连接层契约

// ============================================================
// SimGimbalHandle —— 虚拟云台的"电机 + 收发机"：命令字节进、位形字节出
//
// 连接层的一员，与 PcapHandle / SerialHandle 同契约（继承 Handle 模板是 HandleLike 的硬要求）：
//   · connOpen 造一台电机（GimbalMotion）和一只钟；connLoop 在句柄线程上按节拍推进电机、回报位形；
//   · connSend 收官邸经 Device::send 下发的命令字节（主线程来），放进受锁的命令槽、叫醒循环——
//     命令在主线程投递、在句柄线程兑现，这就是"命令响应器"；后来的命令覆盖先来的（电机只听最新）。
//   · 线协议 SimGimbalWire 只在官邸与本句柄之间：POD 原样拷贝，不复刻任何厂家报文。
// 不认识设备层：电机的物理住 Algorithm/Sim，起始位形与节拍从连接参数进。回报的到料时刻取本钟的时刻，
// 仍是"收集器盖章"那一处时间来源。
// ============================================================
namespace SimGimbalWire
{
    struct Command
    {
        enum Kind : int
        {
            GoTo,
            Stop
        };
        Kind kind;
        double pan;          // GoTo 的目标位形
        double tilt;
        MotionLimits limits; // GoTo 的限速与加速度
    };
    struct Report
    {
        double pan;
        double tilt;
    };
    static_assert(std::is_trivially_copyable_v<Command> && std::is_trivially_copyable_v<Report>);

    template <typename T>
    [[nodiscard]] inline QByteArray encode(const T &v)
    {
        return QByteArray(reinterpret_cast<const char *>(&v), sizeof v);
    }
    template <typename T>
    [[nodiscard]] inline std::optional<T> decode(const QByteArray &b)
    {
        if (b.size() != static_cast<qsizetype>(sizeof(T)))
            return std::nullopt;
        T v;
        std::memcpy(&v, b.constData(), sizeof v);
        return v;
    }
} // namespace SimGimbalWire

// 连接参数：出生位形与回报节拍。Handle::start 按 != 判"同参重连"，故要可比较。
struct SimGimbalParams
{
    double startPan = 0.0;
    double startTilt = 0.0;
    std::chrono::milliseconds tick{20};
    [[nodiscard]] bool operator==(const SimGimbalParams &) const = default;
};

// 一次连接的状态：电机 [仅句柄线程] + 命令槽 [gate]。
struct SimGimbalConn
{
    explicit SimGimbalConn(const SimGimbalParams &p) : motor(PanTiltModel(p.startPan, p.startTilt)), tick(p.tick) {}
    GimbalMotion motor;
    const std::chrono::milliseconds tick;
    std::mutex gate;
    std::condition_variable wake;
    std::optional<SimGimbalWire::Command> pending; // 最近一条未兑现的命令
    bool stopping = false;
};

class SimGimbalHandle final : public Handle<SimGimbalParams, SimGimbalConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（同 PcapHandle）
public:
    using Handle::Handle;
    ~SimGimbalHandle() override { stop(); } // 对象完整期 join（同 PcapHandle）
Q_SIGNALS:
    void connectionChanged(bool connected) override;

private:
    [[nodiscard]] std::shared_ptr<SimGimbalConn> connOpen(const SimGimbalParams &params) override
    {
        return std::make_shared<SimGimbalConn>(params);
    }

    // 句柄线程的循环：等一拍或等命令，兑现命令，按真实流逝时间推进电机，回报位形。停机票到则干净退出。
    [[nodiscard]] bool connLoop(std::shared_ptr<SimGimbalConn> conn, Sink sink) override
    {
        using Clock = std::chrono::steady_clock;
        auto last = Clock::now();
        for (;;)
        {
            std::optional<SimGimbalWire::Command> cmd;
            {
                std::unique_lock lock(conn->gate);
                conn->wake.wait_for(lock, conn->tick, [&conn] { return conn->stopping || conn->pending; });
                if (conn->stopping)
                    return true;
                cmd.swap(conn->pending);
            }
            if (cmd)
            {
                if (cmd->kind == SimGimbalWire::Command::GoTo)
                    conn->motor.aim(PanTiltModel(cmd->pan, cmd->tilt), cmd->limits);
                else
                    conn->motor.halt();
            }
            const auto now = Clock::now();
            conn->motor.step(std::chrono::duration<double>(now - last).count());
            last = now;
            const PanTiltModel &p = conn->motor.pose();
            sink(conn, SimGimbalWire::encode(SimGimbalWire::Report{p.pan(), p.tilt()}), std::chrono::system_clock::now());
        }
    }

    void connBreak(std::shared_ptr<SimGimbalConn> h) const override
    {
        if (!h)
            return;
        {
            const std::lock_guard lock(h->gate);
            h->stopping = true;
        }
        h->wake.notify_all();
    }

    [[nodiscard]] bool connSend(std::shared_ptr<SimGimbalConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            log_.post("设备未连接，无法发送数据");
            return false;
        }
        const auto cmd = SimGimbalWire::decode<SimGimbalWire::Command>(data);
        if (!cmd)
            return false; // 不是本线协议的命令：拒发
        {
            const std::lock_guard lock(h->gate);
            h->pending = cmd;
        }
        h->wake.notify_all();
        return true;
    }

    [[nodiscard]] RXRuling onRX(const QByteArray &raw, const RxTime at, std::shared_ptr<SimGimbalConn>) override
    {
        return {RXRuling::Decode, raw, at};
    }
    [[nodiscard]] TXRuling onTX(const QByteArray &payload, std::shared_ptr<SimGimbalConn>) const override
    {
        return {TXRuling::Encode, payload};
    }
};
