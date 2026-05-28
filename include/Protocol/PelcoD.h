#pragma once
#include <cmath>
#include <numeric>
#include <QByteArray>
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
// ============================================================
namespace PelcoD
{
    enum Direction : quint8
    {
        Up = 0x08, RightUp = 0x0a, Right = 0x02, RightDown = 0x12,
        Down = 0x10, LeftDown = 0x14, Left = 0x04, LeftUp = 0x0c
    };

    // ── 7 字节帧 + 校验 ─────────────────────────────────
    [[nodiscard]] inline QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[7] = {0xff, 0x01, 0x00, cmd1, cmd2, d1, d2};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), 7};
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
