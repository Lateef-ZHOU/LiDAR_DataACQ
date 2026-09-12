#pragma once
#include <memory>
#include <utility>
#include <QMetaObject>
#include <QObject>
#include <QString>
#include "Device/DAQCollector.h" // 本族收集器标签（斗的那一半）
#include "Device/GMBCollector.h" // 云台族收集器（朝向的那一半）

// ============================================================
// DAQWorker.h — **采集卡族的帧处理契约，兼投递锚点**（2026-09-12 立）。
//
// 一个类担三件事，而这三件本就是同一件事的三个面：
//   · **契约**：型号填 `operator()`——收齐一帧之后该算什么、画什么、往哪儿落盘；
//   · **锚点**：Qt 的队列投递必须有一个"住在目标线程上的 QObject 收件人"，而那个收件人理应
//     就是干活的人本身。从前另立一个空 QObject 当靶子，是把一个东西拆成了两个；
//   · **投递口**：`post` 把一帧交给自己所在的那条线程。
//
// **lambda 全族只此一处**：队列投递带参数就必须有一个把参数拎着走的可调用体，这是 Qt 的机制
// 不是选择；能选的只是写在哪儿——写在这里，`DAQDevice::consume` 那一侧遂是一行。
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
    // [主] 投一帧给自己所在的那条线程。到点时已在工作线程上，回调下面的 `operator()`。
    // 份额与字符串**按值进闭包**，跨线程保活；本口不阻塞调用方。
    void post(std::shared_ptr<const C> self, std::shared_ptr<const GMBCollector> pose,
              const bool save, QString sessionDir, const bool sync)
    {
        QMetaObject::invokeMethod(
            this,
            [this, self = std::move(self), pose = std::move(pose), save,
             sessionDir = std::move(sessionDir), sync]
            { (*this)(self, pose, save, sessionDir, sync); },
            Qt::QueuedConnection);
    }

    // [工作线程] **型号唯一要填的一口**：真正的处理逻辑（边算边推）。
    //   · self       —— 本卡这一帧（判空与取材归本口自解，代客解引用禁令）；
    //   · pose       —— 同一束的云台斗，**可空**（单卡测试没有云台）。空 = 朝向未知：该束照常
    //                   出图落盘，只是进环时记一个无效朝向，反演那步自会因几何退化而拒绝；
    //   · save / sessionDir —— 落盘开关与本组会话目录（编排层算好，斗里不再背）；
    //   · sync       —— 风廓线同步位：本束写进环之后，若为真就用环里 N 束反演一次。
    //
    // **写成 `operator()` 而不是具名口**：本类对外就是"一个可调用的活"，`post` 里那一句
    // `(*this)(…)` 读起来正是它的全部语义。
    virtual void operator()(const std::shared_ptr<const C> &self,
                            const std::shared_ptr<const GMBCollector> &pose, bool save,
                            const QString &sessionDir, bool sync) = 0;

protected:
    DAQWorker() = default;
    // **非虚 + protected**：本类从不经基类指针 delete（worker 是官邸的值成员，同生同死），
    // protected 顺带把裸删门封死——同 Collector / GMBDeviceBase 的判例。
    // （QObject 的析构本就是虚的，这里 protected 管的是"谁删得着"。）
    ~DAQWorker() = default;
};
