#pragma once
#include <cmath>
#include <numeric>
#include <optional>
#include <QByteArray>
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
// 接收：tryExtractFrame(QByteArray&)
//   串口字节流入口：找 sync → 凑帧 → 头+尾原子校验 → 提字段
// ============================================================
namespace PelcoD
{
    // ── 帧常量 ──────────────────────────────────────────
    constexpr int FrameSize = 7;
    constexpr quint8 SyncByte = 0xff;
    constexpr quint8 TypeLongitude = 0x59;  // 回包类型：经度
    constexpr quint8 TypeLatitude  = 0x5b;  // 回包类型：纬度

    enum Direction : quint8
    {
        Up = 0x08, RightUp = 0x0a, Right = 0x02, RightDown = 0x12,
        Down = 0x10, LeftDown = 0x14, Left = 0x04, LeftUp = 0x0c
    };

    // ── 7 字节帧 + 校验（发送侧）────────────────────────
    [[nodiscard]] inline QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, 0x00, cmd1, cmd2, d1, d2};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

    // ── 接收帧（解析结果）───────────────────────────────
    struct ExtractedFrame
    {
        quint8 type;
        quint16 code;  // big-endian payload，由 type 决定语义
    };

    // 从字节流头部尝试解出一个有效帧。
    //   找 SyncByte → 凑齐 FrameSize → 头+尾原子校验 → 提字段
    //   成功推进 7 / 失败推进 1（嵌入的下一个 SyncByte 不会丢）
    [[nodiscard]] inline std::optional<ExtractedFrame> tryExtractFrame(QByteArray &buffer)
    {
        while (buffer.size() >= FrameSize)
        {
            const int start = buffer.indexOf(static_cast<char>(SyncByte));
            if (start < 0)
            {
                buffer.clear();
                return std::nullopt;
            }
            if (start > 0)
                buffer.remove(0, start);
            if (buffer.size() < FrameSize)
                return std::nullopt;
            const auto *p = reinterpret_cast<const unsigned char *>(buffer.constData());
            const auto sum = std::accumulate(p + 1, p + 6, 0u) & 0xff;
            if (p[0] == SyncByte && p[6] == sum)
            {
                ExtractedFrame frame{p[3], qFromBigEndian<quint16>(p + 4)};
                buffer.remove(0, FrameSize);
                return frame;
            }
            buffer.remove(0, 1);  // 校验失败，跳过此 sync byte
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
        if (latitude < -18000) latitude += 36000;
        else if (latitude >= 18000) latitude -= 36000;
        return latitude / 100.0;
    }
}
