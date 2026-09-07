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
//    只有两件词汇——**一只斗**与**一个完成回调**，下单件（RunItem）交出这两件即止。状态在岗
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
// **本基类只留 feed 一个虚口，另外四口走 duck typing**（`CollectorLike` 以 requires 块钉扣）。
// 不是偷懒，是**擦除与具体型在此打架**：
//   · `DoneFn` 与 `RunItem::result()` 递的是 `shared_ptr<const Collector>`——**类型擦除全靠本
//     类是非模板基类**，协程侧的异构名单（RunAwaiter）站在这上面；
//   · 而 `makeSelf` 必须返**自身的具体型**（Device 要拿它造下一只尝试）。放非模板基类只能返
//     基类份额，Device 就得下行转型——那正是"杀 RunItem"方案被否掉的理由的小号版；想保住具体
//     返回型就得再分出一层模板基类，等于把 RunSpec 换个名字请回来。
//   两难的出路是**别让它虚**：`Device<HandleT, CollectorT>` 本就持有具体型，直接调即得具体
//   返回值，零转型、零虚派发。契约遂由 concept 承担。
//   [挂账] 这是"先 duck typing 跑通"的过渡形态（用户 2026-09-05 裁定）；形制稳定后再看哪几口
//   能抽成真契约基类。眼下的代价：漏实现报在**使用点**（Device 实例化处）而非官邸自己的文件里。
//
// **feed 留虚的理由不是派发，是多态性**：Device 拿的是具体型、调用早已去虚化；但消费端要对
// `shared_ptr<const Collector>` 做 `dynamic_pointer_cast`（成品形制是型号知识，取材归使用端），
// 那要求本类是多态类型——留一个纯虚口即可，顺带把"核心职责是判齐"写在脸上。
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

    // 停机命令表的**默认**：空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    // 非虚——本口由 Device 拿具体型直调，派生只需**同名遮蔽**即可覆写（duck typing 下"遮蔽"
    // 就是覆写）。放在基类只为省掉"多数型号都要写一遍 return {}"那份样板。
    [[nodiscard]] QList<QByteArray> buildStop() const { return {}; }

    // ── 另外三口不在本类声明，由具体收集器直接提供（见 CollectorLike）──
    //   QList<QByteArray> buildStart() const;  启动命令表（空表 = 无启动协议）
    //   int               timeoutMs()  const;  单次尝试时限；非正 = 不设表（NoWatchdogMs）
    //   Self              makeSelf()   const;  造一只同参数的新斗（换斗即重试；**只读指示区**）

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
//    内政化重试）、Rejected 压根不经本口（是等待器账本的出生态，且拒收在 RunItem::start 返
//    nullptr 的当场信息最全）、Ready / Aborted 即"份额非空与否"。
//    递的是份额不是成品：Device 摘桩后对斗**零解引用**（型号成品什么形制、要不要取，全归
//    使用端 —— 下行转型到具体收集器自取），机制层遂不认识任何成品类型。
//    寿命：CAS 摘桩后无写者、无第二持份者，份额一路只读上行，用完即亡。
using DoneFn = std::function<void(std::shared_ptr<const Collector>)>;

// ── StartFn：**启动一次 run 的擦除闭包**——收（完成回调，锁令牌），返"设备收不收"。
//    型号那两件（设备型 + 收集器型）在造闭包的那一刻被收进去，出口只剩本行这个非模板签名。
//    造它的地方有两处，都在"型号还认得出来"的位置上：RunItem 的模板 ctor（协程体就地装订
//    具体官邸），以及族级模板层的 moveTo / acquire（族基对外只认本类型，型号在那一层收进）。
//    与 DoneFn 的分工：本类型是**下单**，DoneFn 是**结账**；一次 run 的两端各一个非模板词汇。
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
//    继承 Collector 拿到 feed 与擦除资格，其余四口以 requires 块钉——**过渡形态**，理由见
//    Collector 类注（擦除要非模板基类、makeSelf 要具体返回型，两者在一个类上不可兼得）。
//    `makeSelf` 那一行是关键约束：返回型必须是**自身**，从而 Device 换斗时全程不丢型。
template <typename C>
concept CollectorLike = std::derived_from<C, Collector> && requires(const C c) {
    { c.buildStart() } -> std::same_as<QList<QByteArray>>;
    { c.buildStop() } -> std::same_as<QList<QByteArray>>;
    { c.timeoutMs() } -> std::same_as<int>;
    { c.makeSelf() } -> std::same_as<C>;
};
