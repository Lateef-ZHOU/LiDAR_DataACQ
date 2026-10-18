#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <type_traits>
#include <vector>
#include <QByteArray>
#include <QEventLoop>
#include <QMetaObject>
#include <QObject>
#include <QString>
#include <QTimer>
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
//   · 架到一台云台上。连接参数带两个问口：此刻的世界指向（官邸从所选云台做成，句柄不认识设备层）与**累积窗内的
//     场景快照**（风场 / 探测器 / 环境折减 / 种子）——场景是 **const 快照**，官邸按节拍从页面现状生成一张新的、带时刻
//     追进场景史（10-13 用户定快照，10-15 用户定真累积）；采样时按窗整批取份额，每张都是某一时刻的定格。
//   · 收到累积命令后计时，到点**现问指向、向官邸要窗内的快照、每张按它覆盖的时长折成帧数各合成一次再求和**——
//     窗内风场怎么变就怎么积（真累积），按真卡的载荷形制（行主序 quint16 计数）吐出字节。指向只问到点这一次
//     （任务里累积期间云台已停稳）。没有指向（云台没连上 / 还没有回报）就采不了：开采前官邸的族口 prepare 已用同一个问口查过一次、没有指向就当场失败；
//     这里兜的是开采之后云台才断的情形——记一条、不吐帧，看门狗到时换斗重发（超时不是结局，见 RunBase.h），每个超时周期记一条，
//     直到云台有了指向或手动停止。
//   · 单卡测试时软件照样不知道这一帧是哪个角度下采的（consume 的 pose 为空），但谱本身是按那一刻的真实指向
//     合成的——与真卡一致。
// **句柄线程跑一个 Qt 事件循环**（10-13 用户定）：累积到点是一只单发 QTimer，命令经队列投到连接对象上兑现，
// 仿真算法在句柄线程上跑，不压主线程；没有互斥量与条件变量。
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

// 场景：合成一帧所需的全部输入（累积秒数来自命令、指向来自云台，不在其列）。官邸每拍按页面现状生成一张，生成即 const。
struct SimScene
{
    WindField field;
    LidarForward::Detector detector; // accumFrames 由句柄按这张在累积窗内覆盖的时长填
    double penaltyDb;
    int framesPerSec;
    unsigned seed;
};
// 场景史的一格：这张快照从 at 起生效（单调钟——量时长），到下一张的 at 为止。
struct SimSceneStamp
{
    std::chrono::steady_clock::time_point at;
    std::shared_ptr<const SimScene> scene;
};

// 连接参数：架在哪台云台上（名字——同参判断与日志只看它）+ 两个问口（句柄线程上调）。
struct SimCardParams
{
    QString mount;
    std::function<std::optional<WorldModel>()> worldPose; // 此刻的世界指向，空 = 没有
    // 最近这么长一段时间内的场景快照：按 at 升序，第一张是覆盖这段起点的那张（at 可早于起点）；空 = 没有场景。
    std::function<std::vector<SimSceneStamp>(std::chrono::steady_clock::duration)> scenes;
    [[nodiscard]] bool operator==(const SimCardParams &o) const { return mount == o.mount; }
};

// 一次连接的状态：住句柄线程的 QObject。成员全部只在句柄线程上碰（命令与停机都经队列投到这里兑现）。
class SimCardConn final : public QObject
{
public:
    explicit SimCardConn(const SimCardParams &p) : params(p) { due.setSingleShot(true); }
    const SimCardParams params;
    QTimer due;      // 累积到点（单发）
    QEventLoop loop; // connLoop 跑它；connBreak 让它退出
    int accumSec = 0;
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
    void logMessage(const QString &text) const final;

private:
    [[nodiscard]] std::shared_ptr<SimCardConn> connOpen(const SimCardParams &p) override
    {
        return std::make_shared<SimCardConn>(p);
    }

    // 句柄线程：跑事件循环直到停机；到点采一帧。到点槽捕获弱份额（连接对象持定时器，定时器持槽，强份额会成环）。
    [[nodiscard]] bool connLoop(std::shared_ptr<SimCardConn> conn, Sink sink) override
    {
        QObject::connect(&conn->due, &QTimer::timeout, conn.get(), [this, weak = std::weak_ptr(conn), sink] {
            if (const auto c = weak.lock())
                sample(c, sink);
        });
        conn->loop.exec();
        conn->due.stop();
        return true; // 只有停机会让循环退出：干净退出，不重连
    }

    // [句柄线程] 到点采样（真累积，2026-10-15 用户定）：现问指向一次；向官邸要累积窗 [now − T, now] 内的场景快照，
    // 每张按它在窗内覆盖的时长折成帧数（N_i，四舍五入；不足一帧的张跳过）各合成一次，逐频点求和——窗内风场怎么变就
    // 怎么积，定常时与 N × 单帧谱完全相同；各张的噪声按各自的 N_i，总和超计数上限顶满（16 位饱和）。种子看最新那张。
    void sample(const std::shared_ptr<SimCardConn> &c, const Sink &sink) const
    {
        using Clock = std::chrono::steady_clock;
        const Clock::time_point now = Clock::now();
        const Clock::duration window = std::chrono::seconds(c->accumSec);
        const auto pose = c->params.worldPose ? c->params.worldPose() : std::nullopt;
        const auto stamps = c->params.scenes ? c->params.scenes(window) : std::vector<SimSceneStamp>{};
        if (!pose)
        {
            Q_EMIT logMessage(QStringLiteral("虚拟采集卡：云台没有指向，这一帧采不了"));
            return;
        }
        if (stamps.empty())
        {
            Q_EMIT logMessage(QStringLiteral("虚拟采集卡：没有场景，这一帧采不了"));
            return;
        }
        const SimScene &newest = *stamps.back().scene;
        if (!c->seeded || *c->seeded != newest.seed)
        {
            c->rng.seed(newest.seed);
            c->seeded = newest.seed;
        }
        const Clock::time_point begin = now - window;
        std::vector<std::uint64_t> sum;
        for (std::size_t i = 0; i < stamps.size(); ++i)
        {
            const Clock::time_point from = std::max(stamps[i].at, begin);
            const Clock::time_point to = i + 1 < stamps.size() ? std::min(stamps[i + 1].at, now) : now;
            const double secs = std::chrono::duration<double>(to - from).count();
            const int frames = static_cast<int>(std::lround(secs * stamps[i].scene->framesPerSec));
            if (frames <= 0)
                continue;
            LidarForward::Detector det = stamps[i].scene->detector;
            det.accumFrames = frames;
            det.maxCounts = 1e12; // 各张不单独顶满，总和才顶满
            const auto part = LidarForward::synthesize(det, stamps[i].scene->penaltyDb, stamps[i].scene->field, *pose, c->rng);
            if (sum.empty())
                sum = part;
            else
                for (std::size_t k = 0; k < sum.size(); ++k)
                    sum[k] += part[k];
        }
        if (sum.empty())
        {
            Q_EMIT logMessage(QStringLiteral("虚拟采集卡：累积窗不足一帧，这一帧采不了"));
            return;
        }
        const auto cap = static_cast<std::uint64_t>(newest.detector.maxCounts);
        QByteArray frame(static_cast<qsizetype>(sum.size()) * static_cast<qsizetype>(sizeof(quint16)), Qt::Uninitialized);
        auto *out = reinterpret_cast<quint16 *>(frame.data());
        for (std::size_t i = 0; i < sum.size(); ++i)
            out[i] = static_cast<quint16>(std::min<std::uint64_t>(std::min(sum[i], cap), 65535));
        sink(c, frame, std::chrono::system_clock::now());
    }

    // 队列投到句柄线程：事件循环还没起来也不丢（排在线程队列里，exec 一开始就处理）。
    void connBreak(std::shared_ptr<SimCardConn> h) const final
    {
        if (!h)
            return;
        QMetaObject::invokeMethod(h.get(), [h] { h->loop.quit(); }, Qt::QueuedConnection);
    }

    [[nodiscard]] bool connSend(std::shared_ptr<SimCardConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            Q_EMIT logMessage("设备未连接，无法发送数据");
            return false;
        }
        const auto cmd = SimCardWire::decode<SimCardWire::Command>(data);
        if (!cmd)
            return false; // 不是本线协议的命令：拒发
        QMetaObject::invokeMethod(
            h.get(),
            [h, c = *cmd] {
                if (c.kind == SimCardWire::Command::Accumulate)
                {
                    h->accumSec = c.accumSec;
                    h->due.start(c.accumSec * 1000); // 一条命令一帧；再来一条就重新计时
                }
                else
                    h->due.stop();
            },
            Qt::QueuedConnection);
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
