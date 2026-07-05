#pragma once
#include <cmath>
#include <numeric>
#include <optional>
#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <QtEndian>
#include <QtGlobal>
#include "Device/ProtocolBase.h"

// ============================================================
// SerialProtocol — Pelco-D 协议全典（TX 词汇 + 信封 + 有状态 RX 处理器，一体）
//
// 词典整本归本类（裁决：7 字节中间那 4 位也是 Pelco-D 规范的一部分，词汇撕给上层就得在两处
// 维护同一份规范知识）。上层只保留**意图**——何时说哪个词、给什么业务量：
//   · TX 词汇（静态 build*）：业务量（角度 / 带符号速度 / 预置位号）→ 4B 命令 payload
//     {cmd1,cmd2,d1,d2}——**词不是帧**。意图方（SerialTask / SerialDevice / GMBDock）取词后经
//     Session::pacSend 送回本类 wrap 上信封，全程单向下行，无"借底层封好再发回"的回流。
//   · TX 信封（wrap）：4B payload → 7B 完整帧（FF + 地址 + 校验和），pacSend 内落 doSend 上线。
//   · RX（实例，常态化）：作为 ProtocolBase，持累积缓冲 + angle_ 滑窗。SerialSession 把串口
//     字节**原样** feed 进来 → 成帧 → 折进滑窗 → 返回裁决。设备说什么是数据流固有语法（0x59/0x5b
//     应答帧 + 码→角），不由 Task 决定——实时角度显示因此与任务存活无关。
//     Pelco-D 纯上报，只产生 accept / drop，无 reject。
//
// 协议最核心：**帧头 FF + 帧尾校验和**（见 private makeFrame / tryExtractFrame）。7 字节成帧 / 校验 /
// 帧类型 / 角↔码这些内核细节一律 private，外部只碰 feed / wrap / build*，杜绝绕过去拼字节。
// ============================================================
class SerialProtocol : public ProtocolBase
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

    // ── TX 信封：4B 词汇 payload {cmd1, cmd2, d1, d2} → 7B 完整帧（FF + 地址 + 校验和）──
    // payload 由下面的词汇表 build* 产出，经 Session::pacSend 送到这里装帧。长度不对即
    // payload 非法，返空（pacSend 据此失败），不猜不补。
    [[nodiscard]] QByteArray wrap(const QByteArray &payload) const override
    {
        if (payload.size() != CommandSize)
            return {};
        const auto *p = reinterpret_cast<const quint8 *>(payload.constData());
        return makeFrame(p[0], p[1], p[2], p[3]);
    }

    // ── TX 词汇表（静态；调用方只给业务量，拿到的是**词不是帧**——信封归 wrap）──
    [[nodiscard]] static QByteArray buildStop() { return makeCommand(0x00, 0x00); }

    // 云台到位：pan(经度) / tilt(纬度) 绝对角 → 设备码 → 命令 payload
    [[nodiscard]] static QByteArray buildLongitude(const double lon)
    {
        const quint16 c = Longitude2Code(lon);
        return makeCommand(0x00, 0x4b, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
    }
    [[nodiscard]] static QByteArray buildLatitude(const double lat)
    {
        const quint16 c = Latitude2Code(lat);
        return makeCommand(0x00, 0x4d, static_cast<quint8>(c >> 8), static_cast<quint8>(c));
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
        return makeCommand(0x00, dir, mag(vh), mag(vv));
    }

    // 预置位 set/clear（也复用于自检 0xd3 / 角度实时回传 0xc8 等"设置型"扩展命令：code 传对应功能字）
    [[nodiscard]] static QByteArray buildPresetting(const quint8 code, const bool setFlag)
    {
        return makeCommand(0x00, setFlag ? 0x03 : 0x07, 0x00, code);
    }
    // 角度查询（设备回 Longitude / Latitude 帧，feed 起表解析——收发词汇在本典团圆）
    [[nodiscard]] static QByteArray buildQueryLongitude() { return makeCommand(0x00, 0x51); }
    [[nodiscard]] static QByteArray buildQueryLatitude() { return makeCommand(0x00, 0x53); }

    // ── 协议期常量（GMB 全协议视作 Pelco-D：默认值与范围随词典走，UI / 装配模型直接取用，
    //    不经 AppConfig→AppWindow 下发——原 AppConfig::GMBMotor/GMBTest 已解散并入此处）──
    static constexpr int kPresetDefault = 1; // 预置位编号默认
    static constexpr int kPresetMin = 1;
    static constexpr int kPresetMax = 255;   // data 字节上限 0xFF

    static constexpr int kSpeedDefault = 63; // 速度默认 = 协议上限（全速）
    static constexpr int kSpeedMin = 1;
    static constexpr int kSpeedMax = 63;     // Pelco-D 速度字节上限 0x3F（协议定死，无需"待确认"）
    static constexpr int kSpeedStep = 1;

    static constexpr double kPanMin = 0.0;   // 水平轴作动范围（°）——SerialTask::kModel 构造即取此
    static constexpr double kPanMax = 360.0;
    static constexpr double kTiltMin = 0.0;  // 俯仰轴作动范围（°）
    static constexpr double kTiltMax = 90.0;
    static constexpr double kAngleDefault = 0.0; // 云台角输入框默认值（°，两轴共用）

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
    static constexpr int CommandSize = 4; // 词汇 payload 定长：{cmd1, cmd2, d1, d2}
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
        Stop = 0x00 // 九宫格中心键，复用 buildStop
    };

    // 4B 命令 payload {cmd1, cmd2, d1, d2}——只有词没有信封（FF/地址/校验和归 makeFrame，wrap 时上）。
    [[nodiscard]] static QByteArray makeCommand(const quint8 cmd1, const quint8 cmd2,
                                                const quint8 d1 = 0, const quint8 d2 = 0)
    {
        const char b[CommandSize] = {static_cast<char>(cmd1), static_cast<char>(cmd2),
                                     static_cast<char>(d1), static_cast<char>(d2)};
        return {b, CommandSize};
    }

    // 7 字节帧 + 校验：FF 01 cmd1 cmd2 d1 d2 sum（地址固定 0x01；sum=(0x01+cmd1+cmd2+d1+d2)&0xff，写 byte6）。
    [[nodiscard]] static QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

    // 角度 → 设备码（发命令用；与 RX 的 Code2* 在同一本典里对望）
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
