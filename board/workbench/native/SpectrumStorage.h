#pragma once
#include "Cdsp.h"
#include <QJsonObject>
#include <QString>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace NativeWorkbench {

class SpectrumStorage {
public:
    SpectrumStorage(QString root, bool requireEmmc);
    SpectrumStorage(const SpectrumStorage &) = delete;
    SpectrumStorage &operator=(const SpectrumStorage &) = delete;
    QJsonObject command(const std::string &op, const QJsonObject &args);
    QJsonObject status() const;
    void submit(SpectrumMetadata metadata, std::shared_ptr<const SpectrumPacket> packet);

private:
    struct Job {
        QString directory;
        SpectrumMetadata metadata;
        std::shared_ptr<const SpectrumPacket> packet;
    };

    QString checked(const QString &directory) const;
    QJsonObject directories(const QString &directory) const;
    void write(const Job &job) const;
    void worker(std::stop_token stop);
    void failure(QString reason);

    const QString root_;
    const bool requireEmmc_;
    mutable std::mutex mutex_;
    std::condition_variable_any pending_;
    QString directory_;
    QString failure_;
    bool saving_ = false;
    bool writing_ = false;
    std::uint64_t completed_ = 0;
    std::deque<Job> queue_;
    std::jthread thread_;
};

} // namespace NativeWorkbench
