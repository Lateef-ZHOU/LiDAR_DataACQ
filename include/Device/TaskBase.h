#pragma once
#include <coroutine>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（AcqMeta::world——本帧世界朝向作动量）

// ============================================================
// Task / Result —— 设备 I/O 任务 + 数据回传容器（基类契约）
//
// 命名说明：本文件曾名 RunPlan.h，类名 GMBRunPlan / DAQRunPlan。
// 实际语义是"给单台设备的一次 I/O 任务"，不是多步运行计划，
// 故改名 Task。多步编排在 RUNManager。
//
// 具体 Task 随设备族走：Device/Serial/SerialTask.h（族内 Angle/Direc 种类多态）·
//   Device/Pcap/PcapTask.h（族级具体，型号任务子类已消亡）· Device/Sleep/stdSleep/SleepTask.h（族级具体）。
// 本文件放两条已对齐的基类契约（ResultBase + TaskBase<ResultT>）+ 成果改道词汇
// （FramePtr / ProfilePhase / AcqMeta——DeviceBase::submitFrame 的随帧实参）。
//
// XxxTask: 命令载体（值类型，主线程持有 / 移交 Device 后即可丢）
//   · commands()            设备应发送的字节序列——**构造期数据**，官邸工厂填发（非虚）
//   · expectedDurationMs()  resend 超时——同上，构造期数据
//   判完成容器不再由任务出：Device<H,T> 私有虚 makeResult(plan)（问设备不问任务——Pcap 按卡、
//   Sleep 族根直出、Serial 族根转询任务种类）。任务 = 纯命令载体 + operation-state，
//   零虚函数（除 dtor）；型号任务子类随之消亡（原 HfnlTask）。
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
    [[nodiscard]] static QByteArray takeBytes(std::unique_ptr<const ResultBase> result)
    {
        // result 已 const，但 QByteArray 子对象需要非 const 才能 move——这里对 pointee
        // 去 const 安全：result 是 unique_ptr 按值消费，move 后立即析构，无别处引用。
        return std::move(const_cast<QByteArray &>(
                             static_cast<const QByteArray &>(*result)));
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
    takeFrame(std::unique_ptr<const ResultBase> result)
    {
        std::shared_ptr<const ResultBase> holder(std::move(result));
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
// FramePtr / ProfilePhase / AcqMeta — 成果改道词汇（DeviceBase::submitFrame 的随帧实参，机制层）
//
// 一帧成果的出处（哪次会话、什么标签、哪个世界方向、风廓线组里的哪一段）出生在编排/测试
// 协程，消费在设备自家的处理管线——中间只隔 DeviceBase::submitFrame 一跳虚派发。原载体类
// （ProcessTask→HfnlProcessTask→PcapProcessTask→HfnlProcessTask 四易其名）与本词汇字段重复
// （2026-07-07 用户裁"删除后者，让管线兼容前者"），已处决：管线直接消费 (FramePtr, AcqMeta)
// 二元组，载体的路径辅助收进 meta 本身，帧时刻收进 frameTime 缺省值。
// ============================================================

// ResultBase::takeFrame 的产物（杀鸡取卵所得帧）——管线的帧词汇。
using FramePtr = std::shared_ptr<const QByteArray>;

// ProfilePhase — 本帧在「一组风廓线波束」里的位置（决定处理管线的风廓线累积行为）：
//   None   —— 不参与风廓线（单轴采集 / DAQ 测试）：既不入组、也不反演。
//   First  —— 一组的首束：先清空旧累积，再存本帧（开新组）。
//   Middle —— 中间束：直接存。
//   Last   —— 末束：存本帧，随即反演 + 落盘 + 喂风羽图。
enum class ProfilePhase
{
    None,
    First,
    Middle,
    Last
};

// AcqMeta — 一帧采集的出处元数据。协程在 co_await 拿到成果处就地聚合初始化：测试投帧只填
// 前三项，world/phase 留空即"不参与风廓线"，frameTime 缺省=构造此刻（成果到手即帧完成时刻）。
struct AcqMeta
{
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None;            // 风廓线组相位
    QDateTime frameTime = QDateTime::currentDateTime(); // 帧时刻（缺省即提交此刻，无需谁来盖章）

    // ── 落盘路径辅助（HfnlSaver 各 doSave* 共用；随载体之死迁入）──
    [[nodiscard]] QString sessionDir() const { return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + tag; }
    [[nodiscard]] QString fileStem()   const { return frameTime.toString("yyyyMMdd_HHmmss_zzz"); }
    [[nodiscard]] QString timeStem()   const { return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz"); }
};

// 友元前置声明：设备模板层 finishRun 调本类私有 deliver 恢复协程。
template <typename HandleT, typename PlanT>
class Device;

// ============================================================
// TaskBase<ResultT> — Task 公共契约 + operation-state（交付载荷 + 续体）
//
// 架构上 SerialTask / PcapTask（族基）永远经 Device<Handle, Task> 模板持有，不存在
// unique_ptr<TaskBase> 这种 runtime 多态用法。本基类两个职责：
//
//   ① 命令载体：commands / expectedDurationMs 是**构造期只读数据**，官邸工厂从词典/常量店
//      填发（原先的两个纯虚已退化：运行期的消费只有「启动发送 + 看门狗超时原样重发」，
//      不存在需要现场重算的场景——数据比虚函数诚实）。判完成容器由设备虚工厂出
//      （Device<H,T>::makeResult(plan)），任务不再声明结果工厂——Serial 族的种类多态
//      （SerialTask::makeResult）是族内自留，由其族根转询。
//
//   ② operation-state：自持本次 co_await 的交付载荷 result_ + 续体 h_。
//      （原先这对住在独立的 DeliverySlot 里、Awaiter shared 拥有 / Task weak 观测；
//       现在设备改以 weak 观测 Task —— Awaiter 持的 shared<Task> 即唯一存活信号，
//       槽没有存在的必要，整个折回 Task 自身。）
//
// ── 所有权 ≠ 访问权（机制，不靠纪律）──────────────────────
//   · Awaiter 以 shared_ptr 拥有 Task（它的 task_），设备 cachedPlan_ 以 weak 观测。
//     Awaiter 一死 → 最后一个 shared 释放 → Task 亡 → 设备 weak 过期：finishRun
//     promote 失败即静默丢弃，机制上不碰已亡协程。这是"存活信号"。
//   · Awaiter 虽拥有 Task，却只能调 public 的 install（装自己的续体，不触发恢复）
//     与 take（取结果）；恢复入口 deliver 是 private + 友元 Device —— 只有设备
//     finishRun 能恢复。Awaiter resume-incapable 靠访问控制兜底，不靠纪律。
//
// ── 线程纪律 ──：result_ / h_ 仅主线程读写（Awaiter install/take、finishRun
//   deliver 都在主线程）。worker 只把 plan 作只读实参递给设备虚工厂 makeResult
//   （commands / expectedDurationMs 由主线程 onResendTimeout 消费），不触 result_ / h_。
//   Task 寿命由设备 weak 观测，worker 用前先 lock() promote。
// ============================================================
template <typename ResultT>
class TaskBase
{
public:
    virtual ~TaskBase() = default;

    // 命令与看门狗时长：构造期数据（官邸工厂填发）。运行期消费只有「发送 + 超时原样重发」
    //（Device 的 onResendTimeout，主线程），无现场重算需求，故非虚。
    [[nodiscard]] const QList<QByteArray> &commands() const { return commands_; }
    [[nodiscard]] int expectedDurationMs() const { return expectedDurationMs_; }

    // [主] Awaiter await_suspend 时装入续体。装句柄 ≠ 能恢复 —— 恢复入口 deliver
    //      私有，Awaiter 够不到。
    void install(std::coroutine_handle<> h) noexcept { h_ = h; }

    // [主] Awaiter await_resume 取走结果（唯一公开取口，碰不到句柄、不触发恢复）。
    [[nodiscard]] std::unique_ptr<const ResultT> take() noexcept { return std::move(result_); }

protected:
    // 官邸工厂填发（数据分发——派生任务不回读常量店、不摸词典）。
    TaskBase(QList<QByteArray> commands, const int expectedDurationMs)
        : commands_(std::move(commands)), expectedDurationMs_(expectedDurationMs) {}

private:
    template <typename, typename>
    friend class Device; // 只有设备 finishRun 能 deliver（恢复协程）

    // [主] finishRun 调：写结果 + 恢复协程。先清 h_ 再 resume —— durable：finishRun
    //      用 lock() promote 出的 shared 局部把 Task 撑过整个 resume，就地析构
    //      Awaiter（连带最后一个 shared）后仍安全返回。
    void deliver(std::unique_ptr<const ResultT> r) noexcept
    {
        result_ = std::move(r);
        auto h = h_;
        h_ = {};
        if (h)
            h.resume();
    }

    const QList<QByteArray> commands_;      // 运行命令（启动发送 + 看门狗超时原样重发）
    const int expectedDurationMs_;          // 完成看门狗时长（ms）

    std::unique_ptr<const ResultT> result_; // [主] 交付载荷（await_resume take 走）
    std::coroutine_handle<> h_;       // [主] 续体（deliver 恢复，非拥有）
};

// ============================================================
// 设计后记：Task = "做什么 + 数据回哪儿 + 谁来续"（operation-state）
//
// TaskBase<ResultT> 自持交付载荷 + 续体，各 Task 只额外描述任务参数。Awaiter 挂起前
// install 续体；完成时 DeviceBase::finishRun 经设备 weak lock() 住 Task、调 deliver
// 写结果并恢复协程，不绕 RUNManager 做路由分发。
//
// 两道机制（不靠纪律）：① deliver/h_ private + 友元 Device —— Awaiter 拥有 Task 却
// 够不到 resume；② 设备只 weak 观测 Task，Awaiter 持唯一 shared —— Awaiter 死则 Task
// 亡、weak 过期，finishRun promote 失败，碰不到已亡协程。恢复期间 Task 被 finishRun
// promote 的 shared 局部撑活，就地析构 Awaiter 后仍安全。打断不走这条线——由协程
// promise 持"当前设备"经 DeviceBase::cancel 发起。
// ============================================================
