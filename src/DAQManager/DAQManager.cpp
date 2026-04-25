#include "DAQManager.h"
#include "DAQNPCapture.h"
#include <QDateTime>

// ============================================================
// 构造 / 析构
// ============================================================
DAQManager::DAQManager(AppParamStore &params, QObject *parent)
    : QObject(parent)
      , params_(params)
      , capture_(new DAQNPCapture(params, this)) {
    // ReceiveFinished → 分发到 testReceiveFinished / runReceiveFinished
    connect(capture_, &DAQNPCapture::receiveFinished,
            this, &DAQManager::onReceiveFinished);

    // TestReceiveFinished → 自动停止测试
    connect(this, &DAQManager::testReceiveFinished,
            this, [this]() { stopTest(); });

    // 网络异常断开
    connect(capture_, &DAQNPCapture::runAutoExit,
            this, &DAQManager::runAutoExit);

    // 转发 oneFFTReceived
    connect(capture_, &DAQNPCapture::oneFFTReceived,
            this, &DAQManager::oneFFTReceived);
}

DAQManager::~DAQManager() {
    // capture_ 是 QObject 子对象，由 Qt 析构树自动销毁
}

// ============================================================
// PTZ 角度转发
// ============================================================
void DAQManager::updatePTZAngles(double longitude, double latitude) { capture_->updateAngles(longitude, latitude); }

// ============================================================
// 设备连接
// ============================================================
bool DAQManager::connectToDevice() {
    if (!capture_->connectToDevice())
        return false;
    params_.statusBar.showMessage(tr("网络设备连接成功"));
    return true;
}

bool DAQManager::disconnectFromDevice() {
    capture_->disconnectFromDevice();
    params_.statusBar.showMessage(tr("网络设备已断开"));

    switch (runType_) {
        case RunType::Stopped:
            break;
        case RunType::Testing:
            stopTest();
            break;
        case RunType::Running:
            stopRun();
            emit runAutoExit();
            break;
    }
    return true;
}

bool DAQManager::isConnected() const { return capture_->isConnected(); }

// ============================================================
// 采集参数下发
// ============================================================
bool DAQManager::sendParamsToDevice() {
    if (!capture_->isConnected()) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法发送参数"));
        return false;
    }
    if (!capture_->sendParamsGain(params_.gain.value())) return false;
    if (!capture_->sendParamsMaxValue(params_.maxValue.value())) return false;
    if (!capture_->sendParamsDuration(params_.acqDuration.value())) return false;
    params_.statusBar.showMessage(tr("采集卡参数发送成功"));
    return true;
}

// ============================================================
// 采集测试
// ============================================================
bool DAQManager::startTest(bool saveData) {
    if (!capture_->isConnected()) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法开始测试"));
        return false;
    }
    if (runType_ != RunType::Stopped && runType_ != RunType::Testing) {
        params_.statusBar.showMessage(tr("网络设备被占用，无法开始测试"));
        return false;
    }

    const int duration = params_.testDuration.value();
    if (!capture_->sendParamsDuration(duration))
        return false;

    // sessionDir 为空 → 不保存数据；非空 → 保存到 yyyyMMdd/yyyyMMdd_HHmmss_Test/
    QString sessionDir;
    if (saveData) {
        const QDateTime now = QDateTime::currentDateTime();
        sessionDir = now.toString(QStringLiteral("yyyyMMdd"))
                     + QStringLiteral("/")
                     + now.toString(QStringLiteral("yyyyMMdd_HHmmss"))
                     + QStringLiteral("_Test");
    }

    if (!capture_->startReceive(true, duration, sessionDir))
        return false;

    runType_ = RunType::Testing;
    params_.statusBar.showMessage(tr("开始测试"));
    return true;
}

bool DAQManager::stopTest() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Testing) {
        params_.statusBar.showMessage(tr("网络设备被占用，无法停止测试"));
        return false;
    }
    runType_ = RunType::Stopped;
    capture_->stopReceive();
    params_.statusBar.showMessage(tr("测试已停止"));
    return true;
}

// ============================================================
// 正式采集
// ============================================================
bool DAQManager::startRun(bool isLoop, const QString &sessionDir) {
    if (!capture_->isConnected()) {
        params_.statusBar.showMessage(tr("网络设备未连接，无法开始采集"));
        return false;
    }
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        params_.statusBar.showMessage(tr("网络设备被占用，无法开始采集"));
        return false;
    }

    if (!capture_->startReceive(isLoop, params_.acqDuration.value(), sessionDir))
        return false;

    runType_ = RunType::Running;
    params_.statusBar.showMessage(tr("开始采集"));
    return true;
}

bool DAQManager::stopRun() {
    if (runType_ != RunType::Stopped && runType_ != RunType::Running) {
        params_.statusBar.showMessage(tr("网络设备被占用，无法停止采集"));
        return false;
    }
    runType_ = RunType::Stopped;
    capture_->stopReceive();
    params_.statusBar.showMessage(tr("采集已停止"));
    return true;
}

// ============================================================
// onReceiveFinished — 分发测试完成 / 正式采集完成信号
// ============================================================
void DAQManager::onReceiveFinished() {
    switch (runType_) {
        case RunType::Stopped:
            break;
        case RunType::Testing:
            emit testReceiveFinished();
            break;
        case RunType::Running:
            emit runReceiveFinished();
            break;
    }
}
