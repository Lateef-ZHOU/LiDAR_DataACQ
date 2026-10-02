#pragma once
#include <array>
#include <functional>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

// ============================================================
// DeviceLog — 一台设备自己的日志（2026-09-14 用户裁定：全局 AppStatusBar 退役）
//
// 从前的状态栏一身三职：连接状态、实时信息、实时消息。前两职各有接班人（设备页的连接指示查
// isOpen，实时角度走角度图那条主线程通路），剩下的只有消息——而消息是**设备知识**：连接成败、
// 断线重连、发送失败都该记在出事的那台设备名下，设备页的日志栏直接接它。任务页也借用本类当自己的
// 日志（2026-09-14：同样是"最近几十条 + 任意线程写"，不另造一份）。
//
// 只存最近 kCapacity 条，环形数组：满了新条目覆盖最旧的（head_ 指最旧，O(1) 移位）。
//
// 线程纪律：
//   · post [任意线程]：只发一个 const 信号（时间戳在调用那一刻盖），经队列连接回到本对象所在的主线程；
//   · 环形数组与 entries() [主]：写只在 append 槽里、读只在主线程——单写者，无锁。
// 队列连接连的是自己，故主线程上的 post 同样排队，全体消息按投递先后入环。
// ============================================================
class DeviceLog : public QObject
{
    Q_OBJECT
    // QML 皮：整条环的文本快照。环只有 50 条，每来一条重取一次比维护一个增量模型便宜得多。
    Q_PROPERTY(QStringList lines READ lines NOTIFY appended)
public:
    struct Entry
    {
        QDateTime at;
        QString text;
    };
    static constexpr int kCapacity = 50;

    explicit DeviceLog(QObject *parent = nullptr) : QObject(parent)
    {
        connect(this, &DeviceLog::posted, this, &DeviceLog::append, Qt::QueuedConnection);
    }

    // [任意线程] 记一条。
    void post(const QString &text) const { Q_EMIT posted(QDateTime::currentDateTime(), text); }

    // [任意线程] post 的回调形态：交给通用件（参数控件、图表）——它们对 DeviceLog 零认知，std::function 的类型
    // 消除只在这道边界发生。捕获的是本对象：拿去用的都是同一台设备的零件，寿命不长于它。
    // （2026-09-14 收拢：从前两台采集卡官邸各有一个静态 postTo、四个设备页各有一个 showMsg_，一模一样。）
    [[nodiscard]] std::function<void(const QString &)> poster() const
    {
        return [this](const QString &text) { post(text); };
    }

    // [主] 当前全部条目，最旧在前（日志栏初次铺开时用；此后逐条接 appended）。
    [[nodiscard]] QList<Entry> entries() const
    {
        QList<Entry> out;
        out.reserve(count_);
        for (int i = 0; i < count_; ++i)
            out.append(ring_[(head_ + i) % kCapacity]);
        return out;
    }

    // [主] QML 日志栏读这一份（"HH:mm:ss  正文"，最旧在前）。
    [[nodiscard]] QStringList lines() const
    {
        QStringList out;
        out.reserve(count_);
        for (int i = 0; i < count_; ++i)
        {
            const Entry &e = ring_[(head_ + i) % kCapacity];
            out << e.at.toString(QStringLiteral("HH:mm:ss  ")) + e.text;
        }
        return out;
    }

Q_SIGNALS:
    // [任意线程发射] post 的载体，只连本对象的 append；外部请接 appended。
    void posted(QDateTime at, QString text) const;
    // [主] 一条新消息已入环。
    void appended(QDateTime at, QString text) const;

private Q_SLOTS:
    void append(const QDateTime &at, const QString &text)
    {
        int slot;
        if (count_ < kCapacity)
            slot = (head_ + count_++) % kCapacity; // 未满：尾部追加
        else
        {
            slot = head_;                       // 满：覆盖最旧
            head_ = (head_ + 1) % kCapacity;
        }
        ring_[slot] = {at, text};
        Q_EMIT appended(at, text);
    }

private:
    std::array<Entry, kCapacity> ring_{};
    int head_ = 0;
    int count_ = 0;
};
