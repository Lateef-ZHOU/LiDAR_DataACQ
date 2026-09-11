#pragma once
#include <optional>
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
//   ③ 累积时间**随族口 acquire(sec) 下单走**（2026-09-11 起，官邸不再存它）：卡累积这么久再
//      吐一张谱。**功能预留**——它本该编进启动命令，目前卡未实现，故眼下只用来算看门狗时限。
//      （本卡的**参数下行**口已于 2026-09-06 整对删除，那是另一件事，理由见其原址的删除注。）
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

    // 斗出口：一次尝试的采集参数就地成一只斗。**只剩累积时间**——落盘那三样（save /
    // sessionTime / tag）已随 consume 搬到消费侧，不再进斗。
    // 调用面一律走族口 `daq.acquire(sec)`；本口是它的落脚处，也供型号专属路径直呼。
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeCollector(const int durationSec) const
    {
        return std::make_shared<HfnlCollector>(durationSec);
    }

    // （**`setDurationSec` 与 `durationSec_` 于 2026-09-11 一并退役**：累积时间是 per-run 参数，
    //  从前却存在 per-device 的官邸上，三处 UI 都得"先设后启"——没有任何东西强制那个顺序，谁漏
    //  设一次就静默沿用上一轮的值。如今它随族口 `acquire(sec)` 下单走，一步到位，顺序无从错。
    //  这是五十四裁"参数归斗、产物归斗、别存在设备上"那条线在本字段上的收尾。）

    // **[2026-09-06] 参数下发口 sendParams / buildParams 整对删除**：那套 `0xAA + 命令字 +
    // 大端 quint16` 是**国耀卡的**报文格式，误抄进本卡是错误的遗留（用户裁定）。
    // **本卡的参数下行协议目前未知**：真码逆向出来之前不重开这口，也不留半截接线（增益 / 最大
    // 值 / 累积时长的 UI 参数页随之删除）。
    // **注意别把两件事混为一谈**：曝光时长（durationSec）该走的是**启动命令**而不是参数下发
    // ——它是"启动这次采集"的参数，本该编进 buildStart，只是目前卡未实现（见 HfnlRunSide 的
    // durationSec_ 注）。删掉的是那条假的参数通路，不是曝光这个功能。

private:
    // 采集卡族口之一（NVI 可变点）：照累积时间造一只斗。**不给就用宪法默认值**——本卡的
    // `timeoutMs` 要拿它算时限，总得有个数，而"没人指定"的正解是默认值，不是不发命令。
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeAcqCollector(std::optional<int> accumSec) override
    {
        return makeCollector(accumSec.value_or(HfnlConfig::durationDefault));
    }



    // **原样转交，不拆包**：判空与取材归消费端（代客解引用禁令）。协程那一侧收的也正是同一
    // 份斗——两侧对称。
    // **单参**：参数与产物如今同住一只斗，递一份份额即两样都到（合并前是斗 + 规格两件）。

};
