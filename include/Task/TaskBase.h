#pragma once
#include <memory>
#include <QByteArray>
#include <QList>

// ============================================================
// Task / Result —— 设备 I/O 任务 + 数据回传容器（基类契约）
//
// 命名说明：本文件曾名 RunPlan.h，类名 PTZRunPlan / DAQRunPlan。
// 实际语义是"给单台设备的一次 I/O 任务"，不是多步运行计划，
// 故改名 Task。多步编排在 RUNManager。
//
// 每个具体 Task（PTZ / DAQ / Sleep）连同它的 Result 各自一文件：
//   Task/PTZTask.h · Task/DAQTask.h · Task/SleepTask.h
// 本文件只放两条已对齐的基类契约：ResultBase + TaskBase<ResultT>。
//
// XxxTask: 命令模板（值类型，主线程持有 / 移交 Device 后即可丢）
//   · buildCommand()        返回设备应发送的字节序列
//   · expectedDurationMs()  用于 resend 超时
//   · makeResult()          工厂：把"如何判完成"的 criteria 烤入 Result
//
// XxxResult: 数据回传容器
//   · 由 Device 在 worker 线程通过 Task::makeResult() 创建
//   · feed(data) / isComplete() 由 Device 的 accumulate 函数调
//
// Task 不持有 Result 实例，只有 makeResult() 工厂方法。
// ============================================================

// ============================================================
// ResultBase — Result 公共契约 + 字节存储 + 完成态冻结
//
// QByteArray 作为字节缓冲的实现细节：
//   · protected 继承：派生类可直接用 size()/constData()/append()/operator= 等，
//     外部看不到 QByteArray API，只看 Result 自己的接口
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
//   ~ResultBase virtual：多态基类卫生底线（DeviceBase 当前用静态派生类型
//   释放，目前用不到 vtable，但日后被 unique_ptr<ResultBase> 持有不会泄漏）。
// ============================================================
class ResultBase : protected QByteArray
{
public:
    virtual ~ResultBase() = default;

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

    // 杀鸡取卵：原子地"取字节 + 销毁 Result"。详见下方注释。
    //
    //   · 消费 unique_ptr<ResultBase>：所有权进入函数体；函数返回时局部 unique_ptr
    //     析构，Result 整体灰飞烟灭，调用方手里没有任何残留可以误用 —— 类型系统
    //     直接禁绝"先 take 再访问"的错误。
    //   · 显式 static_cast<QByteArray&> 切片：只搬 QByteArray 子对象；
    //     基类自己的成员函数能看见自己的 protected 基类，转换合法。
    //   · 返回 prvalue → C++17 强制省略拷贝 → 全程零字节拷贝。
    //
    // 典型用法：
    //   auto bytes = ResultBase::takeBytes(std::move(daqResult));   // daqResult 现在已亡
    [[nodiscard]] static QByteArray takeBytes(std::unique_ptr<ResultBase> result)
    {
        return std::move(static_cast<QByteArray &>(*result));
        // result 在此处析构 → 空壳 Result 销毁
    }

    // 杀鸡取卵 · 零 move 版本：把 Result 整体抬进一个 shared_ptr，再用
    // aliasing 构造给出一个指向其 QByteArray 子对象的 shared_ptr<const>。
    //
    //   · 跟 takeBytes 共享"unique_ptr 消费 = 调用方手里没有残留"的契约；
    //   · 但不再把 QByteArray 子对象 move 出来，连那一次 d-pointer swap 都省了；
    //   · ResultBase 整体随 aliasing-shared 一起延寿到最后一个 holder 释放。
    //     ResultBase 除了 QByteArray 子对象就只有一个 bool frozen_，延寿成本忽略。
    //
    // QByteArray 是 protected 基类——外部无法做 static_cast<const QByteArray*>
    // 切片，所以这一步只能在 ResultBase 自己的成员函数里做，对外是受控出口。
    //
    // 典型用法：
    //   auto frame = ResultBase::takeFrame(std::move(daqResult));   // shared_ptr<const QByteArray>
    [[nodiscard]] static std::shared_ptr<const QByteArray>
    takeFrame(std::unique_ptr<ResultBase> result)
    {
        std::shared_ptr<ResultBase> holder(std::move(result));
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

// ============================================================
// TaskBase<ResultT> — Task 公共契约 + 闪现锚点容器
//
// 架构上 PTZTask / DAQTask 永远经 DeviceBase<Handle, Task> 模板持有，
// 不存在 unique_ptr<TaskBase> 这种 runtime 多态用法。本基类的两个职责：
//
//   ① 文档式契约：buildCommand / expectedDurationMs 两个 virtual 让派生类
//      照着实现就行。makeResult 因 ResultType 各异无法虚化，由
//      PlanT 家族基类（PTZTask / DAQTask）声明虚函数。
//
//   ② 闪现锚点容器：cb_ / user_ 私有，register/unregister/deliverTo 一组
//      公开方法。提交前由 Awaiter 调 registerDestination 烤入，完成时
//      DeviceBase::finishRun 调 deliverTo，Awaiter 析构调 unregisterDestination。
//
//      register: 已注册即拒绝（防覆盖 / 防劫持）。
//      unregister: 不是注册时的 user 即拒绝（防错误注销）。
//
// 模板参数 ResultT 是为了让 cb_ 的签名类型化；运行时无开销，编译期 PTZ/DAQ
// 两条线类型完全隔离。
//
// 线程纪律：cb_ / user_ 仅主线程读写（Awaiter 注册 / 注销、finishRun 投递
// 都在主线程）。worker 线程只通过 makeResult() / buildCommand() 读 Task
// 描述字段，不触 cb_ / user_，无需 atomic。
// ============================================================
template <typename ResultT>
class TaskBase
{
public:
    using ResultCb = void (*)(void *user, std::unique_ptr<ResultT>);

    virtual ~TaskBase() = default;

    [[nodiscard]] virtual QList<QByteArray> buildCommand() const = 0;
    [[nodiscard]] virtual int expectedDurationMs() const = 0;

    // ── 闪现锚点 ──────────────────────────────────────────
    void registerDestination(void *u, ResultCb c) noexcept
    {
        if (user_)
            return;
        user_ = u;
        cb_ = c;
    }
    void unregisterDestination(void *who) noexcept
    {
        if (user_ != who)
            return;
        user_ = nullptr;
        cb_ = nullptr;
    }
    void deliverTo(std::unique_ptr<ResultT> r) const noexcept
    {
        if (cb_)
            cb_(user_, std::move(r));
    }

private:
    void *user_ = nullptr;
    ResultCb cb_ = nullptr;
};

// ============================================================
// 设计后记：Task = "做什么 + 做完了找谁"（红警超时空采矿车模型）
//
// TaskBase<ResultT> 把"闪现锚点"统一封在基类里 —— 各 Task 只描述任务参数，
// cb / user 容器和 register/unregister/deliverTo 接口由基类共享。提交前
// Awaiter 调 task->registerDestination 烤入 cb；完成时 DeviceBase::finishRun
// 调 task->deliverTo 把 result 闪给发起方，不绕 RUNManager 做路由分发。
//
// 这样 Lock 退化为纯设备排他令牌（连 submit/stop 回调都没了），不再
// 承担"结果路由表"的角色。bare 路径下没有 Lock 也无所谓——只要 cb 填了，
// 结果自然回到发起方手上。
// ============================================================
