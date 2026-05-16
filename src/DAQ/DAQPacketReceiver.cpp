#include "DAQPacketReceiver.h"
#include "DAQConnection.h"
#include "DAQPacketBuilder.h"

DAQPacketReceiver::DAQPacketReceiver(DAQConnection &connection, QObject *parent) : QObject(parent),
                                                                                   connection_(connection) {
    receiveTimer_.setSingleShot(true);
    connect(&connection_, &DAQConnection::udpPacketReceived, this, &DAQPacketReceiver::onUdpPacket);
    connect(&receiveTimer_, &QTimer::timeout, this, &DAQPacketReceiver::restartReceive);
    connect(this, &DAQPacketReceiver::oneSPECReceived, this, &DAQPacketReceiver::onSpecReceived);
}

DAQPacketReceiver::~DAQPacketReceiver() = default;

bool DAQPacketReceiver::startReceiveTRY() const {
    return receiveFlag_.load(std::memory_order_acquire) == ReceiveFlag::None;
}

bool DAQPacketReceiver::startReceive(const bool isLoop, const bool saveDataFlag, const int durationSec,
                                     const QString &sessionName, const QDateTime &sessionTime, const double longitude,
                                     const double latitude) {
    if (!startReceiveTRY()) return false;
    cachedSaveDataFlag_ = saveDataFlag;
    cachedDurationSec_ = durationSec;
    cachedSessionName_ = sessionName;
    cachedSessionTime_ = sessionTime;
    cachedLongitude_ = longitude;
    cachedLatitude_ = latitude;
    packetOfBuffer_ = 0;
    receiveFlag_.store(isLoop ? ReceiveFlag::Always : ReceiveFlag::OneShot, std::memory_order_release);
    if (!DAQPacketBuilder::sendRecvRequest(connection_)) return false;
    receiveTimer_.setInterval((durationSec + 2) * 1000);
    receiveTimer_.start();
    return true;
}

void DAQPacketReceiver::stopReceive() {
    receiveTimer_.stop();
    receiveFlag_.store(ReceiveFlag::None, std::memory_order_release);
}

bool DAQPacketReceiver::restartReceiveTRY() const {
    return receiveFlag_.load(std::memory_order_acquire) != ReceiveFlag::None;
}

void DAQPacketReceiver::restartReceive() {
    if (!restartReceiveTRY()) return;
    packetOfBuffer_ = 0;
    [[maybe_unused]] const bool sendOk = DAQPacketBuilder::sendRecvRequest(connection_);
    receiveTimer_.start();
}

void DAQPacketReceiver::onSpecReceived() {
    switch (receiveFlag_.load(std::memory_order_acquire)) {
        case ReceiveFlag::None: break;
        case ReceiveFlag::OneShot: stopReceive();
            emit receiveFinished();
            break;
        case ReceiveFlag::Always: restartReceive();
            break;
    }
}

void DAQPacketReceiver::onUdpPacket(const std::shared_ptr<const QByteArray> data) {
    using namespace AppConfig::UDPPacketConfig;
    if (receiveFlag_.load(std::memory_order_acquire) == ReceiveFlag::None) return;
    if (data->size() != udpPacketByte) {
        emit specFrameReceived(static_cast<int>(specID_), false);
        return;
    }
    const std::size_t offset = packetOfBuffer_ * udpPacketByte;
    std::memcpy(specBuffer_ + offset, data->constData(), data->size());
    ++packetOfBuffer_;
    if (packetOfBuffer_ < allSpecPacket) { return; }
    packetOfBuffer_ = 0;
    emit specFrameReceived(static_cast<int>(specID_++), true);
    const QDateTime specTime = QDateTime::currentDateTime();
    const auto frame = std::make_shared<const QByteArray>(reinterpret_cast<const char *>(specBuffer_),
                                                          static_cast<int>(allSpecByte));
    emit oneSPECReceived(frame, cachedSaveDataFlag_, cachedSessionName_, cachedSessionTime_, specTime, cachedLongitude_,
                         cachedLatitude_);
}
