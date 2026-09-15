#pragma once
#include <memory>
#include <QObject>
#include <QString>
#include "Device/DAQCollector.h" // 本族收集器标签（斗的那一半）
#include <optional>
#include "Algorithm/SO3.h"        // WorldModel（朝向的那一半）

// ============================================================
// DAQWorker.h — **采集卡族的帧处理契约，兼投递锚点**（2026-09-12 立）。
//
// 一个类担三件事，而这三件本就是同一件事的三个面：
//   · **契约**：型号填 `operator()`——收齐一帧之后该算什么、画什么、往哪儿落盘；
//   · **锚点**：Qt 的队列投递必须有一个"住在目标线程上的 QObject 收件人"，而那个收件人理应
//     就是干活的人本身。从前另立一个空 QObject 当靶子，是把一个东西拆成了两个。
//
// **本类没有投递口**（2026-09-12 删了一个 `post`）：本类的成员全部标 [工作线程]，而投递是一件
// **主线程**的事——把它写成本类的成员，等于在一个整体住在工作线程的类上开一个反向的口，
// 线程标注就不干净了（用户裁定）。投递留在 `DAQDevice::consume`——那是一个地道的主线程口。
//
// **拆机安全由 Qt 兜**：`~QObject` 会把投给自己的待处理事件一并摘掉（removePostedEvents），
// 故 worker 一亡，路上那几拍自动作废——不像"投给设备、再虚派发给官邸"那条路，得靠一个空默认
// 体去接住已经半死的对象。**前提仍是先停线程**：一个 QObject 不能在它的亲和线程还在跑时被
// 别的线程销毁，那一步由 `DAQDevice::stopWorker` 在官邸析构的第一句完成。
//
// **为什么是 QObject 而不是 QThread**：QThread 对象是线程的**控制器**，它不可能住在自己控制
// 的那条线程里（用户裁定 2026-09-12；`moveToThread(this)` 实测能跑也不死锁，但概念上是反的，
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
    //   · pose       —— 同一束的**世界朝向**，编排层经云台族口 `worldOf` 换好（2026-09-13 起
    //                   不再收云台斗）。**空 = 朝向未知**（单卡测试没有云台，或实测出了位形范围）：
    //                   该束照常出图落盘，进环时记空，`WindProfile::Calc` 见空即整组拒绝；
    //   · saveRoot / sessionDir —— 落盘根目录（**空 = 不落盘**；2026-09-14 由 bool save 改来，设备页可选目录）
    //                与本组会话目录名（编排层算好，斗里不再背）；
    //   · sync       —— 风廓线同步位：本束写进环之后，若为真就用环里 N 束反演一次。
    //
    // **写成 `operator()` 而不是具名口**：本类对外就是"一个可调用的活"，投递那一句
    // `(*w)(…)` 读起来正是它的全部语义。
    virtual void operator()(const std::shared_ptr<const C> &self,
                            const std::optional<WorldModel> &pose, const std::optional<QString> &saveRoot,
                            const QString &sessionDir, bool sync) = 0;

    // **公开析构**（虚性继自 QObject）：本类恰恰是**经基类的份额删除的**——族层
    // `DAQDevice` 以 `shared_ptr<DAQWorker<C>>` 持有它（2026-09-12 改所有权）。
    // **封门的判据随删除路径翻**：所有权在官邸、值成员的那一版里它是 protected 非虚
    // （同 Collector / GMBDeviceBase 的判例）；所有权一搬到族层，那一判就不再成立。
    // （shared_ptr 的删除器在造那一刻按**具体型**定死，故即便基类析构非虚也删得对；但门开着
    //  这件事本身仍得是自觉的判断，不该靠一个智能指针的实现细节兜底。）
    ~DAQWorker() override = default;

protected:
    DAQWorker() = default;
};
