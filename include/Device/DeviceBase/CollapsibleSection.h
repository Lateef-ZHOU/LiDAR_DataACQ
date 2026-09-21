#pragma once
#include <QFont>
#include <QFrame>
#include <QLabel>
#include <QLayout>
#include <QSignalBlocker>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

// ============================================================
// CollapsibleSection — 设备页右栏的一个可展开 / 收起的分区（标题行 + 内容）
//
// **住设备栈基层**（2026-09-14 用户裁定：Qt 没有现成的可折叠分区，自造件放基层）。分区由设备自己做：
// **2026-09-21 起只剩任务页在用**（五台设备的页面已整页 QML，那边的对应物是 qml/Section.qml）。
// 从前的用法：DeviceBase 立 makeSections，族层定有哪几块，官邸填内容；做好交出去即归设备页，
// 设备不再管它的寿命。设备页只管摆。
// 点标题行收起或展开内容；收起时标题行留着——看得见"这里有东西"。
// ============================================================
class CollapsibleSection final : public QFrame
{
    Q_OBJECT
public:
    explicit CollapsibleSection(const QString &title, QWidget *parent = nullptr)
        : QFrame(parent), header_(new QToolButton), body_(new QWidget), bodyLayout_(new QVBoxLayout(body_))
    {
        setFrameShape(QFrame::StyledPanel);

        header_->setText(title);
        header_->setCheckable(true);
        header_->setChecked(true);
        header_->setAutoRaise(true);
        header_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header_->setArrowType(Qt::DownArrow);
        header_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        QFont bold = header_->font();
        bold.setBold(true);
        header_->setFont(bold);

        bodyLayout_->setContentsMargins(8, 2, 8, 8);
        bodyLayout_->setSpacing(6);

        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(2, 2, 2, 2);
        v->setSpacing(0);
        v->addWidget(header_);
        v->addWidget(body_);

        connect(header_, &QToolButton::toggled, this, &CollapsibleSection::setExpanded);
    }

    // 往内容区追加（归本分区所有），自上而下排。
    void addWidget(QWidget *widget) { bodyLayout_->addWidget(widget); }
    void addLayout(QLayout *layout) { bodyLayout_->addLayout(layout); }

    // 分区里的小标题（加粗一行），把一块分区再分几段。
    void addSubtitle(const QString &text)
    {
        auto *label = new QLabel(text);
        QFont bold = label->font();
        bold.setBold(true);
        label->setFont(bold);
        bodyLayout_->addWidget(label);
    }

public slots:
    void setExpanded(const bool expanded)
    {
        body_->setVisible(expanded);
        header_->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        if (header_->isChecked() != expanded)
        {
            const QSignalBlocker blocker(header_);
            header_->setChecked(expanded);
        }
    }

private:
    QToolButton *header_; // 布局接管所有权
    QWidget *body_;
    QVBoxLayout *bodyLayout_;
};
