#pragma once
#include <memory>
#include <optional>
#include <QDir>
#include <QObject>
#include <QString>

#include "Algorithm/Geometry/GimbalModel.h"       // WorldModel（朝向的那一半）
#include "Device/DAQ/DAQCollector.h" // 本族收集器标签（斗的那一半）

// ============================================================
// DAQWorker.h — **采集卡族的帧处理契约，兼投递锚点**。
//
// 一个类担两件事，而它们本就是同一件事的两个面：
//   · **契约**：型号填 `operator()`——收齐一帧之后该算什么、发什么信号、往哪儿落盘；
//   · **锚点**：Qt 的队列投递必须有一个"住在目标线程上的 QObject 收件人"，而那个收件人理应
//     就是干活的人本身。另立一个空 QObject 当靶子，是把一个东西拆成两个。
//
// **本类没有投递口**：本类的成员全部标 [工作线程]，而投递是一件**主线程**的事——把它写成本类的
// 成员，等于在一个整体住在工作线程的类上开一个反向的口，线程标注就不干净了（用户定）。投递在
// `DAQDevice::consume`——那是一个地道的主线程口。
//
// **拆机安全由 Qt 兜**：`~QObject` 会把投给自己的待处理事件一并摘掉（removePostedEvents），
// 故 worker 一亡，路上那几拍自动作废——不像"投给设备、再虚派发给官邸"那条路，得靠一个空默认
// 体去接住已经半死的对象。**前提仍是先停线程**：一个 QObject 不能在它的亲和线程还在跑时被
// 别的线程销毁，那一步由 `DAQDevice::stopWorker` 在官邸析构体里、成员销毁之前完成（紧随 cancelTest）。
//
// **为什么是 QObject 而不是 QThread**：QThread 对象是线程的**控制器**，它不可能住在自己控制
// 的那条线程里（用户定；`moveToThread(this)` 实测能跑也不死锁，但概念上是反的，
// 且会让 `finished()` 的队列连接投进一个已结束的事件循环——`connect(thr, finished, thr,
// deleteLater)` 那类惯用法就此失效）。框架要一个独立的 QObject，那就让干活的人来当。
//
// **本类不带 Q_OBJECT**：它是模板，而 moc 不吃模板；也不需要——`invokeMethod` 收可调用体那一路
// 走的是模板而非元对象系统，只要一个 `QObject *` 做上下文即可。
// ============================================================
template <DAQCollectorLike C>
class DAQWorker : public QObject
{
public:
    // [工作线程] **型号唯一要填的一口**：真正的处理逻辑（边算边推）。
    //   · self       —— 本卡这一帧（判空与取材归本口自解，代客解引用禁令）；
    //   · pose       —— 同一束的**世界朝向**，编排层经云台族口 `worldOf` 换好。**空 = 朝向未知**
    //                   （单卡测试没有云台，或到位斗上还没有实测位形）：该束照常出图落盘，进环时记空，
    //                   `WindProfile::Calc` 见空即整组拒绝；
    //   · saveRoot / sessionDir —— 落盘根目录（**空 = 不落盘**）与本组会话目录名（编排层算好，
    //                斗里不背）；
    //   · sync       —— 风廓线同步位：本束写进环之后，若为真就用环里 N 束反演一次。
    //
    // **写成 `operator()` 而不是具名口**：本类对外就是"一个可调用的活"，投递那一句
    // `(*w)(…)` 读起来正是它的全部语义。
    virtual void operator()(const std::shared_ptr<const C> &self,
                            const std::optional<WorldModel> &pose, const std::optional<QDir> &saveRoot,
                            const QString &sessionDir, bool sync) = 0;

    // **公开析构**（虚性继自 QObject）：本类恰恰是**经基类的份额删除的**——族层 `DAQDevice` 以
    // `shared_ptr<DAQWorker<C>>` 持有它。**封门的判据随删除路径走**：若是值成员、从不经基类指针
    // 删除，它该是 protected 非虚（同 Collector / GMBDeviceBase）；所有权在族层的智能指针里，那一判
    // 就不成立。（shared_ptr 的删除器在造那一刻按**具体型**定死，故即便基类析构非虚也删得对；但门
    // 开着这件事本身仍得是自觉的判断，不该靠一个智能指针的实现细节兜底。）
    ~DAQWorker() override = default;

protected:
    DAQWorker() = default;
};
