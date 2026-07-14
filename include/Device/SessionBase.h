#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QSemaphore>
#include <QString>
#include <QThread>
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — 数据上行回调（lambda 类型擦除，对象携带在闭包里）
//
// 三层通路（2026-07-14 Session 持久化收官）：Session 的 loop 收到字节经本回调上抛——
// 具体 Handle 构造期注入的 sink 闭包（绑其私有处理函数——三十七续，激活门随 Handle
// 无状态化消亡）→ 政策消化 → Handle 的 onData_（Device 注入）→ Device 站点 → 官邸
// onSink 判齐。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// FramePtr — 交付帧词汇（协程成果 / 管线 (FramePtr, AcqMeta) 二元组的帧半边）。
// 判齐成品由官邸 onSink 返回、机制层 hop 时上抬 shared<const>。
using FramePtr = std::shared_ptr<const QByteArray>;

// ============================================================
// SessionBase.h — 会话层双层结构（对齐 DeviceBase.h 的 DeviceBase + Device<H,M> 布局）
//
//   SessionBase（QThread 非模板：停机门铃 + 真信号 + 促断纯虚）
//     ← Session<ParamT, HandleT>（模板：start 收参 + run 重连环形 + 句柄持有与观测口 isOpen/send/breakLoop）
//       ← PcapSession / SerialSession / SleepSession（具体：四原语 open/loop/breakLoop/send——纯协议动作）
//
// ── Session 持久化（2026-07-14 用户裁"设备连接和失败重连应当下放给 Session"）────
// 本层是 QSerialPort 时期的遗留（弥补串口/网口事件模型差异），串口(libserialport)与
// 网口(pcap)同步阻塞模型对齐后，原"纯 I/O 机器"薄层与 HandleBase 的 QThread 泵**合并**：
// 连接生命周期（起线程/重连环形/停机门铃/促断 join）整体下放本层，对外四样：
//   · start(params) [主]  —— 连接/重连启动（参数变了拆旧连新；线程跑动期幂等）
//   · stop()        [主]  —— 停机票 + 促断 + join（幂等）
//   · send(frame) [任意]  —— 原语直发（promote 句柄保活——与 worker 拆资源零竞态）
//   · onData     [ctor]   —— 上抛回调（Handle 注入）
// 随之而来的清算：
//   · **对象生灭 ≠ 连接生灭**——原"RAII：create 即开、析构即关"退役（create 工厂 / CRTP
//     Derived 轴 / session_ 原子 weak 观测 / promote 范式全部消亡），连接资源降为可再生
//     内部资源（open 建 / 断线重建）；
//   · **句柄即状态**（三十三续）——资源句柄升 shared_ptr（拆解知识 = 删除器，这无法避免：
//     各协议拆法不同，经 open 注入 [&pcap_close] 或句柄类型析构自带 [SerialConn/SleepConn]），
//     模板层 atomic<weak_ptr> 观测，**强引用唯一住 run 栈**（连接寿命 = 栈变量作用域）。
//     send/breakLoop [任意线程] promote 保活：未连接 promote 空 = 拒发/no-op；与 worker
//     拆资源零竞态——在飞 promote 者续命句柄至用毕（届时删除器在彼线程执行，彼刻 worker
//     已不碰资源，"单线程使用"不变式保持）。opened_ 原子位与具体类 QMutex 资源小锁全灭：
//     **连接真值 = 句柄在架**（isOpen = weak 非过期判），与 Device"meta 即状态"同构
//     （Handle 无状态化后激活即连接，本真值兼任 isStarted）；线程活性另有 isRunning
//     （QThread 自带）——原 opened_ 的
//     两重职责（线程在跑/连接成功）拆还两处。"新连接新句柄对象"使 open 复位点纪律结构性
//     消亡（break_ 等促断状态随旧句柄湮灭，不可能毒化新连接）；
//   · **虚信号携参正名**（三十五续，反转三十二续"携参版亡"）——联动内迁后 Handle 激活
//     需要参数随信号走（自留快照 pending_ 是错位方案：参数的唯一事实源在 Session，快照
//     是第二份账），而携参信号的参数类型属模板域，非模板基类给不了真信号：**模板层
//     protected 纯虚 connectionChanged(bool, const ParamT&) + 具体 Session signals:
//     override** 的虚派发是唯一通路（moc 生成信号体 = 纯虚的兑现）。发射点即 run 环形
//     （worker 发，AutoConnection 自动 queued）；重连成功/断开都如实上报，Handle 联动
//     激活与 UI 装饰的依据即此信号。首连失败**不发**（用户裁"不是很有用"——状态栏消息
//     足矣，此时无人处于"已连"错觉中，无需纠偏信号）。
//
// ── 三层连接分离 + 联动内迁（用户裁；三十四续改联动）────
// Session 连接 / Handle 激活 / Device 运行是三个独立状态。Handle-Session 的同步已**联动
// 内迁**（充分利用 connectionChanged：Handle 构造期自连本信号——连上自动激活、断开自动
// 去激活，断线自停/重连自启成为 Handle 内政，UI 只调 handle().start/stop 一次）；
// Handle-Device 的联动住断开侧现状（Device::start 判 handle.isStarted + 数据断流由
// awaiter 看门狗超时兜底取消）。断线重连是本层内政（**对上透明**——Device 状态不动）。
//
// ── 环形定案（自原 HandleBase::run 平移，展开法论证不变）────
// 周期相位恒序 [L? → W → C?]：L 门 = run 栈上的强引用 h（连接寿命本体，局部判空零原子）、
// W = 验票 + loop、C = 环尾重建。停机门铃三站票务/交叉互补/可叫醒间隙全套平移
// （stop = release 票 + breakLoop 促断：句柄未上架时票在环头被验、已上架时促断必中——
// 两序必中其一，悬死不可能）。断线下架次序：先 store({}) 降观测（isOpen/send 即刻见断）
// 再 reset 放强引用（删除器随最后引用走）。
//
// ── NVI 纪律 ────
// 四原语全私有虚且**带句柄形参**（open 产句柄；loop/breakLoop/send 拿句柄干活——"底层
// 原语 = 朴素重载集"：公共 send(payload) 与原语 send(h, payload) 同名重载，具体类
// `using Session::send;` 收编被遮蔽的公共皮，对仗 HandleBase 的 QList 皮收编）。open 失败
// **自清**纪律：返回空前资源必须已释放（run 环形不替失败的 open 收拾）。
// ============================================================
class SessionBase : public QThread
{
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
    // 取决于基类中的访问级**，using 声明写在哪个域无关 [P0136]：具体 Session 全靠
    // using 继承本签名，而 HandleBase 值持有 session_ 须能类外构造，protected 会连坐
    // 封死整条链）：statusBar = 连接过程消息出口（showMessage 为信号，跨线程安全）；
    // onData = 上抛回调（具体 Handle 构造期注入的 sink 闭包）。
    // （本层无信号无槽——connectionChanged 携参属模板域，Q_OBJECT 不再需要，QThread 的
    //   元对象机能照旧。）
    SessionBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData)) {}

protected:
    // 析构纪律：QThread 析构前必须 join，但基类析构期虚函数（breakLoop）已退化——
    // **stop() 由具体 Session 的析构调**（对象完整期）；此处 wait 只是兜底（已停则瞬回）。
    ~SessionBase() override { wait(); }

    const AppStatusBar &statusBar_; // 连接过程消息出口
    const DataCallback onData_;     // [worker] 上抛出口（具体类 loop 内直用）
    // [主 release / worker tryAcquire] 停机门铃：QSemaphore 空放安全（无人等待票即入账
    // 不丢失——计数器即防丢失机制）；票务三站 = 环头零超时验票（堵建连窗口）+ 间隙
    // tryAcquire(1,1000)（可叫醒睡眠，返回值即停机判据）+ start 起跑前清票（防毒化）。
    mutable QSemaphore stopGate_;
};

// ============================================================
// Session<ParamT, HandleT> — 参数 + 句柄模板层：start 收参存参 + run 重连环形 + 句柄
// 持有与观测口（promote 样板全在此，具体类只写四原语——纯协议动作，零状态管理）
// ============================================================
template <typename ParamT, typename HandleT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;
    using HandleType = HandleT;

    // [主] 连接/重连启动（原 HandleBase::connectToDevice 平移）：参数变了 → 拆掉旧连接
    // （breakLoop 即 clean 退出，run 收尾）再重启；线程跑动期（含重连间隙）再点 = no-op
    // （门卫：params_ 归 worker 独占读，主线程不得写——用户稍后再点即可）。
    // 返回"参数是否被收下"（门卫拒收 = false——调用方 [Handle::start 皮/UI] 的诚实反馈；
    // 激活参数同源已由携参信号结构性担保，无需返回值参与）。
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

    // [任意线程] 连接真值 = 句柄在架（run 环形上下架；weak 过期即断——与 Handle 的
    // isStarted / Device 的 deviceIsOpen 同构成三层"数据在架即状态"）。
    [[nodiscard]] bool isOpen() const { return !handle_.load().expired(); }

    // [任意线程] 连接参数读口（三十七续"需要 param 找 Session 要"——参数唯一事实源在此，
    // Handle 无状态化后政策取材经此）：连接期返回快照、断连期返回空（params_ 在断连期
    // 语义上是无效值——判 isOpen 而不清成员 [用户案 a]：读口无写者纯读安全，run 尾闾
    // 清空反而制造写读竞态）。跑动期 params_ 无人写（start 门卫），拷贝快照零锁。
    [[nodiscard]] std::optional<ParamType> params() const
    {
        return isOpen() ? std::optional<ParamType>(params_) : std::nullopt;
    }

    // [任意线程] 打断 loop：promote 原物转交——判空/取裸指针全是使用端（原语）的动作，
    // 本层零代劳（空 = 未连接，原语 no-op）。
    void breakLoop() const final { breakLoop(handle_.load().lock()); }

    // [任意线程] 原语直发（"已封好帧"的合法来源 = Handle 政策层，经 doSend 抵达）：
    // promote 原物转交，判空归原语（空 = 未连接返 false）；值传份额即保活——整个发送期
    // 资源必活。未连接的喊话在本皮（三十七续"检测归 Session 自己的 send"——皮只喊话不
    // 拦路，拒发仍是原语的判空职责：消息与控制流分离）。
    bool send(const QByteArray &data) const
    {
        auto h = handle_.load().lock();
        if (!h)
            statusBar_.showMessage("设备未连接，无法发送数据");
        return send(std::move(h), data);
    }

    // [任意线程] send 原语（虚，与上重载成集）：判空归此——空 = 未连接返 false；与 loop 的
    // 并发安全由具体协议自证。**公开而非私有是访问税**：具体类须 `using Session::send;`
    // 收编被 override 遮蔽的公共皮，而 using 声明提名基类**全部**同名重载并要求各个可访问
    // ——私有原语混在集里即编译错（实测）；公开无实害（外部无从取材句柄，误呼无门）。
    virtual bool send(std::shared_ptr<HandleT> h, const QByteArray &data) const = 0;

protected:
    using SessionBase::SessionBase;

    // 携参连接信号（protected 纯虚——具体 Session 以 `signals: ... override` 覆写，moc
    // 生成的信号体即纯虚的兑现，虚派发即发射 [worker 发，AutoConnection 自动 queued]）：
    // 参数 = 本层现用连接参数（唯一事实源随信号走——Handle 联动激活与 UI 装饰取材于此，
    // 自留快照的第二份账消亡）。
    virtual void connectionChanged(bool connected, const ParamT &params) = 0;

    // [worker] 连接的建/毁全在本函数（环形定案平移——L 门 = 栈上强引用 h，连接寿命即
    // 变量作用域）。首连是序幕折不进环（失败出口无"断开"尾、**不发信号**——用户裁：
    // 状态栏消息足矣，无人处于"已连"错觉中）；重连成功如实发 true（对上透明 ≠ 对 UI
    // 隐瞒——状态展示的依据）。上架先于发射（联动槽激活时 isOpen 必真）；下架先于放
    // 引用（观测一致，删除器随最后引用走）。
    void run() final
    {
        auto h = open(params_); // 强引用唯一持有者（拆解知识在删除器里，随 open 而来）
        if (!h)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        handle_.store(h);
        connectionChanged(true, params_);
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
                handle_.store({}); // 先下架（isOpen/send/breakLoop 即刻见断）……
                h.reset();         // ……再放强引用：删除器拆资源（在飞 promote 者续命至用毕）
                if (clean)
                    break;
            }
            statusBar_.showMessage(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            if ((h = open(params_))) // 环尾重建：失败不弃——下轮 L 门跳过，再等再试
            {
                handle_.store(h);
                connectionChanged(true, params_);
            }
        }
        handle_.store({}); // 幂等（clean/断线路径已下架；验票 break 路径句柄仍在，在此收口）
        h.reset();
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false, params_);
    }

private:
    // ── 虚原语其余三件（send 原语因 using 访问税住公开区，见上）——"底层原语 = 朴素重载
    // 集"：公共皮与原语同名，句柄形参即分界。句柄以 **promote 原物（shared_ptr 值传）**
    // 递交：本层零判断零代劳——判空、取裸指针（.get() 直传 C API）、取成员全是使用端的
    // 动作；值传份额即保活（整个调用期资源必活）。空 = 未连接：send 返 false /
    // breakLoop no-op（使用端契约）。──
    // 真连接：产句柄（shared_ptr 自带拆解删除器——新连接新对象，促断标志等连接级状态
    // 随旧句柄湮灭，无复位纪律）。失败**自清**：返回空前资源必须已释放。[worker]
    [[nodiscard]] virtual std::shared_ptr<HandleT> open(const ParamT &params) = 0;
    // 阻塞收循环（收到字节经基类 onData_ 上抛）：返回 true = 促断退出（clean，不重连）、
    // false = I/O 错（断线，走重连）。h 非空由 run 的 L 门业务判断担保（非代劳）。[worker]
    [[nodiscard]] virtual bool loop(std::shared_ptr<HandleT> h) = 0;
    // 打断 loop（判空归此——空 = 未连接 no-op；打给未 loop 的句柄须安全）。[任意线程]
    virtual void breakLoop(std::shared_ptr<HandleT> h) const = 0;

    // [主写（仅线程未跑时，start 门卫）/ 跑动期 worker 独占读] 连接参数。
    ParamT params_;
    // [worker 上下架 / 任意线程 promote] 句柄观测口（weak 不延寿——状态即句柄寿命本身，
    // 不设两份账；强引用唯一在 run 栈）。
    std::atomic<std::weak_ptr<HandleT>> handle_;
};
