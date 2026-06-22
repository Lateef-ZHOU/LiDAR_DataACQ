#pragma once
#include <memory>
#include <QMetaObject>
#include <QSerialPort>
#include "Handle/HandleBase.h"  // HandleBase / DataCallback
#include "Protocol/PelcoD.h"

// ============================================================
// SerialHandle 文件 — 串口 / 云台 的句柄栈（Param + Session + Handle）
//
//   PTZParams（参数） + SerialSession（QSerialPort 事件驱动会话）
//     → SerialHandle（QThread 句柄）
//
// Session 在这一层还不与 PcapSession / SleepSession 对齐——经 SerialHandle
// 封装成统一的 doConnect/doLoop/doSend 后才对齐。故三者同住本文件。
// ============================================================

// ============================================================
// PTZParams — 云台串口参数
// ============================================================
struct PTZParams
{
    QString portName;
    QSerialPort::BaudRate baudRate = QSerialPort::Baud9600;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    QSerialPort::Parity parity = QSerialPort::NoParity;

    bool operator==(const PTZParams &o) const
    {
        return portName == o.portName && baudRate == o.baudRate && dataBits == o.dataBits && stopBits == o.stopBits &&
               parity == o.parity;
    }

    bool operator!=(const PTZParams &o) const { return !operator==(o); }
};

// ============================================================
// SerialSession — 串口会话（public 继承 QSerialPort）
//
// IS-A QSerialPort：自身即为 worker 线程的事件锚点，无需额外 getter。
// onDataReceived 内部完成 7 字节帧解析，回调收到的是校验通过的完整帧。
// ============================================================
class SerialSession : public QSerialPort
{
    Q_DISABLE_COPY(SerialSession)

public:
    static std::unique_ptr<SerialSession> createSession(const PTZParams &params)
    {
        auto s = std::unique_ptr<SerialSession>(new SerialSession(params));
        if (!s->open(QIODevice::ReadWrite))
            return nullptr;
        return s;
    }

    [[nodiscard]] PTZParams params() const
    {
        return {portName(), static_cast<BaudRate>(baudRate()), dataBits(), stopBits(), parity()};
    }

    bool rawSend(const QByteArray &data) { return write(data) != -1 && flush(); }

    // 代理：监听 readyRead → 帧解析 → 回调角度数组（DirectConnection，同线程）
    QMetaObject::Connection onDataReceived(DataCallback callback, void *user)
    {
        callback_ = callback;
        user_ = user;
        return connect(this, &QIODevice::readyRead, this, &SerialSession::onReadyRead, Qt::DirectConnection);
    }

private:
    explicit SerialSession(const PTZParams &params) : QSerialPort(params.portName)
    {
        setBaudRate(params.baudRate);
        setDataBits(params.dataBits);
        setStopBits(params.stopBits);
        setParity(params.parity);
    }

    // [1] 平台 I/O 入口：tryExtractFrame 全权管理 QIODevice cursor
    //     (read 扫 sync / peek 余 6 字节 / 校验通过 skip(6))
    //     未消费字节自然留在 QSerialPort 缓冲，跨 readyRead 自动续传
    void onReadyRead()
    {
        while (auto raw = PelcoD::tryExtractFrame(this))
        {
            onFrame(PelcoD::parseFields(*raw));
        }
    }

    // [2] 协议 dispatch 中心：完整帧 → 状态更新 → 上传。实现见类外。
    void onFrame(const PelcoD::ExtractedFrame &f);

    DataCallback callback_ = nullptr;
    void *user_ = nullptr;
    double angle_[4] = {};
};

// ============================================================
// SerialSession — inline 实现
// ============================================================

// [2] 协议 dispatch 中心：完整帧 → 状态更新 → 上传
//     dispatch 按 type；维护 angle_[4] 滑窗（cur/prev 经纬度）；
//     仅经纬度类型上传，其余类型本地丢弃。
inline void SerialSession::onFrame(const PelcoD::ExtractedFrame &f)
{
    switch (f.type)
    {
    case PelcoD::FrameType::Longitude:
        angle_[2] = angle_[0];
        angle_[0] = PelcoD::Code2Longitude(f.code);
        break;
    case PelcoD::FrameType::Latitude:
        angle_[3] = angle_[1];
        angle_[1] = PelcoD::Code2Latitude(f.code);
        break;
    default:
        return; // 未知 type，丢弃
    }
    // [3] 上传给 Handle（通过 C 风格回调）
    callback_(user_, QByteArray::fromRawData(reinterpret_cast<const char *>(angle_), sizeof(angle_)));
}

// ============================================================
// SerialHandle — QSerialPort 异步封装
// ============================================================
class SerialHandle : public HandleBase<SerialSession, PTZParams>
{
    Q_OBJECT

public:
    explicit SerialHandle(const AppStatusBar &statusBar,
                          DataCallback onData, void *onDataUser)
        : HandleBase(statusBar, onData, onDataUser)
    {
    }

    ~SerialHandle() override { disconnectFromDevice(); }

signals:
    // 虚信号：override HandleBase::connectionChanged 纯虚。moc 生成的
    // signal body 即虚函数实现，HandleBase::run() 的虚调用直接 emit。
    void connectionChanged(bool connected) override;

private:
    std::unique_ptr<SerialSession> doConnect(const PTZParams &params) override
    {
        return SerialSession::createSession(params);
    }

    PTZParams params(const std::unique_ptr<SerialSession> &session) const override { return session->params(); }

    bool doLoop(const std::unique_ptr<SerialSession> &s) override
    {
        if (!onDataCallback_)
        {
            statusBar_.showMessage("数据回调未设置，无法接收数据");
            return false;
        }
        statusBar_.setPTZSerialStatus(params(s).portName);
        const auto conn = s->onDataReceived(onDataCallback_, onDataUser_);
        const int ret = exec();
        disconnect(conn);
        statusBar_.resetPTZSerialStatus();
        return ret == 0;
    }

    void doDisconnect(std::unique_ptr<SerialSession>) override {}
    void doBreakLoop(const std::unique_ptr<SerialSession> & /*s*/) override { quit(); }

    bool doSend(const std::unique_ptr<SerialSession> &session, const QByteArray &data) const override
    {
        bool ok = false;
        QMetaObject::invokeMethod(session.get(), [&]
                                  { ok = session->rawSend(data); }, Qt::BlockingQueuedConnection);
        return ok;
    }
};
