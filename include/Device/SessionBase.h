#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <QByteArray>
#include <QSemaphore>
#include <QString>
#include <QThread>
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// 通路（四十三续 Session/Handle 合并后）：具体类 loop 收到字节直进本对象 dispatch（裁决
// 派发，HandleBase 层）→ Decode 产物经 onData_（Device 注入）→ Device 站点 → 官邸
// onSink 判齐。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// FramePtr — 交付帧词汇（协程成果 / 管线 (FramePtr, AcqMeta) 二元组的帧半边）。
// 判齐成品由官邸 onSink 返回、机制层 hop 时上抬 shared<const>。
using FramePtr = std::shared_ptr<const QByteArray>;

// ============================================================
// SessionBase.h — 会话层双层结构（对齐 DeviceBase.h 的 DeviceBase + DeviceCore 布局）
//
//   SessionBase（QThread 非模板：停机门铃 + **真信号 connectionChanged(bool)** + 促断纯虚）
//     ← Session<ParamT, ConnT>（模板：start 收参 + run 重连环形 + 连接句柄持有与观测口）
//       ← HandleBase<ParamT, ConnT>（协议扩展层，HandleBase.h——四十三续合并进本继承链）
//         ← PcapHandle / SerialHandle / SleepHandle（具体：四原语 + 三裁决——遗留接口全实现）
//
// ── Session/Handle 合并（四十三续，用户裁）────
// "HandleBase 已经没有状态了，状态全在 Handle 的派生类里，而且状态是和 Session 同步的
// ——Session 和 Handle 就可以合并了，这个合并和 DeviceCore 和 Device 的那种非常像：
// HandleBase 继承 SessionBase，主要是对功能做扩展，派生类再继承 HandleBase，实现它们
// 遗留下来的接口"。垂直分工小分层的第二例：Session = 连接件（生命周期/重连环形/句柄），
// HandleBase = 协议件（裁决器/联动/上抛），具体类 = 全部虚接口的实现体。合并清算：
//   · Handle 四口皮（start/stop/isStarted 转发）死——外界直达 Session 面（isStarted ⇔
//     isOpen 本就一个真值，皮税清零）；
//   · **携参虚信号 hack 二次退役**（三十五续正名复辟 → 四十三续随参数扁平死）：Handle
//     自持 params_ 死后信号不必携参——SessionBase 回归**真信号 connectionChanged(bool)**
//     （Q_OBJECT 复活；三十二续形态回归），具体类 signals: override 的 moc 兑现税全灭；
//   · Handle 政策取材 = **直读本对象 params_**（protected——运行期 worker 独占读、主线
//     程零写 [start 门卫]，任意线程读安全：ARPRequest 应答的 invokeMethod 阻塞查询税与
//     其环等死锁窗口一并消亡）；学习活值（Pcap deviceMAC_）是派生类属地状态，联动
//     true 时由 params_ 种子初始化——"状态和 Session 同步"；
//   · sink 闭包死（SessionBase ctor 单参化）——loop 收字节直调 dispatch（HandleBase
//     protected，层内直达）。
//
// ── 连接生命周期（既有定案照旧）────
//   · **对象生灭 ≠ 连接生灭**——连接资源是可再生内部资源（open 建 / 断线重建）；
//   · **句柄即状态**（三十三续）——资源句柄 shared_ptr（拆解知识 = 删除器），模板层
//     atomic<weak_ptr> 观测，**强引用唯一住 run 栈**（连接寿命 = 栈变量作用域）。
//     doSend/breakLoop [任意线程] promote 保活：未连接 promote 空 = 拒发/no-op；断线
//     下架次序 = 先 store({}) 降观测再 reset 放强引用（在飞 promote 者续命至用毕）。
//     连接真值 = 句柄在架（isOpen = weak 非过期判）；"新连接新句柄对象"使 open 复位点
//     纪律结构性消亡；
//   · 环形定案（展开法论证不变）：周期相位恒序 [L? → W → C?]，停机门铃三站票务/交叉
//     互补/可叫醒间隙全套照旧（stop = release 票 + breakLoop 促断，两序必中其一）。
//
// ── 三层→两层连接分离 ────
// Session 连接（含协议件）/ Device 运行是两个独立状态。断线重连是本层内政（**对上透明**
// ——Device 状态不动，数据断流由设备层看门狗超时兜底取消 [四十续内迁]）；联动内迁照旧
// （HandleBase 构造期自连 connectionChanged——连上派发联动虚，断线自停/重连自启）。
//
// ── NVI 纪律 ────
// 四原语全私有虚且**带句柄形参**（open 产句柄；loop/breakLoop/sendRaw 拿句柄干活）。
// 原语 sendRaw 改名（四十三续——原"公共皮与原语同名重载集"判例退役：合并后公共 send
// 是 HandleBase 裁决动作，同名会遮蔽跨层公共口、逼出两级 using 收编税，改名彻底解套）。
// open 失败**自清**纪律：返回空前资源必须已释放（run 环形不替失败的 open 收拾）。
// ============================================================
class SessionBase : public QThread
{
    Q_OBJECT // 真信号复活（四十三续：携参虚信号 hack 随参数扁平死——bool-only 回非模板层）

public:
    // [主] 断开：停机票（叫醒重连间隙的可叫醒睡眠）+ 促断（打断 loop）+ join。幂等——
    // 未跑时票空放入账（下次 start 起跑前清票），breakLoop 打给空句柄是 no-op（原语自判空）。
    void stop()
    {
        stopGate_.release();
        breakLoop();
        wait();
    }

    // [任意线程] 打断 loop（模板层实现 = promote + 原语；纯虚住本层只为 stop 的虚派发）。
    virtual void breakLoop() const = 0;

    // 构造公开（本类抽象性由 breakLoop 纯虚担保，不靠域拦——**继承构造函数的可访问性
    // 取决于基类中的访问级**，using 声明写在哪个域无关 [P0136]：整条链靠 using 继承本
    // 签名，protected 会连坐封死）：statusBar = 连接过程消息出口（showMessage 为信号，
    // 跨线程安全）。（onData 参数已随 sink 闭包死于四十三续——字节入口 = 本对象 dispatch。）
    explicit SessionBase(const AppStatusBar &statusBar) : statusBar_(statusBar) {}

signals:
    // 连接态真信号（worker 发，AutoConnection 对主线程接收方自动 queued）：重连成功/断开
    // 都如实上报——HandleBase 联动虚与 UI 装饰的依据。首连失败**不发**（用户裁"不是很
    // 有用"——状态栏消息足矣，无人处于"已连"错觉中）。bool-only：参数不随信号走（四十三
    // 续——政策取材直读本对象 params_，UI 装饰取自家表单现值）。
    void connectionChanged(bool connected);

protected:
    // 析构纪律：QThread 析构前必须 join，但基类析构期虚函数（breakLoop）已退化——
    // **stop() 由具体类的析构调**（对象完整期）；此处 wait 只是兜底（已停则瞬回）。
    ~SessionBase() override { wait(); }

    const AppStatusBar &statusBar_; // 连接过程消息出口
    // [主 release / worker tryAcquire] 停机门铃：QSemaphore 空放安全（无人等待票即入账
    // 不丢失——计数器即防丢失机制）；票务三站 = 环头零超时验票（堵建连窗口）+ 间隙
    // tryAcquire(1,1000)（可叫醒睡眠，返回值即停机判据）+ start 起跑前清票（防毒化）。
    mutable QSemaphore stopGate_;
};

// ============================================================
// Session<ParamT, ConnT> — 参数 + 连接句柄模板层：start 收参存参 + run 重连环形 + 句柄
// 持有与观测口（promote 样板全在此；模板第二参数四十三续 HandleT→ConnT 改名——Handle
// 词汇让位继承链上的协议层，本参数指的是连接资源句柄 [pcap_t / SerialConn / SleepConn]）
// ============================================================
template <typename ParamT, typename ConnT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;
    using ConnType = ConnT;

    // [主] 连接/重连启动：参数变了 → 拆掉旧连接（breakLoop 即 clean 退出，run 收尾）再
    // 重启；线程跑动期（含重连间隙）再点 = no-op（门卫：params_ 归 worker 独占读，主线程
    // 不得写——用户稍后再点即可）。返回"参数是否被收下"（门卫拒收 = false——调用方的
    // 诚实反馈）。
    bool start(const ParamType &params)
    {
        if (isOpen() && params_ != params)
        {
            breakLoop();
            wait();
        }
        if (isRunning())
            return false;
        params_ = params;
        // 清旧停机票（上次停机若由 breakLoop 生效，票未被间隙消费）：现值一次清光——
        // 门卫已保证线程未跑（无 worker 并发验票），读-清两步无竞态。
        stopGate_.tryAcquire(stopGate_.available());
        QThread::start();
        return true;
    }

    // [任意线程] 连接真值 = 句柄在架（run 环形上下架；weak 过期即断——与 Device 的
    // deviceIsOpen 同构"数据在架即状态"；四十三续合并后 isStarted 皮死，本口即协议层
    // 激活真值）。
    [[nodiscard]] bool isOpen() const { return !conn_.load().expired(); }

    // [任意线程] 打断 loop：promote 原物转交——判空/取裸指针全是使用端（原语）的动作，
    // 本层零代劳（空 = 未连接，原语 no-op）。
    void breakLoop() const final { breakLoop(conn_.load().lock()); }

protected:
    using SessionBase::SessionBase;

    // [任意线程] 原语直发（"已封好帧"的合法来源 = HandleBase 两动作 [Encode 支 / Reject
    // 支]，经 doSend 抵达）：promote 原物转交零代劳——判空与未连接喊话都归原语（**谁解
    // 引用谁判空**，喊话随判断走）；值传份额即保活。四十三续自 HandleBase::doSend 收编
    // 皮体（原 Session 公共 send 皮死——与裁决动作 send 同名遮蔽，改由本口一站直达）。
    bool doSend(const QByteArray &data) const { return sendRaw(conn_.load().lock(), data); }

    // [worker] 连接的建/毁全在本函数（环形定案——L 门 = 栈上强引用 h，连接寿命即变量
    // 作用域）。首连是序幕折不进环（失败出口无"断开"尾、**不发信号**）；重连成功如实
    // 发 true（对上透明 ≠ 对 UI 隐瞒）。上架先于发射（联动槽激活时 isOpen 必真）；下架
    // 先于放引用（观测一致，删除器随最后引用走）。信号 = SessionBase 真信号（四十三续
    // ——虚派发发射体死，emit 直发 bool）。
    void run() final
    {
        auto h = open(params_); // 强引用唯一持有者（拆解知识在删除器里，随 open 而来）
        if (!h)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        conn_.store(h);
        emit connectionChanged(true);
        statusBar_.showMessage("设备连接成功");

        for (int i = 1;; ++i)
        {
            if (h) // L 门：这轮有无连接可跑（无 = 上轮重建失败，直接再等再连）
            {
                // 零超时验票（上架已先于验票）：与 stop 的"放票 → 促断"交叉互补，悬死
                // 不可能（详见基类门铃注释）。
                if (stopGate_.tryAcquire())
                    break;
                const bool clean = loop(h);
                conn_.store({}); // 先下架（isOpen/doSend/breakLoop 即刻见断）……
                h.reset();       // ……再放强引用：删除器拆资源（在飞 promote 者续命至用毕）
                if (clean)
                    break;
            }
            statusBar_.showMessage(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            if ((h = open(params_))) // 环尾重建：失败不弃——下轮 L 门跳过，再等再试
            {
                conn_.store(h);
                emit connectionChanged(true);
            }
        }
        conn_.store({}); // 幂等（clean/断线路径已下架；验票 break 路径句柄仍在，在此收口）
        h.reset();
        statusBar_.showMessage("设备连接断开");
        emit connectionChanged(false);
    }

    // [主写（仅线程未跑时，start 门卫）/ 跑动期任意线程只读] 连接参数——protected 供
    // 协议层与具体类政策直读（四十三续合并红利：运行期零写多读，worker 裁决取材 [如
    // ARP 应答身份 hostMAC] 直读零投递——原 invokeMethod 阻塞查询税与其环等死锁窗口
    // 一并消亡）。断连期语义上是无效值——判 isOpen 而不清成员（判而不清 [用户案 a]：
    // 读口无写者纯读安全，run 尾闾清空反而制造写读竞态）。学习类活值**不写回本成员**
    // （原件不漂移——重连判据用原件；活值是派生类属地成员，联动时种子初始化）。
    ParamT params_;

private:
    // ── 四原语（私有虚 + 句柄形参；具体类 = "遗留接口"的实现体 [四十三续用户语]）。
    // 句柄以 **promote 原物（shared_ptr 值传）**递交：本层零判断零代劳——判空、取裸指针
    // （.get() 直传 C API）、取成员全是使用端的动作；值传份额即保活。──
    // 真连接：产句柄（shared_ptr 自带拆解删除器——新连接新对象，促断标志等连接级状态
    // 随旧句柄湮灭，无复位纪律）。失败**自清**：返回空前资源必须已释放。[worker]
    [[nodiscard]] virtual std::shared_ptr<ConnT> open(const ParamT &params) = 0;
    // 阻塞收循环（收到字节直调 dispatch——HandleBase 层裁决派发，四十三续 sink 闭包死）：
    // 返回 true = 促断退出（clean，不重连）、false = I/O 错（断线，走重连）。h 非空由
    // run 的 L 门业务判断担保（非代劳）。[worker]
    [[nodiscard]] virtual bool loop(std::shared_ptr<ConnT> h) = 0;
    // 打断 loop（判空归此——空 = 未连接 no-op；打给未 loop 的句柄须安全）。[任意线程]
    virtual void breakLoop(std::shared_ptr<ConnT> h) const = 0;
    // 原始发送（判空归此——空 = 未连接，喊话 + 返 false；与 loop 的并发安全由具体协议
    // 自证）。四十三续改名（原与公共 send 同名重载——判例退役，见头注释）。[任意线程]
    [[nodiscard]] virtual bool sendRaw(std::shared_ptr<ConnT> h, const QByteArray &data) const = 0;

    // [worker 上下架 / 任意线程 promote] 连接句柄观测口（weak 不延寿——状态即句柄寿命
    // 本身，不设两份账；强引用唯一在 run 栈。四十三续 handle_→conn_ 改名随模板参数）。
    std::atomic<std::weak_ptr<ConnT>> conn_;
};
