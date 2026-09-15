#pragma once
#include <QAbstractButton>
#include <QButtonGroup>
#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPen>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QWidget>

// ============================================================
// CollectionTab — 合集栏上的一个标签：状态点 + 名称 + 副标题（链路），可选中
// ============================================================
class CollectionTab final : public QAbstractButton
{
    Q_OBJECT
public:
    CollectionTab(const QString &name, const QString &sub, QWidget *parent = nullptr)
        : QAbstractButton(parent), name_(name), sub_(sub)
    {
        setCheckable(true);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setToolTip(name + QStringLiteral(" · 未连接"));
    }

    [[nodiscard]] QSize sizeHint() const override
    {
        const QFontMetrics fm(font());
        return {qMax(160, 36 + qMax(fm.horizontalAdvance(name_), fm.horizontalAdvance(sub_))), 2 * fm.height() + 12};
    }

public slots:
    // 连接态：直接接设备的 connectionChanged（事件驱动，2026-09-15）。
    void setConnected(const bool connected)
    {
        connected_ = connected;
        refreshTip();
        update();
    }

    // 占用态：锁没有事件，点标签时由窗口现问喂进来（见 WorkbenchWindow::refreshStates）。
    void setLock(const bool locked, const QString &holder)
    {
        locked_ = locked;
        holder_ = holder;
        refreshTip();
        update();
    }

    // 任务标签的状态（运行中 / 空闲）：点开始 / 停止与切标签页时由窗口喂进来。
    void setRunning(const bool running)
    {
        running_ = running;
        setToolTip(name_ + (running ? QStringLiteral(" · 运行中") : QStringLiteral(" · 空闲")));
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette &pal = palette();
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (isChecked())
        {
            p.setPen(pal.color(QPalette::Mid));
            p.setBrush(pal.color(QPalette::Base));
            p.drawRoundedRect(r, 6, 6);
        }
        else if (underMouse())
        {
            p.setPen(Qt::NoPen);
            p.setBrush(pal.color(QPalette::Midlight));
            p.drawRoundedRect(r, 6, 6);
        }
        if (hasFocus())
        {
            p.setPen(QPen(pal.color(QPalette::Highlight), 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(2, 2, -2, -2), 5, 5);
        }

        // 状态点：任务运行中琥珀；设备被占用青、已连接绿、未连接灰（占用者名字在悬停提示里）
        p.setPen(Qt::NoPen);
        p.setBrush(running_   ? QColor(154, 91, 19)
                   : locked_  ? QColor(11, 122, 131)
                   : connected_ ? QColor(43, 134, 83)
                                : pal.color(QPalette::Mid));
        p.drawEllipse(QPointF(16, height() / 2.0), 4, 4);

        const int x = 30, w = width() - x - 8, half = height() / 2;
        QFont nameFont = font();
        nameFont.setBold(isChecked());
        p.setFont(nameFont);
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRect(x, 4, w, half - 4), Qt::AlignLeft | Qt::AlignBottom, name_);
        p.setFont(font());
        p.setPen(pal.color(QPalette::PlaceholderText));
        p.drawText(QRect(x, half + 1, w, half - 5), Qt::AlignLeft | Qt::AlignTop, sub_);
    }

private:
    void refreshTip()
    {
        QString tip = name_ + (connected_ ? QStringLiteral(" · 已连接") : QStringLiteral(" · 未连接"));
        if (locked_)
            tip += holder_.isEmpty() ? QStringLiteral(" · 被占用") : QStringLiteral(" · 被「%1」占用").arg(holder_);
        setToolTip(tip);
    }

    QString name_;
    QString sub_;
    bool connected_ = false;
    bool locked_ = false;
    QString holder_; // 占用者名字（仅 locked_ 时有意义，悬停提示用）
    bool running_ = false;
};

// ============================================================
// CollectionBar — 顶部合集栏（2026-09-14，新工作台）
//
// 两组：设备（每台一个标签）与任务（第一版固定一个）。点哪个就切到哪一页（pageRequested 带页码）。
// 新增设备 / 任务的入口还没有——不留点了没反应的按钮。
// ============================================================
class CollectionBar final : public QWidget
{
    Q_OBJECT
public:
    explicit CollectionBar(QWidget *parent = nullptr)
        : QWidget(parent), devices_(new QHBoxLayout), tasks_(new QHBoxLayout)
    {
        auto *label = new QLabel(QStringLiteral("设备"));
        label->setForegroundRole(QPalette::PlaceholderText);
        auto *separator = new QFrame;
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);
        auto *taskLabel = new QLabel(QStringLiteral("任务"));
        taskLabel->setForegroundRole(QPalette::PlaceholderText);

        devices_->setSpacing(4);
        tasks_->setSpacing(4);
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(10, 6, 10, 6);
        h->setSpacing(8);
        h->addWidget(label);
        h->addLayout(devices_);
        h->addWidget(separator);
        h->addWidget(taskLabel);
        h->addLayout(tasks_);
        h->addStretch();

        group_.setExclusive(true);
        connect(&group_, &QButtonGroup::idClicked, this, &CollectionBar::pageRequested);
    }

    // 加一台设备的标签，pageIndex = 它在页面栈里的下标。第一个加进来的默认选中。
    CollectionTab *addDevice(const QString &name, const QString &sub, const int pageIndex)
    {
        auto *tab = new CollectionTab(name, sub);
        group_.addButton(tab, pageIndex);
        devices_->addWidget(tab);
        if (group_.buttons().size() == 1)
            tab->setChecked(true);
        return tab;
    }

    // 加一个任务的标签（与设备标签同一互斥组）。
    CollectionTab *addTask(const QString &name, const QString &sub, const int pageIndex)
    {
        auto *tab = new CollectionTab(name, sub);
        tab->setRunning(false);
        group_.addButton(tab, pageIndex);
        tasks_->addWidget(tab);
        return tab;
    }

signals:
    void pageRequested(int pageIndex);

private:
    QHBoxLayout *devices_; // 布局接管所有权
    QHBoxLayout *tasks_;
    QButtonGroup group_;   // 只管互斥与页码；标签归布局
};
