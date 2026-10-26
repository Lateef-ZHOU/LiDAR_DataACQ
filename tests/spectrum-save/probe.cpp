#include "Acquisition/AcqSaver.h"
#include <QtCore/private/qabstractfileengine_p.h>
#include <QCoreApplication>
#include <QDate>
#include <QFileInfo>
#include <QMutex>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTime>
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

enum class Mode { Block, MkdirFail, OpenFail, ShortWrite, ZeroWrite, WriteFail, FlushFail, FinalFlushFail };
struct IOState
{
    const Mode mode;
    const char *expectedData = nullptr;
    std::atomic<int> engines{0};
    std::atomic<bool> finished{false};
    QSemaphore entered, release;
    QByteArray written;
    bool samePointer = false;
    int writes = 0, flushesWithData = 0;
    explicit IOState(Mode value) : mode(value) {}
};
class Engine final : public QAbstractFileEngine
{
public:
    Engine(QString name, std::shared_ptr<IOState> state) : path_(std::move(name)), state_(std::move(state))
    { ++state_->engines; }
    ~Engine() override
    {
        if (path_.endsWith(".bin") || path_.endsWith(".txt")) state_->finished = true;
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
        if (!state_->written.isEmpty()) {
            ++state_->flushesWithData;
            if (state_->mode == Mode::FlushFail
                || (state_->mode == Mode::FinalFlushFail && state_->flushesWithData >= 2)) {
                setError(QFile::WriteError, "injected flush failure"); return false;
            }
        }
        return true;
    }
    qint64 write(const char *data, qint64 len) override
    {
        state_->samePointer = data == state_->expectedData;
        if (++state_->writes == 1 && state_->mode == Mode::Block) {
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
    { return (ExistsFlag | ((path_.endsWith(".bin") || path_.endsWith(".txt")) ? FileType : DirectoryType)) & flags; }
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

QVector<AcqSaver::RadialChannel> radialChannels()
{
    const double missing = std::numeric_limits<double>::quiet_NaN();
    return {{"CDL", {{1.25, missing, -2.0}, {-0.5, 2.0, missing}}},
            {"HOM", {{3.5}, {-4.25}}}};
}
VerticalWindProfilePtr windProfile()
{
    const QDateTime at(QDate(2026, 10, 26), QTime(12, 34, 56, 789));
    return std::make_shared<const VerticalWindProfileUnit>(VerticalWindProfileUnit{
        RxTime{std::chrono::milliseconds(at.toMSecsSinceEpoch())}, 100.0, 50.0,
        {LinAlg::Vec3(3.0, -4.0, 1.0), LinAlg::Vec3::Empty()}});
}
const QByteArray radialExpected =
    "{\n  \"Vrcdl\":[1.250000,NaN,-2.000000],\n  \"CNRcdl\":[-0.500000,2.000000,NaN],\n"
    "  \"Vrhom\":[3.500000],\n  \"CNRhom\":[-4.250000],\n  \"date\":\"2026-10-26 12:34:56.789\"\n}\n";
const QByteArray profileExpected =
    "{\"HSpeed\":[5.0000,NaN],\n\"HDir\":[323.1301,NaN],\n\"VSpeed\":[1.0000,NaN],\n"
    "\"High\":[100.0000,150.0000],\n\"Date\":\"2026-10-26 12:34:56\"\n}\n";

QByteArray nativeText(QByteArray text)
{
#ifdef Q_OS_WIN
    text.replace("\n", "\r\n");
#endif
    return text;
}

void realTextFiles(const QDir &root)
{
    const auto profile = windProfile();
    require(AcqSaver::fileStem(profile->at) == "20261026_123456_789"
            && AcqSaver::timeStem(profile->at) == "2026-10-26 12:34:56.789",
            "frame timestamp formatting changed");
    AcqSaver::saveRadialWind(root, "text", "radial", AcqSaver::timeStem(profile->at), radialChannels());
    AcqSaver::saveWindProfile(profile, root, "text", "TEST");
    require(QTest::qWaitFor([&] {
        return readFile(root.filePath("Radialwind/text/radial.txt")) == nativeText(radialExpected)
            && readFile(root.filePath("Windprofile/TEST_text.txt")) == nativeText(profileExpected);
    }, 5000), "text fields, ordering, precision, NaN, dates or line endings changed");
}

void radialLifetime(const QString &prefix)
{
    auto state = std::make_shared<IOState>(Mode::Block);
    Handler handler(prefix, state);
    auto source = radialChannels();
    AcqSaver::saveRadialWind(QDir(prefix), "frame", "blocked", "2026-10-26 12:34:56.789", source);
    require(state->entered.tryAcquire(1, 5000), "radial writer did not enter engine");
    require(!source.isDetached(), "radial writer detached shared channel array");
    source[0].data.ws[0] = 99.0;
    source[0].tag = "CHANGED";
    source.clear(); source.squeeze();
    state->release.release();
    require(QTest::qWaitFor([&] { return state->finished && state->engines == 0; }, 5000),
            "radial writer did not finish");
    require(state->written == nativeText(radialExpected), "radial source mutation/release changed saved snapshot");
}

void profileLifetime(const QString &prefix)
{
    auto state = std::make_shared<IOState>(Mode::Block);
    Handler handler(prefix, state);
    auto source = windProfile();
    const auto *const winds = source->winds.data();
    const std::weak_ptr<const VerticalWindProfileUnit> observer(source);
    AcqSaver::saveWindProfile(source, QDir(prefix), "frame", "TEST");
    require(state->entered.tryAcquire(1, 5000), "profile writer did not enter engine");
    source.reset();
    {
        const auto held = observer.lock();
        require(held && held->winds.data() == winds, "profile writer did not retain original frame");
    }
    state->release.release();
    require(QTest::qWaitFor([&] { return state->finished && state->engines == 0 && observer.expired(); }, 5000),
            "profile writer did not release its frame");
    require(state->written == nativeText(profileExpected), "profile source release changed saved snapshot");
}

void textFault(const QString &prefix, const bool profile, const Mode mode, const QString &message)
{
    auto state = std::make_shared<IOState>(mode);
    Handler handler(prefix, state);
    if (profile)
        AcqSaver::saveWindProfile(windProfile(), QDir(prefix), "frame", "TEST");
    else
        AcqSaver::saveRadialWind(QDir(prefix), "frame", "fault", "2026-10-26 12:34:56.789", radialChannels());
    const QString expectedPath = QDir(prefix).filePath(mode == Mode::MkdirFail
        ? (profile ? "Windprofile" : "Radialwind/frame")
        : (profile ? "Windprofile/TEST_frame.txt" : "Radialwind/frame/fault.txt"));
    require(QTest::qWaitFor([&] { return hasMessage(message, expectedPath) && state->engines == 0; }, 5000),
            qPrintable("missing text failure diagnostic or cleanup: " + message));
    if (mode == Mode::FinalFlushFail)
        require(state->flushesWithData >= 2, "final file flush failure was not exercised");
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
    realTextFiles(root);
    radialLifetime(root.filePath("radial-shared"));
    profileLifetime(root.filePath("profile-shared"));
    for (const bool profile : {false, true}) {
        const QString product = profile ? "wind profile" : "radial wind";
        const QString prefix = root.filePath(profile ? "profile-fault" : "radial-fault");
        textFault(prefix + "-mkdir", profile, Mode::MkdirFail, "Cannot create " + product + " directory:");
        textFault(prefix + "-open", profile, Mode::OpenFail, "Cannot open " + product + " file:");
        for (const auto mode : {Mode::ShortWrite, Mode::ZeroWrite, Mode::WriteFail, Mode::FlushFail})
            textFault(prefix + QString::number(static_cast<int>(mode)), profile, mode, "Cannot write " + product + " file:");
        textFault(prefix + "-final-flush", profile, Mode::FinalFlushFail, "Cannot flush " + product + " file:");
    }
    qInstallMessageHandler(oldHandler);
    std::puts("PASS: spectrum binary64; radial/profile exact text; shared snapshots/lifetimes; mkdir/open/short/zero/write/stream-flush/file-flush failures");
}
