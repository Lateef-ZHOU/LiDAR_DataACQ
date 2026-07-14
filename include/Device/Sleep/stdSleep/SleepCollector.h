#pragma once
#include <QByteArray>
#include <QtGlobal>
#include "Device/CollectorBase.h"
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 睡眠协议词典（此处只用 decodeMs 解回传——encodeMs 取词在官邸三虚 buildCommands）

// ============================================================
// SleepCollector — 伪设备"睡眠"的收集器（本文件曾名 SleepTask.h）
//
// 2026-07-07 用户裁"删除 Task"+"参数拉模式"：SleepTask 类消亡——meta 即毫秒数（唯一
// 事实源），命令（编码等待毫秒数的一帧，SleepSession::send 解出来起截止表）与看门狗
// 由官邸 StdSleepDevice 三私有虚现场衍生。本收集器收到到点喂的一帧即完成。
// ============================================================
class SleepCollector : public CollectorBase
{
public:
    // worker 到点回传的就是实际睡眠时长（会话记下的表长），解出来物尽其用。
    [[nodiscard]] qint32 sleptMs() const
    {
        return SleepProtocol::decodeMs(static_cast<const QByteArray &>(*this));
    }

private:
    // 双流选 raw（会话到点回传的原始帧即产品，无语义解析——parseData 用默认占位空产出）。
    // 纯吸收裁决（up/down 空；exit 由基类按 checkComplete 盖章）。
    [[nodiscard]] RxRuling doFeed(const QByteArray &raw, const QByteArray & /*data*/) override
    {
        append(raw);
        return {};
    }
    [[nodiscard]] bool checkComplete() const override
    {
        return size() >= static_cast<qsizetype>(sizeof(qint32));  // 收齐一个时长即完成
    }
};
