#pragma once
#include <QLabel>
#include <QMetaType>
#include <QPointer>
#include <QStatusBar>
#include <QString>
#include <vector>

// 跨线程 setGMBReceiveStatus 信号需登记。收一袋 double 而非某个位姿类型：本口是**纯显示**，
// 只要两个数字上屏，不参与任何换算，故不必认识参考系。
Q_DECLARE_METATYPE(std::vector<double>)

// ============================================================
// AppStatusBar — 状态栏控件聚合（继承 QObject，信号即公共 API）
//
// 构造时创建全部子控件（无 parent），布局由外部负责。
// 外部通过 getter 取指针放入布局（Qt 自动 reparent）。
// 所有 set* / reset* / show* 均为 Qt 信号，跨线程安全 —
// 主线程调走 DirectConnection，子线程调走 QueuedConnection。
// ============================================================

class AppStatusBar : public QObject {
    Q_OBJECT public:
    explicit AppStatusBar(QObject *parent = nullptr) : QObject(parent),
                                                       daqNetworkLabel_(new QLabel),
                                                       ptzSerialLabel_(new QLabel),
                                                       daqReceiveBar_(new QStatusBar),
                                                       ptzReceiveBar_(new QStatusBar),
                                                       messageBar_(new QStatusBar) {
        daqNetworkLabel_->setMinimumWidth(350);
        ptzSerialLabel_->setMinimumWidth(150);

        daqReceiveBar_->setSizeGripEnabled(false);
        daqReceiveBar_->setMinimumWidth(150);

        ptzReceiveBar_->setSizeGripEnabled(false);
        ptzReceiveBar_->setMinimumWidth(200);

        messageBar_->setSizeGripEnabled(false);
        messageBar_->setMinimumWidth(300);

        qRegisterMetaType<std::vector<double>>(); // setGMBReceiveStatus 跨线程队列连接需此登记

        connect(this, &AppStatusBar::setDAQNetworkStatus, this, &AppStatusBar::setDAQNetworkStatusSlots,
                Qt::QueuedConnection);
        connect(this, &AppStatusBar::resetDAQNetworkStatus, this, &AppStatusBar::resetDAQNetworkStatusSlots);
        connect(this, &AppStatusBar::setGMBSerialStatus, this, &AppStatusBar::setGMBSerialStatusSlots);
        connect(this, &AppStatusBar::resetGMBSerialStatus, this, &AppStatusBar::resetGMBSerialStatusSlots);
        connect(this, &AppStatusBar::setDAQReceiveStatus, this, &AppStatusBar::setDAQReceiveStatusSlots);
        connect(this, &AppStatusBar::setGMBReceiveStatus, this, &AppStatusBar::setGMBReceiveStatusSlots);
        connect(this, &AppStatusBar::showMessage, this, &AppStatusBar::showMessageSlots);

        resetDAQNetworkStatus();
        resetGMBSerialStatus();
    }

    AppStatusBar(const AppStatusBar &) = delete;

    AppStatusBar &operator=(const AppStatusBar &) = delete;

    AppStatusBar(AppStatusBar &&) = delete;

    AppStatusBar &operator=(AppStatusBar &&) = delete;

    [[nodiscard]] QLabel *daqNetworkLabel() const { return daqNetworkLabel_; }
    [[nodiscard]] QLabel *ptzSerialLabel() const { return ptzSerialLabel_; }
    [[nodiscard]] QStatusBar *daqReceiveBar() const { return daqReceiveBar_; }
    [[nodiscard]] QStatusBar *ptzReceiveBar() const { return ptzReceiveBar_; }
    [[nodiscard]] QStatusBar *messageBar() const { return messageBar_; }

signals:
    void setDAQNetworkStatus(const QString &ifaceName, const QString &hostAddr, const QString &hostPort,
                             const QString &deviceAddr, const QString &devicePort) const;

    void resetDAQNetworkStatus() const;

    void setGMBSerialStatus(const QString &portName) const;

    void resetGMBSerialStatus() const;

    void setDAQReceiveStatus(const int &fftID, const bool &received) const;

    void setGMBReceiveStatus(std::vector<double> angles) const;

    void showMessage(const QString &message) const;

private slots:
    void setDAQNetworkStatusSlots(const QString &ifaceName, const QString &hostAddr, const QString &hostPort,
                                  const QString &deviceAddr, const QString &devicePort) const {
        if (!daqNetworkLabel_) { return; }
        daqNetworkLabel_->setText(QString("网络配置：%1 %2:%3<-->%4:%5").arg(ifaceName, hostAddr, hostPort, deviceAddr,
                                                                        devicePort));
    }

    void resetDAQNetworkStatusSlots() const {
        if (!daqNetworkLabel_) { return; }
        daqNetworkLabel_->setText("网络配置：未配置");
    }

    void setGMBSerialStatusSlots(const QString &portName) const {
        if (!ptzSerialLabel_) { return; }
        ptzSerialLabel_->setText(QString("串口配置：%1").arg(portName));
    }

    void resetGMBSerialStatusSlots() const {
        if (!ptzSerialLabel_) { return; }
        ptzSerialLabel_->setText("串口配置：未配置");
    }

    void setDAQReceiveStatusSlots(const int &fftID, const bool &received) const {
        if (!daqReceiveBar_) { return; }
        daqReceiveBar_->showMessage(QString("FFT ID:%1 %2").arg(fftID).arg(received ? "接收" : "丢失"), 2000);
    }

    void setGMBReceiveStatusSlots(const std::vector<double> angles) const {
        if (!ptzReceiveBar_ || angles.size() < 2) { return; }
        ptzReceiveBar_->showMessage(
            QString("水平角：%1° 俯仰角：%2°").arg(angles[0], 0, 'f', 2).arg(angles[1], 0, 'f', 2), 2000);
    }

    void showMessageSlots(const QString &message) const {
        if (!messageBar_) { return; }
        messageBar_->showMessage(message, 2000);
    }

private:
    QPointer<QLabel> daqNetworkLabel_;
    QPointer<QLabel> ptzSerialLabel_;
    QPointer<QStatusBar> daqReceiveBar_;
    QPointer<QStatusBar> ptzReceiveBar_;
    QPointer<QStatusBar> messageBar_;
};
