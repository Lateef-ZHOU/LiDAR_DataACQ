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
// 衍生（拉模式）；operation-state（meta+恢复器）归机制层 RunState（DeviceBase.h）；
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
//   feed(data) → bool 完成态：         isComplete():
//     ① frozen_ ? return true            return frozen_   ← O(1) 读
//     ② doFeed(data)
//     ③ checkComplete() → 冻结 → 返回
//
//   "完成"是单调状态（一旦达到永不回退），值得 memo。
//   收益：每次 feed 周期里重的 checkComplete() 只跑一次；外部 isComplete()
//   退化为标志位读；feed 直接返回完成态，调用方一行 if 收完成事件。
//
//   ~CollectorBase virtual：多态基类卫生底线（takeFrame 以 unique_ptr<const CollectorBase>
//   持有并经 shared_ptr 释放，须虚析构）。
// ============================================================
class CollectorBase : protected QByteArray
{
public:
    virtual ~CollectorBase() = default;

    // 返回值：本次 feed 之后是否进入完成态（含此前已冻结的情况）
    bool feed(const QByteArray &data)
    {
        if (frozen_)
            return true;
        doFeed(data);
        if (checkComplete())
        {
            frozen_ = true;
        }
        return frozen_;
    }

    [[nodiscard]] bool isComplete() const { return frozen_; }

    // 杀鸡取卵：原子地"取字节 + 销毁收集器"。详见下方注释。
    //
    //   · 消费 unique_ptr<CollectorBase>：所有权进入函数体；函数返回时局部 unique_ptr
    //     析构，收集器整体灰飞烟灭，调用方手里没有任何残留可以误用 —— 类型系统
    //     直接禁绝"先 take 再访问"的错误。
    //   · 显式 static_cast<QByteArray&> 切片：只搬 QByteArray 子对象；
    //     基类自己的成员函数能看见自己的 protected 基类，转换合法。
    //   · 返回 prvalue → C++17 强制省略拷贝 → 全程零字节拷贝。
    //
    // 典型用法：
    //   auto bytes = CollectorBase::takeBytes(std::move(collector));   // collector 现在已亡
    [[nodiscard]] static QByteArray takeBytes(std::unique_ptr<const CollectorBase> collector)
    {
        // collector 已 const，但 QByteArray 子对象需要非 const 才能 move——这里对 pointee
        // 去 const 安全：collector 是 unique_ptr 按值消费，move 后立即析构，无别处引用。
        return std::move(const_cast<QByteArray &>(
                             static_cast<const QByteArray &>(*collector)));
    }

    // 杀鸡取卵 · 零 move 版本：把收集器整体抬进一个 shared_ptr，再用
    // aliasing 构造给出一个指向其 QByteArray 子对象的 shared_ptr<const>。
    //
    //   · 跟 takeBytes 共享"unique_ptr 消费 = 调用方手里没有残留"的契约；
    //   · 但不再把 QByteArray 子对象 move 出来，连那一次 d-pointer swap 都省了；
    //   · 收集器整体随 aliasing-shared 一起延寿到最后一个 holder 释放。
    //     CollectorBase 除了 QByteArray 子对象就只有一个 bool frozen_，延寿成本忽略。
    //
    // QByteArray 是 protected 基类——外部无法做 static_cast<const QByteArray*>
    // 切片，所以这一步只能在 CollectorBase 自己的成员函数里做，对外是受控出口。
    //
    // 典型用法：
    //   auto frame = CollectorBase::takeFrame(std::move(collector));   // shared_ptr<const QByteArray>
    [[nodiscard]] static std::shared_ptr<const QByteArray>
    takeFrame(std::unique_ptr<const CollectorBase> collector)
    {
        std::shared_ptr<const CollectorBase> holder(std::move(collector));
        return std::shared_ptr<const QByteArray>(
            holder, static_cast<const QByteArray *>(holder.get()));
    }

protected:
    // 派生类的算法实现 —— 不直接对外暴露，由基类 feed 编排调用
    virtual void doFeed(const QByteArray &data) = 0;
    [[nodiscard]] virtual bool checkComplete() const = 0;

private:
    bool frozen_ = false;
};

// CollectorBase::takeFrame 的产物（杀鸡取卵所得帧）——管线的帧词汇。
using FramePtr = std::shared_ptr<const QByteArray>;
