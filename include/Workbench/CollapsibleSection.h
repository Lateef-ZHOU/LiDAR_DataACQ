#pragma once
#include <QFont>
#include <QFrame>
#include <QSignalBlocker>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

// ============================================================
// CollapsibleSection — 右栏的一个可展开 / 收起的分区（标题行 + 内容）
//
// 设备页右栏的四块（设备连接、状态展示、设备控制、日志）统一用它：点标题行收起或展开内容，
// 收起时标题行留着——看得见"这里有东西"。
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

    // 往内容区追加一个控件（归本分区所有），自上而下排。
    void addWidget(QWidget *widget) { bodyLayout_->addWidget(widget); }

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
