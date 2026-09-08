#pragma once
#include <memory>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/DAQDevice.h"             // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/hfnlDAQ/HfnlRunSide.h" // 运行侧：常量 + 收集器 + 规格
#include "Device/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（创建与所有权归本官邸——值成员）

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
//   ② **规格出口 makeCollector**：创建权归官邸（官邸模式），UI 只说意图（meta），型号侧的引线
//      （此处是处理器）由本口就地绑上——调用面遂无须认识 HfnlProcessor；
//   ③ 积分时长设定口 setDurationSec：纯主机侧的量（只算看门狗时限）。**本卡的参数下行口
//      已于 2026-09-06 整对删除**，理由见其原址的删除注。
// 注：族根别名 PcapDevice 已退役——模板层按**型号收集器**参数化后，族基的收集器型是族级的，
// 值持有即切片，故 run 不可能经族基启动。调用面改持具体官邸引用（型号知识仍不外泄：走
// makeCollector 打包）。
// ============================================================
class HfnlDevice final : public DAQDevice<PcapHandle, HfnlCollector, HfnlProcessor>
{
    Q_OBJECT

public:
    // 处理器与设备同生（GUI 线程构造）——statusBar 原样递给处理器：处理器是型号件，自己
    // 有资格持状态栏（statusBar 是 AppWindow 首成员，寿命盖过本设备）。
    // 处理器由族层就地直构（本卡无前置参数，故只递 statusBar+parent 给族层）；出借口
    // processor() 也在族层，返具体型，AppWindow 照取六图不误。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DAQDevice(statusBar, parent)
    {
    }

    // 斗出口：一次尝试的采集参数就地成一只斗。**只剩积分时长**——落盘那三样（save /
    // sessionTime / tag）已随 consume 搬到消费侧，不再进斗。
    // 调用面通常走族口 `daq.acquire()`（它自己取 durationSec_）；要指定别的时长才用本口。
    [[nodiscard]] HfnlCollector makeCollector(const int durationSec) const
    {
        return HfnlCollector{durationSec};
    }

    // 积分时长设定口：族口 acquire 不带它（见 makeAcqCollector 注），故由型号专属 UI 直接设。
    // **纯主机侧**：它只决定"一次采集等多久算超时"（HfnlCollector::timeoutMs 的唯一输入）。
    // 卡自己积多久不由这里决定——那本该由参数下行协议告诉它，而本卡那条协议现已判定未知。
    void setDurationSec(const int sec) { durationSec_ = sec; }

    // **[2026-09-06] 参数下发口 sendParams / buildParams 整对删除**：那套 `0xAA + 命令字 +
    // 大端 quint16` 是**国耀卡的**报文格式，误抄进本卡是错误的遗留（用户裁定）。
    // 佐证就在本夹里：本卡的 durationSec **从没进过 buildStart**（那是 p0/p1 两串现场标定的
    // 固定魔法字节），它唯一的去处是 timeoutMs——也就是说，卡能得知积分时长的唯一通路正是那条
    // 假 0xAA，而它是假的 ⇒ 那条通路从来就没通过。
    // **本卡的参数下行协议目前未知**：真码逆向出来之前不重开这口，也不留半截接线（增益 / 最大
    // 值 / 累积时长的 UI 参数页随之删除）。durationSec 现在纯是**主机侧**的量：只用来算看门狗
    // 时限，不下发。

private:
    // 采集卡族口之一（NVI 可变点）：照**本卡自有的积分时长**造一只斗。durationSec 不在族口
    // 里：它是本卡的概念（据以算看门狗时限），国耀卡是常发流没有它——族口带上它就有一族成员
    // 填不出。它遂是本官邸的出生属性，由型号专属 UI 经 setDurationSec 设定。
    [[nodiscard]] HfnlCollector makeAcqCollector() const override { return makeCollector(durationSec_); }



    // **原样转交，不拆包**：判空与取材归消费端（代客解引用禁令）。协程那一侧收的也正是同一
    // 份斗——两侧对称。
    // **单参**：参数与产物如今同住一只斗，递一份份额即两样都到（合并前是斗 + 规格两件）。

    // **本卡自有的积分时长**（秒）：卡按它累积后吐一帧。**但本值只决定看门狗时限，不下发**
    // ——告诉卡积多久本该是参数下行协议的事，而本卡那条协议现已判定未知（见上方 sendParams
    // 的删除注）。住官邸而非族口：国耀卡没有这个概念，进族口就有人填不出。
    // 出生取宪法默认值，由型号专属 UI（DAQDock / RUNDock）经 setDurationSec 改。
    int durationSec_ = HfnlConfig::durationDefault;

};
