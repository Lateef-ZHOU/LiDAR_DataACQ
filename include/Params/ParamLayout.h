#pragma once
#include <concepts>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QVBoxLayout>
#include <QWidget>

// ============================================================
// ParamLayout.h —— 参数控件的**摆放工厂**：参数对象只出借控件，怎么摆归这里
//
// **为什么单独立一层**（2026-09-20，迁 QML 的第一刀）：到了 QML，参数对象要删掉全部控件出借口
// （`label()` / `edit()` / `slider()` / `combo()` / `editors()` …），改成 `Q_PROPERTY`。
// 那一刀的代价与调用点数量成正比——从前散在各官邸与图表里 40 多处，现在收敛到本文件几处。
// **值内核（取值、校验、免疫、信号）一个字不动**，将来删的只有"皮"这一层。
//
// **工厂是模板不是虚接口**：各参数类之间没有共享实现，只共享形状（`label()` + `editors()`），
// 用 concept 约束即可，不必为摆放造继承（见记忆 feedback_abstraction_philosophy）。
//
// 两种摆法，对应界面上本来就有的两种形制：
//   · `controlStrip(...)`  图表底部的控件条：每个参数一列「上 label + 下并排编辑框」，列间竖线分隔。
//   · `addParamRow(...)`   设备页分区里的表单行：label 在左、编辑框在右。
// ============================================================

// 参数对象交得出「一个提示词 + 若干编辑框」就能摆
template <typename P>
concept ParamWithWidgets = requires(const P &p) {
    { p.label() } -> std::convertible_to<QLabel *>;
    { p.editors() } -> std::convertible_to<QList<QWidget *>>;
};

// 竖线分隔条（控件条里列与列之间）
[[nodiscard]] inline QWidget *paramSeparator()
{
    auto *line = new QFrame;
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Sunken);
    return line;
}

// 一列：上 label（加粗）+ 下并排编辑框。
// 列宽随 label / 编辑框较宽者自适应 → 提示词可以写得更详细。
template <ParamWithWidgets P>
[[nodiscard]] QWidget *paramColumn(const P &param)
{
    auto *column = new QWidget;
    auto *stack = new QVBoxLayout(column);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(2);

    if (QLabel *label = param.label())
    {
        QFont bold = label->font();
        bold.setBold(true);
        label->setFont(bold);
        stack->addWidget(label);
    }
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    for (QWidget *editor : param.editors())
        row->addWidget(editor);
    stack->addLayout(row);
    return column;
}

// 一条控件条：若干列等宽铺开，列间竖线分隔，整体一行。
// 交出去即归调用方的布局（Qt 对象树接管）。
template <ParamWithWidgets... Ps>
[[nodiscard]] QWidget *controlStrip(const Ps &...params)
{
    auto *strip = new QWidget;
    auto *row = new QHBoxLayout(strip);
    row->setContentsMargins(8, 4, 8, 4);
    bool first = true;
    const auto put = [&](const auto &param) {
        if (!first)
            row->addWidget(paramSeparator());
        first = false;
        row->addWidget(paramColumn(param), 1);
    };
    (put(params), ...);
    return strip;
}

// 表单一行：label 在左、编辑框在右（多个编辑框并排占右半边）。
template <ParamWithWidgets P>
inline void addParamRow(QFormLayout *form, const P &param)
{
    const QList<QWidget *> editors = param.editors();
    if (editors.size() == 1)
    {
        form->addRow(param.label(), editors.front());
        return;
    }
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    for (QWidget *editor : editors)
        row->addWidget(editor);
    form->addRow(param.label(), row);
}
