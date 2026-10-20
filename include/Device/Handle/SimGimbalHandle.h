#pragma once
#include <chrono>
#include <cstring>
#include <memory>
#include <optional>
#include <type_traits>
#include <QByteArray>
#include <QEventLoop>
#include <QMetaObject>
#include <QObject>
#include <QTimer>

#include "Algorithm/Sim/GimbalMotion.h" // 电机：两轴匀速趋近的运动模型
#include "Device/Base/HandleBase.h"      // Handle<ParamT, ConnT> 连接层契约

// ============================================================
// SimGimbalHandle —— 虚拟云台的"电机 + 收发机"：命令字节进、位形字节出
//
// 连接层的一员，与 PcapHandle / SerialHandle 同契约（继承 Handle 模板是 HandleLike 的硬要求）。
// **句柄线程跑一个 Qt 事件循环**（10-13 用户定：虚拟设备的线程用事件循环实现，方便）：
//   · connOpen 在句柄线程里造连接对象（一个 QObject，亲和即句柄线程），电机、节拍定时器、事件循环都在它身上；
//   · connLoop 起节拍、跑事件循环：每拍按真实流逝时间推进电机、回报位形；
//   · connSend（主线程来）把命令经队列投到连接对象上，在句柄线程兑现——电机只听最新一条；connBreak 同路投"退出"。
//   没有互斥量与条件变量：连接对象的成员只在句柄线程上碰。
//   · 线协议 SimGimbalWire 只在官邸与本句柄之间：POD 原样拷贝，不是 Pelco-D、不复刻任何厂家报文，**形制照 Pelco-D**
//     （10-13 用户定）：定位命令只带目标，限速另有速度命令（滑块改了即下发；连接参数带初值），停机 = 目标置空。
// 不认识设备层：电机的物理住 Algorithm/Sim，起始位形与节拍从连接参数进。回报的到料时刻取本钟的时刻，
// 仍是"收集器盖章"那一处时间来源。
// ============================================================
namespace SimGimbalWire
{
    struct Command
    {
        enum Kind : int
        {
            GoTo,     // 去目标位形（pan / tilt）
            Stop,     // 停：目标置空，原地不动
            SetSpeed, // 改两轴限速（limits）
        };
        Kind kind;
        double pan;
        double tilt;
        MotionLimits limits;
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

// 连接参数：电机出生在哪个位形、多久回报一次、出生时的限速。
// **限速不进同参判断**：它是电机的运行态（此后由速度命令改），只是借连接参数把初值带进句柄线程；拿它比较会让
// "改了速度再点连接"变成重连、电机被送回出生位形。
struct SimGimbalParams
{
    double startPan = 0.0;
    double startTilt = 0.0;
    std::chrono::milliseconds tick{20};
    MotionLimits limits{0.0, 0.0};
    [[nodiscard]] bool operator==(const SimGimbalParams &o) const
    {
        return startPan == o.startPan && startTilt == o.startTilt && tick == o.tick;
    }
};

// 一次连接的状态：住句柄线程的 QObject。成员全部只在句柄线程上碰（命令与停机都经队列投到这里兑现）。
class SimGimbalConn final : public QObject
{
public:
    explicit SimGimbalConn(const SimGimbalParams &p) : motor(PanTiltModel(p.startPan, p.startTilt), p.limits), tick(p.tick) {}
    GimbalMotion motor;
    const std::chrono::milliseconds tick;
    QTimer timer;                                // 节拍
    QEventLoop loop;                             // connLoop 跑它；connBreak 让它退出
    std::chrono::steady_clock::time_point last{}; // 上一拍时刻：电机按真实流逝推进，不假定定时器准点
};

class SimGimbalHandle final : public Handle<SimGimbalParams, SimGimbalConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（同 PcapHandle）
public:
    using Handle::Handle;
    ~SimGimbalHandle() override { stop(); }
Q_SIGNALS:
    void connectionChanged(bool connected) override;
    void logMessage(const QString &text) const final;

private:
    [[nodiscard]] std::shared_ptr<SimGimbalConn> connOpen(const SimGimbalParams &p) override
    {
        return std::make_shared<SimGimbalConn>(p);
    }

    // 句柄线程：起节拍、跑事件循环直到停机。节拍槽捕获弱份额（连接对象持定时器，定时器持槽，强份额会成环）。
    [[nodiscard]] bool connLoop(std::shared_ptr<SimGimbalConn> conn, Sink sink) override
    {
        conn->last = std::chrono::steady_clock::now();
        QObject::connect(&conn->timer, &QTimer::timeout, conn.get(), [weak = std::weak_ptr(conn), sink] {
            const auto c = weak.lock();
            if (!c)
                return;
            const auto now = std::chrono::steady_clock::now();
            c->motor.step(std::chrono::duration<double>(now - c->last).count());
            c->last = now;
            const PanTiltModel &p = c->motor.pose();
            sink(c, SimGimbalWire::encode(SimGimbalWire::Report{p.pan(), p.tilt()}), std::chrono::system_clock::now());
        });
        conn->timer.start(conn->tick);
        conn->loop.exec();
        conn->timer.stop();
        return true; // 只有停机会让循环退出：干净退出，不重连
    }

    // 队列投到句柄线程：事件循环还没起来也不丢（排在线程队列里，exec 一开始就处理）。
    void connBreak(std::shared_ptr<SimGimbalConn> h) const final
    {
        if (!h)
            return;
        QMetaObject::invokeMethod(h.get(), [h] { h->loop.quit(); }, Qt::QueuedConnection);
    }

    [[nodiscard]] bool connSend(std::shared_ptr<SimGimbalConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            Q_EMIT logMessage("设备未连接，无法发送数据");
            return false;
        }
        const auto cmd = SimGimbalWire::decode<SimGimbalWire::Command>(data);
        if (!cmd)
        {
            Q_EMIT logMessage(QStringLiteral("虚拟云台指令格式错误，未发送"));
            return false;
        }
        const bool queued = QMetaObject::invokeMethod(
            h.get(),
            [h, c = *cmd] {
                switch (c.kind)
                {
                case SimGimbalWire::Command::GoTo:
                    h->motor.aim(PanTiltModel(c.pan, c.tilt));
                    break;
                case SimGimbalWire::Command::Stop:
                    h->motor.halt();
                    break;
                case SimGimbalWire::Command::SetSpeed:
                    h->motor.setLimits(c.limits);
                    break;
                }
            },
            Qt::QueuedConnection);
        if (!queued)
            Q_EMIT logMessage(QStringLiteral("虚拟云台指令投递失败"));
        return queued;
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
