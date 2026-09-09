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
//   ③ 曝光时长设定口 setDurationSec：卡累积这么久再吐一张谱。**功能预留**——它本该编进启动
//      命令，目前卡未实现，故眼下只用来算看门狗时限。（本卡的**参数下行**口已于 2026-09-06
//      整对删除，那是另一件事，理由见其原址的删除注。）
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
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeCollector(const int durationSec) const
    {
        return std::make_shared<HfnlCollector>(durationSec);
    }

    // 积分时长设定口：族口 acquire 不带它（见 makeAcqCollector 注），故由型号专属 UI 直接设。
    // 设的是**雷达曝光时长**：卡累积这么久再吐一张谱。**功能预留**——它本该编进启动命令，
    // 目前卡没实现（是卡落后于我们），故眼下只兑现了一半用途：算看门狗时限。等卡跟上，
    // acqCommands 就该把它编进去，本口一个字不用改。
    void setDurationSec(const int sec) { durationSec_ = sec; }

    // **[2026-09-06] 参数下发口 sendParams / buildParams 整对删除**：那套 `0xAA + 命令字 +
    // 大端 quint16` 是**国耀卡的**报文格式，误抄进本卡是错误的遗留（用户裁定）。
    // **本卡的参数下行协议目前未知**：真码逆向出来之前不重开这口，也不留半截接线（增益 / 最大
    // 值 / 累积时长的 UI 参数页随之删除）。
    // **注意别把两件事混为一谈**：曝光时长（durationSec）该走的是**启动命令**而不是参数下发
    // ——它是"启动这次采集"的参数，本该编进 buildStart，只是目前卡未实现（见 HfnlRunSide 的
    // durationSec_ 注）。删掉的是那条假的参数通路，不是曝光这个功能。

private:
    // 采集卡族口之一（NVI 可变点）：照**本卡自有的积分时长**造一只斗。durationSec 不在族口
    // 里：它是本卡的概念（据以算看门狗时限），国耀卡是常发流没有它——族口带上它就有一族成员
    // 填不出。它遂是本官邸的出生属性，由型号专属 UI 经 setDurationSec 设定。
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeAcqCollector() const override
    {
        return makeCollector(durationSec_);
    }



    // **原样转交，不拆包**：判空与取材归消费端（代客解引用禁令）。协程那一侧收的也正是同一
    // 份斗——两侧对称。
    // **单参**：参数与产物如今同住一只斗，递一份份额即两样都到（合并前是斗 + 规格两件）。

    // **本卡自有的雷达曝光时长**（秒）：卡累积这么久再吐一张谱。用途本有两处——编进启动命令
    // （**功能预留，卡未实现**）与算看门狗时限（已兑现）。住官邸而非族口：国耀卡是常发流，
    // 没有曝光这个概念，进族口就有人填不出。
    // 出生取宪法默认值，由型号专属 UI（RUNDock 的采集页）经 setDurationSec 改。
    int durationSec_ = HfnlConfig::durationDefault;

};
