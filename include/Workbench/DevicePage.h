#pragma once
#include <QFrame>
#include <QGroupBox>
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
#include "Workbench/LogPanel.h"

// ============================================================
// DevicePage — 一台设备的页面框架（2026-09-14，新工作台）
//
// 布局：[ 图表集（标签页，撑满）| 右栏（连接状态 + 型号卡片，可滚动）]
//       [ 日志通栏（本台设备自己的 DeviceLog）                       ]
// 框架不认识型号：型号页（SqafPage / HfnlPage …）继承本类，构造体里把官邸的图表借来挂上、把自己的
// 控件卡片塞进右栏。**设备页不知道任务**——这里只有本台设备自己的事：连没连上、它的日志、它的控件。
//
// **连接状态**：每 500 ms 查一次 isOpen（Handle 的连接真值，任意线程可读），变了才发 connectedChanged。
// 合集栏标签的状态点接这个信号；右栏顶部的状态行由本类自己刷。
//
// **图表是借来的**：图表归官邸值持有，挂进标签页只是换了 parent。本页必须先于设备析构（页里的测试
// 协程拿着设备引用），可 Qt 会在页面析构时连带删掉子控件——那就把官邸的图表删了第二次。故析构第一件事
// 是把借来的图表摘出去（setParent(nullptr)），由官邸自己去删。**标签页里只放借来的图表**，本页自己造的
// 控件一律进右栏。
// ============================================================
class DevicePage : public QWidget
{
    Q_OBJECT
public:
    explicit DevicePage(const DeviceBase &device, QWidget *parent = nullptr)
        : QWidget(parent), device_(device), charts_(new QTabWidget), rail_(new QVBoxLayout),
          status_(new QLabel)
    {
        charts_->setDocumentMode(true);

        auto *railBody = new QWidget;
        railBody->setLayout(rail_);
        rail_->setContentsMargins(8, 8, 8, 8);
        rail_->setSpacing(8);
        rail_->addWidget(status_);
        rail_->addStretch();

        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(railBody);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFixedWidth(360);

        auto *top = new QHBoxLayout;
        top->setContentsMargins(0, 0, 0, 0);
        top->setSpacing(0);
        top->addWidget(charts_, 1);
        top->addWidget(scroll);

        auto *separator = new QFrame;
        separator->setFrameShape(QFrame::HLine);
        separator->setFrameShadow(QFrame::Sunken);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addLayout(top, 1);
        v->addWidget(separator);
        v->addWidget(new LogPanel(device.log()));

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

    // 右栏加一张卡片（卡片归本页所有），按调用先后自上而下排。
    void addRailCard(const QString &title, QWidget *body)
    {
        auto *card = new QGroupBox(title);
        auto *layout = new QVBoxLayout(card);
        layout->setContentsMargins(8, 8, 8, 8);
        layout->addWidget(body);
        rail_->insertWidget(rail_->count() - 1, card); // 插在末尾的弹簧之前
    }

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
        status_->setText(connected_ ? QStringLiteral("<span style='color:#2B8653'>●</span> 已连接")
                                    : QStringLiteral("<span style='color:#8A969C'>●</span> 未连接"));
    }

    const DeviceBase &device_;
    QTabWidget *charts_; // 布局接管所有权
    QVBoxLayout *rail_;
    QLabel *status_;
    QTimer poll_;
    QList<QPointer<QWidget>> borrowed_; // 借来的图表（QPointer：官邸若先删了它，这里自动变空）
    bool connected_ = false;
};
