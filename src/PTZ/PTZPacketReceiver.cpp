#include "PTZPacketReceiver.h"
#include "PTZConnection.h"
#include "PTZStaticToolkit.h"

PTZPacketReceiver::PTZPacketReceiver(PTZConnection &connection, QObject *parent)
    : QObject(parent), connection_(connection) {
    connect(&connection_, &PTZConnection::frameReceived, this, &PTZPacketReceiver::onFrameReceived);
}

void PTZPacketReceiver::setAngleTarget(const double longitude, const double latitude) {
    targetLongitude_ = longitude;
    targetLatitude_ = latitude;
    runState_.store(RunState::AngleRunning, std::memory_order_release);
}

void PTZPacketReceiver::setDirecRun() {
    runState_.store(RunState::DirecRunning, std::memory_order_release);
}

void PTZPacketReceiver::stopRun() {
    runState_.store(RunState::Stop, std::memory_order_release);
}

void PTZPacketReceiver::onFrameReceived(const QByteArray &frame) {
    switch (static_cast<quint8>(frame[3])) {
        case 0x59:
            lastLongitude_ = realLongitude_;
            realLongitude_ = PTZStaticToolkit::Code2Longitude(qFromBigEndian<quint16>(frame.constData() + 4));
            break;
        case 0x5b:
            lastLatitude_ = realLatitude_;
            realLatitude_ = PTZStaticToolkit::Code2Latitude(qFromBigEndian<quint16>(frame.constData() + 4));
            break;
        default: return;
    }

    emit positionUpdated(realLongitude_, realLatitude_);
    if (runState_.load(std::memory_order_acquire) != RunState::AngleRunning) return;

    static constexpr double kRobustAngle = AppConfig::PTZMotor::robustAngle;
    const bool isStatic = realLongitude_ == lastLongitude_ && realLatitude_ == lastLatitude_;
    const bool isLongitudeArrived = realLongitude_ < targetLongitude_ + kRobustAngle
                                    && realLongitude_ > targetLongitude_ - kRobustAngle;
    const bool isLatitudeArrived = realLatitude_ < targetLatitude_ + kRobustAngle
                                   && realLatitude_ > targetLatitude_ - kRobustAngle;
    if (!isStatic || !isLongitudeArrived || !isLatitudeArrived) return;

    runState_.store(RunState::Stop, std::memory_order_release);
    emit angleRunFinished(realLongitude_, realLatitude_);
}
