#pragma once
#include <cmath>
#include <numeric>
#include <optional>
#include <QByteArray>
#include <QIODevice>
#include <QtEndian>
#include <QtGlobal>

// ============================================================
// PelcoD — Pelco-D 协议层（framing 原语）
//
// 只放外部规范定义的、不会随设备变的东西：
//   · 7 字节帧结构 + 校验和
//   · 角度⇄编码转换
//   · 标准方向码
//
// 具体命令字节（如 0x4b/0x51/0x53 等）属于"设备指令层"，
// 由 PTZTask / SerialDevice 各自持有。
//
// ── 接收侧两层 API ─────────────────────────────────────
//   tryExtractFrame(QIODevice*)  ← 层 1：成帧 + 完整性校验
//                                  从字节流找 sync → 凑帧 → 校验
//                                  返回合法的 7 字节原始帧
//   parseFields(7字节)           ← 层 2：字段语义提取
//                                  假定输入已通过 framing 校验
//                                  纯函数，返回 {type, code}
//
// 跟 DAQNet 的 readEtherType / extractARPSender 对仗：
// 两个协议都是 "framing 层 + field extraction 层" 的二段式。
// ============================================================
namespace PelcoD
{
    // ── 帧常量 ──────────────────────────────────────────
    constexpr int FrameSize = 7;
    constexpr quint8 SyncByte = 0xff;

    enum class FrameType : quint8
    {
        Longitude = 0x59,
        Latitude = 0x5b,
    };

    enum Direction : quint8
    {
        Up = 0x08,
        RightUp = 0x0a,
        Right = 0x02,
        RightDown = 0x12,
        Down = 0x10,
        LeftDown = 0x14,
        Left = 0x04,
        LeftUp = 0x0c,
        Stop = 0x00   // 九宫格中心键，复用 buildStop 帧
    };
    [[nodiscard]] inline QString directionToString(Direction dir)
    {
        switch (dir)
        {
        case Up: return "上";
        case RightUp: return "右上";
        case Right: return "右";
        case RightDown: return "右下";
        case Down: return "下";
        case LeftDown: return "左下";
        case Left: return "左";
        case LeftUp: return "左上";
        case Stop: return "停止";
        default:return QString::asprintf("未知方向(0x%02x)", dir);
        }
        return {};
    }

    // ── 7 字节帧 + 校验（发送侧）────────────────────────
    //   帧结构：FF 01 cmd1 cmd2 d1 d2 sum（地址固定 0x01；
    //   sum = (0x01 + cmd1 + cmd2 + d1 + d2) & 0xff，写入 byte6）。
    [[nodiscard]] inline QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

    // ── 接收帧（字段解析结果）───────────────────────────
    struct ExtractedFrame
    {
        FrameType type;
        quint16 code; // big-endian payload，由 type 决定语义
    };

    // ── 层 2：字段语义提取（纯函数）─────────────────────
    //   假定输入是已通过 framing 校验的 7 字节帧；无副作用。
    //   replay / 测试 fixture / 网口（如未来 Pelco over UDP）可直接调。
    [[nodiscard]] inline ExtractedFrame parseFields(const QByteArray &frame)
    {
        const auto *p = reinterpret_cast<const unsigned char *>(frame.constData());
        return {static_cast<FrameType>(p[3]), qFromBigEndian<quint16>(p + 4)};
    }

    // ── 层 1：成帧 + 完整性校验（消耗字节流）────────────
    //   从 QIODevice 找 sync → peek 余下 6 字节 → 校验和
    //   成功：消费 7 字节，返回合法 7 字节原始帧（NRVO 优化）
    //   失败：消费跳过坏 sync，下轮接着扫
    //   数据不足：保留未消费字节，返回 nullopt 等下次 readyRead
    //
    //   实现：read(1) 扫 sync 比 peek(7) + skip 省 6 倍内存拷贝；
    //         成帧通过后 peek(6) + skip(6)，避免把数据吃了又退回。
    [[nodiscard]] inline std::optional<QByteArray> tryExtractFrame(QIODevice *dev)
    {
        if (dev->bytesAvailable() < FrameSize)
            return std::nullopt; // 数据不够，连 buffer 都不必构造
        QByteArray buffer(FrameSize, Qt::Uninitialized);
        while (dev->bytesAvailable() >= FrameSize)
        {
            if (dev->read(buffer.data(), 1) != 1)
                return std::nullopt;
            if (static_cast<quint8>(buffer[0]) != SyncByte)
                continue;
            if (dev->peek(buffer.data() + 1, FrameSize - 1) != FrameSize - 1)
                return std::nullopt;
            const auto *p = reinterpret_cast<const unsigned char *>(buffer.constData());
            const auto sum = std::accumulate(p + 1, p + 6, 0u) & 0xff;
            if (p[6] != sum)
                continue;
            dev->skip(FrameSize - 1);
            return buffer;
        }
        return std::nullopt;
    }

    // ── 角度 ⇄ 设备码 ───────────────────────────────────
    [[nodiscard]] inline quint16 Longitude2Code(const double longitude)
    {
        return static_cast<quint16>(std::lround(longitude * 100.0)) % 36000;
    }
    [[nodiscard]] inline quint16 Latitude2Code(const double latitude)
    {
        return 36000 - static_cast<quint16>(std::lround(latitude * 100.0)) % 36000;
    }
    [[nodiscard]] inline double Code2Longitude(const quint16 code)
    {
        return code % 36000 / 100.0;
    }
    [[nodiscard]] inline double Code2Latitude(const quint16 code)
    {
        int latitude = 36000 - static_cast<int>(code);
        if (latitude < -18000)
            latitude += 36000;
        else if (latitude >= 18000)
            latitude -= 36000;
        return latitude / 100.0;
    }
}
