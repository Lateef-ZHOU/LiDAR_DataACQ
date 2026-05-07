#pragma once
#include <QSemaphore>

struct SignalHandle {
    bool result = false;
    QSemaphore semaphore;
};
