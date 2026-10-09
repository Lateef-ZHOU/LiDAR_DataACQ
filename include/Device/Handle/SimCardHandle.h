#pragma once
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <type_traits>
#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include "Algorithm/Geometry/GimbalModel.h" // WorldModel（采样时现问的指向）
#include "Algorithm/Sim/LidarForward.h"     // 正向模型：风场 + 指向 → 一帧谱
#include "Algorithm/Sim/WindField.h"        // 虚拟风场
#include "Device/Base/HandleBase.h"         // Handle<ParamT, ConnT> 连接层契约

// ============================================================
// SimCardHandle —— 虚拟采集卡的"硬件"：一只钟 + 一台采样器
//
// 真卡的硬件在累积期间自己攒谱、攒够一帧吐出来；软件不知道它此刻指向哪儿——望远镜架在云台上，那是物理的事，
// 不经任务链。虚拟卡照这个样子做（10-09 用户定）：
//   · 连接 = 把卡架到一台云台上。连接参数带两个问口：此刻的世界指向（官邸从所选云台做成，句柄不认识设备层）
//     与此刻的场景（风场 / 探测器 / 环境折减 / 种子，页面改了下一帧就按新的）。
//   · 收到累积命令后计时，到点**现问指向、现问场景、现合成一帧谱**，按真卡的载荷形制（行主序 quint16 计数）吐出
//     字节。没有指向（云台没连上 / 还没有回报）就采不了：记一条、不吐帧，这次采集由看门狗判败。
//   · 单卡测试时软件照样不知道这一帧是哪个角度下采的（consume 的 pose 为空），但谱本身是按那一刻的真实指向
//     合成的——与真卡一致。
// 线协议 SimCardWire 只在官邸、收集器与本句柄之间：POD 原样拷贝，不复刻 UDP 分包。到料时刻取本钟的时刻。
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
    static_assert(std::is_trivially_copyable_v<Command>);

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

// 场景：合成一帧所需的全部输入（累积秒数来自命令、指向来自云台，不在其列）。官邸按页面现状做成，经问口交来。
struct SimScene
{
    WindField field;
    LidarForward::Detector detector; // accumFrames 由句柄按本次累积秒数填
    double penaltyDb;
    int framesPerSec;
    unsigned seed;
};

// 连接参数：架在哪台云台上（名字——同参判断与日志只看它）+ 两个问口（句柄线程上调）。
struct SimCardParams
{
    QString mount;
    std::function<std::optional<WorldModel>()> worldPose; // 此刻的世界指向，空 = 没有
    std::function<SimScene()> scene;                      // 此刻的场景
    [[nodiscard]] bool operator==(const SimCardParams &o) const { return mount == o.mount; }
};

// 一次连接的状态：命令槽 [gate]，计时与随机源 [仅句柄线程]。
struct SimCardConn
{
    using Clock = std::chrono::steady_clock;
    explicit SimCardConn(const SimCardParams &p) : params(p) {}
    const SimCardParams params;
    std::mutex gate;
    std::condition_variable wake;
    std::optional<SimCardWire::Command> pending;
    bool stopping = false;
    bool accumulating = false;
    int accumSec = 0;
    Clock::time_point due{};
    std::mt19937 rng;               // 种子由场景给，变了就重播
    std::optional<unsigned> seeded; // 上次播下的种子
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
    [[nodiscard]] std::shared_ptr<SimCardConn> connOpen(const SimCardParams &p) override
    {
        return std::make_shared<SimCardConn>(p);
    }

    // 句柄线程的循环：没在累积就等命令；在累积就等到点或等命令。到点采一帧。停机票到则干净退出。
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
                sample(*conn, conn, sink);
            }
        }
    }

    // [句柄线程] 到点采样：现问指向与场景，合成一帧，按真卡载荷形制吐出。
    void sample(SimCardConn &c, const std::shared_ptr<SimCardConn> &self, const Sink &sink) const
    {
        const auto pose = c.params.worldPose ? c.params.worldPose() : std::nullopt;
        if (!pose || !c.params.scene)
        {
            log_.post(QStringLiteral("虚拟采集卡：云台没有指向，这一帧采不了"));
            return;
        }
        SimScene s = c.params.scene();
        if (!c.seeded || *c.seeded != s.seed)
        {
            c.rng.seed(s.seed);
            c.seeded = s.seed;
        }
        s.detector.accumFrames = c.accumSec * s.framesPerSec;
        const auto counts = LidarForward::synthesize(s.detector, s.penaltyDb, s.field, *pose, c.rng);
        QByteArray frame(static_cast<qsizetype>(counts.size()) * static_cast<qsizetype>(sizeof(quint16)), Qt::Uninitialized);
        auto *out = reinterpret_cast<quint16 *>(frame.data());
        for (std::size_t i = 0; i < counts.size(); ++i)
            out[i] = static_cast<quint16>(std::min<std::uint64_t>(counts[i], 65535));
        sink(self, frame, std::chrono::system_clock::now());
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
