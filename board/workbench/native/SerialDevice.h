#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>

namespace NativeWorkbench {

// One business-thread supervisor for a serial program's JSON-lines pipes.
// Passing a configuration never opens the serial port; only open() starts a child.
class SerialDevice final : public QObject {
public:
    using Event = std::function<void(const QJsonObject &)>;

    SerialDevice(QString id, QString program, QString serialPort, Event onEvent,
                 QObject *parent = nullptr);
    ~SerialDevice() override;

    SerialDevice(const SerialDevice &) = delete;
    SerialDevice &operator=(const SerialDevice &) = delete;
    SerialDevice(SerialDevice &&) = delete;
    SerialDevice &operator=(SerialDevice &&) = delete;

    [[nodiscard]] bool open();
    [[nodiscard]] bool open(const QString &serialPort);
    [[nodiscard]] static QStringList ports();
    [[nodiscard]] bool holdsPort(const QString &path) const { return active_ && serialPort_ == path; }
    void close();
    [[nodiscard]] bool send(const QJsonObject &command);

private:
    void readOutput();
    bool acceptLine(QByteArray line);
    void phase(const QString &value);
    void emitEvent(QJsonObject message);
    void report(const QString &message);
    void done();

    const QString id_;
    const QString program_;
    const QString defaultPort_;
    QString serialPort_;
    const Event publish_;
    QProcess process_;
    QTimer deadline_;
    QByteArray pending_;
    QString phase_ = QStringLiteral("offline");
    bool active_ = false;
    bool closing_ = false;
    bool termSent_ = false;
};

} // namespace NativeWorkbench
