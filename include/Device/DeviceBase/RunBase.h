#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QList>
#include "Device/DeviceBase/RxTime.h"

// ============================================================
// RunBase.h — 一次 run 的词汇底座：一个契约基类（Collector）+ 配套机制词
// （DoneFn<C> 完成回调 / DeviceLock 锁令牌 / CollectorLike 钉扣 / NoWatchdogMs）。
// 与邻居分层：HandleBase.h = 连接层契约，本文件 = 运行层契约，DeviceBase.h = 设备层实现，
// DeviceCoro.h = 协程编排层。
//
// 两条支柱：
// ① **一次 run 的一切都在 Collector 上**：命令（buildStart/buildStop）、时限（timeoutMs）、
//    攒料判齐（feed）、自造下一只（makeSelf）。一斗 = 一次尝试；换斗即重试，新斗由旧斗照自己的
//    **指示区**现造，参数遂不必另立一个类来存。
// ② **run 状态住 Device 的单槽，而本文件不认识那个状态**：斗与完成回调怎么装在一起、装在哪，
//    是设备内政（私有嵌套聚合 `Device::State` + 看门狗表，见 DeviceBase.h）。运行层契约对外
//    只有两件词汇——**一只斗**与**一个完成回调**，下单方交出这两件即止。状态在岗
//    ⟺ run 进行中，CAS 摘出即注销——摘状态一个动作同时取得投递权与结果所有权，**一道闸**。
// ============================================================

// ── DeviceLock：锁令牌 = **身份 + 取消槽**两件一体。
//    · 身份：**指针本身即 identity**——设备 lockMatches 比对的就是它（全链 shared_ptr，比对是
//      一次 `==`）；
//    · 取消槽：槽**就是本类的成员**（一支可换弹的铃）。
//    **令牌锁上了才造**：协程的准备模块（`DeviceCoro::promise_type` 的构造函数）造一枚、逐台
//    试锁，全员锁上才留下——故"帧里有令牌 ⟺ 本帧持锁"。
//    **放锁不在本类**：那是后处理模块（promise 的析构与 final_suspend）显式做的一件事——逐台
//    releaseLock。本类只有"身份 + 铃"。
//    调铃 = 打断当前挂起的等待（谁调都行：断联级联 / 用户停 / ~DeviceCoro）；令牌可被多发促调，
//    故不自耗。
//    **换弹权由 const 结构性把守，界线画在协程帧上**：`arm` 非 const、`ring` const；
//    **帧内**（promise / 等待器 / 协程体）持 `shared_ptr<DeviceLock>`，**设备一侧一律
//    `shared_ptr<const DeviceLock>`**——设备只调得动 ring，编译期就换不了弹（等待器要 arm 得了，
//    而这道守卫要挡的是设备）。
//    **打断路径全程不碰协程帧**：
//        shared_ptr<const DeviceLock> → ring() → 铃 → Cell → resume
//    铃捕的是 weak_ptr<Cell>（在 await_suspend 里现造），**全栈无一处捕 promise 的 this**。
//    令牌万一活过帧（设备槽里还留着一份），读到的也只是一支过期的铃——铃 promote 不到
//    已亡的 Cell，调之即静默作废。悬空在此结构性不成立，不倚赖"谁先死"的论证。
class DeviceLock
{
public:
    // 换弹 [仅主]：装进"唤醒本次等待"的铃（AwaiterBase 挂起成立之后调，每次挂起一发）。
    // **非 const 是设计**：见类注——它把"谁能换弹"变成编译期的事。
    void arm(std::function<void()> bell) { bell_ = std::move(bell); }

    // 断联级联 / 停止 → 打断当前挂起的等待。**具名而非 operator()**：本类恒经 shared_ptr 触及
    // （设备与协程各持一份 shared），`(*p)()` 那种拼写既难读又是一次裸解引用，`p->ring()` 直陈其事。
    // 拷局部再调：促醒的协程可能同步开下一个 await 并当场换弹——被调的那支铃必须持过整调。
    void ring() const
    {
        if (const auto bell = bell_)
            bell();
    }

private:
    // 变量槽：空 = 当前无等待可打断（出生态即此；令牌随最后一份份额而亡，铃随之亡，无须另行清空）。
    // **态②：六件特殊成员全由编译器生成**（本类恒经 shared_ptr 触及，从不拷贝搬家，也没有特需
    // 析构要保护）。
    std::function<void()> bell_;
};

// ── Collector：**一次 run 的全部**——命令 / 时限 / 攒料判齐 / 自造下一只。
//
// **onFeed / settled / buildStart / buildStop / timeoutMs 是本类的虚口；`makeSelf` 不在本类
// 声明**（见类尾的注），由族收集器提供、`CollectorLike` 以一行 requires 钉。前五口放虚口一字
// 不损：返回型都与"谁在实现"无关（bool / 命令表 / 毫秒数）；漏实现报在**型号自己的文件里**
// （抽象类不可实例化，缺谁点谁），拼错名字则 `override` 当场编不过。
// 交付路递的是 `shared_ptr<const 族收集器>`——份额上行到**族**为止（GMBCollector / DAQCollector
// 是非模板类，协程侧的账本站在它们上面）；本类按喂料类型做成模板，跨族的根不被任何人引用。
//
// **留虚的第二重理由是多态性**：消费端要对族收集器份额做 `dynamic_pointer_cast`（成品形制是
// 型号知识，取材归使用端），那要求本类是多态类型。
//
// **取件口不在契约里**：成品的形制是型号知识——帧型收集器攒出 QByteArray，到位型收集器攒出
// 实测位形。把二者压进同一个"字节成品"是有损硬凑。故契约只管判齐，取材归具体收集器自定读口。
//
// **喂料类型是模板参数**：`Collector<FeedT>`。采集卡族吃字节（`Collector<QByteArray>`，分片 / 包
// 原样喂），云台族吃位形（`Collector<PanTiltModel>`，族层解帧后直接喂一台位形）。机制层
// `Device<HandleT, CollectorT>` 从 `CollectorT::Feed` 取喂料类型，`onStream` 按它返回——云台不必
// 把角度打成字节、斗里再拆回来。线上收包（Handle 回调）仍是字节，只有喂斗这一跳带类型。
//
// **线程分区（最要紧的一条纪律）**：
//   · **const 成员 = 指示区**——本次 run 的参数（命令怎么成、时限多少、判到位拿什么当参照、
//     后处理要哪些出处），出生即定，多线程只读；
//   · **非 const 成员 = 收集区**——[仅 worker] 攒料与产物。
//   `makeSelf() const` 遂**证明性地**只读指示区，与 worker 正在写的收集区不同内存，主线程换斗
//   与 worker 进料可以并发。**这条隔离由 const 兑现，不靠自觉**——加成员时先问它属哪一区。
template <typename FeedT>
class Collector
{
public:
    using Feed = FeedT; // 本族喂给斗的那一口是什么（Device 据此定 onStream 的返回型）

    // 进料 + 判齐一口 [worker]：true = 已收齐（Device 随即 CAS 摘状态、投递交付）；false = 未齐
    // 继续收。**非虚，是 NVI 的皮**：形状恒为「双防夹一口」——
    //     已齐 → 不再吃料，直接说齐；否则吃一口，再问一次齐没齐。
    // 型号遂只写两件事：`onFeed` 怎么吃、`settled()` 怎么算齐；**"吃完了返什么"不必各写一遍**。
    //
    // **前一道防不是防御，是承重**：`settled()` 问的是"数据此刻齐不齐"，而那是个**可回退**的
    // 状态——国耀卡的 `count_` 见到新帧号就清零。是这道闸保证了"一旦收齐就不再进料"，收齐的斗
    // 遂不会被后来的字节改写。今天 Device 判齐当场 CAS 摘桩、worker 此后见空槽即 idle，到不了
    // 这道闸；但"到不了"与"调不着"是两回事，这里要的是后者。
    // **代价明码**：每口料多算一次 `settled()`。各家的判据都是几条比较（缓冲长度 / 计数 / 两个
    // 时刻之差），而进料是百赫兹量级，这笔换"型号不必自己收尾"是划算的。
    // `at` = 这一口料的**到料时刻**（Handle 层交上来，网口是内核盖的章；见 RxTime 的长注）。
    // 谁用谁决定：采集卡族拿它盖帧时刻，云台族不用（判到位量的是**时长**，见 GMBCollector）。
    bool feed(const FeedT &item, const RxTime at)
    {
        if (settled())
            return true; // 已是成品：不再吃料（收齐的斗不可被后来的料改写）
        onFeed(item, at);
        return settled();
    }

    // 这只斗是**成品**（收齐过）还是**原型**（从未收齐）[判齐后跨线程只读]。
    // **为什么要有这一口**：一只斗**既是参数又是结果**——下单时它是原型，交付时它是成品。既然
    // 同一个类型担两个角色，"我是哪一个"就该由它自己答，而不是靠调用方另立一个同型字段用位置
    // 去编码（编排层的单据 RunOrder 因此只有一格斗）。
    // **问的是"数据此刻齐不齐"，不是"曾经齐过"**：消费端要读的正是数据本身，履历对它没有意义。
    // 各家都从自己的收集区直接算——两张卡看缓冲长度 / 分片计数，云台看驻留时长。于是 `feed` 的
    // 返回值与本口读的是同一份状态，不设第二本账。
    // **失效方向也因此是保守的那一侧**：国耀卡新帧来了只清计数不清缓冲，万一计数回退，按状态
    // 判会说"没齐"（数据到不了 worker），而拿履历标记判则会喊"齐了"、把撕裂的一帧交出去。
    // **前提是收集区诚实**：实测量若是零初始化裸值，"没收到过"与"收到过 0"分不开，本口会让
    // 新斗谎报成品。收集区用带空态的量（optional、"首次达标时刻"）表达"还没有"，那一类误判
    // 结构性不成立。
    // 跨线程安全性与取件口同源：worker 写在前、CAS 摘桩 + 队列投递给出 happens-before，此后只在
    // 主线程读。
    [[nodiscard]] virtual bool settled() const = 0;

    // 启动命令表 [主]：空表 = 无启动协议（常发流的采集卡即如此），连发口对空表零次循环。
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;

    // 本次尝试的时限 [主]：非正 = 不设表（见 NoWatchdogMs）。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // 停机命令表 [主]，**带默认**：空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    // 给默认体而非纯虚，是为省掉"多数型号都要写一遍 return {}"那份样板。覆写方写 `override`，
    // 拼错名字遂当场编不过。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }

    // ── `makeSelf` 不在本类声明，**由族收集器提供** ──
    //   std::shared_ptr<族收集器> makeSelf() const;  造一只同参数的新斗（换斗即重试；只读指示区）
    //
    // **为什么不在这一层**：返回型必须是 `Device` 那个模板口的实参型（族收集器，如
    // `Device<HandleT, GMBCollector>`），而不是本根基类——写在根上只能返 `shared_ptr<Collector>`，
    // Device 就得再下行转型一次才装得回自己的槽。协变返回只认裸指针与引用、不认 shared_ptr，
    // 故也没法"根上声明、族上收窄"。
    // 落在族上则刚好：DAQCollector 把它声明成纯虚（各卡收集器实现，返族份额）；GMBCollector 是
    // 族级具体类，直接实现。`CollectorLike` 钉的就是"它返的正是自身这一型"。

private:
    // 可变点：**吃一口料**，就这一件事——校验不过就直接返回，吃下了就把状态更新掉。
    // **返 void 是刻意的**：齐没齐由 `settled()` 一处回答，不在此处再答一遍（两处答同一个问题
    // 就是两份账）。型号侧的副作用（如盖帧时刻）也写在本口里；皮保证了已齐之后本口不再被调。
    virtual void onFeed(const FeedT &item, RxTime at) = 0;

protected:
    Collector() = default; // 契约基类不单独成活
    // 基类份额（shared_ptr<const Collector>）确会上行，但销毁恒经控制块记下的**具体删除器**
    // （make_shared<CollectorT> 时定死），从不经基类指针 delete——故非虚仍安全；protected
    // 继续封死裸删门（`delete (Collector *)p` 编不过）。
    ~Collector() = default;

    // ── 四扇门全封：**斗从出生就住堆上，只以份额示人** ────────────────
    // **拷一只斗 = 连收集区一起拷**，而收集区正是 worker 在写的那块内存：拷到半截的攒料、
    // 拷到一半的帧、以及一次货真价实的数据竞争。**移动同理且更险**——搬走一只在跑的斗，留下的
    // 是个僵尸，而 worker 手里那根指针还指着原地。斗是"一次尝试"本身，它没有搬家的语义。
    // **造一只同参数的新斗全栈只此一途：`makeSelf`**——它 const，故**证明性地**只读指示区，
    // 造出来的收集区必然干净；而且它**直接返份额**，就地 make_shared 一次成型，中间不经任何
    // 拷贝或移动（所以移动门也不必留）。
    // 两扇赋值门一并 delete：原地换值毫无意义——换斗即换对象。
    Collector(const Collector &) = delete;
    Collector &operator=(const Collector &) = delete;
    Collector(Collector &&) = delete;
    Collector &operator=(Collector &&) = delete;

    // （字节缓冲 `buf_` 不在本类：只有采集卡族用它，住 DAQCollector。）
};

// ── DoneFn<C>：run 完成回调——**唯一实参 = 收齐的那只斗**：交付路促发（斗份额）、停止路促发
//    （空份额）。
//    **C 是族收集器**：机制层与族口用的都是 `DoneFn<GMBCollector>` / `DoneFn<DAQCollector>`，
//    编排层的账本遂**族级有型**——等待器交回来的名单里直接就是族斗，不必运行期转型。
//    约束只要 `CollectorFamily`（继承 Collector<Feed>）；`CollectorLike` 多出来的那条 makeSelf
//    本别名用不着。
//    **结局即载荷，不设两份账**：份额非空 ⟺ 这次 run 成了。二者恒完全相关（交付路的斗必非空
//    ——CAS 成功时 expected 不被改写；停止路必空），故再挂一枚结局枚举就是第二份账，两账一旦
//    打架谁也说不清以哪份为准。超时不是一种结局（看门狗内政化重试，对 run 不可达）；拒收也
//    不经本口（它在 begin 返 false 的当场信息最全）。
//    递的是份额不是成品：Device 摘桩后对斗**零解引用**（型号成品什么形制、要不要取，全归
//    使用端），机制层遂不认识任何成品类型。
//    寿命：CAS 摘桩后无写者、无第二持份者，份额一路只读上行，用完即亡。
template <typename C>
concept CollectorFamily = requires { typename C::Feed; } && std::derived_from<C, Collector<typename C::Feed>>;

template <CollectorFamily C>
using DoneFn = std::function<void(std::shared_ptr<const C>)>;

// ── NoWatchdogMs：Collector::timeoutMs 的哨兵——**本次 run 不设看门狗**。
// 看门狗管的是"一次尝试卡住了"，而它到点能做的只有两件事：发停机命令、换斗重发启动命令。
// **若这两件恰好都是空动作**——既无停机协议、又无启动命令（常发流的采集卡即如此，lidarqDAQ 是
// 现成的客户）——换斗重发就是换一只空斗再什么都不发；而时限还只能靠猜，猜小了就周期性丢掉
// **正在收的**那一帧，run 反而永远收不满。这类 run 的出路只有收齐 / 取消 / 断联级联三条，本就
// 不需要表。
// 同理，结构上就没有终点的 run（连续运动，只能被取消）也不该设表：表一到点就是停机 + 重发，
// 对连续运动即周期性顿挫——那是看门狗在制造故障，不是发现故障。（目前没有这种 run：云台的
// 扇扫 / 循环只直发、不造斗。）
// **判据是非正而不只是负**：0 同样无意义（QTimer::start(0) 下一轮事件循环即触发，会退化成
// 不停重发），两者一并当"不设表"处理，比让一个笔误变成疯狂重发安全。
inline constexpr int NoWatchdogMs = -1;

// ── CollectorLike：**"能不能做 `Device` 的模板实参"** 的钉扣（对仗 HandleLike）。
//    两句各管各的：继承 Collector 拿到契约的那几个虚口；requires 那行钉的是**换斗时不丢型**
//    ——`Device::start` / `restart` 要照手里这只造下一只，造出来的必须还能装回同一个槽。
//    **满足它的是族收集器**：`DAQCollector::makeSelf()` 返 `shared_ptr<DAQCollector>`，
//    `GMBCollector::makeSelf()` 返 `shared_ptr<GMBCollector>`，都恰是自身。
//    采集卡族另有自己的钉扣（DAQCollectorLike），钉的是"这只斗属不属于本族"。
template <typename C>
concept CollectorLike = CollectorFamily<C> && requires(const C c) {
    { c.makeSelf() } -> std::same_as<std::shared_ptr<C>>;
};
