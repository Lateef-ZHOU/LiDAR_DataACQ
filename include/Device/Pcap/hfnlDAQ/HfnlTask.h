#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QtGlobal> // quint8/quint16（词汇字节）
#include "Device/Pcap/PcapTask.h" // 族基 PcapTask / PcapResult（一台 Device 一种 Task 的收口点）

// ============================================================
// HfnlTask.h — 国实卡任务（随采集卡走的高层协议：p0/p1 启动双包 + 0xAA 参数词汇 + 判齐）
//
// 派生族基 PcapTask（2026-07-06 随 B 方案设备侧落地具名化）：durationSec / 完成看门狗在族基，
// 本类只带国实卡专属。型号常量不再住这里——官邸模式（对齐 AppConfig→AppWindow→Dock::Config）：
// 常量店 HfnlConfig 立在子夹最高长官 HfnlDevice 前面，本类只声明自己需要的形参结构体
// Config，由 HfnlDevice::makeAcqTask 从店里填好经 ctor 分发进来，本类对店零认知。
// 换卡 = 平行新增 LidarQTask（族基收口，Device/RUNManager 全不动）。
// 底层协议（IP/UDP/ARP）是传输，与卡无关，住 Device/Pcap/PcapProtocol.h。
// ============================================================

// ============================================================
// HfnlResult — 国实卡原始帧（worker 填、主线程接管）：裸累积，判齐 = 攒够 allSpecByte
// （阈值经 HfnlTask::makeResult 分发注入——不再回读常量类，原先"类体在前、函数体在后"
//   的定义序束缚随之消失，两个覆写就地内联。）
// ============================================================
class HfnlResult final : public PcapResult
{
public:
    explicit HfnlResult(const int allSpecByte) : allSpecByte_(allSpecByte) { reserve(allSpecByte_); }

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override { return size() >= allSpecByte_; }

    const int allSpecByte_; // 判齐阈值 = 整帧字节数（HOM+CDL 两谱；亦是构造期预留量）
};
Q_DECLARE_METATYPE(HfnlResult *)

// ============================================================
// HfnlTask — 国实卡任务（形参经 Config 注入；词汇编译期固定）
// ============================================================
class HfnlTask final : public PcapTask
{
public:
    // 形参结构体：本类（含它工厂出的 HfnlResult）需要的全部型号常量。
    // 官邸 HfnlDevice 从常量店 HfnlConfig 填好传入——分发靠结构体，不靠回读。
    struct Config
    {
        int allSpecByte; // 判齐阈值（= HfnlResult 预留量）
    };

    // durationSec / 完成看门狗 expectedDurationMs 在族基 PcapTask（跨卡共有的采集语义）。
    explicit HfnlTask(const Config &cfg, const int sec) : PcapTask(sec), cfg_(cfg) {}

    [[nodiscard]] QList<QByteArray> buildCommand() const override
    {
        // DAQ 采集启动：p0/p1 双包。字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive
        // （现场标定的魔法字节，含义未逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。
        // 此处只出 payload——UDP 信封由会话的 PcapProtocol::wrap 在 pacSend 时上（V6 版靠单例抓
        // MAC/IP/端口现场拼完整帧，Task 拿不到会话参数，故长期搁置为 TODO；pacSend 落地后解禁）。
        // 超时重发（onResendTimeout）重发本双包，对齐 V6 RestartReceive 的语义。
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray(reinterpret_cast<const char *>(p1), sizeof p1)};
    }

    // 族基虚工厂的国实实现：裸累积结果（判齐阈值随 Config 分发）。
    [[nodiscard]] std::unique_ptr<PcapResult> makeResult() const override
    {
        return std::make_unique<HfnlResult>(cfg_.allSpecByte);
    }

    // ── TX 参数词汇（0xAA 参数帧 payload）：与 p0/p1 启动包同属这张卡的规范，词典不撕两处
    //    （原挂 PcapDevice——型号知识误住链路层，换卡本不该动 Device/Pcap 机制件）。UI 取词后经
    //    handle().send（pacSend）下发，以太/IP/UDP 信封由会话的 PcapProtocol::wrap 上。
    //    对仗 GMB 侧：SerialProtocol::build* 之于云台 UI。──
    [[nodiscard]] static QByteArray buildParamsGain(const quint16 gain)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x02));
        p.append(static_cast<char>(gain >> 8 & 0xFF));
        p.append(static_cast<char>(gain & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsMaxValue(const quint16 maxValue)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x03));
        p.append(static_cast<char>(maxValue >> 8 & 0xFF));
        p.append(static_cast<char>(maxValue & 0xFF));
        return p;
    }

    [[nodiscard]] static QByteArray buildParamsDuration(const quint16 durationSec)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(0x04));
        p.append(static_cast<char>(durationSec >> 8 & 0xFF));
        p.append(static_cast<char>(durationSec & 0xFF));
        return p;
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override 设备层 buildStopCommand（用基类默认空）。
    // TODO: 硬件支持后在 PcapDevice::buildStopCommand override——解决"上次采集尾巴混进下次"的重入。

private:
    const Config cfg_; // 官邸分发来的型号常量（值持有：Task 是移交 Device 的值类型，不牵店的寿命）
};
