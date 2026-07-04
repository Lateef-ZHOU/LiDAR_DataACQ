#pragma once
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Serial/SerialSession.h" // SerialSession / GMBParams / SerialPortInfo

// ============================================================
// SerialHandle — 薄句柄：HandleBase<SerialSession> + 虚信号 + 状态栏装饰
//
// 串口栈三件套（Session/Handle/Device）同住 Device/Serial/，include 箭头单向向下：
//   SerialDevice → SerialHandle → SerialSession（+ 各自对应基类）。
// ============================================================
class SerialHandle : public HandleBase<SerialSession>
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
    // 装饰钩子（覆写基类私有虚）：只做展示，数据由参数传入——不碰基类状态。
    void onSessionUp(const GMBParams &params) override { statusBar_.setGMBSerialStatus(params.portInfo.portName); }
    void onSessionDown() override { statusBar_.resetGMBSerialStatus(); }
};
