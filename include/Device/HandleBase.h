#pragma once
#include <atomic>
#include <memory>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QSemaphore>
#include <QThread>
#include "Device/SessionBase.h" // SessionBase / DataCallback
#include "Widgets/AppStatusBar.h"

// ============================================================
// HandleBase<SessionT> — QThread 异步骨架：建会话 / 跑循环 / 重连 / 收发通路（设备栈基类三部曲之二）
//
//   SessionBase（SessionBase.h） ← HandleBase<SessionT>（本文件） ← 具体句柄（族协议政策宿主）
//
// 与 Device 层完全同构：DeviceBase ← Device<HandleT> ← 具体设备（传具体 Handle 实参），
//                      SessionBase ← HandleBase<SessionT> ← 具体句柄（传具体 Session 实参）。
//
// 通路重划（2026-07-13 骨架落成）：本层是 Device↔Session 双向通路的**断口**，派生类是**族协议
// 政策的宿主**——Session 已裁成纯 I/O 机器（loop/send/breakLoop 三原语），协议知识全数上移：
//   · RX：run() 把 sink_ 递给会话 loop。sink 由派生类构造期生成（政策闭包：Pcap 甄别 switch
//     ——UDP 载荷上抛 / 被问作答 / 其余 drop，Serial 成帧续帧），分析后经上抛出口 onData_ 交
//     Device 流水线；
//   · TX：公开纯虚 send = 政策口——派生类接受发送指令、分析后经 protected 原语 rawSend 发出
//     原始指令（Pcap 查参组包——**静态寻址案 2**，Serial 上 Pelco-D 信封，Sleep 直发）。
//   · 参数：**双 ParamType**——ParamT = 原始参数（应用语义唯一事实源：connectToDevice 收、
//     params_ 持、重连判据、connectionChanged 携带），SessionT::ParamType = 会话机器参数
//     （衍生物：私有虚 buildSessionParams 每次建连现场衍生，不落地——参数拉模式下沉本边界，
//     对齐 Device 的 meta → buildCommands；Pcap = 设备名 + BPF 过滤器，Session 对应用语义
//     零认知）。同型族（Serial / Sleep）模板第二参走默认、覆写一行 identity。
// 两回调的"连接"（sink 何时/如何调 onData_）本是派生类政策；持有是共性——故双双落本层
// protected const。具体 Handle 五件事：① 虚信号 connectionChanged（携参；moc 需要 Q_OBJECT，
// 模板给不了）+ 连自家信号的装饰槽；② 构造期生成 sink（RX 政策）；③ 实现 send（TX 政策）；
// ④ 实现 buildSessionParams（参数虚派发）；⑤ `using HandleBase::send;` 收编 QList 逐帧皮。
// TODO(通路重划)：骨架已立、政策未驻——过渡态 RX 直通上抛（sink = onData 拷贝，Pcap 含 ARP
// 帧、Serial 未成帧）/ TX 裸发（send = rawSend 直转），免检期不跑真流量。下一步三族政策入驻
// （Pcap 甄别 / 应答 / 查参组包；Serial 成帧 / 信封），随后协议家族处决。ARP 学习 / 探测 /
// 补射全套按案 2 封存 PcapProtocol.h 蓝本（现役采集卡不答 ARP——死代码不建；UDP 云台到货按
// 案 1 复活：学习表 [仅主] + 复位铃清表 + 建连探测 + 定时补射）。
//
// ── 域纪律（通路重划修正）─────────────────────────────
// protected 域 = const 数据（statusBar_ / onData_ / sink_——派生类政策的展示出口与通路两端）
// + 唯一原语函数 rawSend（政策分析后的下行出口）；可变状态（params_ / session_ / stopGate_）
// 全私有。公开纯虚 send 与构造期 sink 是派生类的两个政策可变点（原"子类只装饰、不参与行为
// 决策"的纪律随政策宿主升格而修订）；虚信号 connectionChanged 仍私有虚（只发信号/装饰展示）。
//
// ── 线程纪律（严格遵守，对齐 Device 层标记法）───────────
//   · 主线程函数：connectToDevice / disconnectFromDevice / isOpen / send / rawSend —— 标记 [主]
//   · worker 线程函数：run() 及其发的 connectionChanged、其递入会话 loop 的 sink_ —— 标记 [worker]
//   · session_ 是跨线程**数据**（worker 建/毁，主线程要用）：数据寿命只能靠 refcount 续命
//     ——**唯一强引用在 run() 栈上（worker 即所有者），成员只存 atomic<weak_ptr> 观测口**
//     （与 Device 的 collector_ 同理：原子保指针完整、智能指针保活），主线程 lock()
//     promote 出局部强引用再用：worker
//     中途 reset 也只是放掉所有权，会话对象活到主线程用完（析构因此可能落在主线程：
//     sp_close/pcap_close/cv 均无线程亲和，安全）。weak 的关键红利：强引用亡则自动过期，
//     isOpen 的真值**结构导出**，不靠"reset 前先 store(nullptr)"的顺序纪律。原 unique_ptr
//     版本 send 与 run() 尾部 reset 之间是裸 TOCTOU→UAF，已修。原子非 lock-free（带小锁），
//     但只在连/断/发送触碰——热路径 worker 用 run() 的局部强引用，零原子操作。
//     观测口**指向 const**（用户裁决：const=可并发调用的入口白名单）：send/breakLoop 已
//     const 化（内部 mutable+同步自证，如 SleepSession 的表状态在互斥下改），主线程经 const
//     视图只够到并发安全子集；loop() 非 const=worker 专属，编译期挡住。
//   · params_：仅线程**未跑**时由主线程写（isRunning 门卫），worker 跑动期间独占读——
//     堵住重连间隙（session 已 reset、线程未亡）主线程写 params_ 的数据竞争窗口。
//
// 连接状态变更走「虚信号」connectionChanged：HandleBase **私有纯虚** → 派生 Q_OBJECT 用
// `signals: ... override` 接（覆写私有虚合法——访问控制只管调用不管覆写），moc 生成的 signal
// body 即虚函数实现，run() 的虚调用直接 emit（AutoConnection 跨线程自动 queued）；对外可连接的
// 是派生类的公开信号，基类私有化只封"当普通函数调"的口子。**信号携参**（2026-07-13 用户令，
// 原 onSessionUp/Down 装饰钩子对删——"有信号还不够？"）：装饰改由派生类连自家信号的私有槽
// （PMF+receiver=自身，queued 落主线程）；既有 bool 槽照连不误（Qt 允许槽吃更少实参）；params
// 兼作连接期状态的复位铃（connected=true 槽内清表/清缓存）。注意：携参跨线程 queued 需参数
// 类型可拷贝（Qt6 moc 自动登记 metatype——三族 Params 均满足，首建观察点）。
// ============================================================
template <typename SessionT, typename ParamT = typename SessionT::ParamType>
class HandleBase : public QThread
{
public:
    // 原始参数类型（应用语义）；SessionT::ParamType 是其虚派发衍生的机器参数——同型族走默认参。
    using ParamType = ParamT;
    Q_DISABLE_COPY(HandleBase)

    static_assert(std::is_base_of_v<SessionBase, SessionT> || sizeof(SessionT) == 0,
                  "SessionT 必须派生自 SessionBase（RAII 会话契约）");

    ~HandleBase() override { wait(); }

    // [主] const 化是为了让上层 (Device<H,T>) 暴露 const ref 即可提供完整 API，外部无需再写一层 pass-through。
    // 撒谎的局部：QThread::start()/wait() 非 const，在入口处一次性 const_cast 自己；
    // mutable 仅落在确实需要写的两个成员（params_ / stopGate_）上。
    void connectToDevice(const ParamType &params) const
    {
        auto *self = const_cast<HandleBase *>(this);
        if (const auto s = session_.load().lock(); s && params_ != params) // 参数变了 → 拆掉旧连接（breakLoop 即 clean 退出，run 收尾）
        {
            s->breakLoop(); // promote 出的局部强引用：worker 中途 reset 也不悬空
            self->wait();
        }
        // 门卫：线程跑动期间（含重连间隙的 session 空窗）params_ 归 worker 独占读，主线程不得写。
        // 空窗期点连接 = no-op（线程本就活着，start() 对运行中线程也是 no-op），用户稍后再点即可。
        if (self->isRunning() || session_.load().lock())
            return;
        params_ = params;
        // 清旧停机票（上次停机若由 breakLoop 生效，票未被间隙消费）：available() 现值一次清光
        // ——门卫已保证线程未跑（无 worker 并发验票），读-清两步无竞态；0 张时 tryAcquire(0) 无害。
        stopGate_.tryAcquire(stopGate_.available());
        self->start();
    }

    // [主] 请求停机：下停机票（叫醒重连间隙的可叫醒睡眠）+ 打断当前会话（promote 防 worker
    // 并发 reset）+ join。双通道各管一段：loop 期靠 breakLoop（clean 退出），间隙期靠票（即时醒）。
    void disconnectFromDevice() const
    {
        stopGate_.release();
        if (const auto s = session_.load().lock())
            s->breakLoop();
        const_cast<HandleBase *>(this)->wait();
    }

    // [主] 会话在 = 连接在（RAII：生命周期即连接）。promote 失败 = worker 强引用已亡 = 未连——
    // 真值由 weak 过期结构导出，无需 worker 显式清口。
    [[nodiscard]] bool isOpen() const { return session_.load().lock() != nullptr; }

    // [主] TX 政策口（公开纯虚）：派生类接受发送指令，分析后经 rawSend 发出原始指令——
    // Pcap 查 ARP 表组包 / 无表发探测 + 定时补射（send-miss 挂账的宿主：本类是主线程 QObject，
    // 有钟），Serial 上 Pelco-D 信封，Sleep 直发。
    // TODO(通路重划)：三族过渡态皆 rawSend 直转（裸发），政策下一步入驻。
    virtual bool send(const QByteArray &payload) const = 0;

    // [主] 命令组逐帧皮：逐帧过 send 政策、短路失败（调用面 = Device 的 buildCommands /
    // buildStopCommand）。派生类 override send(QByteArray) 会遮蔽本重载——各派生类以
    // `using HandleBase::send;` 显式收编重载集（忘写 = 调用点编译错自曝，非静默）。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!send(cmd))
                return false;
        return true;
    }

protected:
    // 双回调构造（构造只服务派生类——本类抽象，中间层构造 protected 家规）：onData = 上层
    // （Device）传入的上抛出口，sink = 派生类现场生成的会话数据入口。派生类 sink 闭包捕 this
    // 合法：构造期只存不调，调用全在 run() 会话期（对象早已完整）。
    HandleBase(const AppStatusBar &statusBar, DataCallback onData, DataCallback sink)
        : statusBar_(statusBar), onData_(std::move(onData)), sink_(std::move(sink))
    {
    }

    // [主] TX 原语：promote + 守卫 → 会话原始直发（派生类 send 政策的唯一下行出口——"已封好
    // 帧"的合法来源即政策层自身，口跟着封装知识走）。lock-promote：发送前把 weak 提成局部强
    // 引用，撑过整个发送期——worker 此间 reset/重连不构成 UAF（会话对象延至本函数返回后才
    // 析构）；promote 失败即未连。
    bool rawSend(const QByteArray &payload) const
    {
        const auto s = session_.load().lock();
        if (!s)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return s->send(payload);
    }

    // ── protected const 数据（派生类政策的合法出口与通路两端；可变状态全私有）──
    const AppStatusBar &statusBar_; // 装饰槽 / 政策消息的展示出口
    const DataCallback onData_;     // [worker 内调，ctor 定] 上抛出口（Device 传入）：sink 分析毕经此交流水线
    const DataCallback sink_;       // [worker 读，ctor 定] 会话数据入口（派生类生成）：run() 递给 loop——RX 政策本体

private:
    // ── 私有虚可变点 ──
    // [worker] 虚信号（派生 signals: override 接，moc 生成体即实现；AutoConnection 自动 queued 到
    // 主线程）。携参：装饰/连接期复位由派生类连自家信号的私有槽完成（原 onSessionUp/Down 钩子
    // 对删——2026-07-13 用户令"有 connectionChanged 信号还不够？"）。
    virtual void connectionChanged(bool connected, const ParamType &params) = 0;

    // [worker] 参数虚派发：原始参数（应用语义）→ 会话机器参数（衍生物，每次建连现场衍生不落地
    // ——对齐 Device 的 meta → buildCommands）。实现须为纯函数（worker 调用，勿碰 [仅主] 状态）；
    // 同型族一行 identity（return params）。
    [[nodiscard]] virtual typename SessionT::ParamType buildSessionParams(const ParamType &params) const = 0;

    // [worker] 会话的建/毁全在本函数：**唯一强引用是栈上局部 s**（worker 即所有者，热路径零原子
    // 操作），session_ 只存 weak 观测。s.reset() 放掉所有权即弃——weak 自动过期，主线程侧"未连"
    // 真值结构导出，无需显式清口；主线程恰在 promote 期内时，会话对象由其局部强引用续命到用完
    // ——数据寿命由 refcount 管，这正是 unique_ptr 版做不到的。
    // 环形定案（2026-07-13 展开法：去环直写、找周期、回折）：**周期相位恒序 [L? → W → C?]**——
    // 失败原因（创建败 / 循环败）的随机性只拨动两段各自的门（L 门 = 手里有无会话 if (s)，
    // C 门 = create 成败），从不改变相位顺序，故单循环充分；s 本身即状态变量。
    // **环头合站**（同日用户令"把循环尾部放到头部、删环外 store"）：store 收进 L 门内与 loop
    // 同站——首连与重连共用同一上架点，环外副本消亡；环尾只剩裸 create（失败不弃：下轮 L 门
    // 整段跳过，再等再连——重连 create 失败由"放弃"改"再等再试"，终止 = 停机票 / 设备回归）。
    // 首连是序幕折不进环（语义不对称：失败出口 return 无"断开"尾 + 仪式 connectionChanged(true)
    // 每逻辑连接一次）。**宣布先于上架**（环头合站的代价，有意接受）：connectionChanged(true)
    // 发出时 store 未落——消费契约 = 槽自足于信号携带的 params，不回头同步反查 isOpen/send
    // （携参信号的本意）。间隙 = stopGate_.tryAcquire(1, 1000) 可叫醒睡眠（返回值即停机判据）。
    // 判空守卫已删（判空归发起者）。
    void run() final
    {
        std::shared_ptr<SessionT> s = SessionT::create(buildSessionParams(params_));
        if (!s)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        connectionChanged(true, params_);
        statusBar_.showMessage("设备连接成功");

        for (int i = 1;; ++i)
        {
            if (s) // L 门：这轮手里有无会话可跑（无 = 上轮重建失败，直接再等再连）
            {
                session_.store(s); // 上架与 loop 同站（环头合站——首连/重连共用，环外副本已删）
                // 零超时验票（顺序不可换：**上架必须先于验票**）——堵"建连窗口"悬死：停机若落在
                // create 后、上架前，放票与 breakLoop 双双扑空。本站与 disconnect 的"放票→促断"
                // 构成交叉互补：验票未见票 ⇒ 验票早于放票 ⇒ 上架更早于促断 ⇒ promote 必得会话、
                // breakLoop 必中——两序必中其一，悬死不可能（票空放入账是这套交叉的前提）。
                if (stopGate_.tryAcquire())
                    break;
                const bool clean = s->loop(sink_); // sink = 派生类 RX 政策（过渡态直通上抛）
                s.reset(); // RAII：放掉所有权即关连接（weak 随之过期，isOpen 立即失联）
                if (clean)
                    break;
            }
            statusBar_.showMessage(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            s = SessionT::create(buildSessionParams(params_)); // 环尾裸 create：成败都不判——L 门下轮自决
        }
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false, params_);
    }

    // [主写（仅线程未跑时，isRunning 门卫）/ worker 读] 原始参数（应用语义唯一事实源）：设一次/
    // 连接，worker 跑动期间独占读；机器参数经 buildSessionParams 从它现场衍生（衍生物不落地）。
    mutable ParamType params_;
    // [worker store / 主 load().lock() promote] 会话观测口：**唯一强引用在 run() 栈上**（worker 即
    // 所有者），此处只 weak 观测——对仗 Device 的 cachedMeta_（Awaiter 持 shared、设备 weak 观测）。
    // 过期=未连（真值结构导出）。atomic 非 lock-free，但只在连/断/发送触碰；worker 不回读此口。
    // **指向 const**：观测口的 const 程度 = 观测者（主线程）的权限——promote 出的 const 视图只够到
    // 会话的 const（=自证并发安全）入口 send/breakLoop，worker 专属的 loop()（非 const）连编译
    // 都过不去，线程标记升编译期强制。无需 mutable：写只在非 const 的 run()，主线程入口全是 load。
    std::atomic<std::weak_ptr<const SessionT>> session_;
    // [主 release / worker tryAcquire] 停机门铃（原 stopRequested_ 标志处决——2026-07-13 用户令
    // "用 sleeper 句柄代替，提前叫醒返回不同值"）：QSemaphore 自带同步（mutable=位可变、语义
    // 线程安全，内同步诚实）。**空放安全**（release 时对方不一定在 tryAcquire——用户点名确保）：
    // 计数信号量原生支持——无人等待票即入账不丢失、下次验票即刻消费；这正是弃 QWaitCondition
    // 选它的核心理由（cv 的 notify 无人等待即蒸发 = lost wakeup，计数器即防丢失机制）；连点
    // disconnect 多次 release 只是计数累积，无上限之忧（对比 std::counting_semaphore 超 max=UB）。
    // 票务三站：验在间隙（tryAcquire(1,1000)，可叫醒睡眠，返回值即停机判据）+ 环头零超时验票
    // （堵建连窗口，与"放票→促断"交叉互补）+ connectToDevice 起跑前清票（停机走 breakLoop 生效
    // 路径时票未被消费，不清则毒化下次连接）。
    mutable QSemaphore stopGate_;
};
