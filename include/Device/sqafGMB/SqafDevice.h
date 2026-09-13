#pragma once
#include <optional>
#include <array>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QtEndian>        // qFromBigEndian（常态灶解应答帧码字段）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel（本台的装配模型，由基类子句继承）
#include "Device/DeviceBase/SerialHandle.h" // 连接机制 SerialHandle
#include "Device/GMBDevice.h"               // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/sqafGMB/SqafConfig.h"  // 型号夹宪法
#include "Device/sqafGMB/SqafRunSide.h" // 运行侧：词汇典 + 运动参数 + 收集器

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
//   ③ **是一台 pan-tilt 云台**（族层 GMBDevice 继承 PanTiltModel；模型模板口 2026-09-13 已删）——
//      2026-09-12 由 `static const PanTiltModel kModel` + `model()` 改为继承，理由同 Mczt：
//      模型已不带参数，静态持有只剩"说自己是哪种"这一个作用。本卡的角度输入范围仍取宪法，
//      消费者是 UI 校验器。
// 注：族根**类型别名** SerialDevice 已退役（同 PcapDevice，理由见 HfnlDevice.h；与连接层
// 文件后来改名 SerialHandle.h 是两件事）。
// ============================================================
class SqafDevice final : public GMBDevice<SerialHandle, SqafCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;

    // 斗出口（原 makeSpec）：UI 只给意图（meta），斗里再没有别的东西——状态栏不进斗，实时
    // 回显是族层常态灶的事（本官邸只填解析口 decodeStream）。
    // 调用面拼写：`co_await RunAwaiter{ptz, ptz.makeCollector(SqafMoveMeta{...})}`
    // ——角度定位另有族口 moveTo(target)，方向连动是型号专有，只能走这条。
    [[nodiscard]] std::shared_ptr<SqafCollector> makeCollector(SqafMoveMeta meta) const
    {
        return std::make_shared<SqafCollector>(std::move(meta));
    }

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
    // 云台族可变点之一（NVI）：照目标造一只斗。本卡的角度定位不带速度字段（速度只在方向
    // 连动那一支用），故除目标外无可填——族口 moveTo(target) 在此正好一一对应。
    [[nodiscard]] std::shared_ptr<SqafCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 够不着：空份额往上走，失败路是响的（见族口那侧的注）
        return makeCollector(SqafMoveMeta{.target = *target});
    }

    // [worker] 族层常态灶的解析口：一帧 Pelco 应答 → { 回显用 {h, v}，喂斗的一格滑窗 }。
    // **本卡一帧只报一根轴**（经、纬分两种应答帧），故官邸攒四格——当前 / 上一次各一对。每来一帧
    // 只更新其中一根，**交回的仍是完整一对当前值**，族层链路遂与一帧同报两轴的型号一字不差
    // （用户 2026-09-13 定的形制）。
    // **两样的就绪时机不同**：
    //   · 回显角：两根都收到过就交（另一根拿 0 补位就是占位冒充读数）；
    //   · 喂斗窗：四格都收到过才交——判到位比的是"当前 vs 上一次"，而"上一次必须真的存在"
    //     （2026-09-10 修的真 bug）由这里保证，斗那边遂是平凡的 double。
    // **喂斗的字节指向本官邸的 `window_`**（`fromRawData`，不拷）：机制层在同一次同步派发里就喂给
    // 斗，斗 memcpy 取走；下一帧才覆写。
    // **滑窗跨 run 长寿**：新 run 头几格窗可能全是起转前的采样，Direc 模式由斗那边的保险门槛兜着
    // （见 SqafCollector 类注）。
    // 上抛的是**完整 7 字节 Pelco 帧**（SerialHandle::onRX 只做帧头/长度/校验和三判，不剥
    // 信封）：p[3] 取应答帧型、p[4..5] 取大端码值——偏移与解码全走 SqafVocab。
    [[nodiscard]] std::pair<std::vector<double>, QByteArray> decodeStream(const QByteArray &raw) override
    {
        if (raw.size() < PelcoFrame::Size)
            return {}; // 短于一帧：不认（正常路径上抛恒是整帧，此判为防御）
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::Longitude:
            hPrev_ = h_; // 先滑窗再写新值
            h_ = SqafVocab::Code2Longitude(code);
            break;
        case SqafVocab::RxFrame::Latitude:
            vPrev_ = v_;
            v_ = SqafVocab::Code2Latitude(code);
            break;
        default:
            return {}; // 非经纬度应答：不回显、不喂斗
        }
        if (!h_ || !v_)
            return {}; // 两根里还有没收到过的：不交半对
        std::vector<double> act{*h_, *v_};
        if (!hPrev_ || !vPrev_)
            return {std::move(act), QByteArray{}}; // 回显得出，窗还没满：不喂斗
        window_[SqafCollector::SlotH] = *h_;
        window_[SqafCollector::SlotV] = *v_;
        window_[SqafCollector::SlotHPrev] = *hPrev_;
        window_[SqafCollector::SlotVPrev] = *vPrev_;
        return {std::move(act),
                QByteArray::fromRawData(reinterpret_cast<const char *>(window_.data()),
                                        sizeof(double) * window_.size())};
    }

    // [仅 worker] 四格滑窗（当前 / 上一次 × 水平 / 俯仰），各自可空——"没收到过"不得冒充"收到过 0"。
    std::optional<double> h_, hPrev_;
    std::optional<double> v_, vPrev_;
    // [仅 worker] 喂斗字节的落脚处：`fromRawData` 视图指向它，故必须是成员。它是上面四格"都在"
    // 时的平凡快照，不是第二本账——四格才是源。
    std::array<double, 4> window_{}; // 下标见 SqafCollector::Slot*
};

