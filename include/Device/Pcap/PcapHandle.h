#pragma once
#include <QString>
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Pcap/PcapSession.h" // PcapSession / DAQParams / NetworkInterfaceInfo

// ============================================================
// PcapHandle — 薄句柄：HandleBase<PcapSession> + 虚信号 + 状态栏装饰
//
// 数采栈三件套（Session/Handle/Device）同住 Device/Pcap/，include 箭头单向向下：
//   PcapDevice → PcapHandle → PcapSession（+ 各自对应基类）。
// ============================================================
class PcapHandle : public HandleBase<PcapSession>
{
    Q_OBJECT

public:
    explicit PcapHandle(const AppStatusBar &statusBar, DataCallback onData)
        : HandleBase(statusBar, std::move(onData))
    {
    }

    ~PcapHandle() override { disconnectFromDevice(); }

signals:
    void connectionChanged(bool connected) override;

private:
    // 装饰钩子（覆写基类私有虚）：只做展示，数据由参数传入——不碰基类状态。
    void onSessionUp(const DAQParams &params) override
    {
        statusBar_.setDAQNetworkStatus(params.ifaceInfo.friendlyName, DAQNet::formatIPv4(params.hostIPv4),
                                       QString::number(params.hostPort), DAQNet::formatIPv4(params.deviceIPv4),
                                       QString::number(params.devicePort));
    }
    void onSessionDown() override { statusBar_.resetDAQNetworkStatus(); }
};
