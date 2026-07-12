#pragma once
#include <cstring>
#include <QByteArray>
#include <QtGlobal>
#include "Device/ProtocolBase.h"

// ============================================================
// TODO(通路重划 2026-07-12)：identity 处理器半边（feed/wrap + Protocol<SleepParams> 基座）已被
// Session 解除挂载、无调用者——待删；**词典半边（encodeMs/decodeMs/kDisarm）与 SleepParams
// 全数存活**（SleepSession/SleepCollector/官邸取词），届时本类退化为纯词典（基座摘除）。
// ============================================================

// ============================================================
// SleepProtocol — 伪设备"睡眠"的协议全典（identity 处理器 + 词典，一体）
//
// 对表真实设备：等价 SerialProtocol 之于 GMB——协议词典骑在协议处理器上，随设备族住 Device/Sleep/。
// 伪设备没有传输层、没有成帧没有校验，词典（毫秒数 ↔ 字节）即整个协议栈，故处理器两向皆 identity：
//   · feed：到点回传的时长字节原样 Accept 上抛（SleepCollector 解码物尽其用）；
//   · wrap：命令 payload 无信封可上，原样落 doSend（会话解码起表——会话即"硬件"）。
// 本类同时是处理器族的 identity 元素（原 TransparentProcessor 已并入——它唯一的用户就是本会话；
// 将来若出现第二个无线协议会话，再把 identity 半边拆回通用 Transparent）。
// 词汇：qint32 毫秒数原样四字节；负数 = 撤表（kDisarm）。
// ============================================================

// ── 参数：伪设备无真实参数，空结构占位（HandleBase 需要 ParamType；Protocol<ParamT> 契约
//    签名需要它，随协议全典同住——Sleep 族无 Info 文件可去）──
struct SleepParams
{
    bool operator==(const SleepParams &) const { return true; }
    bool operator!=(const SleepParams &) const { return false; }
};

class SleepProtocol final : public Protocol<SleepParams>
{
public:
    // ── identity 处理器半边（无成帧无信封；零数据成员=无状态自证，契约形参不具名）──
    [[nodiscard]] Processed feed(const QByteArray &raw, const SleepParams &) override { return accept(raw); }
    [[nodiscard]] QByteArray wrap(const QByteArray &payload, const SleepParams &) const override { return payload; }

    // ── 词典半边（官邸工厂/SleepDevice 取词下发、SleepSession 与 SleepCollector 解码）──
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
