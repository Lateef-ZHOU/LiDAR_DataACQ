#pragma once
#include <QString>
#include <QStringList>

// TaskShape.h — 任务形状（与任务页「类型」下拉框的下标一一对应）。
// 这是任务的业务词汇，住任务层；两个消费者（TaskPage 排计划、BeamCompassItem 画罗盘）都来包含它——
// 单独成叶子头是因为 Task/ 里别的头都拖着设备栈，画罗盘的不该背那些。
enum class TaskShape
{
    Fixed, // 单轴
    Cycle, // 循环四轴
    Snake, // 蛇形四轴
};

// 档位 → 人话。**与枚举同住**（同串口档位与颜色图的口径）：「有哪些档」与「这档叫什么」是
// 同一件知识，分居两处迟早对不上——名字若写死在 qml 的字面量数组里，加一种形状就得改两处、
// 还跨语言。下标即枚举值，界面交下来的就是它。
[[nodiscard]] inline QString toString(const TaskShape v)
{
    switch (v)
    {
    case TaskShape::Fixed: return QStringLiteral("单轴");
    case TaskShape::Cycle: return QStringLiteral("循环四轴");
    case TaskShape::Snake: return QStringLiteral("蛇形四轴");
    default: return {};
    }
}

[[nodiscard]] inline QStringList taskShapeNames()
{
    return {toString(TaskShape::Fixed), toString(TaskShape::Cycle), toString(TaskShape::Snake)};
}
