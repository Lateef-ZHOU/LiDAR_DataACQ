#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <QByteArray>
#include <QObject>
#include <QSemaphore>
#include <QString>
#include <QThread>
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — 字节出口词汇（lambda 类型擦除，**字节-only**）
//
// 两岗（2026-07-18 收窄：RX 派发口升为 conn-aware 的 `Handle::Sink`，见其注）：
//   · **onData_**——Device 注入的上抛出口（Decode 动作的唯一消费点）；
//   · **connLoop 里的 C 桥 feed**——把 conn 绑进字节流，喂 pcap_loop / SerialConn::loop 那种
//     字节-only 的 C 回调（onPacket/onChunk 保持字节-only，conn 随 feed 的捕获走到 Sink）。
// RX 通路：connLoop 每收一段字节 →（C 桥 feed 补上 conn）→ `Handle::Sink`（= dispatch_）→ onRX
// 裁决 → Decode 产物经 onData_ → Device 站点 → 官邸 onRX 判齐。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// （原交付帧词汇 FramePtr = shared_ptr<const QByteArray> 已处决 [三十五裁，用户重大决定：
//   "QByteArray 我们不再套用指针，但是加 const 修饰，避免写时复制操作"]——QByteArray 本身即
//   隐式共享 [COW]，暂认作安全可拷贝值类：管线/协程词汇直接裸拼 QByteArray，const 封 detach，
//   空帧 [isEmpty] 顶替 null 表"未齐/取消"。指针壳一层不留 [两态持有面：值类禁套]。）

// ============================================================
// RXRuling — RX 裁决结果（四十一续裁决器复活：**没有新增类层次**——裁决函数写在基类、
// 子类只裁决，基类按裁决结果做标准动作，"算是加强了 NVI 思想"[用户]）
//
// 三值 + Exit 标志位（用户定形；原 Access→Accept→**Decode**——"Accept 有着解析的含义"：
// 接受一帧的实质是解码出上抛产物，名字随实质走）。**每裁决恰一产物、每进料恰一裁决**
// （"目前可以认只有单包需要发送"[用户]——Serial 成帧余帧留缓冲，随下次进料消化）：
//   · Decode：本帧已解码——payload = 解析产物，基类经 onData_ 同步上抛（视图安全：寿命
//     = 本递交链）；
//   · Reject：不上抛、回发响应——payload = 回发帧（worker 当场经 connSend 直发 [2026-07-18
//     十六裁：connSend 本就 [任意线程] 原语且不碰 Handle 可变成员，原"投递主线程发送"的绕行
//     删；同步消费即毕，寿命 = 本递交链与 Decode 同，"必须自持"随异步投递一并消亡——TX 帧族
//     构造即报文照旧自足]），对位 netfilter 的 REJECT（丢弃但给回应——
//     ARP 被问作答即此形态；学习毕补发挂起报文亦借此口出线 [四十四修正案："把动作标准
//     化，就是为了避免自己 send"[用户]——派生类零自发送]）；
//   · Drop：静默丢弃（不认识的种类 / 纯副作用支 [如 ARP 学习] / 半帧未齐 / 垫底）。
//   · exit（正交附带）：本帧裁定断开连接——dispatch_ 把它作返回值交 connLoop，
//     connLoop 见 true 即自断收 clean（十五裁·再结：返回值驱动，原"投递主线程
//     stop()"的出口转内销删）。预留形制：三族现无产出点。
// ============================================================
struct RXRuling
{
    enum Act
    {
        Decode, // 解码上抛（payload = 产物帧）
        Reject, // 回发响应（payload = 回发帧，自持纪律）
        Drop    // 静默丢弃
    };

    Act act = Drop;
    bool exit = false;
    QByteArray payload;
};

// ============================================================
// TXRuling — TX 裁决结果（四十一续修正案二：发送端对称裁决——"仍然是基类主持裁决，
// 派生类决定裁决结果"[用户]；四十六修五 Tx→TX 统一大小写，对齐 RXRuling）
//
// 两值 + ok 位（用户定形）：
//   · Encode（对称 RX 的 Decode）：payload = 组好信封的完整帧——基类经 connSend 下行，
//     send 返回值 = 实发结果；
//   · Drop：拒发（组不出合法帧——如词长非法；喊话随判断走，裁决体内自呈。**未连接
//     不归裁决口判**[四十四续]——判空与喊话在 connSend [谁解引用谁判空]；Pcap 身份不
//     全也已不 Drop——缓存 + 探测走 Encode 支）——send 返回值 = ok 位（false = 报败；
//     true = 申告性吞帧不算错，预留）。
//   默认 {Drop, false} = 拒发报败（安全缺省）。
// ============================================================
struct TXRuling
{
    enum Act
    {
        Encode, // 编码下行（payload = 信封成品帧）
        Drop    // 拒发
    };

    Act act = Drop;
    bool ok = false;
    QByteArray payload;
};

// ============================================================
// HandleBase.h — 协议栈**单模板根**（文件名对仗 DeviceBase.h：文件名表达"Handle 族的
// 基类住这儿"，类名是 Handle<>——四十六修四定名 [用户]）
//
//   Handle<ParamT, ConnT>（QThread 直系模板单根：会话机件 [start/stop/run 重连环形/
//     门铃全协议私有/句柄观测] + 型化 [params_/ConnT] + 协议件 [双向裁决器/上抛出口]
//     + 虚信号发射点）
//     ← PcapHandle / SerialHandle（具体：Q_OBJECT + signals:
//        connectionChanged override [moc 兑现发射体] + 四原语 + 两裁决；现两族皆零联动
//        零自连 [Pcap 种子已改 connOpen 拷入]。原第三族 SleepHandle 随 Sleep 伪设备
//        整族退役 [二十四裁——沉降等待改协程 SleepAwaiter]）
//
// ── 派生类实现面 = 两族六口（四十六修五定名，用户裁）────
//   · **句柄控制层（conn 前缀）**：connOpen / connLoop / connBreak / connSend——一族
//     四口全与句柄打交道（产/跑/断/发），前缀即族名。原 sendRaw 的 Raw 后缀随之退休
//     （四十三续改名只为避开与公共 send 的同名遮蔽——conn 前缀后不同名，理由消失）。
//   · **协议决策层（RX/TX）**：onRX / onTX——收发两向的裁决口，与 RXRuling / TXRuling
//     词汇对仗（原 onSink/onSend：Sink/Send 方向感弱、Send 与公共 send 撞词）。
//     （2026-07-17：**RXRuling/TXRuling 现在只剩本层用**——Device 官邸层曾同采，后经用户裁
//      退回：那层的裁决其实只有"齐/未齐"一问，onRX 改返成品帧 [今 QByteArray 裸值——三十五裁]、onTX 整个删。本层不同——
//      ARP 要 Reject、断连要 exit，四值裁决在这里是真需要的。同名不再对称，但本就分属两条链。）
//   分层判据：句柄层是**机制**（与 C 库句柄打交道，不懂协议）、决策层是**政策**（懂
//   协议，不碰句柄）——两族名字分开，一眼可辨某口属于哪一层。
//
// ── 非模板基类之死（四十六修三）────
// 修二曾以"真信号必须住非模板类"为由保留非模板基类——用户驳回："模板信号早就有解决
// 办法：虚派发啊，让子类 signals: ... override"（三十五续范式三次复辟）：模板层纯虚
// 声明发射点、具体类 `signals: ... override` 交 moc 兑现发射体、run 虚派发即发射。
// 非模板基类死后连锁红利：**shared_ptr<void> 抹平与 void↔ConnT 转铸桥全灭**（run/conn_
// 直接带型），机件/型化/协议一类收口——"弱分层存在理由 = 代码量"判据下，会话侧连两层
// 都不配。代价 = 具体类 Q_OBJECT + 一行 override 声明（moc 兑现税，划算 [用户裁]）。
//
// ── 字节通路的终极根治（四十六修四 + 修五，用户裁）────
// "loop 函数加参数，做最后一次收紧——就把 dispatch 作为 lambda 丢给 loop 就行，dispatch
// 本身 private 化"：四十六续的病灶诊断（"dispatch 和 loop 的关系竟然是靠子类联系起来
// 的"）在此收官——**字节出口不再摆在 protected 等 loop 自觉调用，而是基类 run 亲手塞进
// connLoop 手里**（sink 形参）。同门铃降私有一脉：协议靠结构不靠约定。
// **dispatch_ 即闭包本体**（修五："dispatch 自己就写成 lambda，避免被 lambda 包装成薄转发"
// [用户]——成员闭包，run 直接交 connLoop 当 sink）。**2026-07-18 修订**：onRX 要 conn，但
// dispatch_ **不从捕获的裸指针取 conn**（曾试 run 现造 `[this,c=h.get()](raw){dispatch(*c,raw)}`
// 绑 conn——捕裸指针 + 解引用是埋雷 [用户裁]），而是**每包现 promote 成员 conn_**、一如
// Device::dispatch_ 每包 run_.load()。红利不变：C 回调的 user 指针装 &sink——**静态回调与对象
// 解耦**（不回译 this，只触达它真正需要的那个出口）。
//
// ── 调用点不替下游解引用（四十六修四 → 2026-07-18 全栈裁修订，用户裁）────
// "解引用要检查！！！"——原 loop 实现 `pcap_loop(h.get(), ...)` 靠"run 的 L 门保证过"这种
// **推理**放行无检查解引用（与 params_ 的挂账同病）。四十六修四曾以"形参类型即机制"根治：
// connLoop 收 `ConnT&`、run 作为持有者解一次 `*h` 交出去。**2026-07-18 用户翻案**（"不要解
// 引用……检查下其他地方，全部改掉"）：**调用点一律不替下游解引用**——connLoop 改收
// `shared_ptr<ConnT>`，run 传 `h` 原物、`*h` 消亡；**解引用挪进消费者**（connLoop 解自己收的
// `conn->`）。判空**不跟着挪**：conn 由 L 门担保非空 ⇒ 消费者零判空（给必非空的东西加判空 =
// 把 bug 藏进 else 支 [十二裁修正案 ③]）——**挪的是解引用、不是判空**。connBreak/connSend/
// onTX 仍收 shared_ptr **并判空**——**语义上真能为空**（任意线程、任意时刻可调，未连接即空）：
// nullability 定判空、"谁用谁解"定解引用归属，两条正交。
//
// ── 门铃协议（四十六修正案 + 修二定形，全站私有自包）────
// stop 放票 / run 环头零超时验票（堵建连窗口）/ run 间隙 tryAcquire(1,1000)（可叫醒
// 睡眠）/ stop 尾闾清票（自放自清——放票的只有 stop 自己 [四十五修正案后 connBreak
// 不放票]，wait 返回即线程已死无并发验票，票账离开 stop 恒为零，起跑前无票可清）。
// "放一个 stopGate_ 在 protected 域下，人家就会乖乖用了？"[用户]——协议靠结构不靠约定。
//
// ── 连接生命周期（既有定案照旧）────
//   · **对象生灭 ≠ 连接生灭**——连接资源是可再生内部资源（connOpen 建 / 断线重建）；
//   · **句柄即状态**（三十三续）——资源句柄 shared_ptr，**拆解知识唯一住删除器**
//     （四十五续 + 修正案定形：单资源直入 shared_ptr [pcap_t 注入 &pcap_close]；多件
//     连接级状态与资源**同生共死**则聚合纯数据小类、拆解住注入删除器不住析构
//     [SerialConn{port, break_} 注入 SerialConn::close；修二升格 pcap 形制 C 门面]；
//     自家类型默认删除器即拆解 [原 SleepConn 判例，族已退役]），atomic<weak_ptr<ConnT>> 观测，**强引用
//     唯一住 run 栈**（连接寿命 = 栈变量作用域）。promote 保活 [任意线程]：未连接
//     promote 空 = 拒发/no-op（**promote 归用点**——四十六修五 doSend 皮删：一行 promote
//     样板不值一层皮，send 自 `conn_.load().lock()` 现取 [dispatch 侧已改 connLoop 参传
//     （十五裁），Reject 直发亦不再 promote（十六裁）]）；断线
//     下架次序 = 先 store({}) 降观测再 reset 放强引用（在飞 promote 者续命至用毕）。
//     连接真值 = 句柄在架（isOpen = weak 非过期判）；"新连接新句柄对象"使 open 复位点
//     纪律结构性消亡；
//   · 环形定案（展开法论证不变）：周期相位恒序 [L? → W → C?]，停机门铃票务/交叉互补/
//     可叫醒间隙全套照旧（stop = release 票 + 促断，两序必中其一）。
//
// ── 两层连接分离 ────
// 协议栈连接（本文件）/ Device 运行是两个独立状态。断线重连是本层内政（**对上透明**
// ——Device 状态不动，数据断流由设备层看门狗超时兜底取消）。
//
// ── NVI 纪律 ────
// 两族六口全私有虚。connOpen 失败**自清已结构化**（四十五续）：句柄一到手即交删除器
// 接管——失败路径 return 空即自清（返回空前资源必已释放；手拷贝拆解代码禁绝，run 环形
// 不替失败的 connOpen 收拾）。
//
// ── 析构纪律 ────
// 具体类析构必须 `stop()`（对象完整期 join——dispatch 方法调纯虚 onRX，join 前对象必须
// 完整否则 purecall；join 后残余 queued 信号随 QObject 析构自清）。
// ============================================================
template <typename ParamT, typename ConnT>
class Handle : public QThread
{
public:
    using ParamType = ParamT;
    using ConnType = ConnT;
    // Sink — 本层 RX 字节口（**conn-aware**）：connLoop 每收一段字节即 `sink(conn, bytes)`。conn 由
    //   connLoop **自己的 conn 形参**带来（2026-07-18 用户裁："loop 有 h 参数，回调时直接传给
    //   dispatch"）——**worker 全程有 run 经 connLoop 交下的可靠句柄，无须 promote conn_**（那个
    //   atomic<weak> 是给主线程 send/isOpen 观测用的）。区别于 DataCallback（字节-only：onData_ 上抛
    //   + connLoop 内 C 桥 feed）。**返 bool = 本帧是否裁定断连（exit）**（2026-07-18：exit 改返回值
    //   驱动——connLoop 见 true 即自断（收 clean），不再"出口转内销" invokeMethod(stop())）。
    using Sink = std::function<bool(std::shared_ptr<ConnT>, const QByteArray &)>;
    Q_DISABLE_COPY(Handle)

    // 构造公开（本类抽象性由纯虚担保，不靠域拦——**继承构造函数的可访问性取决于基类中
    // 的访问级**，具体类 using 继承本签名 [P0136]）：statusBar = 连接过程消息出口
    // （showMessage 为信号，跨线程安全）；onData = 上层（Device）传入的上抛出口
    // （Decode 动作的唯一消费点）。联动接线不在此（四十六修三属地化——需要联动的具体类
    // 自连自家信号，本层不知具体类型无从取 PMF）。
    Handle(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData))
    {
    }

    // [主] 连接/重连启动：参数变了 → 拆掉旧连接（stop——票账自清见其注，起跑前无票可清）
    // 再重启；线程跑动期（含重连间隙）再点 = no-op（门卫：params_ 归 worker 独占读，
    // 主线程不得写——用户稍后再点即可）。返回"参数是否被收下"（门卫拒收 = false——
    // 调用方的诚实反馈）。
    bool start(const ParamType &params)
    {
        if (isOpen() && params_ != params)
            stop();
        if (isRunning())
            return false;
        params_ = params; // 门卫已过：线程未跑，写安全（线程模型见成员注）
        QThread::start();
        return true;
    }

    // [主] 断开：停机票（叫醒重连间隙的可叫醒睡眠）+ 促断（promote 原物转交打断 loop
    // ——判空归原语：空 = 未连接 no-op）+ join + **尾闾清票**（四十六修二：放票的只有
    // 本函数，线程已死无并发验票——自放自清，票账离开本函数恒为零）。幂等。
    void stop()
    {
        stopGate_.release();
        connBreak(conn_.load().lock());
        wait();
        stopGate_.tryAcquire(stopGate_.available());
    }

    // [任意线程] 连接真值 = 句柄在架（run 环形上下架；weak 过期即断——与 Device 的
    // onPreLock 同构"数据在架即状态"；本口即协议层激活真值）。
    [[nodiscard]] bool isOpen() const { return !conn_.load().expired(); }

    // [主] TX 口（四口之 send——基类主持裁决动作 [四十一续修正案二 TX 裁决器]，政策裁决
    // 归派生类 onTX）：Encode = 信封成品经 connSend 下行；Drop = 拒发，返回 ok 位。
    // **本口不判空、不解引用**（2026-07-18 用户裁"不要传解引用，也不要帮忙判断能不能发数据，
    // 最后的 connSend 会给我们结果"）：promote 一次即把 **shared_ptr 原物**交 onTX（谁用谁判断
    // ——用 conn 组包的 onTX 自己判空；不用 conn 的 Serial 压根不碰）。连接与否是 connSend
    // 的裁决（它判空 + 喊话 + 给结果），本口只当二传，不抢它的活。
    bool send(const QByteArray &payload) const
    {
        const auto conn = conn_.load().lock();  // promote 一次，两处共用
        const TXRuling r = onTX(payload, conn); // 传 shared_ptr 原物（不解引用）
        switch (r.act)
        {
        case TXRuling::Drop:
            return r.ok;
        case TXRuling::Encode:
            return r.ok && connSend(conn, r.payload); // connSend 判空 + 喊话 + 给结果
        }
        return false;
    }

protected:
    // 析构纪律：QThread 析构前必须 join，但基类析构期虚函数已退化——**stop() 由具体类
    // 的析构调**（对象完整期）；此处 wait 只是兜底（已停则瞬回）。
    ~Handle() override { wait(); }

    // [worker 发射语境] 连接态**虚信号**（三十五续范式三次复辟——"模板信号早就有解决
    // 办法：虚派发"[用户]）：本层纯虚声明发射点，具体类 `signals: void
    // connectionChanged(bool) override;` 交 moc 兑现发射体——run 虚派发即发射
    // （AutoConnection 对主线程接收方自动 queued）。重连成功/断开都如实上报；首连失败
    // **不发**（用户裁"不是很有用"——状态栏消息足矣）。bool-only：参数不随信号走
    // （政策取材于 conn，UI 装饰取自家表单现值）。消费者 = UI 装饰（Dock 直连具体
    // 类 PMF）；属地联动现全族无（Pcap 种子已改 connOpen 拷入 [2026-07-18]，Serial 从来零接线）。
    virtual void connectionChanged(bool connected) = 0;

    // **连接参数 = 休眠种子，只有 run() / start() 被允许碰它**（2026-07-18 用户裁：
    // "params_ 的存在一开始就是为了妥协 run() 函数不能带参数而存在的，我们忘了这个语义、
    // 一直没有遵循；原则上有且只有 run() 函数被允许访问 params_，我们应该认为 params_ 是不
    // 存在的"）。QThread 的 `run()` 签名是 `void()`、塞不进参数——params_ 就是把参数走私进
    // run() 的那条唯一通道，仅此而已。它**不是通用状态仓库**：
    //   · **写者 = start [主]**（门卫保证改动期 worker 未启动）；
    //   · **读者 = run [worker]**（`connOpen(params_)` 一次，把 policy 要的那份配置**拷进
    //     ConnT**——此后连接的活状态全在 conn 里，见各具体 ConnT）；
    //   · **比较键 = start**（`params_ != params` 判要不要重连）——故它必须是**不漂移的原件**：
    //     学习类活值（如 ARP 学到的对端 MAC）绝不写回 params_，否则重连判据被污染。
    // **policy（onRX/onTX）从此不碰 params_**——它们收 ConnT&，取材于 conn。原"worker 直读
    // params_ 零投递"那套线程模型连同它的机制化挂账一起退场：conn 里的配置是构造期一次性
    // 拷入、此后不变（worker/main 读皆安全），运行态是 conn 里的原子槽（见具体 ConnT）。
    ParamT params_;

    const AppStatusBar &statusBar_; // 连接过程消息出口

private:
    // [worker] 连接的建/毁全在本函数（环形定案——L 门 = 栈上强引用 h，连接寿命即变量
    // 作用域）。首连是序幕折不进环（失败出口无"断开"尾、**不发信号**）；重连成功如实
    // 发 true（对上透明 ≠ 对 UI 隐瞒）。上架先于发射（联动/装饰槽激活时 isOpen 必真）；
    // **放强引用即下架**（2026-07-18 用户裁：conn_ 是弱引用，h.reset() 一放最后强引用即令其
    // 自然失效、观测者随之见断——配对的 conn_.store({}) 本就多余，删）。发射 = connectionChanged
    // 虚派发（moc 兑现体在具体类）。
    // **connLoop 两实参皆本函数亲手备好**（四十六修四/修五 → 2026-07-18 全栈裁）：conn = `h`
    // **原物传下去（不再 `*h`）**——调用点不替下游解引用，connLoop 按值收 shared_ptr 自持一份
    // 强引用跨阻塞期、自己解 `conn->`；dispatch_ = 字节入口闭包本体（塞到 connLoop 手里，不靠
    // 它自觉去调什么口）。**dispatch_ 里的 conn 由它自己每包 promote 成员 conn_ 取，不经本函数
    // 绑**（2026-07-18：曾试"run 现造 [this,c=h.get()](raw){dispatch(*c,raw)} 把 conn 绑进 sink"
    // ——捕获裸指针 h.get() + 解引用是埋雷 [用户]，遂退回成员闭包 + 每包现 promote，一如
    // Device::dispatch_ 每包 run_.load()）。
    //
    // **上架/告知各归一处**（2026-07-18 用户裁"函数体优化"，收敛旧版散在三处的 store/notify）：
    //   · conn_.store(h)          —— **只在 L 门口一处**（每轮含首轮、先于验票）；旧版散在
    //     循环前 + 环尾重建两处，删。
    //   · connectionChanged(true) —— **只在循环外一次**（首连告知）；循环内是"断线重连中"，
    //     重连不对外声张——否则上层一收断连即撤任务，重连遂失义 [用户]。环尾那处遂删。
    void run() final
    {
        auto h = connOpen(params_); // 强引用唯一持有者（拆解知识在删除器里，随 connOpen 而来）
        if (!h)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        connectionChanged(true); // 虚派发即发射——**只此一次、只在循环外**（首连告知，重连不发）
        statusBar_.showMessage("设备连接成功");

        for (int i = 1;; ++i)
        {
            if (h) // L 门：这轮有无连接可跑（无 = 上轮重建失败，直接再等再连）
            {
                conn_.store(h); // 上架先于验票（每轮含首轮）：与 stop 的"放票 → 促断"交叉
                                // 互补，悬死不可能（详见 stopGate_ 注释）
                if (stopGate_.tryAcquire())
                    break;
                const bool clean = connLoop(h, dispatch_); // 传 h 原物，不 *h（调用点零解引用）
                h.reset(); // 放强引用即下架：删除器拆资源（残留句柄必先关、新连接方可能成——
                           // 隐藏约束；在飞 promote 者续命至用毕）。conn_ 弱引用随之失效，不显式清
                if (clean)
                    break;
            }
            statusBar_.showMessage(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            h = connOpen(params_); // 环尾重建：失败不弃——下轮 L 门跳过，再等再试（上架归下轮
                                   // L 门口做、告知不做——重连不发 connectionChanged）
        }
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false);
        h.reset(); // 收口：验票 break 路径句柄仍在，在此放（clean/断线路径已 reset，幂等）。
        // conn_ 弱引用随最后强引用失效，无需显式清
    }

    // ══ 句柄控制层（conn 前缀四口，私有纯虚——具体类的机制实现面：与 C 库句柄打交道，
    //    不懂协议）══
    // **句柄形参形制按语义分**[四十六修四]：connLoop 收引用（连接期内必非空——类型即
    // 担保）、connBreak/connSend 收 promote 原物（任意时刻可调，语义上真能为空——判空/
    // 取裸指针全归使用端，本层零代劳，值传份额即保活）。
    //
    // 真连接：产句柄（**拆解知识唯一住删除器** [四十五续]——单资源直入 shared_ptr，
    // 连接级状态与资源同生共死则聚合纯数据小类 [修正案]；新连接新对象，连接级状态随
    // 旧句柄湮灭，无复位纪律）。失败**自清已结构化**：句柄一到手即交删除器接管，失败
    // 路径 return 空即自清。[worker]
    [[nodiscard]] virtual std::shared_ptr<ConnT> connOpen(const ParamT &params) = 0;
    // 阻塞收循环：**收 shared_ptr（2026-07-18 全栈裁：调用点不替下游解引用——run 传 h 原物、
    // 不 `*h`）**，按值收即自持一份强引用跨整个阻塞期（比借 run 栈的引用更稳，与 connBreak/
    // connSend 齐）；conn 由 run 的 L 门担保非空，本口解自己收的 `conn->`、**不写死检查兜底**
    // （给必非空的东西加判空 = 把 bug 藏进 else 支）。**sink 收 (conn, bytes)**（2026-07-18：本口
    // 有 conn，回调时直接把它交 sink——worker 全程有可靠句柄，dispatch 遂免掉 conn_ promote）。C
    // 回调族（pcap_loop / SerialConn::loop 只吃字节-only 回调）在实现里绑一个 **feed 桥**：feed 捕获
    // conn、把 (conn,bytes) 补齐后转 sink。**sink 返 true = 本帧裁
    // 定断连（exit）→ 本口须自断**（2026-07-18：feed 见 true 即触发各自的断循环机件——pcap_breakloop
    // / SerialConn::breakLoop，令本口收 clean）。本口返回 true = 促断退出（clean，
    // 不重连——connBreak 外断 或 exit 自断皆归此）、false = I/O 错（断线，走重连）。[worker]
    [[nodiscard]] virtual bool connLoop(std::shared_ptr<ConnT> conn, Sink sink) = 0;
    // 打断 connLoop（判空归此——空 = 未连接 no-op；打给未跑的句柄须安全）。[任意线程]
    virtual void connBreak(std::shared_ptr<ConnT> h) const = 0;
    // 原始发送（判空归此——空 = 未连接，喊话 + 返 false；与 connLoop 的并发安全由具体
    // 协议自证）。四十六修五改名（sendRaw→connSend：Raw 后缀退休——它当初只为避开与
    // 公共 send 的同名遮蔽 [四十三续]，conn 前缀后不同名，理由消失）。[任意线程]
    [[nodiscard]] virtual bool connSend(std::shared_ptr<ConnT> h, const QByteArray &data) const = 0;

    // ══ 协议决策层（RX/TX 两口，私有纯虚——具体类的政策实现面：懂协议，不碰句柄；
    //    裁决归派生类、动作归本层 [四十一续]。原三裁决之联动纯虚随属地化消亡 [修三]）══
    // **两口皆收 `std::shared_ptr<ConnT>`**（2026-07-18 全栈裁"调用点不替下游解引用"；此前 onRX
    //   收 `ConnT&` 系十二裁修正案"必非空即引用"，本裁翻案——**解引用归属改由"谁用谁解"定**）：
    //   · **onRX**——dispatch_ 每包 promote conn_ **直喂、不判空**（句柄先于 loop 先于 dispatch，conn
    //     因果必非空、非要求）；官邸收原物、解自己的 `conn->`，同样不判——非空是因果必然，判它即死兜底。
    //   · **onTX**——send 任意时刻可调，conn 语义上真能为空；send 不判空（"不要帮忙判断能不能发"
    //     [用户]），把原物交下来，**谁用谁判空**：用 conn 组包的 onTX 自己判（Pcap），不用的压根
    //     不碰（Serial）。与 connSend 同则。**两口形同、判空不同**：onRX 因果必非空故不判、
    //     onTX 真能空故判——nullability 定判空、"谁用谁解"定解引用归属，两条正交。
    //   取材（本机 MAC/IP、对端 IP、端口）与运行态（学到的对端 MAC、挂起报文）全在 conn 里，
    //   policy 不再读 params_。学习活值 worker 直接读写 conn 的原子槽——原 invokeMethod/
    //   BlockingQueued 阻塞交接连同环等死锁窗口一并消亡。
    [[nodiscard]] virtual RXRuling onRX(const QByteArray &raw, std::shared_ptr<ConnT> conn) = 0;
    [[nodiscard]] virtual TXRuling onTX(const QByteArray &payload, std::shared_ptr<ConnT> conn) const = 0;

    // [worker] 裁决派发**闭包本体**（成员闭包，对仗 Device::dispatch_）。**conn 由 connLoop 作参数
    //   传入、不再 promote conn_**（2026-07-18 用户裁："loop 函数有 h 参数，回调时直接传给 dispatch"）：
    //   背后是 Handle 的分工——`conn_.load().lock()` **是给主线程观测用的**（send/isOpen 跨线程），
    //   **worker 全程有 run 经 connLoop 交下的可靠原始句柄**，无须再 promote。故本闭包签名 = `Sink`
    //   （收 (conn, bytes)），run 把它交 connLoop、connLoop 回调时补上 conn。conn 因果必非空（句柄→
    //   loop→dispatch），onRX 收 shared_ptr 自解、本闭包不判空（≠ Device::dispatch_ 判 rs 是问"有无
    //   任务"、答真问题非防错）：
    //   · Decode：产物同步上抛（视图安全——寿命 = 本递交链，下游落账即深拷）；
    //   · Reject：回发帧 **worker 当场直发**（2026-07-18 十六裁删 invokeMethod：connSend 是
    //     [任意线程] 原语且不碰 Handle 可变成员 [Pcap sendpacket 与 loop 并发安全 / Serial
    //     全双工]，绕主线程纯付延迟；conn 就在手、同步调
    //     完即毕——载荷寿命 = 本递交链，与 Decode 同）。回发尽力而为：结果无人可报，弃值即申告；
    //   · Drop：无动作；
    //   · exit：**本帧裁定断连 → 返 true**（2026-07-18 用户裁"现在就改"）。**返回值驱动、connLoop
    //     自断**——不再 invokeMethod(stop()) 那条"出口转内销"（worker 发信号求主线程回来打断自己）：
    //     true 让 connLoop 收 clean → run 退重连环、自然收尾（连带 connectionChanged(false)、Device 清
    //     run/锁）。Handle 的 exit 是**连接层断连、不碰 run 收尾**，与 Device 曾删的 exit 不同（那个和
    //     判齐→finishRun 撞车才删）；exit 现三族无产出点，本路是**预留形制先铺好**（"真到那天要用反而
    //     会忘"[用户]）。exit 与 act 正交：可 Decode/Reject/Drop 之后仍 return true。
    const Sink dispatch_ = [this](std::shared_ptr<ConnT> conn, const QByteArray &raw) -> bool
    {
        const RXRuling r = onRX(raw, conn); // conn 由 connLoop 传入（worker 的可靠句柄，非 promote conn_）
        switch (r.act)
        {
        case RXRuling::Decode:
            onData_(r.payload);
            break;
        case RXRuling::Reject:
            (void)connSend(conn, r.payload); // [任意线程] 原语 worker 直发——回发尽力而为，弃值即申告
            break;
        case RXRuling::Drop:
            break;
        }
        return r.exit; // true = 断连 → connLoop 自断（clean 收尾，不再 invokeMethod stop）
    };

    // [worker 内调，ctor 定] 上抛出口（Device 传入）：Decode 动作的唯一消费点——上抛
    // 动作收归本层，派生类零触达。
    const DataCallback onData_;

    // [主 release / worker tryAcquire；**私有**] 停机门铃：**全协议四站自包**（stop 放票 /
    // run 环头零超时验票 [堵建连窗口] / run 间隙 tryAcquire(1,1000) [可叫醒睡眠，返回值
    // 即停机判据] / stop 尾闾清票 [自放自清]）——"放一个 stopGate_ 在 protected 域下，
    // 人家就会乖乖用了？"[用户]：协议靠结构不靠约定，producer 与 consumer 全收本类后
    // 降私有。QSemaphore 空放安全（无人等待票即入账不丢失——计数器即防丢失机制）。
    mutable QSemaphore stopGate_;

    // [worker 上下架 / 任意线程 promote] 连接句柄观测口（weak 不延寿——状态即句柄寿命
    // 本身，不设两份账；强引用唯一在 run 栈。带型直达——void 抹平随非模板基类死）。
    std::atomic<std::weak_ptr<ConnT>> conn_;
};
