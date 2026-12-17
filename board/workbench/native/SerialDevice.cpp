#include "SerialDevice.h"
#include <QDir>
#if defined(__linux__)
#include <sys/stat.h>
#endif

#include <QFileInfo>
#include <QJsonDocument>
#include <QThread>
#include <utility>

namespace NativeWorkbench {
namespace {
constexpr qsizetype maxLine = 16 * 1024;
constexpr qint64 maxOutput = 64 * 1024;
constexpr qsizetype maxCommand = 4096;
constexpr qint64 maxPendingInput = 16 * 1024;
constexpr int eofGraceMs = 1000;
constexpr int terminateGraceMs = 750;
} // namespace

SerialDevice::SerialDevice(QString id, QString program, QString serialPort,
                           Event onEvent, QObject *parent)
    : QObject(parent), id_(std::move(id)), program_(std::move(program)),
      defaultPort_(std::move(serialPort)), publish_(std::move(onEvent)),
      process_(this), deadline_(this)
{
    process_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    deadline_.setSingleShot(true);

    connect(&process_, &QProcess::started, this, [this] {
        if (closing_) process_.closeWriteChannel();
    });
    connect(&process_, &QProcess::readyReadStandardOutput, this, &SerialDevice::readOutput);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (!active_) return;
        if (!closing_) report(process_.errorString());
        if (error == QProcess::FailedToStart) done();
        else if (error == QProcess::ReadError || error == QProcess::WriteError) close();
    });
    connect(&process_, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        if (!active_) return;
        readOutput();
        if (!closing_ && status == QProcess::NormalExit && exitCode != 0)
            report(QStringLiteral("串口程序退出（%1）").arg(exitCode));
        done();
    });
    connect(&deadline_, &QTimer::timeout, this, [this] {
        if (process_.state() == QProcess::NotRunning) return;
        if (!termSent_) {
            termSent_ = true;
            process_.terminate();
            deadline_.start(terminateGraceMs);
        } else {
            process_.kill();
        }
    });
}

SerialDevice::~SerialDevice()
{
    process_.disconnect(this);
    deadline_.stop();
    if (process_.state() == QProcess::NotRunning) return;
    // Let both legacy helpers exit their Qt event loops on EOF, so their
    // device objects release the serial lease before the process is reaped.
    process_.closeWriteChannel();
    if (process_.waitForFinished(eofGraceMs)) return;
    process_.terminate();
    if (process_.waitForFinished(terminateGraceMs)) return;
    process_.kill();
    process_.waitForFinished(terminateGraceMs);
}

QStringList SerialDevice::ports()
{
    QStringList result;
#if defined(__linux__)
    const QDir sys("/sys/class/tty");
    const auto devices = sys.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto &name : devices) {
        if (!QFileInfo::exists(sys.filePath(name + "/device"))) continue;
        const auto path = "/dev/" + name;
        struct stat entry {};
        if (::stat(QFile::encodeName(path).constData(), &entry) == 0 && S_ISCHR(entry.st_mode))
            result.append(path);
    }
#endif
    return result;
}

bool SerialDevice::open() { return open(defaultPort_); }

bool SerialDevice::open(const QString &port)
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (active_) return !closing_;
    const QFileInfo executable(program_);
    if (id_.isEmpty() || port.isEmpty() || !executable.isAbsolute() ||
        !executable.isFile() || !executable.isExecutable()) {
        report(QStringLiteral("未配置串口和可执行程序的绝对路径"));
        return false;
    }
    pending_.clear();
    active_ = true;
    closing_ = false;
    termSent_ = false;
    process_.setProgram(program_);
    serialPort_ = port;
    process_.setArguments({serialPort_});
    process_.start(QIODevice::ReadWrite);
    // FailedToStart can be emitted synchronously on some platforms.
    if (active_ && !closing_ && phase_ == QStringLiteral("offline"))
        phase(QStringLiteral("connecting"));
    return active_;
}

void SerialDevice::close()
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!active_ || closing_) return;
    closing_ = true;
    termSent_ = false;
    phase(QStringLiteral("disconnecting"));
    process_.closeWriteChannel();
    deadline_.start(eofGraceMs);
}

bool SerialDevice::send(const QJsonObject &command)
{
    Q_ASSERT(thread() == QThread::currentThread());
    if (!active_ || closing_ || process_.state() != QProcess::Running ||
        phase_ != QStringLiteral("online") || !command.value("type").isString() ||
        command.value("type").toString().isEmpty())
        return false;
    auto line = QJsonDocument(command).toJson(QJsonDocument::Compact);
    line += '\n';
    if (line.size() > maxCommand || process_.bytesToWrite() > maxPendingInput - line.size()) return false;
    if (process_.write(line) == line.size()) return true;
    report(QStringLiteral("串口命令未完整写入，连接已关闭"));
    close();
    return false;
}

void SerialDevice::readOutput()
{
    if (!active_) return;
    if (process_.bytesAvailable() > maxOutput) {
        if (!closing_) {
            report(QStringLiteral("串口程序输出超限"));
            close();
        }
        // Never copy an oversized QProcess buffer into a second allocation.
        process_.closeReadChannel(QProcess::StandardOutput);
        return;
    }

    char chunk[4096];
    for (qint64 count; (count = process_.read(chunk, sizeof(chunk))) > 0;) {
        if (closing_) continue;
        for (qint64 index = 0; index < count; ++index) {
            if (chunk[index] == '\n') {
                auto line = std::exchange(pending_, {});
                if (!acceptLine(std::move(line))) return;
            } else {
                if (pending_.size() >= maxLine) {
                    report(QStringLiteral("串口程序输出行太长"));
                    close();
                    return;
                }
                pending_.append(chunk[index]);
            }
        }
    }
}

bool SerialDevice::acceptLine(QByteArray line)
{
    if (line.trimmed().isEmpty()) return true;
    const auto document = QJsonDocument::fromJson(line);
    auto event = document.object();
    const auto type = event.value("type").toString();
    if (!document.isObject() || (type != "state" && type != "sample" && type != "log")) {
        report(QStringLiteral("串口程序输出不是有效的 JSON 事件"));
        close();
        return false;
    }
    if (type == "state") {
        const auto value = event.value("phase").toString();
        if (value != "online" && value != "offline" && value != "connecting" && value != "disconnecting") {
            report(QStringLiteral("串口程序返回未知连接状态"));
            close();
            return false;
        }
        phase_ = value;
    }
    emitEvent(std::move(event));
    return active_ && !closing_;
}

void SerialDevice::phase(const QString &value)
{
    if (phase_ == value) return;
    phase_ = value;
    emitEvent({{"type", "state"}, {"phase", value}, {"port", serialPort_}, {"reports", QJsonObject{}}});
}

void SerialDevice::emitEvent(QJsonObject message)
{
    message.insert("device", id_);
    if (publish_) publish_(message);
}

void SerialDevice::report(const QString &message)
{
    emitEvent({{"type", "log"}, {"message", message}});
}

void SerialDevice::done()
{
    deadline_.stop();
    pending_.clear();
    active_ = false;
    closing_ = false;
    termSent_ = false;
    phase(QStringLiteral("offline"));
}

} // namespace NativeWorkbench
