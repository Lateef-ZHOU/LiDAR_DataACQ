#pragma once
#include <QRegularExpressionValidator>

// ============================================================
// LenientValidator —— 宽松校验器
//
// 非法字符仍拒绝（Invalid），但把 Intermediate 视为 Acceptable，确保"部分输入"
// 也能触发 QLineEdit::editingFinished，最终的合法性判定交由参数对象的 fromString
// 完成。供 ParamForLineEdit 等需要"边输边触发"的场景复用（DualParamForLineEdit 已于 2026-09-29 删除）。
// ============================================================
class LenientValidator final : public QRegularExpressionValidator {
public:
    using QRegularExpressionValidator::QRegularExpressionValidator;

    State validate(QString &input, int &pos) const override {
        return QRegularExpressionValidator::validate(input, pos) == Invalid ? Invalid : Acceptable;
    }
};
