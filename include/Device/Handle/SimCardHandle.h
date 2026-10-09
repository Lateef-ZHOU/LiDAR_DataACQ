#pragma once
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <QByteArray>
#include <QtGlobal>

#include "Device/Base/HandleBase.h" // Handle<ParamT, ConnT> 连接层契约

// ============================================================
// SimCardHandle —— 虚拟采集卡的"收发机"：只是一只钟
//
// 真卡在累积期间自己攒谱，攒够一帧吐出来；虚拟卡的谱要等角度到了才能合成，而角度经任务链到 consume
// 时才有（用户定：角度不经句柄）。所以本句柄不产生谱，只兑现"累积多久"：收到启动命令后计时，到点吐一张
// **收据**（帧号 + 这一帧累积了多久），收集器收到它即齐，worker 在 consume 时按收据合成谱。
//   · connSend 收官邸的命令字节（主线程来），放进受锁的命令槽、叫醒循环；后来的覆盖先来的。
//   · 线协议 SimCardWire 只在官邸、收集器、worker 与本句柄之间：POD 原样拷贝，不复刻 UDP 分包。
// 不认识设备层、不认识风场。收据的到料时刻取本钟的时刻，仍是"收集器盖章"那一处时间来源。
// ============================================================
namespace SimCardWire
{
    struct Command
    {
        enum Kind : int
        {
            Accumulate, // 开始累积 accumSec 秒，到点交一帧
            Stop        // 撤销未到点的累积
        };
        Kind kind;
        int accumSec;
    };
    struct Receipt
    {
        quint32 frameId;
        int accumSec;
    };
    static_assert(std::is_trivially_copyable_v<Command> && std::is_trivially_copyable_v<Receipt>);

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
} // namespace SimCardWire

// 连接参数：虚拟卡没有物理连接参数，空结构只为满足 Handle 的契约（start 按 != 判同参重连）。
struct SimCardParams
{
    [[nodiscard]] bool operator==(const SimCardParams &) const = default;
};

// 一次连接的状态：命令槽 [gate]，计时器 [仅句柄线程]。
struct SimCardConn
{
    using Clock = std::chrono::steady_clock;
    std::mutex gate;
    std::condition_variable wake;
    std::optional<SimCardWire::Command> pending;
    bool stopping = false;
    bool accumulating = false;
    int accumSec = 0;
    Clock::time_point due{};
    quint32 frameId = 0;
};

class SimCardHandle final : public Handle<SimCardParams, SimCardConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（同 PcapHandle）
public:
    using Handle::Handle;
    ~SimCardHandle() override { stop(); }
Q_SIGNALS:
    void connectionChanged(bool connected) override;

private:
    [[nodiscard]] std::shared_ptr<SimCardConn> connOpen(const SimCardParams &) override
    {
        return std::make_shared<SimCardConn>();
    }

    // 句柄线程的循环：没在累积就等命令；在累积就等到点或等命令。到点吐收据。停机票到则干净退出。
    [[nodiscard]] bool connLoop(std::shared_ptr<SimCardConn> conn, Sink sink) override
    {
        for (;;)
        {
            std::optional<SimCardWire::Command> cmd;
            {
                std::unique_lock lock(conn->gate);
                const auto ready = [&conn] { return conn->stopping || conn->pending; };
                if (conn->accumulating)
                    conn->wake.wait_until(lock, conn->due, ready);
                else
                    conn->wake.wait(lock, ready);
                if (conn->stopping)
                    return true;
                cmd.swap(conn->pending);
            }
            if (cmd)
            {
                conn->accumulating = cmd->kind == SimCardWire::Command::Accumulate;
                conn->accumSec = cmd->accumSec;
                conn->due = SimCardConn::Clock::now() + std::chrono::seconds(cmd->accumSec);
            }
            if (conn->accumulating && SimCardConn::Clock::now() >= conn->due)
            {
                conn->accumulating = false; // 一条命令一帧
                sink(conn, SimCardWire::encode(SimCardWire::Receipt{++conn->frameId, conn->accumSec}),
                     std::chrono::system_clock::now());
            }
        }
    }

    void connBreak(std::shared_ptr<SimCardConn> h) const override
    {
        if (!h)
            return;
        {
            const std::lock_guard lock(h->gate);
            h->stopping = true;
        }
        h->wake.notify_all();
    }

    [[nodiscard]] bool connSend(std::shared_ptr<SimCardConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            log_.post("设备未连接，无法发送数据");
            return false;
        }
        const auto cmd = SimCardWire::decode<SimCardWire::Command>(data);
        if (!cmd)
            return false; // 不是本线协议的命令：拒发
        {
            const std::lock_guard lock(h->gate);
            h->pending = cmd;
        }
        h->wake.notify_all();
        return true;
    }

    [[nodiscard]] RXRuling onRX(const QByteArray &raw, const RxTime at, std::shared_ptr<SimCardConn>) override
    {
        return {RXRuling::Decode, raw, at};
    }
    [[nodiscard]] TXRuling onTX(const QByteArray &payload, std::shared_ptr<SimCardConn>) const override
    {
        return {TXRuling::Encode, payload};
    }
};
