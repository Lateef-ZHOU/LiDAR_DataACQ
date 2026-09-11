#pragma once
#include <QByteArray>
#include <QtEndian>        // qFromBigEndian（常态灶解应答帧码字段）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel（装配模型 kModel）
#include "Device/DeviceBase/SerialHandle.h" // 连接机制 SerialHandle
#include "Device/GMBDevice.h"               // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/sqafGMB/SqafConfig.h"  // 型号夹宪法（kModel 作动范围直读）
#include "Device/sqafGMB/SqafRunSide.h" // 运行侧：词汇典 + 运动参数 + 收集器
#include "Widgets/AppStatusBar.h" // 常态灶直刷实时角度（setGMBReceiveStatus 是 const 信号，跨线程安全）

// ============================================================
// SqafDevice.h — sqaf 云台型号夹的**官邸**（词汇典 / 运动参数 / 收集器 / 规格住
// SqafRunSide.h）。信封（FF/地址/校验和）归 SerialHandle，中间 4 字节的高层协议整本归本夹。
// 换异构云台 = 平行新增型号夹（编排层不动）；换同构云台 = 只改词汇典里的 pan*/tilt*。
// ============================================================

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 hfnlDAQ）。补三件：
//   ① **斗出口 makeCollector**：创建权归官邸（官邸模式），UI 只说意图（meta），型号侧引线
//      （此处是状态栏回显口）由本口就地绑上；
//   ② 词汇直发口 send*（预置位 / 自检 / 角度回传开关 / 查询）——0xd3/0xc8 等魔法码是本卡
//      词汇，不外泄 UI；
//   ③ 装配模型 kModel（作动范围取宪法）。
// 注：族根**类型别名** SerialDevice 已退役（同 PcapDevice，理由见 HfnlDevice.h；与连接层
// 文件后来改名 SerialHandle.h 是两件事）。
// ============================================================
class SqafDevice final : public GMBDevice<SerialHandle, SqafCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;

    // 云台装配模型（「用哪个约定」的唯一落点）：三个欧拉角不足以定朝向，还需「轴序/内外旋/
    // 符号」——本质是一个轴矩阵（GimbalModel）。轴向/符号由 PanTiltModel 类型固定（pan 绕
    // -ẑ、tilt 绕 x̂，ENU），作动范围取常量店。
    static const PanTiltModel kModel;

    // 斗出口（原 makeSpec）：UI 只给意图（meta），斗里再没有别的东西——状态栏不进斗，实时
    // 回显是本官邸常态灶的事（见 onStream）。
    // 调用面拼写：`co_await RunAwaiter{ptz, ptz.makeCollector(SqafMoveMeta{...})}`
    // ——角度定位另有族口 moveTo(target)，方向连动是型号专有，只能走这条。
    [[nodiscard]] std::shared_ptr<SqafCollector> makeCollector(SqafMoveMeta meta) const
    {
        return std::make_shared<SqafCollector>(std::move(meta));
    }

    // ── 云台族口的本型号落地（两口都是族契约 GMBDeviceBase 的兑现）────────────────
    // 装配模型：族级常识，编排层算逆运动学要它。


    // ── 词汇直发口（UI 只说意图，返 bool；未连接时发送链 [connSend 原语] 已弹状态栏消息）──
    // 走模板层 send 不直连 handle：本层 TX 政策管本层发出的一切——哪天本官邸覆写 onTX
    // （限流/序号/补字段），这些自发报文本就该一并受管。
    // 预置位 set/recall（code = 预置位号，UI 旋钮给）。
    bool sendPresetting(const quint8 code, const bool setFlag) const
    {
        return send({SqafVocab::buildPresetting(code, setFlag)});
    }
    // 自检开关（0xd3 是这台云台的功能码——魔法码归官邸，UI 不背字节）。
    bool sendSelfCheck(const bool on) const { return sendPresetting(0xd3, on); }
    // 角度实时回传开关（0xc8；开 = 持续上报，关 = 停止）。
    bool sendAngleRealtime(const bool on) const { return sendPresetting(0xc8, on); }
    // 单次角度查询（设备回 0x59/0x5b 应答帧，收集器折滑窗——收发词汇在本夹团圆）。
    bool sendQueryLongitude() const { return send({SqafVocab::makeCommand(0x00, 0x51)}); }
    bool sendQueryLatitude() const { return send({SqafVocab::makeCommand(0x00, 0x53)}); }

private:
    // 云台族口之二（NVI 可变点）：照目标造一只斗。本卡的角度定位不带速度字段（速度只在
    // 装配模型（族层算 solve 用；2026-09-11 随族口收缩降为私有可变点）。
    [[nodiscard]] const GimbalModel &model() const override { return kModel; }

    // 方向连动那一支用），故除目标外无可填——族口 moveTo(target) 在此正好一一对应。
    [[nodiscard]] std::shared_ptr<SqafCollector> makeMoveCollector(const Actuation &target) const override
    {
        return makeCollector(SqafMoveMeta{.target = target});
    }

    // [worker] 常态灶（模板层 onStream 虚口的本型号落地）：**实时角度回显**。
    // 与收集器那一灶**各处理一遍同一份数据**，互不借道——分灶的理由是两者寿命与需求都不同：
    //   · 本灶：**常态**（有没有 run 都要显示当前朝向），只需当前值，故 live_ 两长；
    //   · 斗那灶：**run 期**（判到位），要拿当前跟上一次比才能判速度归零，故 angle_ 四长。
    // 从前实时回显寄生在斗里，等于"只有采集期间才看得见角度"——那是把常态需求绑在了 run 的
    // 寿命上。
    // 上抛的是**完整 7 字节 Pelco 帧**（SerialHandle::onRX 只做帧头/长度/校验和三判，不剥
    // 信封）：p[3] 取应答帧型、p[4..5] 取大端码值——偏移与解码全走 SqafVocab，跟斗那灶同典。
    void onStream(const QByteArray &raw) override
    {
        if (raw.size() < PelcoFrame::Size)
            return; // 短于一帧：不认（正常路径上抛恒是整帧，此判为防御）
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::Longitude:
            live_[0] = SqafVocab::Code2Longitude(code);
            break;
        case SqafVocab::RxFrame::Latitude:
            live_[1] = SqafVocab::Code2Latitude(code);
            break;
        default:
            return; // 非经纬度应答：不刷
        }
        statusBar_.setGMBReceiveStatus({live_[0], live_[1]}); // const 信号，跨线程队列派发
    }

    double live_[2] = {}; // [仅 worker] 回显用当前朝向 [h, v]——只此一处读写，无竞态
};

inline const PanTiltModel SqafDevice::kModel{SqafConfig::panMin, SqafConfig::panMax,
                                             SqafConfig::tiltMin, SqafConfig::tiltMax};
