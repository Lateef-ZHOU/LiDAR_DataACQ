#pragma once

#include <QObject>

class DAQConnection;

// ============================================================
// DAQPacketBuilder — DAQ 协议包构造
//
// 持有 DAQConnection&，构建 DAQ 协议包后通过 rawSend() 发出。
// 不负责状态栏消息（由 DAQConnection 内部处理）。
// ============================================================
class DAQPacketBuilder : public QObject {
    Q_OBJECT public:
    explicit DAQPacketBuilder(DAQConnection &connection);

    [[nodiscard]] bool sendParamsGain(quint16 gain) const;
    [[nodiscard]] bool sendParamsMaxValue(quint16 maxValue) const;
    [[nodiscard]] bool sendParamsDuration(quint16 durationSec) const;
    [[nodiscard]] bool sendRecvRequest() const;

    [[nodiscard]] static bool sendRecvRequest(const DAQConnection &connection);

private:
    DAQConnection &connection_;
};
