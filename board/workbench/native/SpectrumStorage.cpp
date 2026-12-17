#include "SpectrumStorage.h"
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLocale>
#include <filesystem>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QUuid>
#include <array>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace NativeWorkbench {
namespace {
constexpr qint64 fileBytes = (cdspBytes - 64) * 2;
constexpr size_t maxPendingFrames = 4;
static_assert(sizeof(float) == 4 && sizeof(double) == 8);
QString volumeIdentity(const QString &directory)
{
    const QStorageInfo info(directory);
    if (!info.isValid() || !info.isReady() || info.isReadOnly() || info.device().isEmpty())
        throw std::runtime_error("保存卷未就绪或只读");
    return QString::fromLatin1(info.device());
}

void checkEmmc(const QString &root)
{
    const QStorageInfo storage(root);
    const auto part = QString::fromLatin1(storage.device());
    const auto id = QRegularExpression("^/dev/(mmcblk[0-9]+)p[0-9]+$").match(part);
    if (!id.hasMatch() || QDir::cleanPath(storage.rootPath()) != root)
        throw std::runtime_error("保存目录不是挂载的 eMMC 分区");
    QFile type("/sys/class/block/" + id.captured(1) + "/device/type");
    if (!type.open(QIODevice::ReadOnly) || type.readAll().trimmed() != "MMC")
        throw std::runtime_error("保存卷不是 eMMC");
}

QString stem(const SpectrumMetadata &meta)
{
    const auto session = QByteArray(reinterpret_cast<const char *>(meta.session.data()), meta.session.size()).toHex();
    const auto angle = [](double v) {
        return QString::number(v == 0 ? 0 : v, 'g', QLocale::FloatingPointShortest);
    };
    return QStringList{QString::number(meta.timeMs), QString::fromLatin1(session), QString::number(meta.sequence),
        QString::number(meta.accumulationSeconds), meta.pose ? angle(meta.pose->azimuth) : QString("NA"),
        meta.pose ? angle(meta.pose->elevation) : QString("NA"), meta.sync ? "1" : "0"}.join("_");
}

void flushFile(QFile &file)
{
    if (!file.flush()) throw std::runtime_error("无法刷新原谱文件");
#ifdef _WIN32
    if (_commit(file.handle()) != 0) throw std::runtime_error("无法提交原谱文件");
#else
    if (::fsync(file.handle()) != 0) throw std::runtime_error("无法提交原谱文件");
#endif
}
}

SpectrumStorage::SpectrumStorage(QString root, bool requireEmmc)
    : root_(root.isEmpty() ? QString{} : QDir::cleanPath(std::move(root))),
      requireEmmc_(requireEmmc), thread_([this](std::stop_token stop) { worker(stop); })
{
    if (!root_.isEmpty() && QDir::isAbsolutePath(root_) &&
        QFileInfo(root_).canonicalFilePath() == root_) directory_ = root_;
}

QString SpectrumStorage::checked(const QString &directory) const
{
    if (root_.isEmpty() || !QDir::isAbsolutePath(root_) || directory.size() > 512 ||
        directory.contains(QChar::Null) || !QDir::isAbsolutePath(directory))
        throw std::runtime_error("保存目录无效");
    if (QFileInfo(root_).canonicalFilePath() != root_ || QDir(root_).isRoot())
        throw std::runtime_error("保存根目录不存在或不是数据目录");
    if (requireEmmc_) checkEmmc(root_);
    const auto clean = QDir::cleanPath(directory);
    const auto info = QFileInfo(clean);
    if ((clean != root_ && !clean.startsWith(root_ + "/")) || !info.isDir() ||
        info.canonicalFilePath() != clean || !info.isWritable() ||
        volumeIdentity(clean) != volumeIdentity(root_))
        throw std::runtime_error("请选择保存分区内的可写目录");
    return clean;
}

QJsonObject SpectrumStorage::directories(const QString &directory) const
{
    const auto path = checked(directory);
    QJsonArray items;
    for (const auto &entry : QDir(path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                                     QDir::Name | QDir::IgnoreCase)) {
        try {
            items.append(QJsonObject{{"name", entry.fileName()}, {"path", checked(entry.absoluteFilePath())}});
        } catch (const std::exception &) {
            // A nested mount outside this storage volume is not selectable.
        }
    }
    return {{"type", "directories"}, {"directory", path},
            {"parent", path == root_ ? QJsonValue(QJsonValue::Null) : QJsonValue(QFileInfo(path).path())},
            {"directories", items}};
}

QJsonObject SpectrumStorage::status() const
{
    QString directory, message;
    bool saving, active;
    std::uint64_t completed;
    {
        std::scoped_lock lock(mutex_);
        directory = directory_;
        message = failure_;
        saving = saving_;
        active = writing_ || !queue_.empty();
        completed = completed_;
    }
    QJsonObject state{{"type", "storageState"}, {"directory", directory}, {"saving", saving}, {"writing", active},
                      {"saved", qint64(completed)}, {"failure", message}, {"frameBytes", fileBytes}, {"unavailable", root_.isEmpty()}};
    if (!root_.isEmpty()) {
        try {
            const QStorageInfo volume(checked(directory.isEmpty() ? root_ : directory));
            state.insert("available", volume.bytesAvailable());
            state.insert("total", volume.bytesTotal());
        } catch (const std::exception &e) {
            state.insert("failure", message.isEmpty() ? QString::fromUtf8(e.what()) : message);
        }
    }
    return state;
}

QJsonObject SpectrumStorage::command(const std::string &op, const QJsonObject &args)
{
    try {
        if (op == "storageStatus") return status();
        if (op == "listDirectories") {
            const auto value = args.value("directory");
            const auto path = value.isUndefined() ? root_ : value.toString();
            return directories(path);
        }
        if (op == "saveDirectory") {
            auto path = checked(args.value("directory").toString());
            std::scoped_lock lock(mutex_);
            if (saving_ || writing_ || !queue_.empty()) throw std::runtime_error("停止保存并等写盘结束后再更换目录");
            directory_ = std::move(path);
            failure_.clear();
        } else if (op == "startSaving") {
            std::scoped_lock lock(mutex_);
            if (saving_) return {{"type", "accepted"}};
            if (directory_.isEmpty()) directory_ = checked(root_);
            const QStorageInfo volume(checked(directory_));
            if (volume.bytesAvailable() < fileBytes) throw std::runtime_error("剩余空间不足一帧");
            failure_.clear();
            saving_ = true;
        } else if (op == "stopSaving") {
            std::scoped_lock lock(mutex_);
            saving_ = false;
        } else {
            return {{"type", "storageError"}, {"message", QStringLiteral("未知保存命令")}};
        }
        return status();
    } catch (const std::exception &e) {
        return {{"type", "storageError"}, {"message", QString::fromUtf8(e.what())}};
    }
}

void SpectrumStorage::submit(SpectrumMetadata metadata, std::shared_ptr<const SpectrumPacket> packet)
{
    std::scoped_lock lock(mutex_);
    if (!saving_) return;
    if (queue_.size() >= maxPendingFrames) {
        saving_ = false;
        failure_ = QStringLiteral("写盘积压，保存已停止；已接收帧继续写完");
        return;
    }
    queue_.push_back({directory_, std::move(metadata), std::move(packet)});
    pending_.notify_one();
}

void SpectrumStorage::failure(QString reason)
{
    std::scoped_lock lock(mutex_);
    writing_ = false;
    saving_ = false;
    queue_.clear();
    failure_ = std::move(reason);
}

void SpectrumStorage::worker(std::stop_token stop)
{
    for (;;) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            if (!pending_.wait(lock, stop, [this]{ return !queue_.empty(); })) return;
            job = std::move(queue_.front());
            queue_.pop_front();
            writing_ = true;
        }
        try {
            write(job);
            std::scoped_lock lock(mutex_);
            writing_ = false;
            ++completed_;
        } catch (const std::exception &e) {
            failure(QString::fromUtf8(e.what()));
        }
    }
}

void SpectrumStorage::write(const Job &job) const
{
    const auto path = checked(job.directory);
    if (!job.packet || job.packet->size() != cdspBytes) throw std::runtime_error("原谱帧长度无效");
    if (QStorageInfo(path).bytesAvailable() < fileBytes) throw std::runtime_error("剩余空间不足一帧");
    const auto destination = QDir(path).filePath(stem(job.metadata) + ".bin");
    const auto temporary = destination + "." + QUuid::createUuid().toString(QUuid::Id128) + ".part";
    QFile out(temporary);
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) throw std::runtime_error("无法创建原谱临时文件");
    try {
        out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        const auto &packet = *job.packet;
        std::array<char, 8192> block{};
        size_t used = 0;
        for (size_t i = 64; i < packet.size(); i += 4) {
            std::uint32_t word = 0;
            for (unsigned j = 0; j < 4; ++j) word |= std::to_integer<std::uint32_t>(packet[i+j]) << (8*j);
            const auto bits = std::bit_cast<std::uint64_t>(static_cast<double>(std::bit_cast<float>(word)));
            for (unsigned j = 0; j < 8; ++j) block[used++] = static_cast<char>((bits >> (8*j)) & 255u);
            if (used == block.size() || i+4 == packet.size()) {
                if (out.write(block.data(), qint64(used)) != qint64(used)) throw std::runtime_error("原谱文件写入失败");
                used = 0;
            }
        }
        flushFile(out);
        out.close();
        // Same-volume hard link publishes the completed file atomically, never replacing an existing name.
        if (checked(path) != path) throw std::runtime_error("保存分区发生变化");
        std::filesystem::create_hard_link(std::filesystem::path(temporary.toStdU16String()),
                                         std::filesystem::path(destination.toStdU16String()));
        if (!QFile::remove(temporary)) throw std::runtime_error("已保存但无法清理临时文件");
#ifndef _WIN32
        const auto dir = ::open(QFile::encodeName(path).constData(), O_DIRECTORY | O_RDONLY | O_CLOEXEC);
        if (dir < 0) throw std::runtime_error("无法打开保存目录");
        const auto flushed = ::fsync(dir);
        ::close(dir);
        if (flushed != 0) throw std::runtime_error("无法提交保存目录");
#endif
    } catch (...) {
        out.close();
        QFile::remove(temporary);
        throw;
    }
}

} // namespace NativeWorkbench
