#include <LaserDeviceT.h>
#include <LaserHandle.h>

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QTimer>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <unistd.h>

namespace {
using namespace Rayshining;
using Phase = HandleCore::ResourcePhase;
constexpr auto Seed = Module::Seed;
const QList<Register> widths{Register::Width0, Register::Width1, Register::Width2,
                             Register::Width3, Register::Width4, Register::Width5};
const QList<Register> serialWords{Register::Serial1, Register::Serial2, Register::Serial3, Register::Serial4};
const QList<Register> modelWords{Register::Model1, Register::Model2, Register::Model3};
const QList<Register> status{Register::Emission, Register::Frequency, Register::Power,
                             Register::WidthIndex, Register::ControlMode, Register::Alarms};
const QList<Register> measurements{Register::LaserTemperature, Register::McuTemperature, Register::PA1Current,
    Register::PA2Current, Register::PA3Current, Register::Voltage, Register::SDCurrent, Register::PztOffset};

QString key(Register address)
{
    return QString::number(static_cast<quint32>(address));
}

void publish(const QJsonObject &message)
{
    const auto json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void log(const QString &message)
{
    publish({{"type", "log"}, {"message", message}});
}

class BoardLaser final : public LaserDeviceT<LaserHandle>
{
    using Base = LaserDeviceT<LaserHandle>;
public:
    explicit BoardLaser(QString port) : Base("RS-1550-300-MINI", nullptr), port_(std::move(port)),
                                      input_(STDIN_FILENO, QSocketNotifier::Read)
    {
        poll_.setInterval(500);
        QObject::connect(&poll_, &QTimer::timeout, this, [this] {
            readRegisters(Seed, activeWidth(), measurements + status);
        });
        QObject::connect(this, &LaserHandle::connectionChanged, this, [this](Phase phase) {
            switch (phase) {
            case Phase::AboutToAcquire:
                publishState("connecting");
                break;
            case Phase::Acquired:
                if (!isOpen()) return;
                received_ = {};
                publishState("online");
                readRegisters(Seed, 0, widths + modelWords + serialWords + measurements + status);
                poll_.start();
                break;
            case Phase::AboutToRelease:
                poll_.stop();
                break;
            case Phase::Released:
                if (isOpen()) return;
                poll_.stop();
                received_ = {};
                publishState("offline");
                break;
            }
        });
        QObject::connect(this, &LaserHandle::logMessage, this,
            [](const std::string &message) { log(QString::fromStdString(message)); });
        QObject::connect(&input_, &QSocketNotifier::activated, this, &BoardLaser::readCommands);
    }

    ~BoardLaser() override { PreDestruction(); }

    bool start()
    {
        if (port_.isEmpty()) {
            log(QStringLiteral("激光串口不存在"));
            return false;
        }
        return LaserHandle::open(LaserHandle::parameters(port_.toLocal8Bit().toStdString()));
    }

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<BoardLaser, decltype(&BoardLaser::PreDestruction), HandleBase, DeviceBase>);
        Base::PreDestruction();
    }

    void lockChanged(Phase) override {}

    void replyReady(RxTime, const Reply &reply) override
    {
        if (reply.module != Seed) return;
        switch (reply.command) {
        case Command::ReadReply: {
            const auto fields = reply.values();
            bool changed = false;
            for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
                if (received_.value(it.key()) == it.value()) continue;
                received_.insert(it.key(), it.value());
                changed = true;
            }
            if (changed) publishState("online");
            break;
        }
        case Command::EmitReply:
        case Command::StopReply:
            readRegisters(Seed, reply.widthIndex, status);
            break;
        case Command::ModeReply:
            readRegisters(Seed, 0, {Register::ControlMode});
            break;
        default:
            break;
        }
    }

    void telemetryReady(RxTime at, Module module, const QVariantMap &values) override
    {
        if (module != Seed) return;
        const qint64 millis = std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();
        publish({{"type", "sample"}, {"time", millis}, {"values", QJsonObject::fromVariantMap(values)}});
    }

    int activeWidth() const
    {
        return received_.value(key(Register::WidthIndex)).toInt();
    }

    int widthNs(int index) const
    {
        if (index < 0 || index >= widths.size()) return 0;
        const auto fields = received_.value(key(widths[index])).toMap();
        return fields.value("selectable").toBool() ? fields.value("value").toInt() : 0;
    }

    QJsonValue identity(const QList<Register> &addresses) const
    {
        QString result;
        for (auto address : addresses) {
            const auto value = received_.value(key(address));
            if (!value.isValid()) return QJsonValue::Null;
            result += value.toString();
        }
        return result.remove(QChar::Null).trimmed();
    }

    void publishState(const char *phase) const
    {
        const auto mode = received_.value(key(Register::ControlMode));
        const auto power = received_.value(key(Register::Power));
        const auto valueOf = [this](Register address) {
            return QJsonValue::fromVariant(received_.value(key(address)));
        };
        QJsonArray options;
        for (int index = 0; index < widths.size(); ++index) {
            const auto ns = widthNs(index);
            if (ns > 0) options.append(QJsonObject{{"index", index}, {"ns", ns}});
        }
        const QJsonObject reports{{"model", identity(modelWords)}, {"serial", identity(serialWords)},
            {"emission", valueOf(Register::Emission)}, {"frequencyKhz", valueOf(Register::Frequency)},
            {"widthIndex", valueOf(Register::WidthIndex)}, {"alarms", valueOf(Register::Alarms)},
            {"internal", mode.isValid() ? QJsonValue((mode.toUInt() & 0x0400u) != 0) : QJsonValue::Null},
            {"powerPercent", power.isValid() ? QJsonValue(power.toDouble() * 100.0 / 255.0) : QJsonValue::Null}};
        publish({{"type", "state"}, {"phase", phase}, {"port", port_}, {"reports", reports}, {"widths", options}});
    }

    void apply(const QJsonObject &command)
    {
        if (!isOpen()) {
            log(QStringLiteral("请在总控连接激光"));
            return;
        }

        const auto action = command.value("type").toString();
        bool accepted;
        QString message;
        if (action == "refreshWidths") {
            accepted = readRegisters(Seed, activeWidth(), widths);
            message = QStringLiteral("脉宽查询已发送");
        } else if (action == "emit") {
            const auto index = command.value("widthIndex").toInt(-1);
            const auto frequency = command.value("frequencyKhz").toInt(-1);
            const auto power = command.value("powerPercent").toInt(-1);
            const auto ns = widthNs(index);
            if (ns <= 0 || (frequency != 5 && frequency != 8 && frequency != 10) || power < 0 || power > 100) {
                log(QStringLiteral("请选择设备支持的脉宽，并检查频率与功率"));
                return;
            }
            accepted = startEmission(Seed, index, frequency, power, ns);
            message = QStringLiteral("出光命令已发送");
        } else if (action == "stop") {
            accepted = stopEmission(Seed, activeWidth());
            message = QStringLiteral("关光命令已发送");
        } else if (action == "mode" && command.value("internal").isBool()) {
            accepted = setControlMode(command.value("internal").toBool());
            message = QStringLiteral("模式切换命令已发送");
        } else {
            log(QStringLiteral("无法识别激光命令"));
            return;
        }
        log(accepted ? message : QStringLiteral("激光命令发送失败"));
    }

    void readCommands()
    {
        char buffer[4096];
        const auto count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) return;
        if (count <= 0) {
            QCoreApplication::exit(count == 0 ? 0 : 1);
            return;
        }
        pending_.append(buffer, count);
        for (auto newline = pending_.indexOf('\n'); newline >= 0; newline = pending_.indexOf('\n')) {
            const auto command = QJsonDocument::fromJson(pending_.first(newline));
            pending_.remove(0, newline + 1);
            if (command.isObject()) apply(command.object());
            else log(QStringLiteral("激光命令格式无效"));
        }
        if (pending_.size() > 4096) QCoreApplication::exit(1);
    }

    QString port_;
    QTimer poll_;
    QSocketNotifier input_;
    QByteArray pending_;
    QVariantMap received_;
};
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 2 || args[1].isEmpty()) {
        std::fputs("Usage: lidar-laser /dev/serial/by-path/...\n", stderr);
        return 2;
    }
    BoardLaser laser(QFileInfo(args[1]).canonicalFilePath());
    return laser.start() ? app.exec() : 1;
}
