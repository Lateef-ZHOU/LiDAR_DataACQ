#include "SerialRxProbe.h"
#include <string>
#include <functional>
#include "PelcoDHandle.h"
#include "../device-lifecycle/CallbackHandle.h"
#include "FakeSerialPort.h"
#include <atomic>
#include <cstdio>
#include <mutex>
#include <vector>
#include <QCoreApplication>

// 仅用于本次同步 feed 表达式；不延长 Qt 测试输入的生命周期。
static std::span<const unsigned char> rxBytes(const QByteArray &bytes)
{
    return {reinterpret_cast<const unsigned char *>(bytes.constData()), static_cast<std::size_t>(bytes.size())};
}

namespace
{
void require(bool ok, const char *what) { if (!ok) qFatal("%s", what); }
template <typename Predicate> bool until(Predicate ready, int ms = 3000)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (!ready() && std::chrono::steady_clock::now() < end) { QCoreApplication::processEvents(); QThread::msleep(1); }
    return ready();
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QByteArray a = PelcoFrame(0, 0x59, 0, 100);
    const QByteArray b = PelcoFrame(0, 0x5b, 0, 50);
    require(a == QByteArray::fromHex("ff0100590064be") && b == QByteArray::fromHex("ff01005b00328e"), "Pelco envelope changed");
    const QByteArray both = a + b;
    const RxTime origin{std::chrono::seconds(1234)};

    // 两帧之间的 13 个边界任意拆分：8192 种分片，验证帧头所在读取块的时间。
    for (unsigned mask = 0; mask < (1u << 13); ++mask)
    {
        SerialRxProbe<PelcoDHandle, PelcoFrame::Size / 2> receiver;
        std::vector<QByteArray> frames;
        std::vector<RxTime> times;
        std::array<RxTime, 2> expected{};
        const std::function<void(std::span<const unsigned char>, RxTime)> collect = [&](std::span<const unsigned char> frame, RxTime at) { frames.emplace_back(reinterpret_cast<const char *>(frame.data()), static_cast<qsizetype>(frame.size())); times.push_back(at); };
        int start = 0;
        for (int end = 1; end <= both.size(); ++end)
        {
            if (end != both.size() && !(mask & (1u << (end - 1)))) continue;
            const auto at = origin + std::chrono::milliseconds(end);
            for (int index = 0; index < 2; ++index)
                if (start <= index * 7 && index * 7 < end) expected[index] = at;
            receiver.feed(rxBytes(both.mid(start, end - start)), at, collect);
            start = end;
        }
        require(frames == std::vector<QByteArray>{a, b}, "partition lost or combined frames");
        require(times == std::vector<RxTime>{expected[0], expected[1]}, "frame timestamp did not follow its header block");
    }
    {
        SerialRxProbe<PelcoDHandle, PelcoFrame::Size / 2> receiver;
        std::vector<QByteArray> frames;
        const std::function<void(std::span<const unsigned char>, RxTime)> collect = [&](std::span<const unsigned char> frame, RxTime) { frames.emplace_back(reinterpret_cast<const char *>(frame.data()), static_cast<qsizetype>(frame.size())); };
        QByteArray bad = a; bad[6] = 0;
        receiver.feed(rxBytes(QByteArray(4096, 'x') + bad + a + b.first(3)), origin, collect);
        require(frames == std::vector<QByteArray>{a}, "noise/checksum/tail handling failed");
        receiver.feed(rxBytes(b.mid(3) + a + b), origin, collect);
        require(frames == std::vector<QByteArray>{a, b, a, b}, "tail plus burst delivery failed");
    }

    using namespace FakeSerialPort;
    reset();
    std::mutex gate;
    std::vector<QByteArray> received;
    std::atomic<bool> worker{true}, typedTime{true};
    {
        CallbackHandle<PelcoDHandle> handle([&](const QByteArray &frame, RxTime at) {
            worker = worker && QThread::currentThread() != app.thread();
            typedTime = typedTime && at != RxTime{};
            const std::lock_guard lock(gate); received.emplace_back(frame.constData(), frame.size());
        });
        const auto count = [&] { const std::lock_guard lock(gate); return received.size(); };
        QStringList logs;
        QObject::connect(&handle, &PelcoDHandle::logMessage, &app, [&](const std::string &utf8Message) { const QString text = QString::fromUtf8(utf8Message.data(), qsizetype(utf8Message.size())); logs.push_back(text); });
        require(handle.open(SerialParams{{"controlled", {}}}) && until([&] { return handle.isOpen(); }), "production Pelco open failed");
        enqueue(both);
        require(until([&] { return count() == 2; }), "production burst needs another input");
        QByteArray burst;
        for (int i = 0; i < 1000; ++i) burst += a;
        enqueue(burst);
        require(until([&] { return count() == 1002; }), "large burst lost frames at serial read boundaries");
        require(handle.send(std::vector<unsigned char>{reinterpret_cast<const unsigned char *>(a.constData() + 2),
                                                      reinterpret_cast<const unsigned char *>(a.constData() + 6)})
                && writes() == std::vector<QByteArray>{a}, "production TX envelope changed");
        const std::vector<unsigned char> invalid{'b', 'a', 'd'};
        require(!handle.send(invalid), "invalid command accepted");
        require(logs.contains("串口指令长度错误（3 字节），未发送"), "invalid TX diagnostic missing");

        const int readBefore = reads();
        enqueue(a.first(3));
        require(until([&] { return reads() > readBefore; }), "partial frame not read");
        failRead();
        require(until([&] { return opens() == 2 && handle.isOpen(); }), "production reconnect failed");
        enqueue(a.mid(3) + b);
        require(until([&] { return count() == 1003; }), "partial frame leaked across reconnect");
        handle.close();
        require(received.back() == b && worker && typedTime, "production receive contract changed");
    }
    require(livePorts() == 0 && closes() == 2, "production destructor did not release connections");
    std::puts("PASS 8192 partitions, noise, timestamp, 1000-frame burst, real Pelco RX/TX and reconnect");
}
