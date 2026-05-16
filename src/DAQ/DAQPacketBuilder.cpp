#include "DAQPacketBuilder.h"
#include "DAQConnection.h"

DAQPacketBuilder::DAQPacketBuilder(DAQConnection &connection)
    : QObject(nullptr), connection_(connection) {}

bool DAQPacketBuilder::sendParamsGain(const quint16 gain) const {
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    payload.append(static_cast<char>(0x02));
    payload.append(static_cast<char>(gain >> 8 & 0xFF));
    payload.append(static_cast<char>(gain & 0xFF));
    return connection_.rawSend(payload);
}

bool DAQPacketBuilder::sendParamsMaxValue(const quint16 maxValue) const {
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    payload.append(static_cast<char>(0x03));
    payload.append(static_cast<char>(maxValue >> 8 & 0xFF));
    payload.append(static_cast<char>(maxValue & 0xFF));
    return connection_.rawSend(payload);
}

bool DAQPacketBuilder::sendParamsDuration(const quint16 durationSec) const {
    QByteArray payload;
    payload.append(static_cast<char>(0xAA));
    // ReSharper disable once CppRedundantCastExpression
    payload.append(static_cast<char>(0x04));
    payload.append(static_cast<char>(durationSec >> 8 & 0xFF));
    payload.append(static_cast<char>(durationSec & 0xFF));
    return connection_.rawSend(payload);
}

bool DAQPacketBuilder::sendRecvRequest() const {
    return sendRecvRequest(connection_);
}

bool DAQPacketBuilder::sendRecvRequest(const DAQConnection &connection) {
    static const quint8 params0[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const quint8 params1[] = {
        0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    return connection.rawSend(QByteArray(reinterpret_cast<const char *>(params0), sizeof(params0)))
           && connection.rawSend(QByteArray(reinterpret_cast<const char *>(params1), sizeof(params1)));
}
