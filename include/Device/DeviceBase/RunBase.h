#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QList>

// ============================================================
// RunBase.h — 一次 run 的词汇底座：一个契约基类（Collector）+ 配套机制词
// （DoneFn 完成回调 / DeviceLock 锁令牌 / CollectorLike 钉扣 / NoWatchdogMs）。
// 与邻居分层：HandleBase.h = 连接层契约，本文件 = 运行层契约，DeviceBase.h = 设备层实现，
// DeviceCoro.h = 协程编排层。
// （旧名 UniqueFn.h：那时装的是自制不可拷贝回调族，早已整族退役，仅文件名滞留至今。）
//
// 两条支柱：
// ① **一次 run 的一切都在 Collector 上**（2026-09-05 合并，前身是 Collector + RunSpec 两类）：
//    命令（buildStart/buildStop）、时限（timeoutMs）、攒料判齐（feed）、自造下一只（makeSelf）。
//    一斗 = 一次尝试；换斗即重试，新斗由旧斗照自己的**指示区**现造，参数遂不必另立一个类来存。
// ② **run 状态住 Device 的单槽，而本文件不认识那个状态**：斗与完成回调怎么装在一起、装在哪，
//    是设备内政（私有嵌套聚合 `Device::State` + 看门狗表，见 DeviceBase.h）。运行层契约对外
//    只有两件词汇——**一只斗**与**一个完成回调**，下单方交出这两件即止。状态在岗
//    ⟺ run 进行中，CAS 摘出即注销——摘状态一个动作同时取得投递权与结果所有权，**一道闸**。
// ============================================================

// ── DeviceLock：锁令牌 = **身份 + 取消槽**两件一体。
//    · 身份：shared 壳的控制块即 identity——设备 lockMatches 比对、weak 观测的就是它；
//    · 取消槽：槽**就是本类的成员**（一支可换弹的铃）。协程出生即造一枚令牌，从不试锁的裸跑
//      协程也有——只是没有设备认识它，无人可调而已。
//    调锁 = 打断当前挂起的等待（谁调都行：断联级联 / 用户停 / ~DeviceCoro）；令牌可被多发促调，
//    故不自耗。
//    **换弹权由 const 结构性把守**：`arm` 非 const、`ring` const，而**全栈只有 promise_type 持
//    非 const 份额**（`shared_ptr<DeviceLock>`），设备一侧一律 `weak_ptr<const DeviceLock>`
//    ——promote 出来也只调得动 ring，编译期就换不了弹。于是"唯一写者是 await_suspend"不再是
//    注释里的约定，而是每个调用点都被编译器拦着的事实。
//    （历史：槽曾是一支与 promise 共持的独立寿命小格 `shared_ptr<function<void()>>`，为的是
//    "令牌不必碰协程帧"。而铃本就只弱观测等待器的 Cell，把它直接放进堆上的令牌同样不碰帧
//    ——那层份额遂是多余的一跳与一次分配，2026-09-02 并入。）
//    **打断路径全程不碰协程帧**：
//        weak_ptr<const DeviceLock> → promote → ring() → 铃 → Cell → resume
//    铃捕的是 weak_ptr<Cell>（在 await_suspend 里现造），**全栈无一处捕 promise 的 this**。
//    令牌万一活过帧（有人正握着 promote 出的份额），读到的也只是一支过期的铃——铃 promote 不到
//    已亡的 Cell，调之即静默作废。悬空在此结构性不成立，不倚赖"谁先死"的论证。
class DeviceLock
{
public:
    // 换弹 [仅主]：装进"唤醒本次等待"的铃（AwaiterBase 挂起成立之后调，每次挂起一发）。
    // **非 const 是设计**：见类注——它把"谁能换弹"变成编译期的事。
    void arm(std::function<void()> bell) { bell_ = std::move(bell); }

    // 断联级联 / 停止 → 打断当前挂起的等待。**具名而非 operator()**：本类恒经 shared_ptr 触及
    // （设备持 weak、协程持强），`(*p)()` 那种拼写既难读又是一次裸解引用，`p->ring()` 直陈其事。
    // 拷局部再调：促醒的协程可能同步开下一个 await 并当场换弹——被调的那支铃必须持过整调。
    void ring() const
    {
        if (const auto bell = bell_)
            bell();
    }

private:
    // 变量槽：空 = 当前无等待可打断（出生态即此；收尾时令牌自杀，铃随之亡，无须另行清空）。
    std::function<void()> bell_;
};

// ── Collector：**一次 run 的全部**——命令 / 时限 / 攒料判齐 / 自造下一只。
//    （2026-09-05 由原 Collector + RunSpec 两类合并；合并史与代价见 DeviceBase.h::Device::State。）
//
// **五口里四口是真虚口，只有 makeSelf 留在 duck typing**（`CollectorLike` 以一行 requires 钉）。
// 这条界线不是风格，是**协变返回的边界**：
//   · `DoneFn` 与 `RunResults` 递的是 `shared_ptr<const Collector>`——**类型擦除全靠本
//     类是非模板基类**，协程侧的异构名单（RunAwaiter）站在这上面；
//   · feed / buildStart / buildStop / timeoutMs 的返回型都与"谁在实现"无关（bool / 命令表 /
//     毫秒数），放虚口一字不损；
//   · 而 `makeSelf` 必须返**自身的具体型**（Device 要拿它造下一只尝试）。**协变返回只对指针与
//     引用成立，对值类型不成立**——写成虚口就只能返基类份额，Device 遂要下行转型；想保住具体
//     返回型就得再分出一层模板基类，等于把 RunSpec 换个名字请回来。
//   它的出路是**别让它虚**：`Device<HandleT, CollectorT>` 本就持有具体型，直接调即得具体返回
//   值，零转型、零虚派发。这一口的契约遂由 concept 承担，且**只剩这一口**。
//   （2026-09-09 销账：四口原本一并挂在 concept 上，是 2026-09-05 规格并入收集器时"先 duck
//   typing 跑通"的过渡形态。形制既已稳定，能进基类的就进——收益是漏实现改报在**官邸自己的
//   文件里**（抽象类不可实例化，缺谁点谁），而非 Device 实例化处一段读不懂的 concept 诊断；
//   顺带堵死拼错名字那条静默路：从前 `buildstop()` 会安静地退回基类的空表，如今 `override`
//   当场编不过。四只收集器全是 final，去虚化照旧，虚调用那笔顾虑是空的。）
//
// **feed 留虚的第二重理由是多态性**：消费端要对 `shared_ptr<const Collector>` 做
// `dynamic_pointer_cast`（成品形制是型号知识，取材归使用端），那要求本类是多态类型。
//
// **取件口不在契约里**：成品的形制是型号知识——帧型收集器攒出 QByteArray，到位型收集器攒出
// 实测角 / 时刻 / 统计量。把二者压进同一个"字节成品"是有损硬凑（旧 SqafDevice 曾 reinterpret_cast
// 一个 double[4] 出来交差）。故契约只管判齐，取材归具体收集器自定读口。
//
// **线程分区（合并后最要紧的一条纪律）**：
//   · **const 成员 = 指示区**——本次 run 的参数（命令怎么成、时限多少、判到位拿什么当参照、
//     后处理要哪些出处），出生即定，多线程只读；
//   · **非 const 成员 = 收集区**——[仅 worker] 攒料与产物。
//   `makeSelf() const` 遂**证明性地**只读指示区，与 worker 正在写的收集区不同内存，主线程换斗
//   与 worker 进料可以并发。**这条隔离由 const 兑现，不靠自觉**——加成员时先问它属哪一区。
class Collector
{
public:
    // 进料 + 判齐一口 [worker]：true = 本料吃下后收齐（Device 随即 CAS 摘状态、投递交付）；
    // false = 未齐继续收。型号侧副作用（盖帧时刻）落判齐当场（返 true 的那次）。
    virtual bool feed(const QByteArray &raw) = 0;

    // 启动命令表 [主]：空表 = 无启动协议（常发流的采集卡即如此），连发口对空表零次循环。
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;

    // 本次尝试的时限 [主]：非正 = 不设表（见 NoWatchdogMs）。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // 停机命令表 [主]，**带默认**：空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    // 给默认体而非纯虚，是为省掉"多数型号都要写一遍 return {}"那份样板。覆写方写 `override`，
    // 拼错名字遂当场编不过——从前的同名遮蔽会安静地退回本默认，那是一条静默路。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }

    // ── 第五口不在本类声明，由具体收集器直接提供（见 CollectorLike）──
    //   Self makeSelf() const;  造一只同参数的新斗（换斗即重试；**只读指示区**）
    //   返回型须是自身具体型，而协变返回不适用于值类型——这是它进不了本类的全部理由。

protected:
    Collector() = default; // 契约基类不单独成活
    // 基类份额（shared_ptr<const Collector>）确会上行，但销毁恒经控制块记下的**具体删除器**
    // （make_shared<CollectorT> 时定死），从不经基类指针 delete——故非虚仍安全；protected
    // 继续封死裸删门（`delete (Collector *)p` 编不过）。
    ~Collector() = default;
};

// ── DoneFn：run 完成回调——**唯一实参 = 收齐的那只斗**：交付路促发
//    (斗份额)、停止路促发 ({})。
//    **结局即载荷，不设两份账**：份额非空 ⟺ 这次 run 成了。二者恒完全相关（交付路的斗必非空
//    ——CAS 成功时 expected 不被改写；停止路必空），故再挂一枚结局枚举就是第二份账，两账一旦
//    打架谁也说不清以哪份为准。原 WaitStatus 四值遂整族消亡：Timeout 对 run 本就不可达（看门狗
//    内政化重试）、Rejected 压根不经本口（是等待器账本的出生态，且拒收在 StartFn 返 false
//    的当场信息最全）、Ready / Aborted 即"份额非空与否"。
//    递的是份额不是成品：Device 摘桩后对斗**零解引用**（型号成品什么形制、要不要取，全归
//    使用端 —— 下行转型到具体收集器自取），机制层遂不认识任何成品类型。
//    寿命：CAS 摘桩后无写者、无第二持份者，份额一路只读上行，用完即亡。
using DoneFn = std::function<void(std::shared_ptr<const Collector>)>;

// ── StartFn：**启动一次 run 的擦除闭包**——收（完成回调，锁令牌），返"设备收不收"。
//    型号那两件（设备型 + 收集器型）在造闭包的那一刻被收进去，出口只剩本行这个非模板签名。
//    造它的地方**全栈只有一处**：`Device::order(斗)`。族口 moveTo / acquire 是"造斗 + 转
//    order"的一行转发，型号专有下单则由调用面自己调 order——两条路殊途同归那一处。
//    与 DoneFn 的分工：本类型是**下单**，DoneFn 是**结账**；一次 run 的两端各一个非模板词汇。
//
//    **它凭什么还在（2026-09-09 复议，理由已改写一次——见文末两条已排除的错误论证）**：
//    因为 **`RunAwaiter` 是个非模板类**。"启动一次 run"这件事要同时知道**设备型与收集器型**
//    （`Device::start` 收 `const CollectorT&`），而非模板类存不下类型相关的东西——只能擦除。
//    本类型就是那个擦除词，`RunOrder` 靠它才能进同一个 `vector`。
//    **删除条件因此不是"换个签名"，是拆等待器**：按族 / 按动作各成一个（或让它变模板），使
//    "启动"由静态类型直接给出。账本 + 判齐 + 撤单那套逻辑随之要么复制三份，要么退成等待器自己
//    的一个虚口——那是把同一次擦除从 `std::function` 挪进 vtable，不是消掉它。这笔交易未做。
//
//    **两条已排除的论证，记下来免得后人重走**：
//    ① "它是一张编译器验过的配对凭证"——`order` 按值收 `CollectorT` 确实让配错型当场编不过，
//       但**查遍九个真实调用点，每一只斗都是收它的那台设备自己造的**（`ptz.order(ptz.make…)`、
//       `daq.acquire()`、`gmb.moveTo()`），工厂与消费者同体，那道检查从没机会触发。真的，但不
//       承重，不能当留它的理由。
//    ② "族口改收族基斗（`start(const 族Collector&, DoneFn, lock)`）会静默丢帧"——**错**。族层
//       落地确实得 `dynamic_cast` 回具体型，但转不动就返 false = 拒收 = 整批判败 = 协程报失败，
//       是响的。（静默那条性质属于 `consume`，两条路不同，当时张冠李戴了。）那条路真正的代价只
//       是把一道静态检查降成运行期，且如上①所述那道检查眼下空转——所以它也不是拦路的理由。
//    **同批异质名单亦非理由**：九个真实调用点全是单台，`{{a,fa},{b,fb}}` 只活在探针里；计划中的
//    多卡同采是族内同质，用族口 `beginAcq(DoneFn, lock)` 那种"族层自造斗"的形状即可，零转型。
using StartFn = std::function<bool(DoneFn, const std::weak_ptr<const DeviceLock> &)>;

// ── NoWatchdogMs：Collector::timeoutMs 的哨兵——**本次 run 不设看门狗**。
// 看门狗管的是"一次尝试卡住了"，前提是这次尝试**本该结束**。有的 run 结构上就没有终点
// （MCZT46 云台的扇扫在两角之间来回、循环一直转圈，只能被取消），对它没有"卡住"可言：表一到
// 点就是停机 + 重发启动命令，对连续运动即周期性顿挫——那是看门狗在制造故障，不是发现故障。
// **第二种情形（理由不同，结论相同）**：run 有终点，但**到点能做的两件事恰好都是空动作**
// ——既无停机协议、又无启动命令（常发流的采集卡即如此，lidarqDAQ 是范本）。换斗重发对它就是
// 换一只空斗再什么都不发；而时限还只能靠猜，猜小了就周期性丢掉**正在收的**那一帧，run 反而
// 永远收不满。这类 run 的出路只有收齐 / 取消 / 断联级联三条，本就不需要表。
// **判据是非正而不只是负**：0 同样无意义（QTimer::start(0) 下一轮事件循环即触发，会退化成
// 不停重发），两者一并当"不设表"处理，比让一个笔误变成疯狂重发安全。
inline constexpr int NoWatchdogMs = -1;

// ── CollectorLike：收集器钉扣（组合拳的"assert"半边，对仗 HandleLike）。
//    **两句，各管各的**：继承 Collector 拿到擦除资格与那四个虚口（漏实现由抽象类拦在官邸自己
//    的文件里）；requires 只剩 makeSelf 一行——它是唯一进不了基类的口（返回型须是自身具体型，
//    而协变返回不适用于值类型，见 Collector 类注）。这一行同时是关键约束：返回**自身**，从而
//    Device 换斗时全程不丢型。
//    **本钉扣只到通用层为止**：族层各有自己的钉扣（GMBCollectorLike / DAQCollectorLike），
//    钉的是"这只斗属不属于本族"——那件事编译器该查，见 GMBCollector.h / DAQCollector.h。
template <typename C>
concept CollectorLike = std::derived_from<C, Collector> && requires(const C c) {
    { c.makeSelf() } -> std::same_as<C>;
};
