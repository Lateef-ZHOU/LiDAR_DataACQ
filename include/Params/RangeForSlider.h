#pragma once
#include <functional>
#include <type_traits>
#include <QLabel>
#include <QList>
#include <QWidget>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include "Widgets/RangeSlider.h"

// ============================================================
// 范围滑块参数对象（全部定义于本文件）—— RangeForLineEdit 的滑块孪生，同构三层：
//
//   RangeForSliderBase : QObject      ← label_/slider_/messageCallback_/connect/纯虚槽
//     └─ RangeForSlider<T>            ← 类型化存取（T↔qint64 转换）+ onRangeChanged 消息
//          ├─ IntRangeForSlider
//          └─ Int64RangeForSlider
//
// widget（RangeSlider）统一 qint64 内核；模板层只做类型语义（int / qint64）与信号桥接。
// 变动发 rangeEdited(lower, upper)——与 IntRangeForLineEdit / Int64RangeForLineEdit 同名同签，
// 便于把范围类 LineEdit 顶替成双滑块。Q_OBJECT 不能模板化，故信号落在具体类、槽落在非模板 Base。
// ============================================================

// ============================================================
// RangeForSliderBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽
// ============================================================
class RangeForSliderBase : public QObject
{
    Q_OBJECT
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注）：双头滑块，量程可动 ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(qint64 lowerValue READ lowerRaw NOTIFY skinChanged)
    Q_PROPERTY(qint64 upperValue READ upperRaw NOTIFY skinChanged)
    Q_PROPERTY(qint64 minimum READ minRaw NOTIFY skinChanged)
    Q_PROPERTY(qint64 maximum READ maxRaw NOTIFY skinChanged)
public:
    explicit RangeForSliderBase(const QString &text, qint64 min, qint64 max, qint64 lower, qint64 upper,
                                std::function<void(const QString &)> messageCallback, QObject *parent = nullptr)
        : QObject(parent),
          labelText_(text),
          label_(new QLabel(text)),
          slider_(new RangeSlider(min, max, lower, upper)),
          messageCallback_(std::move(messageCallback))
    {
        settle_.setSingleShot(true);
        settle_.setInterval(kSettleMs);
        connect(slider_, &RangeSlider::rangeChanged, this, &RangeForSliderBase::onSliderRange);
        connect(&settle_, &QTimer::timeout, this, &RangeForSliderBase::onSettled);
    }

    static constexpr int kSettleMs = 250; // 多久没动算"滑完了"

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] RangeSlider *slider() const { return slider_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——下拉 / 勾选 / 滑块三族的值就存在控件里，那是改造不是清理。
    [[nodiscard]] QList<QWidget *> editors() const { return {slider_}; }

    // ── QML 皮的读口（两端与量程仍存在 RangeSlider 里，两张皮读同一份；qint64 内核，类型语义归 TBase）──
    [[nodiscard]] QString kind() const { return QStringLiteral("range-slider"); }
    [[nodiscard]] QString labelText() const { return labelText_; }
    [[nodiscard]] qint64 lowerRaw() const { return slider_ ? slider_->lower() : 0; }
    [[nodiscard]] qint64 upperRaw() const { return slider_ ? slider_->upper() : 0; }
    [[nodiscard]] qint64 minRaw() const { return slider_ ? slider_->minimum() : 0; }
    [[nodiscard]] qint64 maxRaw() const { return slider_ ? slider_->maximum() : 0; }
    // QML 拖完一次：走的还是控件那条路（setLower/setUpper → rangeChanged → 同一个提交流程）。
    Q_INVOKABLE void slide(const qint64 lower, const qint64 upper)
    {
        if (!slider_)
            return;
        slider_->setLower(lower);
        slider_->setUpper(upper);
    }

signals:
    void skinChanged();

protected:
    // rangeChanged 的虚槽：TBase<T> override 里做 T 化 + 发具体信号 + 消息（详见 RangeForSlider<T>）。
    virtual void onRangeChanged(qint64 lower, qint64 upper) = 0;

    QString labelText_;
    QPointer<QLabel> label_;
    QPointer<RangeSlider> slider_;
    QTimer settle_; // 滑停判据（见 onSliderRange）
    std::function<void(const QString &)> messageCallback_;

private:
    // 控件那头两端变了：先走原来的提交流程，再告诉 QML 皮（次序要紧——QML 读到的必须是落定后的状态）。
    //
    // **信号跟手、日志等滑停**（2026-09-21）：与 IntParamForSlider 不同，本族的 rangeEdited 一路发——
    // 图表要的正是拖着看的实时预览，一帧也不欠；扰人的只是每一格刷一条日志，故只把**那一条**
    // 压到静置之后再报（判据同 ParamForSlider：滚轮 / 键盘 / QML 拖动通吃）。
    void onSliderRange(const qint64 lower, const qint64 upper)
    {
        onRangeChanged(lower, upper);
        emit skinChanged();
        settle_.start();
    }

    void onSettled()
    {
        if (messageCallback_ && slider_)
            messageCallback_(labelText_ +
                             QStringLiteral("：[%1, %2]").arg(slider_->lower()).arg(slider_->upper()));
    }
};

// ============================================================
// RangeForSlider<T> — 模板基类：类型化存取 + 信号桥接
// ============================================================
template<typename T> class RangeForSlider : public RangeForSliderBase
{
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, qint64>,
                  "RangeForSlider<T>: T must be int or qint64");

public:
    explicit RangeForSlider(const QString &text, T defaultLower, T defaultUpper, T min, T max,
                            std::function<void(const T &, const T &)> callback,
                            std::function<void(const QString &)> messageCallback = {},
                            QObject *parent = nullptr)
        : RangeForSliderBase(text, min, max, defaultLower, defaultUpper, std::move(messageCallback), parent),
          callback_(std::move(callback)) {}

    virtual ~RangeForSlider() = default;

    [[nodiscard]] T lower() const { return static_cast<T>(slider_->lower()); }
    [[nodiscard]] T upper() const { return static_cast<T>(slider_->upper()); }
    [[nodiscard]] T rangeMin() const { return static_cast<T>(slider_->minimum()); }
    [[nodiscard]] T rangeMax() const { return static_cast<T>(slider_->maximum()); }

    void setLower(const T v)
    {
        QSignalBlocker blocker(slider_);
        slider_->setLower(v);
        emit skinChanged(); // blocker 压住了控件那条路，QML 皮手动跟上
    }
    void setUpper(const T v)
    {
        QSignalBlocker blocker(slider_);
        slider_->setUpper(v);
        emit skinChanged();
    }
    // 动态量程：重夹 lower/upper，若被动变动则 slider 发 rangeChanged → onRangeChanged → 具体信号。
    // （功率谱自适应、时间窗滚动的入口；此处不屏蔽信号，正是要让视图跟上变动。）
    void setRangeLimits(const T min, const T max)
    {
        slider_->setRangeLimits(min, max);
        emit skinChanged(); // 量程本身也是皮上要显示的东西
    }

protected:
    // 虚槽体（依赖 T：qint64→T 化 + 发具体信号）。callback_ 由具体类注入，emit 其类型化信号。
    void onRangeChanged(const qint64 lower, const qint64 upper) override
    {
        if (callback_)
            callback_(static_cast<T>(lower), static_cast<T>(upper));
        // 日志不在这里报——挪到 Base 的 onSettled（滑停才报一条，见那里的注）
    }

private:
    std::function<void(const T &, const T &)> callback_;
};


// ------------------------------------------------------------
// IntRangeForSlider —— int 具体化
// ------------------------------------------------------------
class IntRangeForSlider final : public RangeForSlider<int>
{
    Q_OBJECT
public:
    // 固定范围：初始 handle 落在 [defaultLower, defaultUpper]
    explicit IntRangeForSlider(const QString &text, const int defaultLower, const int defaultUpper,
                               const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               QObject *parent = nullptr)
        : RangeForSlider<int>(text, defaultLower, defaultUpper, min, max,
                              [this](const int &l, const int &u) { emit rangeEdited(l, u); },
                              std::move(messageCallback), parent) {}

    // 全幅初始：两 handle 默认落在 [min, max] 两端
    explicit IntRangeForSlider(const QString &text, const int min, const int max,
                               std::function<void(const QString &)> messageCallback = {},
                               QObject *parent = nullptr)
        : IntRangeForSlider(text, min, max, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const int &lower, const int &upper);
};


// ------------------------------------------------------------
// Int64RangeForSlider —— qint64 具体化（功率谱、时间窗等越 32 位值域）
// ------------------------------------------------------------
class Int64RangeForSlider final : public RangeForSlider<qint64>
{
    Q_OBJECT
public:
    explicit Int64RangeForSlider(const QString &text, const qint64 defaultLower, const qint64 defaultUpper,
                                 const qint64 min, const qint64 max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr)
        : RangeForSlider<qint64>(text, defaultLower, defaultUpper, min, max,
                                 [this](const qint64 &l, const qint64 &u) { emit rangeEdited(l, u); },
                                 std::move(messageCallback), parent) {}

    explicit Int64RangeForSlider(const QString &text, const qint64 min, const qint64 max,
                                 std::function<void(const QString &)> messageCallback = {},
                                 QObject *parent = nullptr)
        : Int64RangeForSlider(text, min, max, min, max, std::move(messageCallback), parent) {}

signals:
    void rangeEdited(const qint64 &lower, const qint64 &upper);
};
