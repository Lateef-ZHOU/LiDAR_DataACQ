#pragma once
#include <QLabel>
#include <QPointer>
#include <QStatusBar>
#include <QString>

// ============================================================
// AppStatusBar — 状态栏控件聚合
//
// 构造时创建全部子控件（无 parent），布局由外部负责。
// 外部通过 getter 取指针放入布局（Qt 自动 reparent）；
// 通过 set* / reset* / show* 方法直接更新内容。
//
// 无单例、无 QObject 继承、无信号槽。
// 调用方以值方式持有，通过引用传递给各子模块。
// ============================================================

class AppStatusBar {
public:
    AppStatusBar()
        : daqNetworkLabel_(new QLabel)
          , ptzSerialLabel_(new QLabel)
          , daqReceiveBar_(new QStatusBar)
          , ptzReceiveBar_(new QStatusBar)
          , messageBar_(new QStatusBar) {
        daqNetworkLabel_->setMinimumWidth(400);
        ptzSerialLabel_->setMinimumWidth(150);

        daqReceiveBar_->setSizeGripEnabled(false);
        daqReceiveBar_->setMinimumWidth(150);

        ptzReceiveBar_->setSizeGripEnabled(false);
        ptzReceiveBar_->setMinimumWidth(200);

        messageBar_->setSizeGripEnabled(false);
        messageBar_->setMinimumWidth(250);

        resetDAQNetworkStatus();
        resetPTZSerialStatus();
    }

    ~AppStatusBar() {
        if (daqNetworkLabel_ && !daqNetworkLabel_->parent()) delete daqNetworkLabel_;
        if (ptzSerialLabel_ && !ptzSerialLabel_->parent()) delete ptzSerialLabel_;
        if (daqReceiveBar_ && !daqReceiveBar_->parent()) delete daqReceiveBar_;
        if (ptzReceiveBar_ && !ptzReceiveBar_->parent()) delete ptzReceiveBar_;
        if (messageBar_ && !messageBar_->parent()) delete messageBar_;
    }

    AppStatusBar(const AppStatusBar &) = delete;

    AppStatusBar &operator=(const AppStatusBar &) = delete;

    AppStatusBar(AppStatusBar &&) = delete;

    AppStatusBar &operator=(AppStatusBar &&) = delete;

    // ── 控件指针 ──────────────────────────────────────────────
    [[nodiscard]] QLabel *daqNetworkLabel() const { return daqNetworkLabel_; }
    [[nodiscard]] QLabel *ptzSerialLabel() const { return ptzSerialLabel_; }
    [[nodiscard]] QStatusBar *daqReceiveBar() const { return daqReceiveBar_; }
    [[nodiscard]] QStatusBar *ptzReceiveBar() const { return ptzReceiveBar_; }
    [[nodiscard]] QStatusBar *messageBar() const { return messageBar_; }

    // ── DAQ 网络配置状态 ──────────────────────────────────────
    void setDAQNetworkStatus(const QString &ifaceName,
                             const QString &hostAddr, const QString &hostPort,
                             const QString &deviceAddr, const QString &devicePort) const {
        if (!daqNetworkLabel_) { return; }
        daqNetworkLabel_->setText(
            QString("网络配置：%1 %2:%3<-->%4:%5")
            .arg(ifaceName, hostAddr, hostPort, deviceAddr, devicePort));
    }

    void resetDAQNetworkStatus() const {
        if (!daqNetworkLabel_) { return; }
        daqNetworkLabel_->setText("网络配置：未配置");
    }

    // ── PTZ 串口配置状态 ──────────────────────────────────────
    void setPTZSerialStatus(const QString &portName) const {
        if (!ptzSerialLabel_) { return; }
        ptzSerialLabel_->setText(QString("串口配置：%1").arg(portName));
    }

    void resetPTZSerialStatus() const {
        if (!ptzSerialLabel_) { return; }
        ptzSerialLabel_->setText("串口配置：未配置");
    }

    // ── DAQ 数据接收状态（2 s 自动消隐）─────────────────────
    void setDAQReceiveStatus(const int fftID, const bool received) const {
        if (!daqReceiveBar_) { return; }
        daqReceiveBar_->showMessage(
            QString("FFT ID:%1 %2").arg(fftID).arg(received ? "接收" : "丢失"), 2000);
    }

    // ── PTZ 数据接收状态（2 s 自动消隐）─────────────────────
    void setPTZReceiveStatus(const double longitude, const double latitude) const {
        if (!ptzReceiveBar_) { return; }
        ptzReceiveBar_->showMessage(
            QString("水平：%1° 垂直：%2°")
            .arg(longitude, 0, 'f', 2)
            .arg(latitude, 0, 'f', 2), 2000);
    }

    // ── 通用消息（2 s 自动消隐）──────────────────────────────
    void showMessage(const QString &message) const {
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
