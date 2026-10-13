#pragma once
#include <QObject>
#include <QString>
#include <QStringList>

#include "Algorithm/Sim/WindField.h" // 风场值类

// ============================================================
// WindFieldSource —— 虚拟风场源：页面上可编辑的风场描述，交 field() 出值类
//
// 它是虚拟采集卡的"连接对象"（真卡连网卡，虚拟卡连风场）。只有描述与出值，没有行为；
// 改了就发 changed（官邸记一条日志）；场景快照由官邸按节拍从 field() 现出，不在这里推。
// 两种风场：匀强、线性剪切（分层那种先不上页面，算法层已能做）。
// ============================================================
class WindFieldSource final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList kinds READ kinds CONSTANT)
    Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY changed)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY changed)             // 地面风速（m/s）
    Q_PROPERTY(double direction READ direction WRITE setDirection NOTIFY changed) // 地面风向（°，来向）
    Q_PROPERTY(double vertical READ vertical WRITE setVertical NOTIFY changed)    // 垂直速度（m/s）
    Q_PROPERTY(double speedGain READ speedGain WRITE setSpeedGain NOTIFY changed) // 剪切：每千米风速增量
    Q_PROPERTY(double directionGain READ directionGain WRITE setDirectionGain NOTIFY changed) // 每千米风向增量
    Q_PROPERTY(double top READ top WRITE setTop NOTIFY changed)                   // 剪切顶高（m）
public:
    explicit WindFieldSource(QObject *parent = nullptr) : QObject(parent) {}

    [[nodiscard]] static QStringList kinds() { return {QStringLiteral("匀强"), QStringLiteral("线性剪切")}; }
    [[nodiscard]] int kind() const noexcept { return kind_; }
    [[nodiscard]] double speed() const noexcept { return speed_; }
    [[nodiscard]] double direction() const noexcept { return direction_; }
    [[nodiscard]] double vertical() const noexcept { return vertical_; }
    [[nodiscard]] double speedGain() const noexcept { return speedGain_; }
    [[nodiscard]] double directionGain() const noexcept { return directionGain_; }
    [[nodiscard]] double top() const noexcept { return top_; }

    void setKind(const int v) { assign(kind_, v); }
    void setSpeed(const double v) { assign(speed_, v); }
    void setDirection(const double v) { assign(direction_, v); }
    void setVertical(const double v) { assign(vertical_, v); }
    void setSpeedGain(const double v) { assign(speedGain_, v); }
    void setDirectionGain(const double v) { assign(directionGain_, v); }
    void setTop(const double v) { assign(top_, v); }

    // 一句话描述（日志用）。
    [[nodiscard]] QString describe() const
    {
        const QString base = QStringLiteral("%1 m/s 自 %2°，垂直 %3 m/s")
                                 .arg(speed_, 0, 'f', 1).arg(direction_, 0, 'f', 0).arg(vertical_, 0, 'f', 1);
        if (kind_ == 1)
            return QStringLiteral("线性剪切，地面 ") + base +
                   QStringLiteral("，每千米风速 %1 m/s、风向 %2°，顶高 %3 m")
                       .arg(speedGain_, 0, 'f', 1).arg(directionGain_, 0, 'f', 0).arg(top_, 0, 'f', 0);
        return QStringLiteral("匀强，") + base;
    }

    // 当前描述出一张风场（值类，worker 拿去合成）。
    [[nodiscard]] WindField field() const
    {
        if (kind_ == 1)
            return WindField::linearShear(speed_, speedGain_, direction_, directionGain_, top_, vertical_);
        return WindField::uniform(speed_, direction_, vertical_);
    }

Q_SIGNALS:
    void changed();

private:
    template <typename T>
    void assign(T &slot, const T v)
    {
        if (slot == v)
            return;
        slot = v;
        Q_EMIT changed();
    }
    int kind_ = 0;
    double speed_ = 10.0;
    double direction_ = 270.0;
    double vertical_ = 0.0;
    double speedGain_ = 5.0;
    double directionGain_ = 30.0;
    double top_ = 3000.0;
};
