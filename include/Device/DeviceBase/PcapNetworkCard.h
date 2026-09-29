#pragma once
#include <algorithm> // std::clamp（构造期把传入默认值夹进端口区间）
#include <functional>
#include <optional>
#include <QObject>
#include <QString>
#include <QtGlobal>
#include "Device/DeviceBase/PcapHandle.h" // PcapParams / IPv4 / MAC / NetworkInterfaceInfo
#include "Params/ListForComboBox.h"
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
// 设备页可以重建一百次，网卡选了哪块、填的是哪个 IP 不该跟着没。于是它由官邸值持有、只交参数对象，
// 怎么摆归 qml/PcapCard.qml（三台网口设备共用那一份）。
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
    // ── ⚙试水：设备端口已摊平（2026-09-29）────────────────────────────────────────
    // 它不再是参数对象，而是**一个普通的 int 属性 + 两个 CONSTANT 的边界**。界面那头用
    // qml/IntField.qml：范围由 IntValidator 负责，QML 一个判断都不写，C++ 也不写——
    // **两个边界只有这一处出处**。见 qml/ValueField.qml 头注的完整判据。
    //
    // 边界是 **UDP 协议事实**（端口 16 位），不是某台设备的宪法，故就地定义；
    // 从前 0 / 65535 在这里与 AppConfig::DAQNetwork 各写一份，顺手并成一份。
    //
    // **NOTIFY 只在真变了时发**：显示的归一由 ValueField 自己在提交后做（它无条件
    // 重写一次 text），不必靠这一口"无条件喊一声"——那是参数对象时代的补丁。
    Q_PROPERTY(int devicePort READ devicePort WRITE setDevicePort NOTIFY devicePortChanged)
    Q_PROPERTY(int devicePortMin READ devicePortMin CONSTANT)
    Q_PROPERTY(int devicePortMax READ devicePortMax CONSTANT)
public:
    static constexpr int kPortMin = 0;
    static constexpr int kPortMax = 65535;

    // readTimeout / kernelBufferBytes = 读取政策（见 PcapParams 那两员）：**按设备族定的常量，
    // 不是用户参数** —— 故只原样揣着往 PcapParams 里塞，不做参数对象、不出 Q_PROPERTY、不上界面。
    PcapNetworkCard(const IPv4 &hostIPv4, const int hostPort, const IPv4 &deviceIPv4, const int devicePort,
                    const std::optional<MAC> &deviceMAC, const std::chrono::milliseconds readTimeout,
                    const int kernelBufferBytes, const std::function<void(const QString &)> &showMsg,
                    QObject *parent = nullptr)
        : QObject(parent), networkInterface_("网卡", {}, showMsg), hostIPv4_("本机 IPv4", showMsg, hostIPv4),
          hostPort_("本机端口", hostPort, 0, 65535, showMsg),
          deviceIPv4_("设备 IPv4", showMsg, deviceIPv4), devicePort_(std::clamp(devicePort, kPortMin, kPortMax)),
          readTimeout_(readTimeout), kernelBufferBytes_(kernelBufferBytes)
    {
        if (deviceMAC)
            deviceMAC_.emplace(QStringLiteral("设备 MAC"), showMsg, *deviceMAC);
    }

    [[nodiscard]] QObject *networkInterfaceParam() { return &networkInterface_; }
    [[nodiscard]] QObject *hostIPv4Param() { return &hostIPv4_; }
    [[nodiscard]] QObject *hostPortParam() { return &hostPort_; }
    [[nodiscard]] QObject *deviceMACParam() { return deviceMAC_ ? &*deviceMAC_ : nullptr; }
    [[nodiscard]] QObject *deviceIPv4Param() { return &deviceIPv4_; }
    [[nodiscard]] int devicePort() const noexcept { return devicePort_; }
    [[nodiscard]] static int devicePortMin() noexcept { return kPortMin; }
    [[nodiscard]] static int devicePortMax() noexcept { return kPortMax; }
    // 写口**不做钳位**：合法区间已由上面两个 CONSTANT 交给 IntValidator，唯一的写者（界面）
    // 越不了界。这里再钳一次就是第二份账——本轮删掉的正是这种"以防万一"的下位替代。
    void setDevicePort(const int v)
    {
        if (v == devicePort_)
            return;
        devicePort_ = v;
        emit devicePortChanged();
    }

public slots:
    // 两张皮共用这两口：Widgets 的按钮接它们，QML 的按钮直接调。
    void requestConnect()
    {
        emit connectRequested(PcapParams{networkInterface_.value(), hostIPv4_.value(), deviceIPv4_.value(),
                                         deviceMAC_ ? deviceMAC_->value() : MAC{}, // 全零 = 交 ARP 学
                                         static_cast<quint16>(hostPort_.value()),
                                         static_cast<quint16>(devicePort_), readTimeout_,
                                         kernelBufferBytes_});
    }
    void requestDisconnect() { emit disconnectRequested(); }

signals:
    void devicePortChanged();
    // 点"连接"时带着当前填写的参数发出（不留快照）。
    void connectRequested(const PcapParams &params);
    void disconnectRequested();

private:
    NetworkInterfaceListForComboBox networkInterface_;
    IPv4ParamForLineEdit hostIPv4_;
    IntParamForLineEdit hostPort_;
    std::optional<MACParamForLineEdit> deviceMAC_; // 空 = 设备支持完整 ARP，界面不填
    const std::chrono::milliseconds readTimeout_; // 读取政策：族级常量，原样透传
    const int kernelBufferBytes_;
    IPv4ParamForLineEdit deviceIPv4_;
    int devicePort_; // ⚙试水：已摊平，不再是参数对象
};
