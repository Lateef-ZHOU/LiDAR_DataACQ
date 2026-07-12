#pragma once
#include <numeric>
#include <optional>
#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <QtGlobal>
#include "Device/ProtocolBase.h"
#include "Device/Serial/SerialInfo.h" // SerialParams（Protocol<ParamT> 契约签名——串口信封与连接参数无关，形参不用）

// ============================================================
// TODO(通路重划 2026-07-12)：本类已被 Session 解除挂载（proto_ 出列）——feed/wrap 现无调用者。
// 存活知识分两路收编：成帧（feed 体 + buffer_ + tryExtractFrame）→ SerialHandle 现场生成的
// sink（会话级状态住闭包=重连自动清零红利保留）；信封（wrap/makeFrame）→ SerialHandle 的
// send 拦截；**长度契约 FrameSize/CommandSize 仍有活消费者**（SqafDevice 切帧/出词，已改直接
// include 本文件）——收编时随成帧/出词知识一并迁址后，本文件删除。
// ============================================================

// ============================================================
// SerialProtocol — 串口传输协议（**只管信封**：帧头 FF + 地址 + 校验和；族根件）
//
// 2026-07-07 随"信封/语义"分层迁出型号夹（原住 sqafGMB/，词汇同文件）：本类只剩传输层
// 规范——7B 帧的成帧/校验（RX）与上信封（TX），**中间 4 字节说什么一概不懂**。高层协议
//（词汇 build* / 角↔码 / 应答帧型与滑窗）整体归官邸 SqafDevice：中间四字节的含义是型号
// 规范、信封是链路规范——类边界=规范边界=变化轴（对仗 Pcap 侧：PcapProtocol 只管
// 以太/IP/UDP 信封，0xAA 词汇归 HfnlDevice）。
//   · TX 信封（wrap）：4B 词汇 payload {cmd1,cmd2,d1,d2} → 7B 完整帧（FF + 地址 + 校验和），
//     pacSend 内落 doSend 上线。payload 从哪来它不管（官邸工厂造好随任务填发 / 官邸直发口）。
//   · RX（实例，成帧处理器）：持累积缓冲，SerialSession 把串口字节**原样** feed 进来 →
//     成帧 + 校验 → 本批完整帧串联上抛（Accept）；语义解析在设备层私有虚 parseData
//    （SqafDevice 覆写）。纯上报链路，只产生 accept / drop，无 reject。
//
// 协议最核心：**帧头 FF + 帧尾校验和**（见 private makeFrame / tryExtractFrame）。成帧 / 校验
// 内核一律 private，外部只碰 feed / wrap 与两条长度契约，杜绝绕过去拼字节。
// ============================================================
class SerialProtocol final : public Protocol<SerialParams>
{
public:
    // ── RX：成帧处理器（只管信封，与 TX 的 wrap 对称）───────
    // 串口字节原样喂入：QBuffer 把成员累积缓冲伪装成 QIODevice，复用 tryExtractFrame 的 cursor 逻辑攒帧
    //（半帧尾巴留到下次 readyRead）。上抛契约：Accept 数据 = 本批**完整已校验帧**的串联（每帧
    // FrameSize 字节，消费者按此步长切帧解语义）；一帧没凑出 → drop。
    // 串口信封不吃连接参数，契约形参不具名；buffer_ 是**协议状态**（字节流自己的知识）非配置，
    // 处理器持它合法。
    [[nodiscard]] Processed feed(const QByteArray &raw, const SerialParams &) override
    {
        buffer_.append(raw);
        QByteArray frames;
        QBuffer cur(&buffer_);
        cur.open(QIODevice::ReadOnly);
        while (auto frame = tryExtractFrame(&cur))
            frames += *frame;
        buffer_.remove(0, cur.pos()); // 丢弃已消费前缀，半帧留到下次
        return frames.isEmpty() ? drop() : accept(std::move(frames));
    }

    // ── 两条公开长度契约（信封的对外全部知识——字节的**含义**不在此列）──
    // RX 上抛步长（帧定长）：语义消费者（SqafDevice::parseData）切帧用。
    static constexpr int FrameSize = 7;
    // TX 词汇 payload 定长 {cmd1, cmd2, d1, d2}：造词者（SqafDevice::makeCommand）按此出词，
    // wrap 按此校验——长度不对即 payload 非法。
    static constexpr int CommandSize = 4;

    // ── TX 信封：4B 词汇 payload → 7B 完整帧（FF + 地址 + 校验和）──
    // payload 由官邸词汇表产出，经 Session::pacSend 送到这里装帧。长度不对即 payload 非法，
    // 返空（pacSend 据此失败），不猜不补。无状态（串口信封不吃连接参数，契约形参不具名）。
    [[nodiscard]] QByteArray wrap(const QByteArray &payload, const SerialParams &) const override
    {
        if (payload.size() != CommandSize)
            return {};
        const auto *p = reinterpret_cast<const quint8 *>(payload.constData());
        return makeFrame(p[0], p[1], p[2], p[3]);
    }

private:
    // 成帧 + 完整性校验（消耗字节流）：从 QIODevice 找 sync → peek 余下 6B → 校验和。
    //   成功：消费 7B 返回合法原始帧；坏 sync：消费跳过续扫；数据不足：留字节返 nullopt 等下次 feed。
    //   read(1) 扫 sync 比 peek(7)+skip 省 6 倍拷贝；成帧后 peek(6)+skip(6) 避免吃了又退。
    [[nodiscard]] static std::optional<QByteArray> tryExtractFrame(QIODevice *dev)
    {
        if (dev->bytesAvailable() < FrameSize)
            return std::nullopt; // 数据不够，连 buffer 都不必构造
        QByteArray buffer(FrameSize, Qt::Uninitialized);
        while (dev->bytesAvailable() >= FrameSize)
        {
            if (dev->read(buffer.data(), 1) != 1)
                return std::nullopt;
            if (static_cast<quint8>(buffer[0]) != SyncByte)
                continue;
            if (dev->peek(buffer.data() + 1, FrameSize - 1) != FrameSize - 1)
                return std::nullopt;
            const auto *p = reinterpret_cast<const unsigned char *>(buffer.constData());
            const auto sum = std::accumulate(p + 1, p + 6, 0u) & 0xff;
            if (p[6] != sum)
                continue;
            dev->skip(FrameSize - 1);
            return buffer;
        }
        return std::nullopt;
    }

    // 7 字节帧 + 校验：FF 01 cmd1 cmd2 d1 d2 sum（地址固定 0x01；sum=(0x01+cmd1+cmd2+d1+d2)&0xff，写 byte6）。
    [[nodiscard]] static QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

    static constexpr quint8 SyncByte = 0xff;

    // ── RX 状态 ──────────────────────────────────────────
    QByteArray buffer_; // 跨 readyRead 的帧重组缓冲（只留半帧尾巴；随会话生灭——重连即清零）
};
