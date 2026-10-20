#pragma once
#include <QString>

// TaskShape.h — 创建任务页时固定的编排类型。
// 住任务层：AcqTask 按它选择对应的独立协程，罗盘按它画。
// 单独成叶子头：画罗盘的头不该为一个枚举去包含任务对象（那头拖着整个设备栈）。
enum class TaskShape
{
    Fixed, // 单轴
    Cycle, // 环形四轴
    Snake, // 蛇形四轴
};

// 页面标题、占用者名称和任务日志共用同一名称。
[[nodiscard]] inline QString toString(const TaskShape v)
{
    switch (v)
    {
    case TaskShape::Fixed: return QStringLiteral("单轴采集");
    case TaskShape::Cycle: return QStringLiteral("环形四轴");
    case TaskShape::Snake: return QStringLiteral("蛇形四轴");
    default: return {};
    }
}
