#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QList>

// ============================================================
// RunBase.h — 一次 run 的词汇底座：一个契约基类（Collector）+ 配套机制词
// （DoneFn<C> 完成回调 / DeviceLock 锁令牌 / CollectorLike 钉扣 / NoWatchdogMs）。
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

    // ── 归还回执 [仅主]（2026-09-21 用户定案）─────────────────────────────────────
    // 试锁成功的设备把"我被放了"挂上来，**令牌一死就逐枚促调**：协程收尾（final_suspend 的
    // `lock_.reset()`）与帧亡（~DeviceCoro 的 destroy）都经这里，故覆盖全部出路。
    // **为什么要有这一口**：从前放锁唯一的形式是**弱指针过期**，而过期不是事件——谁也收不到，
    // 界面只好在点击 / 切页时现问，占用状态遂总慢一拍（用户原话："消锁没有状态触发器……
    // 那就让协程结束时以主动 Release 的方式结束占用"）。挂上回执，放锁就成了一个事件。
    // **写口 const，与换弹权那道 const 把守不冲突**：把守的是 `arm`（非 const，全栈只有
    // promise 持非 const 份额）；挂回执既不换铃也不改身份，唯一的效果是"我死时被调一次"。
    // 设备持的正是 const 弱形，这一口遂必须 const，`releases_` 随之 mutable。
    // **回执捕的是设备**（设备活得比协程长，见 ~DeviceBase 注），且自带"槽里还是不是我"的核对
    // ——见 DeviceBase::tryLock。
    void enroll(std::function<void()> release) const { releases_.push_back(std::move(release)); }

    DeviceLock() = default;
    // 态①（两扇赋值门 delete ⇒ 允许特需析构）：令牌恒经 shared_ptr 触及，从不拷贝、从不搬家。
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;
    DeviceLock &operator=(DeviceLock &&) = delete;

    // 放锁即在此兑现：逐枚促调回执（设备遂能喊出"空闲"）。
    ~DeviceLock()
    {
        for (const auto &release : releases_)
            release();
    }

private:
    // 变量槽：空 = 当前无等待可打断（出生态即此；收尾时令牌自杀，铃随之亡，无须另行清空）。
    std::function<void()> bell_;

    // 归还回执簿（每台试锁成功的设备一枚）。mutable 的理由见 enroll。
    mutable std::vector<std::function<void()>> releases_;
};

// ── Collector：**一次 run 的全部**——命令 / 时限 / 攒料判齐 / 自造下一只。
//    （2026-09-05 由原 Collector + RunSpec 两类合并；合并史与代价见 DeviceBase.h::Device::State。）
//
// **五口里四口是真虚口，只有 makeSelf 留在 duck typing**（`CollectorLike` 以一行 requires 钉）。
// 这条界线不是风格，是**协变返回的边界**：
//   · 交付路递的是 `shared_ptr<const 族收集器>`——份额上行到**族**为止（GMBCollector / DAQCollector 是非模板类，
//     协程侧的账本站在它们上面）；本类 2026-09-16 起按喂料类型做成模板，跨族的根不再被任何人引用；
//   · onFeed / settled / buildStart / buildStop / timeoutMs 的返回型都与"谁在实现"无关（bool / 命令表 /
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
// **留虚的第二重理由是多态性**：消费端要对 `shared_ptr<const Collector>` 做
// `dynamic_pointer_cast`（成品形制是型号知识，取材归使用端），那要求本类是多态类型。
//
// **取件口不在契约里**：成品的形制是型号知识——帧型收集器攒出 QByteArray，到位型收集器攒出
// 实测角 / 时刻 / 统计量。把二者压进同一个"字节成品"是有损硬凑（旧 SqafDevice 曾 reinterpret_cast
// 一个 double[4] 出来交差）。故契约只管判齐，取材归具体收集器自定读口。
//
// **喂料类型是模板参数**（2026-09-16 用户："onStream 写死 QByteArray 了，能加模板解决吗"）：`Collector<FeedT>`。
// 采集卡族吃字节（`Collector<QByteArray>`，分片 / 包原样喂），云台族吃位形（`Collector<PanTiltModel>`，族层解帧后
// 直接喂一台位形）。机制层 `Device<HandleT, CollectorT>` 从 `CollectorT::Feed` 取喂料类型，`onStream` 按它返回——
// 从前"云台把角度打成字节、斗里再拆回来"那一趟运输随之消失。线上收包（Handle 回调）仍是字节，只有喂斗这一跳带类型。
//
// **线程分区（合并后最要紧的一条纪律）**：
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
    // 型号遂只写两件事：`onFeed` 怎么吃、`settled()` 怎么算齐；**"吃完了返什么"不必各写一遍**
    // （从前四家的 feed 尾巴清一色是 `return settled();`）。
    //
    // **前一道防不是防御，是承重**（2026-09-11）：`settled()` 问的是"数据此刻齐不齐"，而那是个
    // **可回退**的状态——国耀卡的 `count_` 见到新帧号就清零。是这道闸保证了"一旦收齐就不再进料"，
    // 收齐的斗遂不会被后来的字节改写。今天 Device 判齐当场 CAS 摘桩、worker 此后见空槽即 idle，
    // 到不了这道闸；但"到不了"与"调不着"是两回事，这里要的是后者。
    // **代价明码**：每口料多算一次 `settled()`。四家的判据都是几条比较（缓冲长度 / 计数 / 两轴
    // 到位谓词），而进料是 Hz~200Hz 量级，这笔换"型号不必自己收尾"是划算的。
    bool feed(const FeedT &item)
    {
        if (settled())
            return true; // 已是成品：不再吃料（收齐的斗不可被后来的料改写）
        onFeed(item);
        return settled();
    }

    // 这只斗是**成品**（收齐过）还是**原型**（从未收齐）[判齐后跨线程只读]。
    // **为什么要有这一口**：一只斗**既是参数又是结果**——下单时它是原型，交付时它是成品。既然
    // 同一个类型担两个角色，"我是哪一个"就该由它自己答，而不是靠调用方另立一个同型字段用位置
    // 去编码（编排层的单据从前正是 `{proto, result}` 两格，2026-09-10 并作一格）。
    // **问的是"数据此刻齐不齐"，不是"曾经齐过"**（2026-09-11 改口）：消费端要读的正是数据本身，
    // 履历对它没有意义。四家都从自己的收集区直接算——两张卡看缓冲长度 / 分片计数，两台云台返
    // 判到位谓词。于是 `feed` 的返回值与本口读的是同一份状态，不设第二本账。
    // **失效方向也因此是保守的那一侧**：国耀卡新帧来了只清计数不清缓冲，万一计数回退，按状态
    // 判会说"没齐"（数据到不了处理器），而拿履历标记判则会喊"齐了"、把撕裂的一帧交出去。
    // **前提是收集区诚实**（2026-09-10 一并修）：从前两台云台的实测量是零初始化裸值，"没收到过"
    // 与"收到过 0"分不开，本口会让新斗谎报成品（Mczt 的 Stop 档只看速度码是否为 0、Sqaf 的
    // Direc 档跳过角度容差）。收集区改 optional 之后那一类误判结构性不成立。
    // 跨线程安全性与 `frame()` 之类的取件口同源：worker 写在前、CAS 摘桩 + 队列投递给出
    // happens-before，此后只在主线程读。
    [[nodiscard]] virtual bool settled() const = 0;

    // 启动命令表 [主]：空表 = 无启动协议（常发流的采集卡即如此），连发口对空表零次循环。
    [[nodiscard]] virtual QList<QByteArray> buildStart() const = 0;

    // 本次尝试的时限 [主]：非正 = 不设表（见 NoWatchdogMs）。
    [[nodiscard]] virtual int timeoutMs() const = 0;

    // 停机命令表 [主]，**带默认**：空表 = 无停机协议，结构性不上线（连发口对空表零次循环）。
    // 给默认体而非纯虚，是为省掉"多数型号都要写一遍 return {}"那份样板。覆写方写 `override`，
    // 拼错名字遂当场编不过——从前的同名遮蔽会安静地退回本默认，那是一条静默路。
    [[nodiscard]] virtual QList<QByteArray> buildStop() const { return {}; }

    // ── 第五口不在本类声明，**由各族基声明为虚口**（2026-09-12 由 duck typing 改）──
    //   std::shared_ptr<族基> makeSelf() const;  造一只同参数的新斗（换斗即重试；只读指示区）
    //
    // **为什么不在这一层**：返回型必须是 `Device` 那个模板口的实参型，而那个实参如今是**族基**
    // （`Device<HandleT, GMBCollector>`），不是根基类。写在根上只能返 `shared_ptr<Collector>`，
    // Device 就得再下行转型一次——正是本轮要删掉的那次转型。
    // **为什么现在能当虚口了**：从前 Device 吃的是**具体收集器型**，makeSelf 就得返自身具体型，
    // 而协变返回只认裸指针与引用、不认 shared_ptr，遂只能 duck typing。机制层改只认族基之后，
    // "返自身具体型"这条要求本身消失了——返族基份额即可，虚口写得出来。

private:
    // 可变点：**吃一口料**，就这一件事——校验不过就直接返回，吃下了就把状态更新掉。
    // **返 void 是刻意的**：齐没齐由 `settled()` 一处回答，不在此处再答一遍（两处答同一个问题
    // 就是两份账，而那正是本轮一路在删的东西）。型号侧的副作用（盖帧时刻）落"吃完恰好齐了"
    // 那一拍——因为皮保证了已齐之后本口不再被调，那一拍每斗至多发生一次。
    virtual void onFeed(const FeedT &item) = 0;

protected:
    Collector() = default; // 契约基类不单独成活
    // 基类份额（shared_ptr<const Collector>）确会上行，但销毁恒经控制块记下的**具体删除器**
    // （make_shared<CollectorT> 时定死），从不经基类指针 delete——故非虚仍安全；protected
    // 继续封死裸删门（`delete (Collector *)p` 编不过）。
    ~Collector() = default;

    // ── 四扇门全封：**斗从出生就住堆上，只以份额示人**（2026-09-09）────────────────
    // **拷一只斗 = 连收集区一起拷**，而收集区正是 worker 在写的那块内存：拷到半截的攒料、
    // 拷到一半的帧、以及一次货真价实的数据竞争。**移动同理且更险**——搬走一只在跑的斗，留下的
    // 是个僵尸，而 worker 手里那根指针还指着原地。斗是"一次尝试"本身，它没有搬家的语义。
    // **造一只同参数的新斗全栈只此一途：`makeSelf`**——它 const，故**证明性地**只读指示区，
    // 造出来的收集区必然干净；而且它**直接返份额**（`shared_ptr<C>`），就地 make_shared 一次
    // 成型，中间不经任何拷贝或移动。
    // （演进两步：原先 `Device::start` 走拷贝构造 `make_shared<C>(proto)`，不出事只因传进来的
    //  恰好是没喂过的原型——**调用点的事实，不是结构**；改走 `makeSelf` 之后仍要 `make_shared`
    //  再移动一次，那一步既多余又把移动门逼着留下。让 makeSelf 自己返份额，两件事一起解决。）
    // 两扇赋值门一并 delete：原地换值毫无意义——换斗即换对象。
    Collector(const Collector &) = delete;
    Collector &operator=(const Collector &) = delete;
    Collector(Collector &&) = delete;
    Collector &operator=(Collector &&) = delete;

    // （收集区缓冲 `buf_` 2026-09-16 下沉到 DAQCollector：云台族改吃位形之后，只剩两张采集卡用字节缓冲。）
};

// ── DoneFn<C>：run 完成回调——**唯一实参 = 收齐的那只斗**：交付路促发（斗份额）、停止路促发
//    （空份额）。
//    **参数化的是"这一层认得多细"**（2026-09-09）：机制层用 `DoneFn<CollectorT>`（它握着具体
//    型），族口用 `DoneFn<GMBCollector>` / `DoneFn<DAQCollector>`，编排层的账本遂**族级有型**
//    ——等待器交回来的名单里直接就是族斗，从前那两句 `as<族基>(i)` 的运行期转型一并消失。
//    族口把自己那支回调交进 `Device::start` 时会隐式换一层壳（`shared_ptr<const CollectorT>`
//    → `shared_ptr<const 族基>` 是**上行**、恒安全），代价是每次 run 一次 std::function 包装
//    ——run 是 Hz 级动作，用它换掉编排层一处下行转型是划算的。
//    **约束是 `derived_from<C, Collector>` 而非 `CollectorLike`**：后者要 `makeSelf`，那是**每片
//    叶子自己造自己**，族基根本写不出（`static_assert(!CollectorLike<GMBCollector>)` 已验）
//    ——拿它当约束恰好禁掉本别名最要紧的那两个实参。
//    **结局即载荷，不设两份账**：份额非空 ⟺ 这次 run 成了。二者恒完全相关（交付路的斗必非空
//    ——CAS 成功时 expected 不被改写；停止路必空），故再挂一枚结局枚举就是第二份账，两账一旦
//    打架谁也说不清以哪份为准。原 WaitStatus 四值遂整族消亡：Timeout 对 run 本就不可达（看门狗
//    内政化重试）、Rejected 压根不经本口（是等待器账本的出生态，且拒收在 begin 返 false
//    的当场信息最全）、Ready / Aborted 即"份额非空与否"。
//    递的是份额不是成品：Device 摘桩后对斗**零解引用**（型号成品什么形制、要不要取，全归
//    使用端），机制层遂不认识任何成品类型。
//    寿命：CAS 摘桩后无写者、无第二持份者，份额一路只读上行，用完即亡。
template <typename C>
concept CollectorFamily = requires { typename C::Feed; } && std::derived_from<C, Collector<typename C::Feed>>;

template <CollectorFamily C>
using DoneFn = std::function<void(std::shared_ptr<const C>)>;

// **StartFn 已删除（2026-09-09）**。它曾是"启动一次 run"的擦除闭包，由 `Device::order` 唯一
// 生产、装进非模板的 `RunOrder` 供等待器持有。删它的理由是**前提消失了**：等待器不必是非模板
// 类——批量天然族内同质（一台云台带多张卡同时开采），于是族基本身就是可存的类型，
// `RunAwaiter<族基>` 直接持 `{族基&, shared_ptr<const 族斗>}`，"启动"退化成族口 `begin` 的一次
// 虚调用。单据遂由**行为**变回**数据**，`StartFn` / `Device::order` / `RunOrder` 三个词一起消失。
// （曾以三条理由主张保留，三条都不成立：①"order 按值收具体斗 = 编译器验过的配对"——查遍九个
// 真实调用点，每只斗都是收它的那台设备自己造的，工厂与消费者同体，那道检查从没机会触发；
// ②"改收族基斗会静默丢帧"——错，`begin` 返 bool，转型不中就是拒收、整批判败、协程报失败，是响
// 的，静默那条性质属于 `consume`；③"同批异质名单"——零客户，只活在探针里。留下的
// `dynamic_pointer_cast` 在 `begin` 体内，同样因"斗由本设备自造"而恒真。）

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

// ── CollectorLike：**"能不能做 `Device` 的模板实参"** 的钉扣（对仗 HandleLike）。
//    两句各管各的：继承 Collector 拿到擦除资格与那四个虚口（漏实现由抽象类拦在官邸自己的
//    文件里）；requires 那行钉的是**换斗时不丢型**——`Device::start` / `restart` 要照手里这只
//    造下一只，造出来的必须还能装回同一个槽。
//
//    **满足它的是族收集器**（2026-09-12 随"机制层只认族基"翻转）：`DAQCollector::makeSelf()` 返
//    `shared_ptr<DAQCollector>`，恰是自身；云台族 2026-09-16 起只剩族级具体类 `GMBCollector`，同理。
//
//    **采集卡族另有自己的钉扣**（DAQCollectorLike），钉的是"这只斗属不属于本族"；云台族没有型号收集器了，
//    族钉扣 GMBCollectorLike 随之删除。
template <typename C>
concept CollectorLike = CollectorFamily<C> && requires(const C c) {
    { c.makeSelf() } -> std::same_as<std::shared_ptr<C>>;
};
