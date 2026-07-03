#pragma once
#include <cstring>
#include <QByteArray>
#include <QtGlobal>

// ============================================================
// SleepWire — 伪设备"睡眠"的命令线格式（Task 层持有）
//
// 把"等待毫秒数"编进命令字节：SleepTask 编码下发、SleepHandle 解码起表共用。它是命令载荷格式（无传输
// 帧），故归 Task 层（与 DAQ 把包内部结构归 DAQTask 同理）；SleepHandle 作为会话方解码时引用本头。
// 负数 = 撤表。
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
