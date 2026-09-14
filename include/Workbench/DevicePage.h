#pragma once
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QPointer>
#include <QScrollArea>
#include <QString>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceBase/DeviceBase.h"
#include "Workbench/CollapsibleSection.h"
#include "Workbench/LogPanel.h"

// ============================================================
// DevicePage — 一台设备的页面框架（2026-09-14，新工作台）
//
// 布局：[ 图表集（标签页，撑满）| 右栏：设备连接 / 状态展示 / 设备控制（可滚动）]
//                               [       日志（右下角）                      ]
// 右栏四块都是可展开 / 收起的分区（CollapsibleSection）。日志放右下角而不是底部通栏：每行字不多，
// 不该占整个页面的宽度（2026-09-14 用户调整）。
// 框架不认识型号：型号页继承本类，构造体里把官邸的图表借来挂上、把控件放进三个分区。
// **设备页不知道任务**——这里只有本台设备自己的事：连没连上、它的日志、它的控件。
//
// **连接状态**：每 500 ms 查一次 isOpen（Handle 的连接真值，任意线程可读），变了才发 connectedChanged。
// 合集栏标签的状态点接这个信号；"状态展示"分区的第一行由本类自己刷。
//
// **图表是借来的**：图表归官邸值持有，挂进标签页只是换了 parent。本页必须先于设备析构（页里的协程拿着
// 设备引用），可 Qt 会在页面析构时连带删掉子控件——那就把官邸的图表删了第二次。故析构第一件事是把借来
// 的图表摘出去（setParent(nullptr)），由官邸自己去删。**标签页里只放借来的图表**，本页自己造的控件一律进右栏。
// ============================================================
class DevicePage : public QWidget
{
    Q_OBJECT
public:
    explicit DevicePage(const DeviceBase &device, QWidget *parent = nullptr)
        : QWidget(parent), device_(device), charts_(new QTabWidget),
          connection_(new CollapsibleSection(QStringLiteral("设备连接"))),
          status_(new CollapsibleSection(QStringLiteral("状态展示"))),
          control_(new CollapsibleSection(QStringLiteral("设备控制"))), state_(new QLabel)
    {
        charts_->setDocumentMode(true);
        status_->addWidget(state_);

        // 右栏上部：三个分区，内容多了就滚动
        auto *railBody = new QWidget;
        auto *rail = new QVBoxLayout(railBody);
        rail->setContentsMargins(8, 8, 8, 8);
        rail->setSpacing(8);
        rail->addWidget(connection_);
        rail->addWidget(status_);
        rail->addWidget(control_);
        rail->addStretch();

        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(railBody);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        // 右栏下部：日志
        auto *log = new CollapsibleSection(QStringLiteral("日志"));
        log->addWidget(new LogPanel(device.log()));

        auto *right = new QWidget;
        right->setFixedWidth(400);
        auto *rv = new QVBoxLayout(right);
        rv->setContentsMargins(0, 0, 8, 8);
        rv->setSpacing(0);
        rv->addWidget(scroll, 1);
        rv->addWidget(log);

        auto *separator = new QFrame;
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);

        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(0);
        h->addWidget(charts_, 1);
        h->addWidget(separator);
        h->addWidget(right);

        showConnected();
        poll_.setInterval(500);
        connect(&poll_, &QTimer::timeout, this, &DevicePage::pollConnection);
        poll_.start();
    }

    ~DevicePage() override
    {
        for (const auto &chart : borrowed_)
            if (chart)
                chart->setParent(nullptr); // 摘出去：图表归官邸删，不随本页删
    }

    [[nodiscard]] bool connected() const noexcept { return connected_; }

signals:
    void connectedChanged(bool connected);

protected:
    // 借官邸的图表挂一个标签页（不夺所有权，见类注）。
    void addChart(QWidget &chart, const QString &title)
    {
        charts_->addTab(&chart, title);
        borrowed_.append(&chart);
    }

    // 往三个分区里放控件（控件归本页所有），各自按调用先后自上而下排。
    void addConnectionWidget(QWidget *widget) { connection_->addWidget(widget); }
    void addStatusWidget(QWidget *widget) { status_->addWidget(widget); }
    void addControlWidget(QWidget *widget) { control_->addWidget(widget); }

private slots:
    void pollConnection()
    {
        const bool now = device_.isOpen();
        if (now == connected_)
            return;
        connected_ = now;
        showConnected();
        emit connectedChanged(connected_);
    }

private:
    void showConnected()
    {
        state_->setText(connected_ ? QStringLiteral("<span style='color:#2B8653'>●</span> 已连接")
                                   : QStringLiteral("<span style='color:#8A969C'>●</span> 未连接"));
    }

    const DeviceBase &device_;
    QTabWidget *charts_; // 布局接管所有权
    CollapsibleSection *connection_;
    CollapsibleSection *status_;
    CollapsibleSection *control_;
    QLabel *state_;
    QTimer poll_;
    QList<QPointer<QWidget>> borrowed_; // 借来的图表（QPointer：官邸若先删了它，这里自动变空）
    bool connected_ = false;
};
