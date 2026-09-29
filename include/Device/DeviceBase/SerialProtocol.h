#pragma once
#include <numeric>
#include <libserialport.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

// ============================================================
// SerialProtocol.h — 串口协议词汇（Pelco-D 帧 + 甄别）+ 串口设备信息 / 枚举。
// 结构（对仗 PcapProtocol.h；串口无 OSI 继承链，单类收口）：
//   ① PelcoFrame——Pelco-D 报文（"构造即完整报文" + kindOf 甄别）：帧结构知识（定长 7 /
//      词长 4 / 帧头 0xFF / 地址 / 校验和）唯一住此；
//   ② 连接参数枚举 BaudRate / DataBits / StopBits + available* 选项列表族；
//   ③ SerialPortInfo + availablePorts——UI 组合框的轻量入口（UI 不该为一个数据结构拖进
//      Handle/Device 整套栈）。
// ============================================================

// ------------------------------------------------------------
// PelcoFrame — Pelco-D 报文（继承 QByteArray——帧"是"字节序列，与 Pcap 帧族同底座）。
// 七字节定长单层，final 一类收口。TX = 构造即完整报文（四个词字节进构造期，帧头/地址/
// 校验和构造自盖）；RX 甄别口 kindOf 返 bool（定长 + 帧头 + 校验和三判）。
// kindOf 是静态成员而非全局函数：两设备栈常同 TU 并存（RUNManager 双含），全局 kindOf
// 与 Pcap 版仅返回类型不同即重声明冲突——甄别口随类走。
// ------------------------------------------------------------
class PelcoFrame final : public QByteArray
{
public:
    static constexpr int Size = 7;        // 帧定长唯一声明点（RX 切帧步长）
    static constexpr int CommandSize = 4; // TX 词汇 payload 定长 {cmd1, cmd2, d1, d2}
    static constexpr quint8 Sync = 0xFF;  // 帧头（TX 构造写 / RX 扫描判——双栖同住）

    // 构造即完整报文：FF 01 cmd1 cmd2 d1 d2 sum（地址固定 0x01；sum = (01+cmd1+cmd2+d1+d2) & 0xFF）。
    explicit PelcoFrame(const quint8 cmd1, const quint8 cmd2, const quint8 d1 = 0, const quint8 d2 = 0)
        : QByteArray(fill(cmd1, cmd2, d1, d2))
    {
    }

    // 甄别（过关判）：≥7 即判首 7 字节——调用方整缓冲直喂、不必先裁窗（长度门 = 结构最短
    // 长、判的是前缀）；<7 = 数据不足，不过关。RX 成帧滑窗的唯一判据口。
    [[nodiscard]] static bool kindOf(const QByteArray &frame)
    {
        if (frame.size() < Size)
            return false;
        const auto *p = reinterpret_cast<const quint8 *>(frame.constData());
        return p[0] == Sync && p[6] == (std::accumulate(p + 1, p + 6, 0u) & 0xFF);
    }

private:
    // 组包内核：栈上定长成帧、一次拷入。
    [[nodiscard]] static QByteArray fill(const quint8 cmd1, const quint8 cmd2, const quint8 d1, const quint8 d2)
    {
        quint8 b[Size] = {Sync, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xFF;
        return {reinterpret_cast<const char *>(b), Size};
    }
};

// ------------------------------------------------------------
// 串口连接参数枚举：合法档位即枚举成员，底型值 = libserialport 实收的 int（qToUnderlying
// 直喂 sp_set_*——底型即线上值的唯一声明点）。选项列表 available* 随词汇同住。
// ------------------------------------------------------------
enum class BaudRate : int
{
    B1200 = 1200,
    B2400 = 2400,
    B4800 = 4800,
    B9600 = 9600,
    B19200 = 19200,
    B38400 = 38400,
    B57600 = 57600,
    B115200 = 115200,
};

enum class DataBits : int
{
    D5 = 5,
    D6 = 6,
    D7 = 7,
    D8 = 8,
};

enum class StopBits : int
{
    One = 1,
    Two = 2, // libserialport 只收 1/2（无 1.5）——档位即枚举全集
};

[[nodiscard]] inline QList<BaudRate> availableBaudRates()
{
    return {BaudRate::B1200, BaudRate::B2400, BaudRate::B4800, BaudRate::B9600,
            BaudRate::B19200, BaudRate::B38400, BaudRate::B57600, BaudRate::B115200};
}

[[nodiscard]] inline QList<DataBits> availableDataBits()
{
    return {DataBits::D5, DataBits::D6, DataBits::D7, DataBits::D8};
}

[[nodiscard]] inline QList<StopBits> availableStopBits() { return {StopBits::One, StopBits::Two}; }

[[nodiscard]] inline QList<sp_parity> availableParities()
{
    return {SP_PARITY_NONE, SP_PARITY_EVEN, SP_PARITY_ODD, SP_PARITY_MARK, SP_PARITY_SPACE};
}

// ------------------------------------------------------------
// 档位 → 人话。**住词汇层而不是界面层**（2026-09-29 随下拉族摊平搬来）：
// 「9600 这个档叫什么」与「有哪些档」是同一件知识，分居两处迟早对不上。
// 界面只拿现成的字符串表，不认枚举——枚举从不跨到 QML 那边去。
// ------------------------------------------------------------
[[nodiscard]] inline QString toString(const BaudRate v) { return QString::number(qToUnderlying(v)); }
[[nodiscard]] inline QString toString(const DataBits v) { return QString::number(qToUnderlying(v)); }
[[nodiscard]] inline QString toString(const StopBits v) { return QString::number(qToUnderlying(v)); }
[[nodiscard]] inline QString toString(const sp_parity v)
{
    switch (v)
    {
    case SP_PARITY_NONE: return QStringLiteral("None");
    case SP_PARITY_EVEN: return QStringLiteral("Even");
    case SP_PARITY_ODD: return QStringLiteral("Odd");
    case SP_PARITY_MARK: return QStringLiteral("Mark");
    case SP_PARITY_SPACE: return QStringLiteral("Space");
    default: return {};
    }
}

// 一张档位表 → 一张字符串表。界面与日志读的是**同一份**（下拉第 i 项与日志里那个名字
// 必然一致，因为就是同一个 QStringList 的同一个下标）。
template <typename T>
[[nodiscard]] QStringList optionTexts(const QList<T> &options)
{
    QStringList texts;
    texts.reserve(options.size());
    for (const T v : options)
        texts << toString(v);
    return texts;
}

// ------------------------------------------------------------
// SerialPortInfo — 串口设备信息（对仗 Pcap 侧 NetworkInterfaceInfo：名字为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
class SerialPortInfo
{
public:
    QString portName;    // "COM3"——sp_get_port_by_name 的入参（身份键）
    QString description; // 设备描述（如 "USB-SERIAL CH340"）

    bool operator==(const SerialPortInfo &o) const { return portName == o.portName; }
    bool operator!=(const SerialPortInfo &o) const { return portName != o.portName; }
};

// 设备枚举（对仗 availableInterfaces [PcapProtocol.h]）：sp_list_ports 列全部串口，逐个取
// name + description 折进 info；列表用完即还（sp_free_port_list）。
[[nodiscard]] inline QList<SerialPortInfo> availablePorts()
{
    QList<SerialPortInfo> infos;
    sp_port **ports = nullptr;
    if (sp_list_ports(&ports) != SP_OK)
        return infos;
    for (int i = 0; ports[i] != nullptr; ++i)
    {
        infos.append({QString::fromLocal8Bit(sp_get_port_name(ports[i])),
                      QString::fromLocal8Bit(sp_get_port_description(ports[i]))});
    }
    sp_free_port_list(ports);
    return infos;
}
