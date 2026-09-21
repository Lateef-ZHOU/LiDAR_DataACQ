#pragma once
#include <functional>
#include <optional>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QObject>
#include <QPushButton>
#include <QString>
#include <QWidget>
#include <QtGlobal>
#include "Device/DeviceBase/PcapHandle.h" // PcapParams / IPv4 / MAC / NetworkInterfaceInfo
#include "Params/ListForComboBox.h"
#include "Params/ParamLayout.h"
#include "Params/ParamForLineEdit.h"

// ============================================================
// PcapNetworkCard — 网口设备的**连接参数**（网卡 + 两端 IPv4 / 端口 + 可选的设备 MAC）
//
// **住 PcapHandle 旁**（2026-09-14 随分区下沉到设备栈）：三台网口设备的官邸共用（国实卡、国耀卡、铭辰云台）。
// 默认值随型号不同，由官邸按原生值传入（书写形式的常量由调用方 parse，坏常量在那一侧断言）。
// **设备 MAC 可选**（2026-09-15）：传空 = 设备支持完整 ARP，界面不出这一行、连接参数交全零 MAC，
// 由 PcapHandle 的 ARP 学习补上（对端 MAC 未知时先暂存报文、发 ARP 请求，应答回来再补发）。铭辰云台即此；
// 两张采集卡仍填 MAC（是否支持 ARP 未确认）。
//
// **2026-09-21 从 QWidget 改成 QObject**（迁 QML）：连接参数是**设备的属性**，不是设备页的零件——
// 设备页可以重建一百次，网卡选了哪块、填的是哪个 IP 不该跟着没。于是它由官邸值持有，两张皮各取所需：
// Widgets 那头调 `makeForm()` 现做一个表单（交出即归调用方），QML 那头按名读下面那几个 Q_PROPERTY。
// **值只有一份。**
// 本类不认识设备：点"连接"发 connectRequested(当前参数)，官邸在自己的构造体里接到 open；"断开"接 close。
// ============================================================
class PcapNetworkCard final : public QObject
{
    Q_OBJECT
    // ── QML 皮：把自己持有的参数对象交出去（契约见 qml/ParamRow.qml 头注）──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership。
    Q_PROPERTY(QObject *networkInterface READ networkInterfaceParam CONSTANT)
    Q_PROPERTY(QObject *hostIPv4 READ hostIPv4Param CONSTANT)
    Q_PROPERTY(QObject *hostPort READ hostPortParam CONSTANT)
    Q_PROPERTY(QObject *deviceMAC READ deviceMACParam CONSTANT) // 空 = 本台走 ARP，界面不出这一行
    Q_PROPERTY(QObject *deviceIPv4 READ deviceIPv4Param CONSTANT)
    Q_PROPERTY(QObject *devicePort READ devicePortParam CONSTANT)
public:
    PcapNetworkCard(const IPv4 &hostIPv4, const int hostPort, const IPv4 &deviceIPv4, const int devicePort,
                    const std::optional<MAC> &deviceMAC, const std::function<void(const QString &)> &showMsg,
                    QObject *parent = nullptr)
        : QObject(parent), networkInterface_("网卡", {}, showMsg), hostIPv4_("本机 IPv4", showMsg, hostIPv4),
          hostPort_("本机端口", hostPort, 0, 65535, showMsg),
          deviceIPv4_("设备 IPv4", showMsg, deviceIPv4), devicePort_("设备端口", devicePort, 0, 65535, showMsg)
    {
        if (deviceMAC)
            deviceMAC_.emplace(QStringLiteral("设备 MAC"), showMsg, *deviceMAC);
    }

    // [Widgets 皮] 现做一个连接表单，交出即归调用方（Qt 对象树接管）。迁完 QML 后本口随 Widgets 一起删。
    [[nodiscard]] QWidget *makeForm()
    {
        auto *body = new QWidget;
        auto *form = new QFormLayout(body);
        form->setContentsMargins(0, 0, 0, 0);
        addParamRow(form, networkInterface_);
        addParamRow(form, hostIPv4_);
        addParamRow(form, hostPort_);
        if (deviceMAC_)
            addParamRow(form, *deviceMAC_);
        addParamRow(form, deviceIPv4_);
        addParamRow(form, devicePort_);

        auto *btnConnect = new QPushButton(QStringLiteral("连接"));
        auto *btnDisconnect = new QPushButton(QStringLiteral("断开"));
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(btnConnect);
        buttons->addWidget(btnDisconnect);
        form->addRow(buttons);

        connect(btnConnect, &QPushButton::clicked, this, &PcapNetworkCard::requestConnect);
        connect(btnDisconnect, &QPushButton::clicked, this, &PcapNetworkCard::requestDisconnect);
        return body;
    }

    [[nodiscard]] QObject *networkInterfaceParam() { return &networkInterface_; }
    [[nodiscard]] QObject *hostIPv4Param() { return &hostIPv4_; }
    [[nodiscard]] QObject *hostPortParam() { return &hostPort_; }
    [[nodiscard]] QObject *deviceMACParam() { return deviceMAC_ ? &*deviceMAC_ : nullptr; }
    [[nodiscard]] QObject *deviceIPv4Param() { return &deviceIPv4_; }
    [[nodiscard]] QObject *devicePortParam() { return &devicePort_; }

public slots:
    // 两张皮共用这两口：Widgets 的按钮接它们，QML 的按钮直接调。
    void requestConnect()
    {
        emit connectRequested(PcapParams{networkInterface_.value(), hostIPv4_.value(), deviceIPv4_.value(),
                                         deviceMAC_ ? deviceMAC_->value() : MAC{}, // 全零 = 交 ARP 学
                                         static_cast<quint16>(hostPort_.value()),
                                         static_cast<quint16>(devicePort_.value())});
    }
    void requestDisconnect() { emit disconnectRequested(); }

signals:
    // 点"连接"时带着当前填写的参数发出（不留快照）。
    void connectRequested(const PcapParams &params);
    void disconnectRequested();

private:
    NetworkInterfaceListForComboBox networkInterface_;
    IPv4ParamForLineEdit hostIPv4_;
    IntParamForLineEdit hostPort_;
    std::optional<MACParamForLineEdit> deviceMAC_; // 空 = 设备支持完整 ARP，界面不填
    IPv4ParamForLineEdit deviceIPv4_;
    IntParamForLineEdit devicePort_;
};
