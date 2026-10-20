#pragma once
#include <QMetaType>
#include <QtQml/qqmlregistration.h>
#include "Device/Base/RxTime.h"

Q_DECLARE_METATYPE(RxTime)

// QML 只持有和转交原始时刻，不暴露单位换算；RxTime 本身仍是标准库值类型。
struct RxTimeQml
{
    Q_GADGET
    QML_FOREIGN(RxTime)
    QML_ANONYMOUS
};
