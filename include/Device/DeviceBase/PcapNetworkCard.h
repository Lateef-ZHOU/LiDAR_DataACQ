#pragma once
#include <algorithm> // std::clamp（构造期把传入默认值夹进端口区间）
#include <functional>
#include <optional>
#include <QObject>
#include <QString>
#include <QtGlobal>
#include "Device/DeviceBase/PcapHandle.h" // PcapParams / IPv4 / MAC / NetworkInterfaceInfo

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
    // ── QML 面：六行全是普通属性（2026-09-29 摊平收尾，本类再无参数对象）──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership。
    // ⚙网卡下拉已摊平（2026-09-29，本类最后一个参数对象）：**只交字符串表与下标**。
    // NetworkInterfaceInfo 不跨到 QML 那边去——界面选的是名字表的下标，换算在 requestConnect 里做一次。
    Q_PROPERTY(QStringList networkInterfaceOptions READ networkInterfaceOptions CONSTANT)
    Q_PROPERTY(QStringList networkInterfaceTips READ networkInterfaceTips CONSTANT)
    Q_PROPERTY(int networkInterfaceIndex READ networkInterfaceIndex WRITE setNetworkInterfaceIndex NOTIFY
                   networkInterfaceIndexChanged)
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
    // **两个端口必须同形**（2026-09-29 用户报：只换了设备端口，两行记日志的行为就不一致了）。
    // 同族同校验器的东西分两种写法摆在同一块分区里，差异一定会从某个缝里漏出来。
    Q_PROPERTY(int hostPort READ hostPort WRITE setHostPort NOTIFY hostPortChanged)
    Q_PROPERTY(int devicePort READ devicePort WRITE setDevicePort NOTIFY devicePortChanged)
    // 两个端口共用一对边界（UDP 端口 16 位，是协议事实）。
    Q_PROPERTY(int portMin READ portMin CONSTANT)
    Q_PROPERTY(int portMax READ portMax CONSTANT)

    // ── 地址三员：同样摊平（2026-09-29）──────────────────────────────────────────────
    // **交出去的是字符串不是值对象**：IPv4 / MAC 那两个 C++ 值类不下放 QML —— 写口自己解析。
    // 少一份跨语言的类型登记，也少一条"两边各有一份解析"的账（见 qml/IPv4Field.qml 头注）。
    // 界面那头的校验器是严格正则，所以进到写口的串必然解得开；解不开只可能是 C++ 侧写错了，
    // 那属于编程错误，不做静默兜底（与参数对象时代 `parse(str)` 的断言政策同口径）。
    //
    // **deviceMAC 可空**：空 = 本台支持完整 ARP，界面不出这一行（由 PcapHandle 的 ARP 学习补）。
    // 用 `hasDeviceMAC` 交出这件事，QML 照它决定画不画 —— 从前是靠"属性读回空指针"表达的，
    // 换成一个布尔更直白，也不必让 QML 去判 null。
    Q_PROPERTY(QString hostIPv4 READ hostIPv4 WRITE setHostIPv4 NOTIFY hostIPv4Changed)
    Q_PROPERTY(QString deviceIPv4 READ deviceIPv4 WRITE setDeviceIPv4 NOTIFY deviceIPv4Changed)
    Q_PROPERTY(bool hasDeviceMAC READ hasDeviceMAC CONSTANT)
    Q_PROPERTY(QString deviceMAC READ deviceMAC WRITE setDeviceMAC NOTIFY deviceMACChanged)
public:
    static constexpr int kPortMin = 0;
    static constexpr int kPortMax = 65535;

    // readTimeout / kernelBufferBytes = 读取政策（见 PcapParams 那两员）：**按设备族定的常量，
    // 不是用户参数** —— 故只原样揣着往 PcapParams 里塞，不做参数对象、不出 Q_PROPERTY、不上界面。
    // **收书写形的字符串**（2026-09-29 随 ParamForLineEdit 处决改）：两个地址与 MAC 原先由
    // IPv4ParamForLineEdit::parse / MACParamForLineEdit::parse 在官邸那头转好再递进来，
    // 那两个静态口随参数对象一起没了。**政策跟着字段走**：「宪法里写错了就是编程错误」
    // 是本类的政策（它是这几个字段的主人），不是值对象的——IPv4/MAC 刻意不设忽略 ok 的通道
    // （倒逼调用方自带政策，用户旧裁），故断言写在这儿，与写口 assign 那道同源。
    PcapNetworkCard(const QString &hostIPv4, const int hostPort, const QString &deviceIPv4, const int devicePort,
                    const std::optional<QString> &deviceMAC, const std::chrono::milliseconds readTimeout,
                    const int kernelBufferBytes, const std::function<void(const QString &)> &showMsg,
                    QObject *parent = nullptr)
        : QObject(parent), hostIPv4_(literal(IPv4::fromString, hostIPv4)),
          hostPort_(std::clamp(hostPort, kPortMin, kPortMax)),
          deviceIPv4_(literal(IPv4::fromString, deviceIPv4)),
          devicePort_(std::clamp(devicePort, kPortMin, kPortMax)),
          deviceMAC_(deviceMAC ? std::optional<MAC>{literal(MAC::fromString, *deviceMAC)} : std::nullopt),
          readTimeout_(readTimeout), kernelBufferBytes_(kernelBufferBytes), showMsg_(showMsg)
    {
    }

    // 网卡表沿用"首用枚举一次、静态缓存"：插拔要重开程序才看得见，与摊平前一字不差。
    [[nodiscard]] static const QList<NetworkInterfaceInfo> &interfaces()
    {
        static const QList<NetworkInterfaceInfo> kList = availableInterfaces();
        return kList;
    }
    [[nodiscard]] static QStringList networkInterfaceOptions()
    {
        QStringList l;
        for (const auto &n : interfaces())
            l << n.friendlyName;
        return l;
    }
    [[nodiscard]] static QStringList networkInterfaceTips()
    {
        QStringList l;
        for (const auto &n : interfaces())
            l << n.description;
        return l;
    }
    [[nodiscard]] int networkInterfaceIndex() const noexcept { return networkInterfaceIndex_; }
    void setNetworkInterfaceIndex(const int i)
    {
        const QStringList names = networkInterfaceOptions();
        if (i < 0 || i >= names.size() || i == networkInterfaceIndex_)
            return;
        networkInterfaceIndex_ = i;
        Q_EMIT networkInterfaceIndexChanged();
        report(QStringLiteral("网卡"), names.at(i));
    }
    [[nodiscard]] QString hostIPv4() const { return hostIPv4_.toString(); }
    [[nodiscard]] QString deviceIPv4() const { return deviceIPv4_.toString(); }
    [[nodiscard]] bool hasDeviceMAC() const noexcept { return deviceMAC_.has_value(); }
    [[nodiscard]] QString deviceMAC() const { return deviceMAC_ ? deviceMAC_->toString() : QString{}; }
    [[nodiscard]] int hostPort() const noexcept { return hostPort_; }
    [[nodiscard]] int devicePort() const noexcept { return devicePort_; }
    [[nodiscard]] static int portMin() noexcept { return kPortMin; }
    [[nodiscard]] static int portMax() noexcept { return kPortMax; }

    // 写口**不做钳位**：合法区间已由上面两个 CONSTANT 交给 IntValidator，唯一的写者（界面）
    // 越不了界。这里再钳一次就是第二份账——本轮删掉的正是这种"以防万一"的下位替代。
    //
    // **记日志留在 C++ 这一侧**（用户 2026-09-29 报的不一致就出在这儿）：参数对象时代那一发
    // "X：值" 是 commitFrom 里发的；摊平后若改到界面去补，五行里补几行就漏几行。放进写口则
    // **结构性一致**——谁改的都记，而且 QML 不必认识"日志"这回事。
    // 「值没变不记」与参数对象同口径（那边是 `if (input != toString())` 先挡一道）。
    // 另一半 "X 无效设置" 不再有：校验器让非法值压根提交不上来，那条路结构性消失。
    void setHostPort(const int v)
    {
        if (v == hostPort_)
            return;
        hostPort_ = v;
        report(QStringLiteral("本机端口"), QString::number(v));
        Q_EMIT hostPortChanged();
    }
    void setDevicePort(const int v)
    {
        if (v == devicePort_)
            return;
        devicePort_ = v;
        report(QStringLiteral("设备端口"), QString::number(v));
        Q_EMIT devicePortChanged();
    }
    void setHostIPv4(const QString &s)
    {
        if (assign(hostIPv4_, IPv4::fromString, s, QStringLiteral("本机 IPv4")))
            Q_EMIT hostIPv4Changed();
    }
    void setDeviceIPv4(const QString &s)
    {
        if (assign(deviceIPv4_, IPv4::fromString, s, QStringLiteral("设备 IPv4")))
            Q_EMIT deviceIPv4Changed();
    }
    void setDeviceMAC(const QString &s)
    {
        if (!deviceMAC_) // 本台走 ARP，界面压根没这一行，写口不该被调到
            return;
        if (assign(*deviceMAC_, MAC::fromString, s, QStringLiteral("设备 MAC")))
            Q_EMIT deviceMACChanged();
    }

public Q_SLOTS:
    // 两张皮共用这两口：Widgets 的按钮接它们，QML 的按钮直接调。
    void requestConnect()
    {
        Q_EMIT connectRequested(PcapParams{// 下标 → NetworkInterfaceInfo：换算只在这儿做一次。一张网卡都没有时
                                         // 交默认构造的 info（名字为空 ⇒ 开不起来并记日志），同摊平前。
                                         interfaces().isEmpty()
                                             ? NetworkInterfaceInfo{}
                                             : interfaces().at(networkInterfaceIndex_),
                                         hostIPv4_, deviceIPv4_,
                                         deviceMAC_ ? *deviceMAC_ : MAC{}, // 全零 = 交 ARP 学
                                         static_cast<quint16>(hostPort_),
                                         static_cast<quint16>(devicePort_), readTimeout_,
                                         kernelBufferBytes_});
    }
    void requestDisconnect() { Q_EMIT disconnectRequested(); }

private:
    // 解析 + 赋值 + 记日志，三员共用。返"真变了"——只有真变了才发 NOTIFY / 记日志，
    // 与两个端口同口径。解不开即编程错误（界面那头的严格正则已挡住用户），断言修调用方。
    // 宪法常量 → 值。坏常量即编程错误，断言修配置，不静默传播（与 assign 那道同源）。
    template <typename ParseFn>
    [[nodiscard]] static auto literal(ParseFn parse, const QString &s)
    {
        bool ok = false;
        const auto v = parse(s, ok);
        Q_ASSERT(ok);
        return v;
    }

    template <typename T, typename ParseFn>
    bool assign(T &slot, ParseFn parse, const QString &s, const QString &what)
    {
        bool ok = false;
        const T v = parse(s, ok);
        Q_ASSERT(ok);
        if (!ok || v == slot)
            return false;
        slot = v;
        report(what, v.toString());
        return true;
    }

    void report(const QString &what, const QString &value) const
    {
        if (showMsg_)
            showMsg_(what + QStringLiteral("：") + value);
    }

Q_SIGNALS:
    void networkInterfaceIndexChanged();
    void hostPortChanged();
    void devicePortChanged();
    void hostIPv4Changed();
    void deviceIPv4Changed();
    void deviceMACChanged();
    // 点"连接"时带着当前填写的参数发出（不留快照）。
    void connectRequested(const PcapParams &params);
    void disconnectRequested();

private:
    int networkInterfaceIndex_ = 0; // 表可能为空；空表时不会被用来取值（见 requestConnect）
    IPv4 hostIPv4_; // ⚙已摊平
    int hostPort_; // ⚙已摊平，不再是参数对象
    std::optional<MAC> deviceMAC_; // ⚙已摊平；空 = 设备支持完整 ARP，界面不填
    const std::chrono::milliseconds readTimeout_; // 读取政策：族级常量，原样透传
    const int kernelBufferBytes_;
    IPv4 deviceIPv4_; // ⚙已摊平
    int devicePort_; // ⚙已摊平，不再是参数对象
    const std::function<void(const QString &)> showMsg_; // 摊平后的写口自己记日志
};
