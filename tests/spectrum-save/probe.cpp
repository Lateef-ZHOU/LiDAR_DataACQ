#include "Device/DAQ/AcqSaver.h"
#include <QtCore/private/qabstractfileengine_p.h>
#include <QCoreApplication>
#include <QMutex>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest/QTest>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>

namespace {
QMutex messageMutex;
QStringList messages;
void require(bool ok, const char *why)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", why); std::abort(); }
}
void capture(QtMsgType type, const QMessageLogContext &, const QString &text)
{
    if (type == QtFatalMsg) { std::fprintf(stderr, "%s\n", qPrintable(text)); std::abort(); }
    QMutexLocker guard(&messageMutex);
    messages.append(text);
}
bool hasMessage(const QString &prefix, const QString &path)
{
    QMutexLocker guard(&messageMutex);
    return std::any_of(messages.cbegin(), messages.cend(), [&](const QString &m) {
        return m.startsWith(prefix) && m.contains(path);
    });
}
QByteArray encoded(const QVector<double> &values)
{
    QByteArray bytes(values.size() * 8, '\0');
    for (qsizetype i = 0; i < values.size(); ++i)
        qToLittleEndian(std::bit_cast<quint64>(values.at(i)), bytes.data() + 8 * i);
    return bytes;
}
QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}

enum class Mode { Block, MkdirFail, OpenFail, ShortWrite, ZeroWrite, WriteFail, FlushFail };
struct IOState
{
    const Mode mode;
    const char *expectedData = nullptr;
    std::atomic<int> engines{0};
    std::atomic<bool> finished{false};
    QSemaphore entered, release;
    QByteArray written;
    bool samePointer = false;
    explicit IOState(Mode value) : mode(value) {}
};
class Engine final : public QAbstractFileEngine
{
public:
    Engine(QString name, std::shared_ptr<IOState> state) : path_(std::move(name)), state_(std::move(state))
    { ++state_->engines; }
    ~Engine() override
    {
        if (path_.endsWith(".bin")) state_->finished = true;
        --state_->engines;
    }
    bool mkdir(const QString &, bool, std::optional<QFile::Permissions>) const override
    { return state_->mode != Mode::MkdirFail; }
    bool open(QIODevice::OpenMode, std::optional<QFile::Permissions>) override
    {
        if (state_->mode == Mode::OpenFail) { setError(QFile::OpenError, "injected open failure"); return false; }
        return true;
    }
    bool close() override { return true; }
    bool flush() override
    {
        if (state_->mode == Mode::FlushFail && !state_->written.isEmpty()) {
            setError(QFile::WriteError, "injected flush failure"); return false;
        }
        return true;
    }
    qint64 write(const char *data, qint64 len) override
    {
        state_->samePointer = data == state_->expectedData;
        if (state_->mode == Mode::Block) {
            state_->entered.release();
            state_->release.acquire();
        }
        if (state_->mode == Mode::ShortWrite) return len - 8;
        if (state_->mode == Mode::ZeroWrite) return 0;
        if (state_->mode == Mode::WriteFail) { setError(QFile::WriteError, "injected write failure"); return -1; }
        state_->written.append(data, len);
        return len;
    }
    bool isRelativePath() const override { return false; }
    bool isSequential() const override { return false; }
    bool seek(qint64) override { return true; }
    qint64 pos() const override { return 0; }
    qint64 size() const override { return state_->written.size(); }
    QString fileName(FileName) const override { return path_; }
    FileFlags fileFlags(FileFlags flags) const override
    { return (ExistsFlag | (path_.endsWith(".bin") ? FileType : DirectoryType)) & flags; }
private:
    const QString path_;
    const std::shared_ptr<IOState> state_;
};
class Handler final : public QAbstractFileEngineHandler
{
public:
    Handler(QString prefix, std::shared_ptr<IOState> state) : prefix_(std::move(prefix)), state_(std::move(state)) {}
    std::unique_ptr<QAbstractFileEngine> create(const QString &name) const override
    {
        return name.startsWith(prefix_) ? std::make_unique<Engine>(name, state_) : nullptr;
    }
private:
    const QString prefix_;
    const std::shared_ptr<IOState> state_;
};

void realFiles(const QDir &root)
{
    // 与固定十六进制比对，不仅用相同编码过程生成期望值。
    const QVector<double> values{0, 0.5, 1, 30, 9007199254740992.0,
                                 std::numeric_limits<double>::max(), std::numeric_limits<double>::min()};
    const QByteArray known = QByteArray::fromHex(
        "0000000000000000000000000000e03f000000000000f03f0000000000003e40"
        "0000000000004043ffffffffffffef7f0000000000001000");
    require(encoded(values) == known, "test fixture binary64 bytes wrong");
    AcqSaver::saveSpec(root, "real", "values", values, "TEST");
    const QString path = root.filePath("Rawspec/real/TEST_values.bin");
    require(QTest::qWaitFor([&] { return readFile(path) == known; }, 5000), "fractional/large double exact file bytes");
    // 同名文件沿用覆盖语义，不能留下旧尾部；短小写入需要经过 Qt 缓冲 flush。
    AcqSaver::saveSpec(root, "real", "values", QVector<double>{0.5}, "TEST");
    require(QTest::qWaitFor([&] { return readFile(path) == known.mid(8, 8); }, 5000), "overwrite left stale tail");
    AcqSaver::saveSpec(root, "real", "empty", {}, "TEST");
    const QString empty = root.filePath("Rawspec/real/TEST_empty.bin");
    require(QTest::qWaitFor([&] { return QFileInfo::exists(empty); }, 5000) && QFileInfo(empty).size() == 0,
            "empty file contract changed");
    int index = 0;
    for (double bad : {-1., std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        const QString stem = QString("invalid%1").arg(index++);
        const QString target = root.filePath("Rawspec/real/TEST_" + stem + ".bin");
        AcqSaver::saveSpec(root, "real", stem, QVector<double>{1., bad}, "TEST");
        require(QTest::qWaitFor([&] { return hasMessage("Cannot save spectrum:", target); }, 5000)
                && !QFileInfo::exists(target), "invalid power was not rejected before file creation");
    }
}

void sharedLifetime(const QString &prefix)
{
    auto state = std::make_shared<IOState>(Mode::Block);
    Handler handler(prefix, state);
    QVector<double> source(90000, 0.5);
    state->expectedData = reinterpret_cast<const char *>(source.constData());
    AcqSaver::saveSpec(QDir(prefix), "frame", "blocked", source, "TEST");
    require(state->entered.tryAcquire(1, 5000), "asynchronous write did not enter engine");
    require(state->samePointer && !source.isDetached(), "writer detached or used a full-frame conversion buffer");
    source[0] = 99; // 消费者写自己的份额，写盘快照必须不受影响。
    source.clear(); source.squeeze(); // 写入仍在屏障内，来源先释放。
    state->release.release();
    require(QTest::qWaitFor([&] { return state->finished && state->engines == 0; }, 5000), "blocked writer did not finish");
    require(state->written == encoded(QVector<double>(90000, 0.5)), "source mutation/release changed saved snapshot");
}
void fault(const QString &prefix, Mode mode, const QString &message)
{
    auto state = std::make_shared<IOState>(mode);
    Handler handler(prefix, state);
    AcqSaver::saveSpec(QDir(prefix), "frame", "fault", QVector<double>(mode == Mode::FlushFail ? 1 : 90000, 1.25), "TEST");
    const bool finished = QTest::qWaitFor([&] { return hasMessage(message, prefix) && state->engines == 0; }, 5000);
    if (!finished) {
        QMutexLocker guard(&messageMutex);
        for (const auto &m : std::as_const(messages)) std::fprintf(stderr, "%s\n", qPrintable(m));
    }
    require(finished, qPrintable("missing error or engine cleanup: " + message));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    require(temp.isValid(), "temporary output directory unavailable");
    const auto oldHandler = qInstallMessageHandler(capture);
    const QDir root(temp.path());
    realFiles(root);
    sharedLifetime(root.filePath("shared"));
    fault(root.filePath("mkdir"), Mode::MkdirFail, "Cannot create spectrum directory:");
    fault(root.filePath("open"), Mode::OpenFail, "Cannot open spectrum file:");
    fault(root.filePath("short"), Mode::ShortWrite, "Incomplete spectrum write:");
    fault(root.filePath("zero"), Mode::ZeroWrite, "Incomplete spectrum write:");
    fault(root.filePath("write"), Mode::WriteFail, "Incomplete spectrum write:");
    fault(root.filePath("flush"), Mode::FlushFail, "Cannot flush spectrum file:");
    qInstallMessageHandler(oldHandler);
    std::puts("PASS: little-endian binary64, fractions/large values, overwrite/empty, invalid powers, shared buffer/lifetime, mkdir/open/short/zero/write/flush failures");
}
