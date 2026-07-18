#pragma once
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <QByteArray>
#include <QList>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // Handle<> / RXRuling / TXRuling / DataCallback
#include "Device/Sleep/stdSleep/SleepProtocol.h" // 睡眠纯词典（毫秒数↔字节 encodeMs/decodeMs/kDisarm）

// ============================================================
// SleepDevice.h — 伪设备"睡眠"的完整设备栈（Param + Handle + Device，一文件）
//
//   SleepParams（空占位） + SleepConn（连接句柄）
//     → SleepHandle（协议栈具体类 [四十三续 Session/Handle 合并]：cv 截止等待 conn 四口 + RX/TX 直通裁决）
//       → SleepDevice（Device<SleepHandle, int> 锁骨架 + 状态机）
//
// 连接/协议/运行层的通用行为已分别收进 Handle<>/DeviceCore-Device<H,T>
// （见 HandleBase.h / DeviceBase.h——四十六修三单模板根 Handle<>），本文件里的具体类因此很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h / SerialDevice.h）。伪设备无 UI 枚举需求
// （没有 SleepXxxListForComboBox），故无需像 Pcap/Serial 那样再拆一个轻量 Info 文件。
//
// 核心类比：真实设备「阻塞等硬件回数据」→ 这里「阻塞等截止时刻到点回一帧」。对称的
// 同步阻塞模型下，睡眠自然落成 cv 等待。到点 = 一次"采集"完成，交付实际睡眠时长一帧。
// 无线协议——词典（SleepProtocol::encodeMs/decodeMs）编解等待毫秒数；双向直通即终态
// （Sleep 是通路重划的零成本受益者，无甄别无成帧无信封）。
// ============================================================

// ============================================================
// SleepParams —— 伪设备空占位参数（Handle<> 的 ParamType 契约需要它）。
// 2026-07-14 自 SleepProtocol.h 迁入——"参数各归宿主类之前"判例（当年住词典文件的理由是
// Protocol<ParamT> 契约签名，随协议家族处决失效）。
// ============================================================
class SleepParams
{
public:
    bool operator==(const SleepParams &) const { return true; }
    bool operator!=(const SleepParams &) const { return false; }
};

// ============================================================
// SleepConn — 睡眠连接句柄（shared_ptr 载体：促断标志 + 截止表 + 同步原语）。**新连接
// 新对象**：上次促断标志与旧表随旧句柄湮灭，"open 复位点"纪律结构性消亡。无外部资源
// ——默认析构即拆解（原 close no-op 的等价物）。原 mutable 家族正名：状态不再挂 const
// 会话的 this 上，const 原语改非 const 句柄天经地义。
// （四十五修正案后与 Serial 同形：连接级状态与资源同生共死、同住 conn——"促断标志
//   自己单独存在会有很多奇怪的问题"[用户]。差别只在拆解形态：本类无外来资源，默认
//   删除器即拆解；SerialConn 携 sp_port，拆解住注入的删除器 SerialConn::close [小类
//   无析构]——同一"拆解知识唯一住删除器"原则。本类不设 C 门面：cv 等待的循环没有
//   可摘出的"每有数据调一次"节拍，loop 语义即协议本身。）
// （三类数据定型 [2026-07-18 十六裁] 在本类的形态：**只有运行期变量一类**——无设备指针无
//   构建器参数 [伪设备无外部资源、SleepParams 空占位]，且以 mutex+cv 承载而非原子：cv 的
//   等待/唤醒协议本身要求互斥，"原子化"在此无从谈起，互斥即本类运行态的正确同步形态。）
// ============================================================
struct SleepConn
{
    using Clock = std::chrono::steady_clock;

    std::mutex m;
    std::condition_variable cv;
    bool break_ = false;                        // connBreak → connLoop 退出（互斥保护）
    std::optional<Clock::time_point> deadline;  // 空 = 未起表
    qint32 intervalMs = 0;                      // 本次表长（到点回传，物尽其用）
};

// ============================================================
// SleepHandle — 睡眠协议栈具体类（四十三续 Session/Handle 合并：原 SleepSession 类消亡，
// **遗留接口全在此实现**——句柄控制层 conn 四口 + 协议决策层 RX/TX 两口，一类收口；
// connOpen 永不失败——make_shared 产全新句柄即"连接"）
//
// 无线协议、无外部资源。句柄即状态（三十三续）：上下架/promote 保活全在 Handle<> 机件，
// 本类零成员——conn 四口纯句柄操作，RX/TX 两口"无政策"申告（双向直通即终态，不是过渡态）。
//   · connLoop [worker]   无表 → cv.wait 睡；有表 → wait_until 到点交 sink、撤表；
//                         被 connSend/connBreak 唤醒即回头重审状态。唯一退出路径是 connBreak → 永远 clean。
//   · connSend [任意线程] 起 / 撤表：解出毫秒数，ms ≥ 0 起表（记 interval + 截止时刻），ms < 0 撤表；
//                         互斥保护 + notify，与 connLoop 天然并发安全（对齐真实会话的"发送由调用方线程直打"）。
// ============================================================
class SleepHandle final : public Handle<SleepParams, SleepConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（四十六修三）

public:
    using Handle::Handle; // 构造零职责（(statusBar, onData) 直达基类；本族零联动零自连）

    ~SleepHandle() override { stop(); } // 析构纪律：对象完整期 join（基类 dispatch 调纯虚裁决，join 前对象必须完整）

signals:
    // 连接态信号（moc 兑现的虚派发发射体——纯形制兑现：伪设备无 UI 接线也无属地联动，
    // 纯虚必须重写 = 结构性提醒，静默默认是信号的脚枪）。
    void connectionChanged(bool connected) override;

private:
    // ══ 句柄控制层（conn 四口 [Handle<> 声明]——机制面：与 SleepConn 打交道，不懂协议）══

    // 伪设备永不失败：全新句柄即全新连接状态（空占位参数不具名）。
    [[nodiscard]] std::shared_ptr<SleepConn> connOpen(const SleepParams &) override
    {
        return std::make_shared<SleepConn>();
    }

    // [worker] 阻塞收循环：无表 → cv.wait 睡；有表 → wait_until 到点交 sink、撤表；被 connSend/
    //   connBreak 唤醒即回头重审状态。唯一退出路径 connBreak → 永远 clean。**收 shared_ptr、解自己
    //   的 `conn->`**（2026-07-18 全栈裁：调用点不替下游解引用——run 传 h 原物；conn 由 L 门担保
    //   非空、本口不判空）。**sink 收 (conn,bytes)**——本族无 C 回调，到点直接 `sink(conn, ·)`（无
    //   feed 桥；conn 就在手，随手交下去）。
    [[nodiscard]] bool connLoop(std::shared_ptr<SleepConn> conn, Sink sink) override
    {
        std::unique_lock lk(conn->m);
        while (!conn->break_)
        {
            if (!conn->deadline)
            {
                conn->cv.wait(lk); // 无表：睡到被 connSend / connBreak 唤醒
                continue;
            }
            if (conn->cv.wait_until(lk, *conn->deadline) != std::cv_status::timeout)
                continue; // 中途被唤醒（改表 / 撤表 / 停）：回头重审状态
            if (!conn->deadline || SleepConn::Clock::now() < *conn->deadline)
                continue; // 虚假到点或表已被改：再等
            const qint32 ms = conn->intervalMs;
            conn->deadline.reset();
            lk.unlock();
            const bool exit = sink(conn, SleepProtocol::encodeMs(ms)); // 到点 = 一次"采集"完成（conn 随手交）
            lk.lock();
            if (exit) // sink 返 true(exit) → break while（本族无 C 桥、本口自查）→ return true(clean)
                break;
        }
        return true;
    }

    // [任意线程] 打断等待。判空归此：空 = 未连接 no-op。
    void connBreak(std::shared_ptr<SleepConn> c) const override
    {
        if (!c)
            return;
        {
            std::lock_guard lk(c->m);
            c->break_ = true;
        }
        c->cv.notify_all();
    }

    // [任意线程] 起 / 撤表原语（四十六修五 sendRaw→connSend 改名——句柄控制层统一前缀；
    // wire 解码与 connLoop 到点的编码对称；表状态互斥下改，与 connLoop 并发安全）。判空
    // 归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返 false。
    [[nodiscard]] bool connSend(std::shared_ptr<SleepConn> c, const QByteArray &cmd) const override
    {
        if (!c)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        const qint32 ms = SleepProtocol::decodeMs(cmd);
        {
            std::lock_guard lk(c->m);
            if (ms < 0)
                c->deadline.reset();
            else
            {
                c->intervalMs = ms;
                c->deadline = SleepConn::Clock::now() + std::chrono::milliseconds(ms);
            }
        }
        c->cv.notify_all();
        return true;
    }

    // ══ 协议决策层（RX/TX 两口 [Handle<> 声明]——政策面：本族"无政策"申告；联动纯虚
    //    已随属地化消亡 [四十六修三]，本族原空体 override 一并湮灭）══

    // [主] TX 裁决（"无政策"申告：直通即处理，Encode 原样 [修正案二]）。conn 不看（无信封无学习态，
    // 收 shared_ptr 仅对齐基类签名，不判空不解引用——谁用谁判，本口不用）。
    [[nodiscard]] TXRuling onTX(const QByteArray &cmd, std::shared_ptr<SleepConn>) const override
    {
        return {TXRuling::Encode, true, cmd};
    }

    // [worker] RX 裁决（"无政策"申告：到点帧原样 Decode 上抛——无甄别无成帧无取材）。conn 不看。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw, std::shared_ptr<SleepConn>) override
    {
        return {RXRuling::Decode, false, raw};
    }
};

// ============================================================
// SleepDevice — 可取消的定时等待（伪设备，锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← DeviceCore<H,M>（状态机件） ← Device<H,M>（编排+看门狗）
//     ← SleepDevice
// 词典（SleepProtocol）在型号夹 Device/Sleep/stdSleep/——跟真实设备一样的分层（睡眠的
// "协议"含词典故随型号夹；Serial/Pcap 的纯传输协议住族根）。
//
// 伪设备没有 UI 连接入口，构造即自连——联动内迁（三十四续）后一行 open()：
// 发起连接即全部（Handle 无状态化后激活即连接——三十七续；连断走 Device 代理 open/close
// [四十续，非 const handle() 出借已删]）。其余（tryLock/releaseLock/start/finishRun 运行、
// 看门狗重发）全部继承自 Device<SleepHandle, int>——meta 即"等多少毫秒"（一次等待的
// 唯一事实源，命令/看门狗节拍由 Device 的两钩子经官邸公开 build 口就地衍生 [四十续回迁]，
// 判齐在官邸 onRX——收到点帧即成品）。
// 薄类真内容 = 自连对称 + 撤表停机命令（build 口与 onRX 留给官邸，本类仍抽象）。
// ============================================================
class SleepDevice : public Device<SleepHandle, int>
{
    Q_OBJECT

public:
    explicit SleepDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent)
    {
        open(SleepParams{}); // 构造即自连（激活即连接——Handle 无状态）
    }

    // 对称：构造自连 ↔ 析构断联（~SleepHandle 也会兜底停，但显式更清楚——此刻对象完整）。
    ~SleepDevice() override { close(); }

    // 设备级中止命令：撤表（把 Handle 的截止表撤掉）。消费者 = Device::onPostStop（收 run
    // 之后发）——取消/断联时把已起的截止表撤掉，伪设备不会在无人等待时再"到点"一次。
    [[nodiscard]] QList<QByteArray> buildStopCommand() const override
    {
        return {SleepProtocol::encodeMs(SleepProtocol::kDisarm)};
    }
};
