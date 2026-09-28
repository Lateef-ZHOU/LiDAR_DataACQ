#pragma once
#include <atomic>
#include <chrono>
#include <concepts>
#include <functional>
#include <memory>
#include <QByteArray>
#include <QObject>
#include <QSemaphore>
#include <QString>
#include <QThread>
#include "Device/DeviceBase/DeviceLog.h"

// RxTime — **到料时刻**：这一口字节在链路上被观测到的时间。
// **必须是墙钟**（system_clock），不能用 steady_clock：pcap 交的 `pkthdr->ts` 是内核在收包
// 中断里盖的 `timeval`，本就是墙钟；两族的戳要能放在同一条时间轴上比较、要能变成 QDateTime
// 落盘，混进单调钟就全废了。代价是墙钟会被 NTP 拨动——但旧代码本来就在用
// QDateTime::currentMSecsSinceEpoch()，不是新增风险。
//
// **为什么要有这个量**（2026-09-28）：从前时间是在 `onStream` 里现盖的，那是**链路末端**，
// 中间隔着内核缓冲、定时唤醒(to_ms)、线程调度——一批 11 个包会被盖上几乎相同的时刻。
// 判据：**每一份观测的时刻 = 事件时刻 + 某个正延迟，既然都只会偏晚，那就取链路上最靠前
// 的那一份**。网口的最靠前 = 网卡驱动盖的章；串口的最靠前 = 帧首字节那块料的到料时刻。
using RxTime = std::chrono::system_clock::time_point;

// DataCallback — 字节出口词汇（lambda 类型擦除，字节 + 到料时刻）。两岗：
//   · onData_——Device 注入的上抛出口（Decode 动作的唯一消费点）；
//   · connLoop 里的 C 桥 feed——喂 pcap_loop / SerialConn::loop 那种字节-only 的 C 回调
//     （conn 随 feed 的捕获走到 Sink）。
using DataCallback = std::function<void(const QByteArray &data, RxTime at)>;

// RXRuling — RX 裁决结果：裁决归派生类，基类按裁决做标准动作（派生类零自发送）。
// 每进料恰一裁决、恰一产物（Serial 成帧余帧留缓冲，随下次进料消化）：
//   · Decode：本帧已解码——payload = 解析产物，基类经 onData_ 同步上抛（视图安全：
//     寿命 = 本递交链）；
//   · Reject：不上抛、回发响应——payload = 回发帧，worker 当场经 connSend 直发
//     （对位 netfilter 的 REJECT：ARP 被问作答、学习毕补发挂起报文皆此口出线）；
//   · Drop：静默丢弃（不认识的种类 / 纯副作用支 / 半帧未齐 / 垫底）。
//   · exit（正交附带）：本帧裁定断开连接——dispatch_ 把它作返回值交 connLoop，见 true
//     即自断收 clean。**管线已通、只缺生产者**：Sink 的 bool 返回型、两个 connLoop 的
//     `if (sink(...)) 自断` 都在位，至今无任何 onRX 产出过 exit=true（2026-09-02 全栈复核）。
//     刻意留任：它是真协议概念（对位 netfilter 的连接级裁决），且删了要动 Sink 签名与两个
//     connLoop，将来加回来成本高于留着。
struct RXRuling
{
    enum Act
    {
        Decode, // 解码上抛（payload = 产物帧）
        Reject, // 回发响应（payload = 回发帧）
        Drop    // 静默丢弃
    };

    Act act = Drop;
    bool exit = false;
    QByteArray payload;
    // 产物的到料时刻。**由 onRX 决定**——这正是两族唯一分叉的地方：pcap 原样透传内核给的章，
    // 串口在成帧时交出"帧首字节那块料"的时刻。默认值只在 Drop/Reject 上出现（无人读）。
    RxTime at{};
};

// TXRuling — TX 裁决结果（发送端对称裁决）：
//   · Encode：payload = 组好信封的完整帧——基类经 connSend 下行，send 返回值 = 实发结果；
//   · Drop：拒发（组不出合法帧，如词长非法；未连接不归裁决口判——判空与喊话在 connSend），
//     send 一律报败。
//   默认 {Drop} = 拒发报败（安全缺省，`return {}` 即此）。
// **不设 ok 位**：曾有一枚 `bool ok` 想表达"申告性吞帧不算错"，但全栈四个产出点清一色
// `{Encode, true}`、拒发路清一色默认 `{Drop, false}`——ok 完全由 act 决定，是同一份账的第二
// 本。二者一旦打架谁也说不清以哪本为准（同 WaitStatus 被处决的理由）。真需要"吞了但算成功"
// 那天再加，且那时它必须有自己的 Act 名字（如 Swallow），而不是给 Drop 挂一枚修饰位。
struct TXRuling
{
    enum Act
    {
        Encode, // 编码下行（payload = 信封成品帧）
        Drop    // 拒发（send 报败）
    };

    Act act = Drop;
    QByteArray payload;
};

// ============================================================
// Handle<ParamT, ConnT> — 协议栈单模板根（QThread 直系）：会话机件（start/stop/run
// 重连环形/门铃/句柄观测）+ 型化（params_/ConnT）+ 协议件（双向裁决器/上抛出口）+
// 虚信号发射点。具体类（PcapHandle / SerialHandle）：Q_OBJECT + signals:
// connectionChanged override（moc 兑现发射体）+ 四原语 + 两裁决。
//
// 派生类实现面 = 两族六口，全私有虚（NVI）：
//   · 句柄控制层（conn 前缀四口）：connOpen / connLoop / connBreak / connSend——机制，
//     与 C 库句柄打交道，不懂协议；
//   · 协议决策层（RX/TX 两口）：onRX / onTX——政策，懂协议，不碰句柄。
//
// 连接生命周期：对象生灭 ≠ 连接生灭（连接是可再生内部资源）。句柄即状态——资源句柄
// shared_ptr，拆解知识唯一住删除器；atomic<weak_ptr> 观测，强引用唯一住 run 栈（连接
// 寿命 = 栈变量作用域）；连接真值 = 句柄在架（isOpen = weak 非过期）。
//
// 两层连接分离：断线重连是本层内政、对上透明（Device 状态不动，数据断流由上层等待器
// 超时 + 协程重来一轮兜底）。
//
// 析构纪律：具体类析构必须 stop()（对象完整期 join——dispatch 调纯虚 onRX，join 前对象
// 必须完整否则 purecall；join 后残余 queued 信号随 QObject 析构自清）。
// ============================================================
template <typename ParamT, typename ConnT>
class Handle : public QThread
{
public:
    using ParamType = ParamT;
    using ConnType = ConnT;
    // Sink — 本层 RX 字节口（conn-aware）：connLoop 每收一段字节即 sink(conn, bytes)，
    // conn 由 connLoop 自己的形参带来（worker 全程有可靠句柄，无须 promote conn_——那个
    // atomic<weak> 是给主线程 send/isOpen 观测用的）。返 bool = 本帧是否裁定断连（exit），
    // connLoop 见 true 即自断（收 clean）。
    using Sink = std::function<bool(std::shared_ptr<ConnT>, const QByteArray &, RxTime)>;
    Q_DISABLE_COPY(Handle)

    // 构造公开（抽象性由纯虚担保，不靠域拦——继承构造函数的可访问性取决于基类中的访问
    // 级，具体类 using 继承本签名）。onData = 上层（Device）传入的上抛出口。
    Handle(const DeviceLog &log, DataCallback onData)
        : log_(log), onData_(std::move(onData))
    {
    }

    // [主] 连接/重连启动：参数变了 → 拆掉旧连接再重启；线程跑动期（含重连间隙）再点 =
    // no-op（params_ 归 worker 独占读，主线程不得写）。返回"参数是否被收下"。
    bool start(const ParamType &params)
    {
        if (isOpen() && params_ != params)
            stop();
        if (isRunning())
            return false;
        params_ = params; // 门卫已过：线程未跑，写安全
        QThread::start();
        return true;
    }

    // [主] 断开：停机票（叫醒重连间隙）+ 促断（promote 原物转交，判空归原语：空 = 未连接
    // no-op）+ join + 尾闾清票（放票的只有本函数，线程已死无并发验票——自放自清，票账
    // 离开本函数恒为零）。幂等。
    void stop()
    {
        stopGate_.release();
        connBreak(conn_.load().lock());
        wait();
        stopGate_.tryAcquire(stopGate_.available());
    }

    // [任意线程] 连接真值 = 句柄在架（weak 过期即断）。
    [[nodiscard]] bool isOpen() const { return !conn_.load().expired(); }

    // [主] TX 口：基类主持动作，政策归 onTX。本口不判空、不解引用——promote 一次把
    // shared_ptr 原物交 onTX（谁用谁判空：用 conn 组包的自己判，不用的压根不碰）；
    // 连接与否是 connSend 的裁决（它判空 + 喊话 + 给结果），本口只当二传。
    bool send(const QByteArray &payload) const
    {
        const auto conn = conn_.load().lock();  // promote 一次，两处共用
        const TXRuling r = onTX(payload, conn); // 传 shared_ptr 原物（不解引用）
        switch (r.act)
        {
        case TXRuling::Drop:
            return false;
        case TXRuling::Encode:
            return connSend(conn, r.payload); // connSend 判空 + 喊话 + 给结果
        }
        return false;
    }

protected:
    // QThread 析构前必须 join。**join 归具体类的析构**（对象完整期调 stop()——那时四原语还
    // 在，promote 得到句柄、connBreak 打得断阻塞循环）。
    // 本口的 wait() **不是兜底**，别当它是网：走到这里派生部分已亡，connBreak 是纯虚、按不
    // 到，停机门铃 release 也打不断阻塞中的 connLoop——具体类真漏写 stop()，这里做什么都无
    // 济于事，只会从 purecall 崩变成**永久挂死**。留 wait() 仅为"已 stop 则瞬回"这一正常路
    // 提供形式完整性（QThread 析构前未 join 是 UB）。纪律靠具体类，不靠此处。
    ~Handle() override { wait(); }

    // [worker 发射语境] 连接态虚信号：本层纯虚声明发射点，具体类 `signals: void
    // connectionChanged(bool) override;` 交 moc 兑现发射体——run 虚派发即发射
    // （AutoConnection 对主线程接收方自动 queued）。重连成功/断开如实上报；首连失败不发。
    // bool-only：参数不随信号走。
    virtual void connectionChanged(bool connected) = 0;

    // 连接参数 = 休眠种子，只有 run() / start() 被允许碰它（QThread 的 run() 签名塞不进
    // 参数——params_ 就是把参数走私进 run() 的唯一通道，不是通用状态仓库）：
    //   · 写者 = start [主]（门卫保证改动期 worker 未启动）；
    //   · 读者 = run [worker]（connOpen(params_) 一次，配置拷进 ConnT——此后活状态全在 conn）；
    //   · 比较键 = start（params_ != params 判要不要重连）——必须是不漂移的原件：学习类
    //     活值（如 ARP 学到的对端 MAC）绝不写回，否则重连判据被污染。
    // policy（onRX/onTX）不碰 params_——它们取材于 conn。故本成员**私有**（读写者恒是本层
    // 的 start / run 二人，派生类一次都不碰；protected 只放 const 数据）。

    const DeviceLog &log_; // 连接过程消息出口 = 本台设备的日志（子类实时反馈的合法出口：const 数据；post 跨线程安全）

private:
    ParamT params_;
    // [worker] 连接的建/毁全在本函数（L 门 = 栈上强引用 h，连接寿命即变量作用域）。
    // 首连是序幕折不进环（失败出口无"断开"尾、不发信号）；上架先于发射（装饰槽激活时
    // isOpen 必真）；放强引用即下架（conn_ 弱引用自然失效，不显式清），且**下架先于告知**
    // ——于是"告知连上 ⇒ isOpen 真、告知断开 ⇒ isOpen 假"两头对称，上层现问即得真值。
    // 上架/告知各归一处：conn_.store(h) 只在 L 门口一处（每轮含首轮、先于验票）；
    // connectionChanged(true) 只在循环外一次（首连告知）——重连不对外声张，否则上层一收
    // 断连即撤任务，重连遂失义。
    void run() final
    {
        auto h = connOpen(params_); // 强引用唯一持有者（拆解知识在删除器里，随 connOpen 而来）
        if (!h)
        {
            log_.post("设备连接失败");
            return;
        }
        connectionChanged(true); // 只此一次、只在循环外（首连告知，重连不发）
        log_.post("设备连接成功");

        for (int i = 1;; ++i)
        {
            if (h) // L 门：这轮有无连接可跑（无 = 上轮重建失败，直接再等再连）
            {
                conn_.store(h); // 上架先于验票（每轮含首轮）：与 stop 的"放票 → 促断"交叉
                                // 互补，悬死不可能（见 stopGate_ 注）
                if (stopGate_.tryAcquire())
                    break;
                const bool clean = connLoop(h, dispatch_); // 传 h 原物，不 *h（调用点零解引用）
                h.reset(); // 放强引用即下架：删除器拆资源（残留句柄必先关、新连接方可能成；
                           // 在飞 promote 者续命至用毕）
                if (clean)
                    break;
            }
            log_.post(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            h = connOpen(params_); // 环尾重建：失败不弃——下轮 L 门跳过，再等再试
        }
        // **先下架再告知**（2026-09-21）：收口的 reset 原先排在告知之后，于是"用户点断开"那条
        // 路（验票 break，句柄仍在）发出 connectionChanged(false) 时 isOpen 还是真的。
        // 上层如今把连接态做成**现问**（DeviceBase::status 收到事件就问 isOpen），那一拍的真假
        // 便成了正确性问题，不再只是个先后。调成与首连对称：上架先于发射、下架先于告知。
        h.reset(); // 验票 break 路径句柄仍在，在此放（其余路径已 reset，幂等）
        log_.post("设备连接断开");
        connectionChanged(false);
    }

    // ══ 句柄控制层（conn 前缀四口，私有纯虚——机制面：与 C 库句柄打交道，不懂协议）══
    // 形参形制按语义分：connLoop 收的 conn 由 L 门担保非空（消费端自解、不判空——给必
    // 非空的东西加判空 = 把 bug 藏进 else 支）；connBreak / connSend 任意时刻可调、语义
    // 上真能为空——判空归原语。

    // 真连接：产句柄（拆解知识唯一住删除器——单资源直入 shared_ptr，多件连接级状态则
    // 聚合纯数据小类；新连接新对象，无复位纪律）。失败自清结构化：句柄一到手即交删除器
    // 接管，失败路径 return 空即自清。[worker]
    [[nodiscard]] virtual std::shared_ptr<ConnT> connOpen(const ParamT &params) = 0;
    // 阻塞收循环：按值收 shared_ptr 即自持强引用跨整个阻塞期。sink 收 (conn, bytes)——
    // C 回调族（pcap_loop / SerialConn::loop 只吃字节-only 回调）在实现里绑 feed 桥补齐
    // conn；sink 返 true = 本帧裁定断连（exit）→ 本口须自断（pcap_breakloop /
    // SerialConn::breakLoop），令自己收 clean。返回 true = 促断退出（clean，不重连——
    // connBreak 外断或 exit 自断皆归此）、false = I/O 错（断线，走重连）。[worker]
    [[nodiscard]] virtual bool connLoop(std::shared_ptr<ConnT> conn, Sink sink) = 0;
    // 打断 connLoop（判空归此——空 = 未连接 no-op；打给未跑的句柄须安全）。[任意线程]
    virtual void connBreak(std::shared_ptr<ConnT> h) const = 0;
    // 原始发送（判空归此——空 = 未连接，喊话 + 返 false；与 connLoop 的并发安全由具体
    // 协议自证）。[任意线程]
    [[nodiscard]] virtual bool connSend(std::shared_ptr<ConnT> h, const QByteArray &data) const = 0;

    // ══ 协议决策层（RX/TX 两口，私有纯虚——政策面：懂协议，不碰句柄；裁决归派生类、
    //    动作归本层）══
    // 两口皆收 shared_ptr 原物（谁用谁解）、判空不同：onRX 的 conn 因果必非空（句柄先于
    // loop 先于 dispatch）故不判；onTX 任意时刻可调、conn 真能为空，用 conn 组包的自己判
    // （Pcap），不用的压根不碰（Serial）。取材与运行态全在 conn，policy 不读 params_。
    // `at` = 这一口料的到料时刻（网口：内核盖的章；串口：本次 read 返回那一刻）。**两族在此分叉**：
    // pcap 一口即一包，原样填进 RXRuling；串口一口是字节流碎片，要由成帧逻辑决定哪一口的时刻算数。
    [[nodiscard]] virtual RXRuling onRX(const QByteArray &raw, RxTime at, std::shared_ptr<ConnT> conn) = 0;
    [[nodiscard]] virtual TXRuling onTX(const QByteArray &payload, std::shared_ptr<ConnT> conn) const = 0;

    // [worker] 裁决派发闭包本体（签名 = Sink；run 交 connLoop、回调时补上 conn）：
    //   · Decode：产物同步上抛（视图安全——寿命 = 本递交链，下游落账即深拷）；
    //   · Reject：回发帧 worker 当场直发（connSend 系 [任意线程] 原语且不碰可变成员；
    //     尽力而为，弃值即申告）；
    //   · Drop：无动作；
    //   · exit：返 true 让 connLoop 自断收 clean（连接层断连、不碰 run 收尾）。与 act
    //     正交：可 Decode/Reject/Drop 之后仍 return true。
    const Sink dispatch_ = [this](std::shared_ptr<ConnT> conn, const QByteArray &raw, const RxTime at) -> bool
    {
        const RXRuling r = onRX(raw, at, conn); // conn 由 connLoop 传入（worker 的可靠句柄）
        switch (r.act)
        {
        case RXRuling::Decode:
            onData_(r.payload, r.at);
            break;
        case RXRuling::Reject:
            (void)connSend(conn, r.payload); // worker 直发——回发尽力而为，弃值即申告
            break;
        case RXRuling::Drop:
            break;
        }
        return r.exit; // true = 断连 → connLoop 自断（clean 收尾）
    };

    // [worker 内调，ctor 定] 上抛出口（Device 传入）：Decode 动作的唯一消费点。
    const DataCallback onData_;

    // [主 release / worker tryAcquire] 停机门铃，全协议四站自包（私有——协议靠结构不靠
    // 约定）：stop 放票 / run 环头零超时验票（堵建连窗口）/ run 间隙 tryAcquire(1,1000)
    // 可叫醒睡眠 / stop 尾闾清票。QSemaphore 空放安全（计数器即防丢失机制）。
    mutable QSemaphore stopGate_;

    // [worker 上下架 / 任意线程 promote] 连接句柄观测口（weak 不延寿——状态即句柄寿命
    // 本身；强引用唯一在 run 栈）。
    std::atomic<std::weak_ptr<ConnT>> conn_;
};

// ── 契约钉扣（通用模式：契约基类 + 模板值持有 + derived_from 约束）：HandleT 必须公开
//    继承自其申告的 Handle<ParamType, ConnType>——基类是给开发者看的契约，钉扣把声明
//    意图钉在模板口（消费者 = Device<HandleT, ...>）。
template <typename H>
concept HandleLike = std::derived_from<H, Handle<typename H::ParamType, typename H::ConnType>>;
