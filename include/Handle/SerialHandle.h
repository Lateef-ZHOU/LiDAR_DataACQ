#pragma once
#include <memory>
#include <QMetaObject>
#include <QSerialPort>
#include "Handle/HandleBase.h"  // HandleBase / DataCallback
#include "Protocol/PelcoD.h" // Pelco-D 协议处理器（RX feed + TX build*）；含 Verdict / Processed

// ============================================================
// SerialHandle 文件 — 串口 / 云台 的句柄（Param + Handle，Session 已并入）
//
//   GMBParams（参数） + SerialHandle（QThread 句柄，直接持 QSerialPort + PelcoD 处理器）
//
// 从前独立的 SerialSession（IS-A QSerialPort）已并入本 Handle：readyRead 的帧解析 / 状态维护早被
// PelcoD 处理器抽走，Session 只剩「持串口 + 薄收发」，遂并入。QSerialPort 由 doConnect 在 worker 线程
// 创建 → worker 亲和、作事件锚点。
// ============================================================

// ============================================================
// GMBParams — 云台串口参数
// ============================================================
struct GMBParams
{
    QString portName;
    QSerialPort::BaudRate baudRate = QSerialPort::Baud9600;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    QSerialPort::Parity parity = QSerialPort::NoParity;

    bool operator==(const GMBParams &o) const
    {
        return portName == o.portName && baudRate == o.baudRate && dataBits == o.dataBits && stopBits == o.stopBits &&
               parity == o.parity;
    }

    bool operator!=(const GMBParams &o) const { return !operator==(o); }
};

// ============================================================
// SerialHandle — QSerialPort 异步封装（含收发与协议处理）
//
// 直接持 QSerialPort（worker 建）+ PelcoD 处理器。收到字节原样喂 proto_，Accept 则上抛——Handle 是
// 哑泵，不碰 Pelco-D 语义（成帧 / angle_ 滑窗全在 PelcoD）。
// ============================================================
class SerialHandle : public HandleBase<GMBParams>
{
    Q_OBJECT

public:
    explicit SerialHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~SerialHandle() override { disconnectFromDevice(); }

signals:
    // 虚信号：override HandleBase::connectionChanged 纯虚。moc 生成的 signal body 即虚实现，
    // HandleBase::run() 的虚调用直接 emit。
    void connectionChanged(bool connected) override;

private:
    // [worker] 建 QSerialPort（本 worker 线程 → 事件锚点）、配参、开。成功即 true。
    bool doConnect(const GMBParams &params) override
    {
        auto port = std::make_unique<QSerialPort>(params.portName);
        port->setBaudRate(params.baudRate);
        port->setDataBits(params.dataBits);
        port->setStopBits(params.stopBits);
        port->setParity(params.parity);
        if (!port->open(QIODevice::ReadWrite))
            return false;
        port_ = std::move(port);
        return true;
    }

    // [worker] readyRead → onReadyRead（DirectConnection：在 emitter=port_ 的 worker 线程直接跑，
    //   receiver 亲和无关）；exec() 跑事件循环直到 doBreakLoop 的 quit()。
    bool doLoop() override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        statusBar_.setGMBSerialStatus(port_->portName());
        const auto conn = connect(port_.get(), &QSerialPort::readyRead, this, &SerialHandle::onReadyRead,
                                  Qt::DirectConnection);
        const int ret = exec();
        disconnect(conn);
        statusBar_.resetGMBSerialStatus();
        return ret == 0;
    }

    void doDisconnect() override { port_.reset(); } // 析构 QSerialPort：关闭 + 断开 readyRead 连接
    void doBreakLoop() override { quit(); }

    // [主] 命令下发：marshal 到 worker（port_ 亲和）写字节；BlockingQueued 确保返回前已落线。
    [[nodiscard]] bool doSend(const QByteArray &data) const override
    {
        bool ok = false;
        QMetaObject::invokeMethod(port_.get(), [this, &data, &ok] { ok = rawSend(data); },
                                  Qt::BlockingQueuedConnection);
        return ok;
    }

    [[nodiscard]] bool isConnected() const override { return port_ != nullptr; }

    // [worker] 收到字节**原样**喂 proto_，Accept 则上抛。readAll() 全量取出，成帧 / 半帧续传的账由
    //   proto_ 内部缓冲自理。Pelco-D 只产生 Accept / Drop：Accept 上抛、Drop 无操作，无 Reject。
    void onReadyRead()
    {
        const Processed r = proto_.feed(port_->readAll());
        if (r.verdict == Verdict::Accept && onDataCallback_)
            onDataCallback_(r.data);
    }

    // 命令下发原语（写字节 + flush）：const 透过 port_ 指针写，不重指成员。
    bool rawSend(const QByteArray &data) const { return port_->write(data) != -1 && port_->flush(); }

    std::unique_ptr<QSerialPort> port_; // [worker 建/用/析构] 事件锚点
    PelcoD proto_;                      // Pelco-D 处理器（TX 静态 build* + RX feed）
};
