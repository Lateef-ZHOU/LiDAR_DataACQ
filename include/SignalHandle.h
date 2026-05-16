#pragma once
#include <QSemaphore>

struct SignalHandle {
    void reset() {
        result_ = false;
        semaphore_.acquire(semaphore_.available());
    }

    void setResult(const bool &ok) {
        result_ = ok;
        semaphore_.release();
    }

    [[nodiscard]] bool waitForResult() {
        semaphore_.acquire();
        semaphore_.acquire(semaphore_.available());
        return result_;
    }

private:
    bool result_ = false;
    QSemaphore semaphore_;
};

Q_DECLARE_METATYPE(SignalHandle *)
