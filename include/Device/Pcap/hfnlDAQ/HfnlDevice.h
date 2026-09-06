#pragma once
#include <memory>
#include <optional>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h"          // 族级连接机制 PcapHandle
#include "Device/Pcap/hfnlDAQ/HfnlRunSide.h" // 运行侧：常量 + 收集器 + 规格
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（创建与所有权归本官邸——值成员）

// ============================================================
// HfnlDevice.h — 国实采集卡型号夹的**官邸**（型号夹三件套的另外两件——收集器与规格——连同
// 采集参数一并住 HfnlConfig.h，分家理由见那边文件头注）。
// 本文件独担重依赖：官邸值持有 HfnlProcessor（算 + 汇 + 六图 + 3D + 落盘），运行侧那一簇
// 遂不必背这份重量。
// ============================================================

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。模板层携带全部机制，本类补三件型号事：
//   ① 值持有 HfnlProcessor（算 + 汇 + 六图 + 3D 一体）：图表与累积数据同设备共寿命，断线
//      重连都在；挂载归 AppWindow（经 processor() 出借 widget）；
//   ② **规格出口 makeSpec**：创建权归官邸（官邸模式），UI 只说意图（meta），型号侧的引线
//      （此处是处理器）由本口就地绑上——调用面遂无须认识 HfnlProcessor；
//   ③ 参数下发口 sendParams：0xAA 参数词汇归本官邸，UI 只说意图与数值。
// 注：族根别名 PcapDevice 已退役——模板层按**型号规格**参数化后，族基的 SpecType 是族级的，
// 值持有即切片，故 run 不可能经族基启动。调用面改持具体官邸引用（型号知识仍不外泄：走
// makeSpec / sendParams 打包）。
// ============================================================
class HfnlDevice final : public Device<PcapHandle, HfnlSpec>
{
    Q_OBJECT

public:
    // 处理器与设备同生（GUI 线程构造）——statusBar 原样递给处理器：处理器是型号件，自己
    // 有资格持状态栏（statusBar 是 AppWindow 首成员，寿命盖过本设备）。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent), processor_(statusBar)
    {
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，模板层给不了。投帧走本官邸的 onCollected，
    // 不经此口——此口只为 AppWindow 取 widget 挂载。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 规格出口：**一次 run 的全部参数**（本卡的 durationSec + 落盘/风廓线那几项后处理参数）
    // 就地成规格。处理器不进规格、不进斗——它是本官邸自己的消费者，只在 onCollected 里被喂。
    // 调用面拼写：`RunItem run{daq, daq.makeSpec(durationSec, save, sessionTime, tag)};`
    // （定向采集再补 world / phase 两个实参）。参数序与默认值见 HfnlSpec 的 ctor 注。
    [[nodiscard]] HfnlSpec makeSpec(const int durationSec, const bool save, QDateTime sessionTime,
                                    QString tag, std::optional<Actuation> world = {},
                                    const ProfilePhase phase = ProfilePhase::None) const
    {
        return HfnlSpec{durationSec, save, std::move(sessionTime), std::move(tag), std::move(world),
                        phase};
    }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + 模板层 send
    // 下发（本层 onTX 默认直通，以太/IP/UDP 全信封由 PcapHandle::onTX 组包——两层信封各司
    // 其层），任一帧失败即 false。对仗 GMB 侧 SqafDevice::send* 直发口。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return send({buildParams(0x02, gain),          // 0x02 = 增益
                     buildParams(0x03, maxValue),      // 0x03 = 最大值
                     buildParams(0x04, durationSec)}); // 0x04 = FFT 累积时长（秒）
    }

private:
    // [主] 交付当场的消费落点（模板层虚口的本型号落地）：斗收齐了，本官邸把**产物 + 参数**
    // 一并喂给自己的处理器。**方向是"官邸喂处理器"**——斗不认识处理器，处理器也不认识斗的
    // 攒料过程。submit 是 [任意线程入口] 信号（QueuedConnection 派发到处理器 worker）。
    // **原样转交，不拆包**：判空与取材归消费端（代客解引用禁令）。协程那一侧收的也正是同一
    // 份斗——两侧对称。
    // **规格必须拷一份**：模板层递来的是 [主] 局部 run 里的引用，本函数返回后即散；而处理器
    // 在自己的线程上稍后才读它。拷进 shared_ptr 而非按值进队列，一是与"斗走 share"同形，
    // 二是绕开 QMetaType 对队列连接载荷的构造性要求（规格是态①，赋值门焊死）。
    void onCollected(const std::shared_ptr<const HfnlCollector> &collector,
                     const HfnlSpec &spec) override
    {
        processor_.submit(collector, std::make_shared<const HfnlSpec>(spec));
    }

    // 0xAA 参数帧 payload 成帧（词汇内核）：AA + 命令字 + 大端 quint16 值。
    [[nodiscard]] static QByteArray buildParams(const quint8 cmd, const quint16 value)
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return {p, sizeof p};
    }

    HfnlProcessor processor_; // 值成员（声明即所有权）：析构先 quit+wait 停 worker 再亡图
};
