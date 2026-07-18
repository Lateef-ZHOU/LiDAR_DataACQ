#pragma once
#include <numeric>
#include <libserialport.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>

// ============================================================
// SerialProtocol.h — 串口协议词汇（Pelco-D 帧 + 甄别）+ 串口设备信息 / 枚举
// （2026-07-19 二十一裁改名 [原 SerialInfo.h]，整体仿照 PcapProtocol.h [原 PcapInfo.h]：
//   文件主体是**协议词汇**，Info 只是搭住的轻量 UI 入口——名随主体）
//
// 结构（对仗 PcapProtocol.h；串口比网口简单得多 [用户]——无 OSI 继承链，单类收口）：
//   ① PelcoFrame —— Pelco-D 报文（继承 QByteArray 帧底座："构造即完整报文" + kindOf 甄别）；
//      帧结构知识（定长 7 / 词长 4 / 帧头 0xFF / 地址 / 校验和）唯一住此——原 SerialHandle::
//      makeFrame / FrameSize / CommandSize / SyncByte 全员收编（二十裁"协议数字唯一住协议层"
//      的宿主定格：从 Handle 再迁协议词汇文件，与 Pcap 帧族同格同址）；
//   ② 连接参数枚举 BaudRate / DataBits / StopBits + available* 选项列表族（2026-07-19
//      二十三裁"要用枚举"[用户]——裸 int 升格强类型，合法档位即枚举成员、非法值编译不过；
//      ListForComboBox 从本文件拿列表，对仗 availablePorts/availableInterfaces；sp_parity
//      本就是 libserialport 枚举、只补列表）；
//   ③ SerialPortInfo + availablePorts —— UI 组合框的轻量入口（单独住本文件的原因不变：
//      UI 不该为一个数据结构拖进 Handle/Device 整套栈）。
// （连接参数 SerialParams 已迁 SerialDevice.h [二十一裁]——跟 PcapParams 住 PcapDevice.h
//   对齐，"参数各归宿主类"判例补完 Serial 侧；namespace SerialInfo 同裁删除 ["意义不大"
//   (用户)——PcapInfo 名字空间同亡]，availablePorts 落全局。）
// ============================================================

// ------------------------------------------------------------
// PelcoFrame —— Pelco-D 报文（继承 QByteArray——帧"是"字节序列，与 Pcap 帧族同底座判例）。
// **无继承链**：七字节定长单层，无分层无分支，final 一类收口。
// **TX = 构造即完整报文**：四个词字节 {cmd1, cmd2, d1, d2} 进构造期，帧头/地址/校验和由
// 构造自盖（构造体空——fill 一次成帧，对齐 Pcap "组装即构造"）。
// **RX 甄别口 kindOf**（模仿 Pcap，简化返 bool——"只需要知道报文是否过关"[用户]：定长 +
// 帧头 + 校验和三判）。静态成员而非全局函数：两设备栈常同 TU 并存（RUNManager 双含），
// 全局 kindOf 与 Pcap 版仅返回类型不同即重声明冲突——甄别口遂随类走。
// ------------------------------------------------------------
class PelcoFrame final : public QByteArray
{
public:
    static constexpr int Size = 7;        // 帧定长唯一声明点（RX 切帧步长——MAC::Size 同判例）
    static constexpr int CommandSize = 4; // TX 词汇 payload 定长 {cmd1, cmd2, d1, d2}
    static constexpr quint8 Sync = 0xFF;  // 帧头（TX 构造写 / RX 扫描判——双栖同住）

    // 构造即完整报文：FF 01 cmd1 cmd2 d1 d2 sum（地址固定 0x01；sum = (01+cmd1+cmd2+d1+d2) & 0xFF）。
    explicit PelcoFrame(const quint8 cmd1, const quint8 cmd2, const quint8 d1 = 0, const quint8 d2 = 0)
        : QByteArray(fill(cmd1, cmd2, d1, d2))
    {
    }

    // 甄别（过关判）：**≥7 即判首 7 字节**（2026-07-19 二十二裁·修："改为大于等于而非严格等于"
    // [用户]——调用方整缓冲直喂、不必先裁窗；与 pcap kindOf"长度门 = 结构最短长、判的是前缀"
    // 同格）。<7 = 数据不足，不过关。帧头 + 校验和两判——RX 成帧（SerialHandle::onRX 滑窗）的
    // 唯一判据口。
    [[nodiscard]] static bool kindOf(const QByteArray &frame)
    {
        if (frame.size() < Size)
            return false;
        const auto *p = reinterpret_cast<const quint8 *>(frame.constData());
        return p[0] == Sync && p[6] == (std::accumulate(p + 1, p + 6, 0u) & 0xFF);
    }

private:
    // 组包内核（原 SerialHandle::makeFrame）：栈上定长成帧、一次拷入。
    [[nodiscard]] static QByteArray fill(const quint8 cmd1, const quint8 cmd2, const quint8 d1, const quint8 d2)
    {
        quint8 b[Size] = {Sync, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xFF;
        return {reinterpret_cast<const char *>(b), Size};
    }
};

// ------------------------------------------------------------
// 串口连接参数枚举（二十三裁）：合法档位即枚举成员，**底型值 = libserialport 实收的 int**
// （qToUnderlying 直喂 sp_set_*——底型即线上值的唯一声明点，与帧族"底型 = 字段宽"同判例）。
// 选项列表 available* 随词汇同住（ListForComboBox 从 protocol 拿列表，不再本地写死）。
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
// SerialPortInfo —— 串口设备信息（对仗 Pcap 侧 NetworkInterfaceInfo：名字为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
class SerialPortInfo
{
public:
    QString portName;    // "COM3"——sp_get_port_by_name 的入参（身份键）
    QString description; // 设备描述（如 "USB-SERIAL CH340"）

    bool operator==(const SerialPortInfo &o) const { return portName == o.portName; }
    bool operator!=(const SerialPortInfo &o) const { return portName != o.portName; }
};

// 设备枚举（对仗 availableInterfaces [PcapProtocol.h]；namespace SerialInfo 已删，落全局）：
// sp_list_ports 列全部串口，逐个取 name + description 折进 info；列表用完即还（sp_free_port_list）。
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
