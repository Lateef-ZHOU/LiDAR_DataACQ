#pragma once
#include <cstring>
#include <QByteArray>
#include <QtGlobal>

// ============================================================
// SleepWire — 伪设备"睡眠"的命令线格式
//
// 把"等待毫秒数"编进命令字节，供 SleepTask（编码下发）与 SleepHandle
// （解码起表）共用。放在 Protocol/ 这一中立层，避免 Task 反向依赖 Handle。
// 类比 PelcoD（云台串口协议）/ DAQNet（数采网络协议），只是它面向的是一个
// 软件伪设备。负数 = 撤表。
// ============================================================
namespace SleepWire
{
    inline constexpr qint32 kDisarm = -1;

    inline QByteArray encodeMs(qint32 ms)
    {
        return {reinterpret_cast<const char *>(&ms), static_cast<qsizetype>(sizeof(ms))};
    }
    inline qint32 decodeMs(const QByteArray &b)
    {
        if (b.size() < static_cast<qsizetype>(sizeof(qint32)))
            return kDisarm;
        qint32 ms;
        std::memcpy(&ms, b.constData(), sizeof(ms));
        return ms;
    }
} // namespace SleepWire
