#pragma once
#include <cmath> // lround（角→码 / 速度分量 → 整数速度字节）
#include <memory>
#include <QByteArray>
#include <QList>
#include <QtEndian> // qFromBigEndian（RX 应答帧码字段解析）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel / Actuation（装配模型 + 作动量词汇）
#include "Device/Serial/SerialDevice.h" // 别名族根 SerialDevice = Device<SerialHandle, SerialTask>（设备栈；传输协议 SerialProtocol 随之而来）
#include "Device/Serial/sqafGMB/SqafConfig.h" // 型号夹宪法（任务期常量 / kModel 作动范围直读）

// （常量店已独立成 SqafConfig.h——型号夹宪法，夹内皆可读、夹外不可及；UI 型号页
//   直读者 GMBDock 亦改直包宪法头，不再借道本官邸。）

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 hfnlDAQ）
//
// 族根即模板实例（别名 SerialDevice = Device<SerialHandle, SerialTask>，原族根类随"空继承级
// 不留 + 消费拓扑判据"消亡），携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消）；
// 传输协议 SerialProtocol 只管信封（FF/地址/校验和）——**中间 4 字节的高层协议整本归本官邸**。
// 本类直接继承，补六件型号事：
//   ① 任务工厂 makeAngleTask / makeDirecTask（**非虚**：调用方 = 装配根具体成员 ptz_ +
//      RUNDock/GMBDock 经 sqaf() 具体出借口，无族基造任务点——三族工厂同判）——命令在
//      工厂期从本典就地造好、连同到位阈值/看门狗时长随任务填发；
//   ② 收集器工厂 makeResult（Device<H,T> 私有虚的 sqaf 实现）——本族结果种类随**任务
//      种类**走（Angle 判到位 / Direc 判速度归零），一行转询任务的 const makeResult；
//   ③ 词汇直发口 send*（预置位 / 自检 / 角度回传开关 / 查询）——UI（GMBDock）只说意图，
//      成词 + handle().send 直发返 bool（对仗 HfnlDevice::sendParams；0xd3/0xc8 等魔法码
//      是本卡词汇，不外泄 UI）；
//   ④ RX 语义解析 parseData（覆写 Device 私有虚）——应答帧型 0x59/0x5b + 码→角 + 滑窗；
//   ⑤ 停机命令 buildStopCommand（任务取消时 finishRun 发，让云台真正停转）；
//   ⑥ 装配模型 kModel（作动范围取宪法 SqafConfig）。
// 换异构云台 = 平行新增型号夹与官邸（编排层经锁/等待/改道口的族基面不动）；换同构云台 =
// 只改店内 pan*/tilt*。
// ============================================================
class SqafDevice final : public SerialDevice
{
    Q_OBJECT

public:
    using SerialDevice::SerialDevice;

    // 云台装配模型（「用哪个约定」的唯一落点；原 SerialTask::kModel）：三个欧拉角不足以定朝向，
    // 还需「轴序/内外旋/符号」——本质是一个轴矩阵（GimbalModel）。轴向/符号由 PanTiltModel 类型
    // 固定（pan 绕 -ẑ、tilt 绕 x̂，ENU），作动范围取常量店。
    static const PanTiltModel kModel;

    // 任务创建（非虚——无族基造任务点，见类注①）：命令 + 常量现造现发（本典 + 店 → 任务
    // ctor 实参）。定位双包就地成词（4B payload，词不是帧——信封归会话 wrap）；target 同时
    // 作为判到位语义参数进任务。
    [[nodiscard]] std::shared_ptr<SerialTask> makeAngleTask(Actuation target) const
    {
        QList<QByteArray> commands{buildLongitude(target[0]), buildLatitude(target[1])};
        return std::make_shared<SerialAngleTask>(std::move(commands), SqafConfig::expectedDurationMs,
                                                 std::move(target), SqafConfig::angleTol);
    }

    [[nodiscard]] std::shared_ptr<SerialTask> makeDirecTask(Actuation velocity) const
    {
        // Actuation→整数速度是此处的速率解释（符号即方向、绝对值即速度，全零 = 停止）；
        // 方向位合成 / 停止判定在 buildMove。任务不留速度——完成判据（速度归零）不含任务参数。
        const int vh = static_cast<int>(std::lround(velocity[0]));
        const int vv = static_cast<int>(std::lround(velocity[1]));
        return std::make_shared<SerialDirecTask>(QList<QByteArray>{buildMove(vh, vv)},
                                                 SqafConfig::expectedDurationMs);
    }

    // ── 词汇直发口（UI 只说意图，返 bool；未连接时 HandleBase::send 已弹状态栏消息）────
    // 预置位 set/recall（code = 预置位号，UI 旋钮给）。
    bool sendPresetting(const quint8 code, const bool setFlag) const
    {
        return handle().send(buildPresetting(code, setFlag));
    }
    // 自检开关（0xd3 是这台云台的功能码——魔法码归官邸，UI 不背字节）。
    bool sendSelfCheck(const bool on) const { return sendPresetting(0xd3, on); }
    // 角度实时回传开关（0xc8；开 = 持续上报，关 = 停止）。
    bool sendAngleRealtime(const bool on) const { return sendPresetting(0xc8, on); }
    // 单次角度查询（设备回 0x59/0x5b 应答帧，parseData 折滑窗——收发词汇在本官邸团圆）。
    bool sendQueryLongitude() const { return handle().send(makeCommand(0x00, 0x51)); }
    bool sendQueryLatitude() const { return handle().send(makeCommand(0x00, 0x53)); }

private:
    // 收集器工厂（Device<H,T> 私有虚的 sqaf 实现，[worker] 调）：本族结果种类随**任务种类**走
    //（Angle 判到位 / Direc 判速度归零），一行转询任务的 const makeResult——虚派发点在设备、
    // 种类多态留任务，两级各管各的变化轴（原族根 SerialDevice 的转询随族根别名化迁此）。
    [[nodiscard]] std::unique_ptr<SerialResult> makeResult(const std::shared_ptr<const SerialTask> &plan) const override
    {
        return plan->makeResult();
    }

    // ── RX 语义解析（覆写 Device 私有虚，[worker]，每包必经——独立于任务存活）──────
    // 传输协议只上抛**完整已校验帧**的串联（信封归协议，语义归官邸）：按 FrameSize 步长切帧
    // 折进 angle_ 滑窗，本批出现过经纬度应答才有产出——产出即滑窗快照
    // [cur_h, cur_v, prev_h, prev_v]（SerialResult 按此布局判到位，族级 RX 契约），顺手刷
    // 状态栏实时角度（AppStatusBar setter 是 signal，跨线程安全）。返回 fromRawData 零拷贝
    // 视图：消费（Result::doFeed 深拷贝）在同一次回调栈内同步完成，angle_ 到下一包前不变。
    QByteArray parseData(const QByteArray &frames) override
    {
        bool got = false;
        for (qsizetype i = 0; i + SerialProtocol::FrameSize <= frames.size(); i += SerialProtocol::FrameSize)
            got |= fold(frames.constData() + i);
        if (!got)
            return {};
        statusBar_.setGMBReceiveStatus({angle_[0], angle_[1]}); // Actuation{[0]=水平角, [1]=俯仰角}
        return QByteArray::fromRawData(reinterpret_cast<const char *>(angle_), sizeof angle_);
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

    // ── 设备级中止命令（任务取消时 Device::finishRun 发）：让云台真正停转 ──
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override { return {buildStop()}; }

    // ── TX 词汇表（静态：业务量 → 4B payload {cmd1,cmd2,d1,d2}，词不是帧——信封归会话 wrap）──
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

    // 4B 命令 payload 成词内核（长度契约取传输协议的 CommandSize——只借长度，不借含义）。
    [[nodiscard]] static QByteArray makeCommand(const quint8 cmd1, const quint8 cmd2,
                                                const quint8 d1 = 0, const quint8 d2 = 0)
    {
        const char b[SerialProtocol::CommandSize] = {static_cast<char>(cmd1), static_cast<char>(cmd2),
                                                     static_cast<char>(d1), static_cast<char>(d2)};
        return {b, SerialProtocol::CommandSize};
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

    double angle_[4] = {}; // [仅 worker] RX 滑窗 [cur_h, cur_v, prev_h, prev_v]（parseData 折入）
};

inline const PanTiltModel SqafDevice::kModel{SqafConfig::panMin, SqafConfig::panMax,
                                             SqafConfig::tiltMin, SqafConfig::tiltMax};
