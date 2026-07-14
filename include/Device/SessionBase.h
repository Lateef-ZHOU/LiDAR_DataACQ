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
// 三层通路（2026-07-14 Session 持久化收官）：Session 的 loop 收到字节经本回调上抛——
// Handle 构造注入的闭包（内含激活门：params 未上架即丢弃）→ Handle::onSink 政策消化
// → Handle 的 onData_（Device 注入）→ Device 站点 → 官邸 onSink 判齐。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// FramePtr — 交付帧词汇（协程成果 / 管线 (FramePtr, AcqMeta) 二元组的帧半边）。
// 判齐成品由官邸 onSink 返回、机制层 hop 时上抬 shared<const>。
using FramePtr = std::shared_ptr<const QByteArray>;

// ============================================================
// SessionBase.h — 会话层双层结构（对齐 DeviceBase.h 的 DeviceBase + Device<H,M> 布局）
//
//   SessionBase（QThread 非模板：泵骨架 + 停机门铃 + 连接状态 + 真信号）
//     ← Session<ParamT>（模板：start 收参 + run 重连环形）
//       ← PcapSession / SerialSession / SleepSession（具体：五原语 open/loop/close/breakLoop/send）
//
// ── Session 持久化（2026-07-14 用户裁"设备连接和失败重连应当下放给 Session"）────
// 本层是 QSerialPort 时期的遗留（弥补串口/网口事件模型差异），串口(libserialport)与
// 网口(pcap)同步阻塞模型对齐后，原"纯 I/O 机器"薄层与 HandleBase 的 QThread 泵**合并**：
// 连接生命周期（起线程/重连环形/停机门铃/促断 join）整体下放本层，对外四样：
//   · start(params) [主]  —— 连接/重连启动（参数变了拆旧连新；线程跑动期幂等）
//   · stop()        [主]  —— 停机票 + 促断 + join（幂等）
//   · send(frame) [任意]  —— 原语直发（与 worker 拆资源的竞争由具体类内锁自证）
//   · onData     [ctor]   —— 上抛回调（Handle 注入）
// 随之而来的两笔清算：
//   · **对象生灭 ≠ 连接生灭**——原"RAII：create 即开、析构即关"退役（create 工厂 / CRTP
//     Derived 轴 / session_ 原子 weak 观测 / promote 范式全部消亡），pcap_t*/sp_port* 降为
//     可再生内部资源（open 建 / close 拆 / 断线重建），send·breakLoop 与 worker close 的
//     UAF 面改由**具体类内一把小锁**保护（临界区 = 一次 C API 调用，微秒级——refcount
//     续命那套是对象生灭战场的方案，资源指针 + 短临界区用锁更简）；
//   · **虚信号 hack 消亡**——本层是非模板 QObject，connectionChanged 直接做真信号
//     （携参版随之退役：装饰数据不随信号走，消费端 [UI/Dock] 自持表单参数——"槽自足"
//     契约的延续；重连成功/失败都如实上报，UI 手动同步上层的依据即此信号）。
//
// ── 三层连接分离（用户裁）────
// Session 连接 / Handle 激活 / Device 运行是三个独立状态（上级 start 判下级就绪——层级
// 不变量），同步由顶层 UI 手动实现：连接按钮 → session().start(...)；收到
// connectionChanged(true) → handle().start(...)。断线重连是本层内政（**对上透明**——
// Handle/Device 状态不动；在飞 run 的数据断流由 awaiter 看门狗超时兜底取消）。
//
// ── 环形定案（自原 HandleBase::run 平移，展开法论证不变）────
// 周期相位恒序 [L? → W → C?]：L 门 = opened_（连接真值，原"手里有无会话对象"的状态化
// 继任）、W = 验票 + loop、C = 环尾重建。停机门铃三站票务/交叉互补/可叫醒间隙全套平移
// （stop = release 票 + breakLoop 促断：loop 未进入时票在环头被验、已进入时促断必中——
// 两序必中其一，悬死不可能）。"宣布先于上架"的窗口语义随原子 bool 消失。
//
// ── NVI 纪律 ────
// 五原语全私有虚（open/loop/close——run 环形独占；breakLoop/send 公开虚：外部原语口，
// 皮下无肉直接公开）。open 失败**自清**纪律：返回 false 前资源必须已释放（run 环形不替
// 失败的 open 收拾）。open 兼"新连接新状态"复位点（Serial/Sleep 的 break_ 等）。
// ============================================================
class SessionBase : public QThread
{
    Q_OBJECT

public:
    // [主] 断开：停机票（叫醒重连间隙的可叫醒睡眠）+ 促断（打断 loop）+ join。幂等——
    // 未跑时票空放入账（下次 start 起跑前清票），breakLoop 打给无资源是 no-op（锁内判空）。
    void stop()
    {
        stopGate_.release();
        breakLoop();
        wait();
    }

    // [任意线程] 连接真值（run 环形维护：open 成功置位、loop 退出即清——原子状态口）。
    [[nodiscard]] bool isOpen() const { return opened_.load(std::memory_order_relaxed); }

    // [任意线程] 打断 loop（公开虚，无皮；const = 可并发调用——资源触碰由具体类锁自证）。
    virtual void breakLoop() const = 0;

    // [任意线程] 原语直发（"已封好帧"的合法来源 = Handle 政策层，经 rawSend 抵达）。
    // 未连接（资源空）返 false——与 worker close 的竞争由具体类锁自证。
    virtual bool send(const QByteArray &data) const = 0;

signals:
    // [worker 发，AutoConnection 自动 queued] 连接状态变更（真信号——Session 持久化 +
    // QObject 化红利，原"私有纯虚 + 派生 signals: override"hack 全线消亡）。首连失败也
    // 发 false（语义：连接尝试结束、当前未连接——UI 按钮反馈的依据）。
    void connectionChanged(bool connected);

protected:
    // 构造只服务派生类（本类抽象）：statusBar = 连接过程消息出口（showMessage 为信号，
    // 跨线程安全）；onData = 上抛回调（Handle 注入，闭包自带激活门）。
    SessionBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData)) {}

    // 析构纪律：QThread 析构前必须 join，但基类析构期虚函数（breakLoop）已退化——
    // **stop() 由具体 Session 的析构调**（对象完整期）；此处 wait 只是兜底（已停则瞬回）。
    ~SessionBase() override { wait(); }

    const AppStatusBar &statusBar_;   // 连接过程消息出口
    const DataCallback onData_;       // [worker] 上抛出口（具体类 loop 内直用）
    std::atomic<bool> opened_{false}; // [worker 写 / 任意读] 连接真值（L 门兼 isOpen）
    // [主 release / worker tryAcquire] 停机门铃：QSemaphore 空放安全（无人等待票即入账
    // 不丢失——计数器即防丢失机制）；票务三站 = 环头零超时验票（堵建连窗口）+ 间隙
    // tryAcquire(1,1000)（可叫醒睡眠，返回值即停机判据）+ start 起跑前清票（防毒化）。
    mutable QSemaphore stopGate_;
};

// ============================================================
// Session<ParamT> — 参数模板层：start 收参存参 + run 重连环形（具体类只写五原语）
// ============================================================
template <typename ParamT>
class Session : public SessionBase
{
public:
    using ParamType = ParamT;

    // [主] 连接/重连启动（原 HandleBase::connectToDevice 平移）：参数变了 → 拆掉旧连接
    // （breakLoop 即 clean 退出，run 收尾）再重启；线程跑动期（含重连间隙）再点 = no-op
    // （门卫：params_ 归 worker 独占读，主线程不得写——用户稍后再点即可）。
    void start(const ParamType &params)
    {
        if (isOpen() && params_ != params)
        {
            breakLoop();
            wait();
        }
        if (isRunning())
            return;
        params_ = params;
        // 清旧停机票（上次停机若由 breakLoop 生效，票未被间隙消费）：现值一次清光——
        // 门卫已保证线程未跑（无 worker 并发验票），读-清两步无竞态。
        stopGate_.tryAcquire(stopGate_.available());
        QThread::start();
    }

protected:
    using SessionBase::SessionBase;

    // [worker] 连接的建/毁全在本函数（环形定案平移——L 门从"栈上会话对象"状态化为
    // opened_）。首连是序幕折不进环（失败出口无"断开"尾）；重连成功如实 emit true
    // （对上透明 ≠ 对 UI 隐瞒——状态展示的依据）。收尾 close 幂等兜底（票路径资源仍开）。
    void run() final
    {
        if (!open(params_))
        {
            statusBar_.showMessage("设备连接失败");
            emit connectionChanged(false); // 尝试结束、未连接（UI 按钮反馈依据）
            return;
        }
        opened_.store(true);
        emit connectionChanged(true);
        statusBar_.showMessage("设备连接成功");

        for (int i = 1;; ++i)
        {
            if (isOpen()) // L 门：这轮有无连接可跑（无 = 上轮重建失败，直接再等再连）
            {
                // 零超时验票（上架已先于验票——opened_ 在 open 成功处置位）：与 stop 的
                // "放票 → 促断"交叉互补，悬死不可能（详见基类门铃注释）。
                if (stopGate_.tryAcquire())
                    break;
                const bool clean = loop();
                opened_.store(false); // 先降真值再拆资源（isOpen 观测一致）
                close();
                if (clean)
                    break;
            }
            statusBar_.showMessage(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            if (open(params_)) // 环尾重建：失败不弃——下轮 L 门跳过，再等再试
            {
                opened_.store(true);
                emit connectionChanged(true);
            }
        }
        opened_.store(false);
        close(); // 幂等（clean/断线路径已拆；验票 break 路径资源仍开，在此收口）
        statusBar_.showMessage("设备连接断开");
        emit connectionChanged(false);
    }

private:
    // ── 三私有虚原语（run 环形独占调用，全 [worker]）──
    // 真连接（含"新连接新状态"复位：break_ 标志/残留表等）。失败**自清**：返 false 前
    // 资源必须已释放（环形不替失败的 open 收拾）。
    [[nodiscard]] virtual bool open(const ParamT &params) = 0;
    // 阻塞收循环（收到字节经基类 onData_ 上抛）：返回 true = 促断退出（clean，不重连）、
    // false = I/O 错（断线，走重连）。
    [[nodiscard]] virtual bool loop() = 0;
    // 拆连接资源（幂等：资源空 = no-op——收尾兜底会二次调用）。
    virtual void close() = 0;

    // [主写（仅线程未跑时，start 门卫）/ 跑动期 worker 独占读] 连接参数。
    mutable ParamT params_;
};
