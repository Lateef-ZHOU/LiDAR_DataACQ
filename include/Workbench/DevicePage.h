#pragma once
#include <QFrame>
#include <QHBoxLayout>
#include <QList>
#include <QPointer>
#include <QScrollArea>
#include <QString>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include "Device/DeviceBase/CollapsibleSection.h"
#include "Device/DeviceBase/DeviceBase.h"
#include "Workbench/LogPanel.h"

// ============================================================
// DevicePage — 一台设备的页面（2026-09-14 新工作台；同日收紧为通用框架，四个型号页整批删除）
//
// 布局：[ 图表（一张直接铺满，多张进标签页）| 右栏：设备做好交出来的分区（可滚动）]
//                                              [ 日志（右下角）                  ]
// **本类不认识型号，也不认识族**：图表经 DeviceBase::charts() 借来，右栏分区经 makeSections() 现做现交
// （族层定有哪几块、官邸填内容，交出即归本页）。本类只摆，另管日志与连接状态。
// 日志放右下角而不是底部通栏：每行字不多，不该占整个页面的宽度。
// **设备页不知道任务**——这里只有本台设备自己的事。
//
// **连接状态**：每 500 ms 查一次 isOpen，变了才发 connectedChanged（合集栏标签的状态点接它）。
//
// **图表是借来的**：归设备值持有，挂上只是换了 parent。本页先于设备析构，而 Qt 会在页面析构时连带删掉子控件
// ——那就把设备的图表删了第二次。故析构第一件事是把借来的图表摘出去（setParent(nullptr)），由设备自己去删。
// 分区不同：它们是设备现做交出来的，归本页，随本页一起删。
// ============================================================
class DevicePage final : public QWidget
{
    Q_OBJECT
public:
    explicit DevicePage(DeviceBase &device, QWidget *parent = nullptr) : QWidget(parent), device_(device)
    {
        // 左：图表。一张直接铺满，不套标签页；多张进标签页，标题取各图的 windowTitle。
        const QList<QWidget *> charts = device.charts();
        QWidget *chartArea;
        if (charts.size() == 1)
            chartArea = charts.front();
        else
        {
            auto *tabs = new QTabWidget;
            tabs->setDocumentMode(true);
            for (auto *chart : charts)
                tabs->addTab(chart, chart->windowTitle());
            chartArea = tabs;
        }
        for (auto *chart : charts)
            borrowed_.append(chart);

        // 右栏上部：设备交出来的分区，内容多了就滚动
        auto *railBody = new QWidget;
        auto *rail = new QVBoxLayout(railBody);
        rail->setContentsMargins(8, 8, 8, 8);
        rail->setSpacing(8);
        for (auto *section : device.makeSections())
            rail->addWidget(section);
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
        h->addWidget(chartArea, 1);
        h->addWidget(separator);
        h->addWidget(right);

        poll_.setInterval(500);
        connect(&poll_, &QTimer::timeout, this, &DevicePage::pollConnection);
        poll_.start();
    }

    ~DevicePage() override
    {
        for (const auto &chart : borrowed_)
            if (chart)
                chart->setParent(nullptr); // 摘出去：图表归设备删，不随本页删
    }

signals:
    void connectedChanged(bool connected);

private slots:
    void pollConnection()
    {
        const bool now = device_.isOpen();
        if (now == connected_)
            return;
        connected_ = now;
        emit connectedChanged(connected_);
    }

private:
    const DeviceBase &device_;
    QTimer poll_;
    QList<QPointer<QWidget>> borrowed_; // 借来的图表（QPointer：设备若先删了它，这里自动变空）
    bool connected_ = false;
};
