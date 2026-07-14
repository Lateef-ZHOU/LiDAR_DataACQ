#pragma once
#include <cstring>
#include <QByteArray>
#include <QtGlobal>

// ============================================================
// SleepProtocol — 伪设备"睡眠"的**纯词典**（毫秒数 ↔ 字节）
//
// 2026-07-14 随通路重划收官退化至此：identity 处理器半边（feed/wrap + Protocol<SleepParams>
// 基座）随协议家族处决——到点帧本就原样上抛（SleepHandle sink 直通即终态）、命令无信封可上
// （send 直通即终态），identity 在新通路里连形式都不剩。SleepParams 随"参数各归宿主类之前"
// 判例迁 SleepDevice.h（SleepSession 前）。
// 词典即 Sleep 族的全部协议：qint32 毫秒数原样四字节；负数 = 撤表（kDisarm）。消费者 =
// SleepSession（loop 到点编码 / send 解码起撤表）、官邸 StdSleepDevice 与 SleepDevice
// （取词下发 / 停机命令；到点帧解码按需——SleepCollector 已随删减令处决）。
// ============================================================
class SleepProtocol final
{
public:
    static constexpr qint32 kDisarm = -1;

    [[nodiscard]] static QByteArray encodeMs(qint32 ms)
    {
        return {reinterpret_cast<const char *>(&ms), static_cast<qsizetype>(sizeof(ms))};
    }

    [[nodiscard]] static qint32 decodeMs(const QByteArray &b)
    {
        if (b.size() < static_cast<qsizetype>(sizeof(qint32)))
            return kDisarm;
        qint32 ms;
        std::memcpy(&ms, b.constData(), sizeof(ms));
        return ms;
    }
};
