#pragma once
#include <QMetaType>
#include <QtQml/qqmlregistration.h>
#include "Algorithm/Wind/VerticalWindProfile.h"

Q_DECLARE_METATYPE(VerticalWindProfilePtr)

// QML 只转交整帧份额，不展开层数组，也不转换时间。
struct VerticalWindProfileQml
{
    Q_GADGET
    QML_FOREIGN(VerticalWindProfilePtr)
    QML_ANONYMOUS
};
