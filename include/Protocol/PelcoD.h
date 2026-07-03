#pragma once
#include <cmath>
#include <numeric>
#include <optional>
#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <QtEndian>
#include <QtGlobal>
#include "Protocol/ProtocolProcessor.h"

// ============================================================
// PelcoD — Pelco-D 协议（framing 内核 + 有状态 RX 处理器，一体）
//
// 从「静态工具类 + 外挂 PelcoDProcessor」彻底合并成一个类：所有 Pelco-D 知识收在此，两组高层 API——
//   · TX（静态）：命令帧构造 buildLongitude / buildMove / buildStop / buildPresetting / buildQuery*；
//                 GMBTask / SerialDevice / GMBDock 直接 PelcoD:: 调，不实例化。
//   · RX（实例）：作为 ProtocolProcessor，持累积缓冲 + angle_ 滑窗。SerialSession 把串口字节**原样**
//                 feed 进来 → 成帧 → 折进滑窗 → 返回裁决。Pelco-D 纯上报，只产生 accept / drop，无 reject。
//
// 协议最核心：**帧头 FF + 帧尾校验和**（见 private makeFrame / tryExtractFrame）。7 字节成帧 / 校验 /
// 方向码 / 角↔设备码 / 帧类型这些内核细节一律 private，外部只碰上面两组高层 API，杜绝绕过去拼字节。
// PTZ 命令与 framing、角↔码强耦合（收发对称：发 Longitude 命令、收 Longitude 帧起表），故整体归本类。
// ============================================================
class PelcoD : public ProtocolProcessor
{
public:
    // ── RX：作为协议处理器（有状态）───────────────────────
    // 串口字节原样喂入：QBuffer 把成员累积缓冲伪装成 QIODevice，复用 tryExtractFrame 的 cursor 逻辑攒帧
    //（半帧尾巴留到下次 readyRead），每完整帧折进 angle_ 滑窗；本批出现过经纬度帧 → accept(快照上抛)，
    // 否则 drop。一次 feed 含多帧（低波特率罕见）折成一个净裁决（最新快照）——下游只关心当前姿态。
    [[nodiscard]] Processed feed(const QByteArray &raw) override
    {
        buffer_.append(raw);
        bool got = false;
        QBuffer cur(&buffer_);
        cur.open(QIODevice::ReadOnly);
        while (auto frame = tryExtractFrame(&cur))
            got |= fold(parseFields(*frame));
        buffer_.remove(0, cur.pos()); // 丢弃已消费前缀，半帧留到下次
        if (!got)
            return drop();
        return accept(QByteArray(reinterpret_cast<const char *>(angle_), sizeof(angle_)));
    }

    // ── TX：PTZ 命令帧构造（静态；调用方只给业务量：角度 / 带符号速度 / 预置位号）──
    [[nodiscard]] static QByteArray buildStop() { return makeFrame(0x00, 0x00); }

    // 云台到位：pan(经度) / tilt(纬度) 绝对角 → 设备码 → 命令帧
    [[nodiscard]] static QByteArray buildLongitude(const double lon)
    {
        const quint16 c = Longitude2Code(lon);
        return makeFrame(0x00, 0x4b, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
    [[nodiscard]] static QByteArray buildLatitude(const double lat)
    {
        const quint16 c = Latitude2Code(lat);
        return makeFrame(0x00, 0x4d, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }

    // 方向连续运动：带符号速度分量 (vh,vv) → Pelco 方向位（Right/Left/Up/Down）+ 速度大小；全零即停止。
    [[nodiscard]] static QByteArray buildMove(const int vh, const int vv)
    {
        if (vh == 0 && vv == 0)
            return buildStop();
        quint8 dir = 0;
        if (vh > 0) dir |= Right; else if (vh < 0) dir |= Left;
        if (vv > 0) dir |= Up;    else if (vv < 0) dir |= Down;
        const auto mag = [](const int x) { return static_cast<quint8>(x < 0 ? -x : x); };
        return makeFrame(0x00, dir, mag(vh), mag(vv));
    }

    // 预置位 set/clear（也复用于自检 0xd3 / 角度实时回传 0xc8 等"设置型"扩展命令：code 传对应功能字）
    [[nodiscard]] static QByteArray buildPresetting(const quint8 code, const bool setFlag)
    {
        return makeFrame(0x00, setFlag ? 0x03 : 0x07, 0x00, code);
    }
    // 角度查询（设备回 Longitude / Latitude 帧，本处理器 feed 起表解析）
    [[nodiscard]] static QByteArray buildQueryLongitude() { return makeFrame(0x00, 0x51); }
    [[nodiscard]] static QByteArray buildQueryLatitude() { return makeFrame(0x00, 0x53); }

private:
    // ── RX 帧语义（仅 feed 内部用）────────────────────────
    enum class FrameType : quint8
    {
        Longitude = 0x59,
        Latitude = 0x5b,
    };
    struct ExtractedFrame
    {
        FrameType type;
        quint16 code; // big-endian payload，由 type 决定语义
    };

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

    // 字段语义提取（纯函数，假定输入已过 framing 校验）。
    [[nodiscard]] static ExtractedFrame parseFields(const QByteArray &frame)
    {
        const auto *p = reinterpret_cast<const unsigned char *>(frame.constData());
        return {static_cast<FrameType>(p[3]), qFromBigEndian<quint16>(p + 4)};
    }

    // 设备码 → 角度（收帧起表用）
    [[nodiscard]] static double Code2Longitude(const quint16 code)
    {
        return code % 36000 / 100.0;
    }
    [[nodiscard]] static double Code2Latitude(const quint16 code)
    {
        int latitude = 36000 - static_cast<int>(code);
        if (latitude < -18000)
            latitude += 36000;
        else if (latitude >= 18000)
            latitude -= 36000;
        return latitude / 100.0;
    }

    // 单帧折入 angle_ 滑窗：经度 / 纬度各维护 cur/prev；返回是否为可上抛的经纬度帧（未知 type 不折）。
    bool fold(const ExtractedFrame &f)
    {
        switch (f.type)
        {
        case FrameType::Longitude:
            angle_[2] = angle_[0];
            angle_[0] = Code2Longitude(f.code);
            return true;
        case FrameType::Latitude:
            angle_[3] = angle_[1];
            angle_[1] = Code2Latitude(f.code);
            return true;
        default:
            return false;
        }
    }

    // ── framing 内核（帧头 FF + 校验和）+ 方向码 + 角→设备码：外部不碰 ──
    static constexpr int FrameSize = 7;
    static constexpr quint8 SyncByte = 0xff;

    enum Direction : quint8
    {
        Up = 0x08,
        RightUp = 0x0a,
        Right = 0x02,
        RightDown = 0x12,
        Down = 0x10,
        LeftDown = 0x14,
        Left = 0x04,
        LeftUp = 0x0c,
        Stop = 0x00 // 九宫格中心键，复用 buildStop 帧
    };

    // 7 字节帧 + 校验：FF 01 cmd1 cmd2 d1 d2 sum（地址固定 0x01；sum=(0x01+cmd1+cmd2+d1+d2)&0xff，写 byte6）。
    [[nodiscard]] static QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

    // 角度 → 设备码（发命令用）
    [[nodiscard]] static quint16 Longitude2Code(const double longitude)
    {
        return static_cast<quint16>(std::lround(longitude * 100.0)) % 36000;
    }
    [[nodiscard]] static quint16 Latitude2Code(const double latitude)
    {
        return 36000 - static_cast<quint16>(std::lround(latitude * 100.0)) % 36000;
    }

    // ── RX 状态 ──────────────────────────────────────────
    QByteArray buffer_;    // 跨 readyRead 的帧重组缓冲（只留半帧尾巴）
    double angle_[4] = {}; // [cur_h, cur_v, prev_h, prev_v]
};
