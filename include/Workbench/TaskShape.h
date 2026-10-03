#pragma once
#include <QString>
#include <QStringList>

// TaskShape.h — 任务形状（与任务页「类型」下拉框的下标一一对应）。
// 住工作台而不住任务层：任务对象的入口是三个带类型的口（startFixed / startCycle / startSnake），自己不读
// 这个枚举；读它的只有任务页（下标 → 调哪个口）与罗盘（按形状分支画），连档位名都是界面文字。
// 单独成叶子头：画罗盘的头不该为一个枚举去包含任务页（那头拖着整个设备栈）。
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
