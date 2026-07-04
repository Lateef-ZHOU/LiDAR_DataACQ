#pragma once
#include <QtGlobal> // quint64（ElementByte = sizeof(quint64)）

// ============================================================
// DAQFrame — DAQ 采集帧的数据定义（Task 层持有；编译期固定）
//
// 描述 DAQ 一帧原始数据「长什么样」：谱矩阵维度 / 帧内偏移 / 物理换算（频率↔风速、门↔距离）+ 包载荷
// 字节结构。这是 DAQ 设备帧格式，随该设备走，故落在 Task 层（DAQTask/DAQResult 就是这帧的载体）。
// 底层协议（IP/UDP/ARP、Pelco-D）现为协议处理器，随各自设备住在 Device 子夹
// （Device/Pcap/DAQNet.h、Device/Serial/PelcoD.h）。
//
// 消费者往下读它：DAQResult 判帧齐（allSpecByte）、FrameProcessor 抽谱/算风、绘图层按谱维定尺。
// 注：udpPacketByte 是 UDP 传输级常量（"UDP 这个层次"，本属 Device/Handle/Session）；此处仅为算包数暂
// 放，且包数目前无消费者（reassembly 未实现），待接收层落地时下沉。
// ============================================================
namespace DAQFrame {
    // ── 谱矩阵维度 + 帧内偏移 ────────────────────────────────────
    static constexpr int homSpecDbin = 80;
    static constexpr int homSpecFreq = 160;
    static constexpr int cdlSpecDbin = 400;
    static constexpr int cdlSpecFreq = 80;
    static constexpr int homSpecElement = homSpecDbin * homSpecFreq;
    static constexpr int cdlSpecElement = cdlSpecDbin * cdlSpecFreq;
    static constexpr int allSpecElement = homSpecElement + cdlSpecElement;
    static constexpr int homSpecElementIndex = 0;
    static constexpr int cdlSpecElementIndex = homSpecElementIndex + homSpecElement;

    // ── 物理换算（频率 → 风速、距离门 → 距离）────────────────────
    static constexpr double homFreq2WsSlope = 500. / 1024. * 1.55 / 2.;
    static constexpr double cdlFreq2WsSlope = 500. / 512. * 1.55 / 2.;
    static constexpr double homFreq2WsIntercept = -homSpecFreq * homFreq2WsSlope / 2.;
    static constexpr double cdlFreq2WsIntercept = -cdlSpecFreq * cdlFreq2WsSlope / 2.;
    static constexpr double homDBinDist = 150.;
    static constexpr double cdlDBinDist = 60.;

    // ── 包载荷字节结构（"UDP Packet 内部的样子"）────────────────
    static constexpr int udpPacketByte = 1024; // UDP 传输级：单包载荷字节（待下沉接收层）
    static constexpr int ElementByte = sizeof(quint64);
    static constexpr int homSpecByte = ElementByte * homSpecElement;
    static constexpr int cdlSpecByte = ElementByte * cdlSpecElement;
    static constexpr int allSpecByte = homSpecByte + cdlSpecByte;
    static constexpr int homSpecPacket = homSpecByte / udpPacketByte;
    static constexpr int cdlSpecPacket = cdlSpecByte / udpPacketByte;
    static constexpr int allSpecPacket = homSpecPacket + cdlSpecPacket;
} // namespace DAQFrame
