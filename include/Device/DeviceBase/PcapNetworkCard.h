#pragma once
#include <functional>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QString>
#include <QWidget>
#include <QtGlobal>
#include "Device/DeviceBase/PcapHandle.h" // PcapParams / IPv4 / MAC / NetworkInterfaceInfo
#include "Params/ListForComboBox.h"
#include "Params/ParamForLineEdit.h"

// ============================================================
// PcapNetworkCard — 网口设备的连接表单（设备连接分区的内容）
//
// **住 PcapHandle 旁**（2026-09-14 随分区下沉到设备栈）：三台网口设备的官邸共用（国实卡、国耀卡、铭辰云台）。
// 网卡 + 本机 IPv4 / 端口 + 设备 MAC / IPv4 / 端口 + 连接 / 断开。默认值随型号不同，由官邸按原生值传入
// （书写形式的常量由调用方 parse，坏常量在那一侧断言）。设备 MAC 可以给全零（MAC{} = 未知），连上后由 ARP 学到。
// 本卡不认识设备：点"连接"发 connectRequested(当前参数)，官邸直接接到自己的 open；"断开"接 close。
// ============================================================
class PcapNetworkCard final : public QWidget
{
    Q_OBJECT
public:
    PcapNetworkCard(const IPv4 &hostIPv4, const int hostPort, const IPv4 &deviceIPv4, const int devicePort,
                    const MAC &deviceMAC, const std::function<void(const QString &)> &showMsg,
                    QWidget *parent = nullptr)
        : QWidget(parent), networkInterface_("网卡", {}, showMsg), hostIPv4_("本机 IPv4", showMsg, hostIPv4),
          hostPort_("本机端口", hostPort, 0, 65535, showMsg), deviceMAC_("设备 MAC", showMsg, deviceMAC),
          deviceIPv4_("设备 IPv4", showMsg, deviceIPv4), devicePort_("设备端口", devicePort, 0, 65535, showMsg)
    {
        auto *form = new QFormLayout(this);
        form->setContentsMargins(0, 0, 0, 0);
        form->addRow(networkInterface_.label(), networkInterface_.combo());
        form->addRow(hostIPv4_.label(), hostIPv4_.edit());
        form->addRow(hostPort_.label(), hostPort_.edit());
        form->addRow(deviceMAC_.label(), deviceMAC_.edit());
        form->addRow(deviceIPv4_.label(), deviceIPv4_.edit());
        form->addRow(devicePort_.label(), devicePort_.edit());

        auto *btnConnect = new QPushButton(QStringLiteral("连接"));
        auto *btnDisconnect = new QPushButton(QStringLiteral("断开"));
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(btnConnect);
        buttons->addWidget(btnDisconnect);
        form->addRow(buttons);

        connect(btnConnect, &QPushButton::clicked, this, &PcapNetworkCard::requestConnect);
        connect(btnDisconnect, &QPushButton::clicked, this, &PcapNetworkCard::disconnectRequested);
    }

signals:
    // 点"连接"时带着当前填写的参数发出（不留快照）。
    void connectRequested(const PcapParams &params);
    void disconnectRequested();

private slots:
    void requestConnect()
    {
        emit connectRequested(PcapParams{networkInterface_.value(), hostIPv4_.value(), deviceIPv4_.value(),
                                         deviceMAC_.value(), static_cast<quint16>(hostPort_.value()),
                                         static_cast<quint16>(devicePort_.value())});
    }

private:
    NetworkInterfaceListForComboBox networkInterface_;
    IPv4ParamForLineEdit hostIPv4_;
    IntParamForLineEdit hostPort_;
    MACParamForLineEdit deviceMAC_;
    IPv4ParamForLineEdit deviceIPv4_;
    IntParamForLineEdit devicePort_;
};
