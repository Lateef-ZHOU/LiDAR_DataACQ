#pragma once
#include <QByteArray>
#include <QtEndian>
#include <QtGlobal>
#include "Device/Pcap/mcztGMB/McztVocab.h" // 协议实现层：帧常量 + AxisCmd + 角速度↔码 + 累加和

// ============================================================
// McztRunSide.h — MCZT46 电机云台型号夹的**运行侧**。
// 现有：运动参数 McztMoveMeta + 成帧 buildFrame。
// 待建：McztCollector（200Hz 回传流的判到位）与 McztSpec（收 meta，buildStart 即成帧）——
//       两者一并落地，因为 RunSpec 是按收集器型参数化的，Spec 立不起来除非 Collector 先在。
//
// **为什么 meta 恰是 8 个字段**：线上那一帧的可变部分正好是 8 个槽位——两个命令字节 + 两组
// {速度, 定位角/扇扫起始角, 扇扫终止角}。meta 用工程量（度、度/秒）表达同样的 8 样，
// buildFrame 遂退成一次纯编码，两边没有第三种中间形态。
// ============================================================

// ── McztMoveMeta：一次云台运动的运行参数（唯一事实源）──────────────────────────
// 两轴对称的两组 {模式, 起始角, 终止角, 速度}。**协程只表达意图**，命令由 buildFrame 就地
// 衍生、判到位由收集器以它为参照（形制承自 SqafMoveMeta，只是这台云台的形态多了扇扫与循环，
// 用"两态 Mode + 各态自己的字段"已经装不下，遂改成两轴同形的平铺）。
//
// **两轴默认都是 Hold**（协议 04 位 = 空操作）：只想动一个轴，就只写那一组字段，另一轴不被
// 本帧干预。这也是 `McztMoveMeta{}` 的含义——一帧什么都不做。
//
// **与模式无关的字段会被成帧丢弃**：buildFrame 按 McztVocab::usesSpeed/usesStart/usesEnd 决定
// 哪几个槽位真写、其余写零。故"Stop 模式却留着上一轮的角度值"这类残留漏不到线上，同一个
// 模式恒出同一串字节。（这一条是 PanCommand/TiltCommand 两个类被裁撤时留下的不变量——那两
// 个类除了"只填该填的槽位"没有别的内容，把这件事下沉进成帧后它们就是纯转发皮了。）
struct McztMoveMeta
{
    // ── 方位轴 ──
    McztVocab::AxisCmd panMode = McztVocab::AxisCmd::Hold;
    double panStart = 0.0; // 定位角 / 扇扫起始角（°，0~360）
    double panEnd = 0.0;   // 扇扫终止角（°，0~360）
    double panSpeed = 0.0; // °/s（0~40）

    // ── 俯仰轴 ──（无 Rotate 档：给了会被 McztVocab::tiltCmdOf 折成 Hold）
    McztVocab::AxisCmd tiltMode = McztVocab::AxisCmd::Hold;
    double tiltStart = 0.0; // 定位角 / 扇扫起始角（°，-2~+92）
    double tiltEnd = 0.0;   // 扇扫终止角（°，-2~+92）
    double tiltSpeed = 0.0; // °/s（0~2）
};

// ── buildFrame：McztMoveMeta → 30 字节 UDP 载荷 ────────────────────────────────
// 载荷即整帧：帧头 / 累加和 / 帧尾都是 MCZT 自己的成帧，不是 UDP 的——以太/IP/UDP 那层信封
// 归 PcapHandle::onTX，两层信封各司其层。
// 量程钳位在 McztVocab 的各 *2Code 里（发给电机的最后一道闸），此处只管把码放进槽位。
// **本函数即将来 McztSpec::buildStart 的全部内容**；此刻留作具名自由函数，是为了在 Collector
// 落地前也能被字节级探针直接验（Spec 立不起来就测不了成帧，那代价不必付）。
[[nodiscard]] inline QByteArray buildFrame(const McztMoveMeta &m)
{
    using namespace McztVocab;
    QByteArray frame(DownSize, '\0'); // 三字节预留区靠这一次零填到位，下面不再碰
    auto *p = reinterpret_cast<quint8 *>(frame.data());

    p[0] = HeadHi;
    p[1] = HeadLo;

    const AxisCmd pan = m.panMode;
    const AxisCmd tilt = tiltCmdOf(m.tiltMode); // 俯仰无 Rotate，折成 Hold（见该函数注）
    p[DownPanCmdOff] = static_cast<quint8>(pan);
    p[DownTiltCmdOff] = static_cast<quint8>(tilt);

    // 用不到的槽位写零：判据来自协议表（哪个命令带哪几个数据），不看 meta 里存了什么。
    qToBigEndian<quint16>(usesSpeed(pan) ? PanSpeed2Code(m.panSpeed) : quint16{0}, p + DownPanSpeedOff);
    qToBigEndian<quint32>(usesStart(pan) ? PanAngle2Code(m.panStart) : quint32{0}, p + DownPanAngle1Off);
    qToBigEndian<quint32>(usesEnd(pan) ? PanAngle2Code(m.panEnd) : quint32{0}, p + DownPanAngle2Off);
    qToBigEndian<quint16>(usesSpeed(tilt) ? TiltSpeed2Code(m.tiltSpeed) : quint16{0}, p + DownTiltSpeedOff);
    qToBigEndian<qint32>(usesStart(tilt) ? TiltAngle2Code(m.tiltStart) : qint32{0}, p + DownTiltAngle1Off);
    qToBigEndian<qint32>(usesEnd(tilt) ? TiltAngle2Code(m.tiltEnd) : qint32{0}, p + DownTiltAngle2Off);

    p[DownChecksumOff] = checksum(p + DownPanCmdOff, p + DownChecksumOff); // [2,27)：不含帧头、不含自身
    p[DownTailOff] = TailHi;
    p[DownTailOff + 1] = TailLo;
    return frame;
}
