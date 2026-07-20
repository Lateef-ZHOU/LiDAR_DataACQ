#pragma once
#include <cmath> // lround（角→码 / 速度分量 → 整数速度字节）
#include <memory>
#include <QByteArray>
#include <QList>
#include <QtEndian> // qFromBigEndian（RX 应答帧码字段解析）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel / Actuation（装配模型 + 作动量词汇）
#include "Device/Serial/SerialDevice.h" // 别名族根 SerialDevice = Device<SerialHandle, SerialMoveMeta>（设备栈；帧词汇 PelcoFrame [SerialProtocol.h] 亦随之而来——切帧/出词长度契约取其 Size/CommandSize）
#include "Device/Serial/sqafGMB/SqafConfig.h" // 型号夹宪法（任务期常量 / kModel 作动范围直读）

// （常量店已独立成 SqafConfig.h——型号夹宪法，夹内皆可读、夹外不可及；UI 型号页
//   直读者 GMBDock 亦改直包宪法头，不再借道本官邸。）

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 hfnlDAQ）
//
// 族根即模板实例（别名 SerialDevice = Device<SerialHandle, SerialMoveMeta>，
// 原族根类随"空继承级不留 + 消费拓扑判据"消亡），携带全部机制（锁骨架 / 状态机 / 运行提交 /
// 断联取消）；信封（FF/地址/校验和——成帧 sink + 信封 send）归政策宿主 SerialHandle
// （2026-07-14 政策入驻，原 SerialProtocol 处决）——**中间 4 字节的高层协议整本归本官邸**。
// 本类直接继承，补四件型号事：
//   ① 主动知识公开口 buildStartCommands / expectedDurationMs / buildStopCommand：命令从本典按
//      mode 现场成词、**重发节拍**取宪法常量（看门狗到点即重发指令，不是取消）、停机命令
//      让云台真正停转。消费者 = Device 的 onPreStart（发命令 + 起表）/ onPostStop（停表 +
//      发停机命令）。+ RX 政策 onRX（语义解析 + 判到位一站：Angle 判到位带 target/angleTol /
//      Direc 判速度归零——收集器家族已随删减令处决，种类分派与判据全收官邸实现）；
//   ② 词汇直发口 send*（预置位 / 自检 / 角度回传开关 / 查询）——UI（GMBDock）只说意图，
//      成词 + 族基 send 下发返 bool（对仗 HfnlDevice::sendParams；0xd3/0xc8 等魔法码
//      是本卡词汇，不外泄 UI）；
//   ③ 装配模型 kModel（作动范围取宪法 SqafConfig）。
//（RX 语义解析——应答帧型 0x59/0x5b + 码→角 + 滑窗——已并入①的 onRX 一站。）
// 换异构云台 = 平行新增型号夹与官邸（编排层经锁/等待/改道口的族基面不动）；换同构云台 =
// 只改店内 pan*/tilt*。
// ============================================================
class SqafDevice final : public SerialDevice
{
    Q_OBJECT

public:
    using SerialDevice::SerialDevice;

    // 云台装配模型（「用哪个约定」的唯一落点；曾住旧 SerialTask）：三个欧拉角不足以定朝向，
    // 还需「轴序/内外旋/符号」——本质是一个轴矩阵（GimbalModel）。轴向/符号由 PanTiltModel 类型
    // 固定（pan 绕 -ẑ、tilt 绕 x̂，ENU），作动范围取常量店。
    static const PanTiltModel kModel;

    // ── 词汇直发口（UI 只说意图，返 bool；未连接时发送链 [connSend 原语] 已弹状态栏消息）────
    // **走族基的 send，不再直连 handle().send**（2026-07-17 用户裁："有 Device 的代理 send 啊，
    // 即 onTX 那一支"）：本官邸没覆写 onTX ⇒ 默认直通 ⇒ 两条路逐字节等价，而绕开一层是白绕。
    // 语义上也该走：**本层 TX 政策管本层发出的一切**——哪天本官邸真要覆写 onTX（限流/序号/
    // 补字段），这些自发自成的报文本就该一并受管，没有理由从后门溜出去。
    // 预置位 set/recall（code = 预置位号，UI 旋钮给）。
    bool sendPresetting(const quint8 code, const bool setFlag) const
    {
        return send(buildPresetting(code, setFlag));
    }
    // 自检开关（0xd3 是这台云台的功能码——魔法码归官邸，UI 不背字节）。
    bool sendSelfCheck(const bool on) const { return sendPresetting(0xd3, on); }
    // 角度实时回传开关（0xc8；开 = 持续上报，关 = 停止）。
    bool sendAngleRealtime(const bool on) const { return sendPresetting(0xc8, on); }
    // 单次角度查询（设备回 0x59/0x5b 应答帧，onRX 折滑窗——收发词汇在本官邸团圆）。
    bool sendQueryLongitude() const { return send(makeCommand(0x00, 0x51)); }
    bool sendQueryLatitude() const { return send(makeCommand(0x00, 0x53)); }

    // ── 主动知识公开口的 sqaf 实现（Hook 已死——唯一消费者 Device::start 就地衍生
    //    [四十续回迁]，随基类声明域公开；种类分派 Angle/Direc 收在此处，判到位**逻辑**仍在
    //    收集器子类，无 if 复写）──
    // 命令按 mode 现场成词（定位双包 / 移动单包；4B payload，词不是帧——信封归响应器 TX 裁决）。
    // Direc 的 Actuation→整数速度是此处的速率解释（符号即方向、绝对值即速度，全零=停止）。
    [[nodiscard]] QList<QByteArray> buildStartCommands(std::shared_ptr<const SerialMoveMeta> meta) const override
    {
        // 用者自解 meta->（全栈裁补：onPreStart 透传指针，本口用字段故自解、不代解）
        if (meta->mode == SerialMoveMeta::Mode::Angle)
            return {buildLongitude(meta->value[0]), buildLatitude(meta->value[1])};
        return {buildMove(static_cast<int>(std::lround(meta->value[0])),
                          static_cast<int>(std::lround(meta->value[1])))};
    }

    // 重发节拍：本云台统一（取宪法常量，与 meta 无关；Device::onPreStart 上表）——到点即
    // **在同一个 run 内重发本条指令**，不是取消。
    [[nodiscard]] int expectedDurationMs(std::shared_ptr<const SerialMoveMeta>) const override
    {
        return SqafConfig::expectedDurationMs;
    }

    // ── 设备级中止命令（消费者 = Device::onPostStop，收 run 之后发）：让云台真正停转 ──
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override { return {buildStop()}; }

private:
    // ── RX 政策口（覆写 Device 私有虚 onRX，[worker]——原 parseData 语义解析 + SerialCollector
    //    家族判到位收编一站；收集器家族已随删减令处决）──────
    // 政策宿主 SerialHandle 成帧后上抛**恰一完整已过关帧**（信封归 Handle，语义归官邸；二十二
    // 裁·修定形：Handle 每进料至多摘一帧 [拷 7 + 左移 7]，恰 7 字节上抛——PelcoFrame::Size 步长
    // 切帧循环对单帧退化兼容，防御性保留）：折进 angle_ 滑窗
    // [cur_h, cur_v, prev_h, prev_v]，本批出现过经纬度应答才判到位，顺手刷状态栏实时角度
    // （AppStatusBar setter 是 signal，跨线程安全）。判到位（原 Angle/Direc 收集器判据，
    // 种类分派收在此）：速度归零（cur == prev——设备同源同精度，严格 ==；滑窗初值 0 只存活
    // 到首帧，不构成误判）+ Angle 模式再判贴近目标（target/angleTol 从 meta/宪法取）。
    // 到位即交付滑窗快照（深拷——angle_ 是本官邸长寿成员，跨 run 持续跟踪不清零：新 run
    // 首包前"云台停在上次目标"本就是物理事实，判据以当前 meta 为参照天然正确）。
    // 返回 QByteArray（三十五裁裸值）：空=未到位（继续等）/ 非空=到位（快照即成品）。**本官邸不用 rs.collector**
    // （那是跨包累积的料斗，供 Hfnl 那种攒半截的设备用）：angle_ 是**物理状态**不是半截结果，
    // 跨 run 持续跟踪本就该留——"该重来了"这件事对它没有意义。
    [[nodiscard]] QByteArray onRX(const QByteArray &frames, std::shared_ptr<RunState> rs) override
    {
        const SerialMoveMeta &meta = *rs->meta; // 官邸解自己收的 rs->（非空 = RunState 构造期不变量，门卫判过）
        bool got = false;
        for (qsizetype i = 0; i + PelcoFrame::Size <= frames.size(); i += PelcoFrame::Size)
            got |= fold(frames.constData() + i);
        if (!got)
            return {}; // 无经纬度应答：未齐，继续等
        statusBar_.setGMBReceiveStatus({angle_[0], angle_[1]}); // Actuation{[0]=水平角, [1]=俯仰角}
        if (angle_[0] != angle_[2] || angle_[1] != angle_[3])
            return {}; // 速度未归零：仍在转
        if (meta.mode == SerialMoveMeta::Mode::Angle &&
            (std::abs(angle_[0] - meta.value[0]) >= SqafConfig::angleTol ||
             std::abs(angle_[1] - meta.value[1]) >= SqafConfig::angleTol))
            return {}; // 停着但不在目标上（未启动/半途）：继续等
        // 到位：返回滑窗快照即成品（深拷——angle_ 是长寿成员，跨 run 持续跟踪不清零；
        // 三十五裁裸值：QByteArray(data, size) 深拷构造顶替原 make_shared 壳）
        return QByteArray(reinterpret_cast<const char *>(angle_), sizeof angle_);
    }

    // 应答帧型词汇（帧内第 3 字节；与下方 TX 词汇同典团圆——那边"说"，这边"听"）。
    enum class RxFrame : quint8
    {
        Longitude = 0x59,
        Latitude = 0x5b,
    };

    // 单帧折入滑窗：经度 / 纬度各维护 cur/prev；返回是否为经纬度应答帧（未知帧型不折）。
    bool fold(const char *frame)
    {
        const auto *p = reinterpret_cast<const unsigned char *>(frame);
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<RxFrame>(p[3]))
        {
        case RxFrame::Longitude:
            angle_[2] = angle_[0];
            angle_[0] = Code2Longitude(code);
            return true;
        case RxFrame::Latitude:
            angle_[3] = angle_[1];
            angle_[1] = Code2Latitude(code);
            return true;
        default:
            return false;
        }
    }

    // ── TX 词汇表（静态：业务量 → 4B payload {cmd1,cmd2,d1,d2}，词不是帧——信封归响应器 TX 裁决）──
    // 原 SerialProtocol 的词汇 build* 整本迁此：中间 4 字节的含义是型号规范，随官邸走。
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

    // 方向连续运动：带符号速度分量 (vh,vv) → 方向位（Right/Left/Up/Down）+ 速度大小；全零即停止。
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

    // 4B 命令 payload 成词内核（长度契约取协议词汇 PelcoFrame::CommandSize [二十一裁迁址]——
    // 只借长度，不借含义）。
    [[nodiscard]] static QByteArray makeCommand(const quint8 cmd1, const quint8 cmd2,
                                                const quint8 d1 = 0, const quint8 d2 = 0)
    {
        const char b[PelcoFrame::CommandSize] = {static_cast<char>(cmd1), static_cast<char>(cmd2),
                                                 static_cast<char>(d1), static_cast<char>(d2)};
        return {b, PelcoFrame::CommandSize};
    }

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

    // ── 角↔码（TX"说" / RX"听"在本官邸对望）──────────────
    [[nodiscard]] static quint16 Longitude2Code(const double longitude)
    {
        return static_cast<quint16>(std::lround(longitude * 100.0)) % 36000;
    }
    [[nodiscard]] static quint16 Latitude2Code(const double latitude)
    {
        return 36000 - static_cast<quint16>(std::lround(latitude * 100.0)) % 36000;
    }
    [[nodiscard]] static double Code2Longitude(const quint16 code) { return code % 36000 / 100.0; }
    [[nodiscard]] static double Code2Latitude(const quint16 code)
    {
        int latitude = 36000 - static_cast<int>(code);
        if (latitude < -18000)
            latitude += 36000;
        else if (latitude >= 18000)
            latitude -= 36000;
        return latitude / 100.0;
    }

    double angle_[4] = {}; // [仅 worker] RX 滑窗 [cur_h, cur_v, prev_h, prev_v]（onRX 折入；跨 run 持续跟踪不清零）
};

inline const PanTiltModel SqafDevice::kModel{SqafConfig::panMin, SqafConfig::panMax,
                                             SqafConfig::tiltMin, SqafConfig::tiltMax};
