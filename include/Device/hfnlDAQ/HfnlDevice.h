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
#include <functional>
#include "Device/hfnlDAQ/HfnlWorker.h" // 本卡的 [工作线程] 帧处理逻辑 HfnlWorker

// ============================================================
// HfnlDevice.h — 国实采集卡型号夹的**官邸**（型号夹三件套的另外两件——收集器与规格——连同
// 采集参数一并住 HfnlConfig.h，分家理由见那边文件头注）。
// 本文件独担重依赖：官邸值持有六路数据汇（3D ×2 / 2D ×2 / 风羽 ×2）与本卡的帧处理逻辑，
// 运行侧那一簇遂不必背这份重量。
// ============================================================

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。**本类如今只剩两件事**（一路上迁的结果，
// 官邸越薄越好）：
//   ① **拥有六路数据汇与本卡的帧处理逻辑**（2026-09-12 由退场的 HfnlProcessor 接手）：图表与累积
//      数据同设备共寿命、断线重连都在；挂载归 AppWindow（经本类出借 widget）。**线程不在这儿**
//      ——族层 `DAQDevice` 自带一条工作线程，本类只填那个在它上面跑的虚口 `onFrame`；
//   ② 填族口唯一的可变点 `makeAcqCollector`：照累积时间造一只斗。**累积时间随族口
//      `acquire(sec)` 下单走**（2026-09-11 起官邸不再存它）——卡累积这么久再吐一张谱；
//      **功能预留**，它本该编进启动命令，目前卡未实现，故眼下只用来算看门狗时限。
//      （本卡的**参数下行**口已于 2026-09-06 整对删除，那是另一件事，理由见其原址的删除注。）
// 注：族根别名 PcapDevice 已退役——模板层按**型号收集器**参数化后，族基的收集器型是族级的，
// 值持有即切片，故 run 不可能经族基启动。编排层改持**族基**引用，型号知识不外泄。
// ============================================================
class HfnlDevice final : public DAQDevice<PcapHandle, HfnlCollector>
{
    Q_OBJECT

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 图表天然 GUI 亲和；工作线程只经引用 invokeMethod
    // 喂）。量程 / 维度自读宪法 HfnlConfig 装配；跨通用边界照旧走结构体（VTK3DConfig 等由本类
    // 现填，ChartWidget 层对型号零认知、只见数值）。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DAQDevice(statusBar, parent, std::make_shared<HfnlWorker>()),
          hom3D_(VTK3DConfig{0, HfnlConfig::homSpecDbin, 0, HfnlConfig::homSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, showMsgOf(statusBar)),
          cdl3D_(VTK3DConfig{0, HfnlConfig::cdlSpecDbin, 0, HfnlConfig::cdlSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, showMsgOf(statusBar)),
          hom2D_{{HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist},
                 HfnlConfig::plt2dDistMin, HfnlConfig::plt2dHomDistMax,
                 HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax,
                 HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax, showMsgOf(statusBar)},
          cdl2D_{{HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist},
                 HfnlConfig::plt2dDistMin, HfnlConfig::plt2dCdlDistMax,
                 HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax,
                 HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax, showMsgOf(statusBar)},
          homBarb_{{HfnlConfig::homSpecDbin, HfnlConfig::barbMaxColumns},
                   HfnlConfig::plt2dHomDistMax, HfnlConfig::homSpecDbin,
                   HfnlConfig::homSpecDbin, showMsgOf(statusBar)},
          cdlBarb_{{HfnlConfig::cdlSpecDbin, HfnlConfig::barbMaxColumns},
                   HfnlConfig::plt2dCdlDistMax, 100, HfnlConfig::cdlSpecDbin, showMsgOf(statusBar)},
          hom3DTab_(hom3D_), cdl3DTab_(cdl3D_)
    {
        // **接线**：worker 住工作线程、图表住主线程，故这些连接自动是队列连接。
        // 下行转型恒真——那只 worker 就是上面这一行造出来交给族层的。
        // **接收者一亡即自动断连**，故图表先于 worker 死也不出事（那正是改信号的顺带好处）。
        auto &w = static_cast<HfnlWorker &>(*worker()); // 族层递原物，解引用归本处
        connect(&w, &HfnlWorker::homSpecReady, &hom3D_, &VTK3DController::updateSpectrum);
        connect(&w, &HfnlWorker::cdlSpecReady, &cdl3D_, &VTK3DController::updateSpectrum);
        connect(&w, &HfnlWorker::homWSReady, &hom2D_, &QCP2DBase::updateWS);
        connect(&w, &HfnlWorker::homCNRReady, &hom2D_, &QCP2DBase::updateCNR);
        connect(&w, &HfnlWorker::cdlWSReady, &cdl2D_, &QCP2DBase::updateWS);
        connect(&w, &HfnlWorker::cdlCNRReady, &cdl2D_, &QCP2DBase::updateCNR);
        connect(&w, &HfnlWorker::homProfileReady, &homBarb_, &WindBarbChart::appendColumn);
        connect(&w, &HfnlWorker::cdlProfileReady, &cdlBarb_, &WindBarbChart::appendColumn);
    }

    // **第一句停机**。注意它买的东西已经变了（2026-09-12 worker 改发信号之后）：
    // 不再是"防悬垂"——worker 已经不持任何图表引用，而信号连接在接收者析构时由 Qt 自动
    // 断开（connect / disconnect / emit 都走同一把锁）。它买的是**确定性**：线程先停，图表死的
    // 时候就一拍发射都不会有，于是不必把拆机的正确性厕在 Qt 的连接锁上。
    // （worker 本身的寿命不归本类管——族层以 shared_ptr 持有它，在停线程之后才析构。）
    ~HfnlDevice() override { stopWorker(); }

    // 数据汇访问器：六个可挂载 widget（3D 上壳 VTKTab ×2 + 2D ×2 + 风羽 ×2）按引用出借给
    // 上层（AppWindow）addTab——图归本类拥有（与 worker 喂图引用同源，寿命由本类声明序统一
    // 保证；addTab reparent 不夺所有权，析构时自动从宿主摘除，无双删）。
    [[nodiscard]] VTKTab &hom3DTab() { return hom3DTab_; }
    [[nodiscard]] VTKTab &cdl3DTab() { return cdl3DTab_; }
    [[nodiscard]] QCP2DBase &hom2D() { return hom2D_; }
    [[nodiscard]] QCP2DBase &cdl2D() { return cdl2D_; }
    [[nodiscard]] WindBarbChart &homBarb() { return homBarb_; }
    [[nodiscard]] WindBarbChart &cdlBarb() { return cdlBarb_; }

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
    // （原先还有一个公开的 `makeCollector(int)`，与本口只差一层转发且**零外部调用者**，
    //  2026-09-11 折叠进来——同国耀卡那处的判例。将来写多卡 UI 时若真有型号专属路径要直呼，
    //  再加回来即可，眼下不留半截接线。）
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeAcqCollector(std::optional<int> accumSec) override
    {
        return std::make_shared<HfnlCollector>(accumSec.value_or(HfnlConfig::durationDefault));
    }



    // 状态栏 → 通用图表层回调的成形点：ChartWidget / Params 层对 AppStatusBar 零认知（通用件
    // 不许反向依赖应用件），std::function 的类型消除只发生在这道通用边界。捕获的是 statusBar
    // 引用的对象（AppWindow 首成员），寿命盖过本类连同全部图表。
    [[nodiscard]] static std::function<void(const QString &)> showMsgOf(const AppStatusBar &statusBar)
    {
        return [&s = statusBar](const QString &m) { s.showMessage(m); };
    }

    // ── 六路数据汇（值成员，GUI 线程内构造 → GUI 亲和；worker 经引用 invokeMethod 投事件）──
    VTK3DController hom3D_;
    VTK3DController cdl3D_;
    QCP2DBase hom2D_;
    QCP2DBase cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;

    // 3D 上壳（按引用装配上面的控制器，声明在后 → 析构先亡）。
    VTKTab hom3DTab_;
    VTKTab cdl3DTab_;
};
