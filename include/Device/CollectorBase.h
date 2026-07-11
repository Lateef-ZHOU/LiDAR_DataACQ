#pragma once
#include <memory>
#include <QByteArray>

// ============================================================
// CollectorBase — 数据收集器（基类契约）：收字节 + 判完成 + 完成态冻结
//
// 命名沿革：本类曾名 ResultBase（文件曾名 TaskBase.h / RunPlan.h）。"Result" 不形象——
// 它的职责是**在 worker 流水线上收集设备回传字节并自判完成**（收集逻辑随族/型号：裸累积 /
// 帧重组 / 到位判据），装满后才作为交付载荷闪回协程。2026-07-07 用户裁"删除 Task"：
// 任务类三族消亡——meta（运行参数）是唯一事实源，命令/看门狗/收集器由设备三私有虚现场
// 衍生（拉模式）；meta 观测与 one-shot 恢复器直接是 Device<H,C,M> 成员（机制层私有）；
// 本文件只剩收集器契约 + 帧词汇 FramePtr。
//
// 具体收集器随设备族走：Device/Serial/SerialCollector.h（族内 Angle/Direc 种类多态）·
//   Device/Pcap/PcapCollector.h（族级交付词汇，判齐逻辑随卡住官邸）·
//   Device/Sleep/stdSleep/SleepCollector.h。
//
// QByteArray 作为字节缓冲的实现细节：
//   · protected 继承：派生类可直接用 size()/constData()/append()/operator= 等，
//     外部看不到 QByteArray API，只看收集器自己的接口
//
// NVI 模板方法：基类持有 frozen_，派生类只实现"做事 + 判完成"两个算法步骤：
//   feed(raw, data) → bool 完成态：      isComplete():
//     ① frozen_ ? return true            return frozen_   ← O(1) 读
//     ② doFeed(raw, data)
//     ③ checkComplete() → 冻结 → 返回
//
// 喂入是**双流**（raw=会话原始帧 / data=parseData 语义产出），用哪个收集器自选：
//   一次调用链内 raw 全程存活，parseData 值返回只是复制了一个句柄、原件并没消失——
//   把两个句柄都递到消费点，信息不因中转而丢失（Hfnl/Sleep 吃 raw，Serial 吃 data）。
//
//   "完成"是单调状态（一旦达到永不回退），值得 memo。
//   收益：每次 feed 周期里重的 checkComplete() 只跑一次；外部 isComplete()
//   退化为标志位读；feed 直接返回完成态，调用方一行 if 收完成事件。
//
//   ~CollectorBase virtual：多态基类卫生底线（成果经 shared_ptr<const CollectorBase>
//   多持交付并最终经基类指针释放，须虚析构）。
// ============================================================
class CollectorBase : protected QByteArray
{
public:
    virtual ~CollectorBase() = default;

    // 返回值：本次 feed 之后是否进入完成态（含此前已冻结的情况）
    bool feed(const QByteArray &raw, const QByteArray &data)
    {
        if (frozen_)
            return true;
        doFeed(raw, data);
        if (checkComplete())
        {
            frozen_ = true;
        }
        return frozen_;
    }

    [[nodiscard]] bool isComplete() const { return frozen_; }

    // 帧视图（aliasing 构造）：指向收集器 QByteArray 子对象的 shared_ptr<const>，与收集器
    // 共寿——原"杀鸡取卵"takeFrame(unique_ptr) 的 shared 版：交付链 shared 化（管线钩子与
    // 协程共享成果）后独占前提不再成立，本口只取视图不夺所有权，零字节拷贝零 move；
    // 收集器整体随 aliasing-shared 延寿到最后一个 holder 释放（CollectorBase 除 QByteArray
    // 子对象外只有一个 bool frozen_，延寿成本忽略）。
    //
    // QByteArray 是 protected 基类——外部无法做 static_cast<const QByteArray*> 切片，
    // 所以这一步只能在 CollectorBase 自己的成员函数里做，对外是受控出口。
    //
    // 典型用法：
    //   FramePtr frame = CollectorBase::frameOf(collector);
    [[nodiscard]] static std::shared_ptr<const QByteArray>
    frameOf(const std::shared_ptr<const CollectorBase> &collector)
    {
        return {collector, static_cast<const QByteArray *>(collector.get())};
    }

protected:
    // 派生类的算法实现 —— 不直接对外暴露，由基类 feed 编排调用。双流任选其一消费
    // （另一个形参占位即可）：raw / data 都是调用栈上的 const 视图，只在本次调用内有效，
    // 要跨包留存必须深拷贝（QByteArray append/= 即可，CoW 帮不上 fromRawData 视图）。
    virtual void doFeed(const QByteArray &raw, const QByteArray &data) = 0;
    [[nodiscard]] virtual bool checkComplete() const = 0;

private:
    bool frozen_ = false;
};

// CollectorBase::frameOf 的产物（收集器帧视图）——管线的帧词汇。
using FramePtr = std::shared_ptr<const QByteArray>;
