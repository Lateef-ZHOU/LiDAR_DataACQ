#pragma once
#include <atomic>
#include <memory>
#include <libserialport.h>
#include <QByteArray>
#include <QList>
#include <QString>
#include "Device/DeviceBase/DeviceBase.h"            // DeviceBase / Device / DeviceLock
#include "Device/DeviceBase/HandleBase.h"            // Handle<> / RXRuling / TXRuling / DataCallback
#include "Device/DeviceBase/SerialProtocol.h" // PelcoFrame（Pelco-D 帧词汇 + kindOf 甄别）+ SerialPortInfo + availablePorts

// ============================================================
// SerialHandle.h — 串口这条**连接机制**（Params + Conn + Handle 一文件，对仗 PcapHandle.h）：
// SerialParams + SerialConn → SerialHandle（conn 四口 + onRX 成帧 + onTX 信封）。
// **文件名 2026-09-06 由 SerialDevice.h 改来**，理由同 PcapHandle.h：本文件无一个 Device，
// 而"Device"接下来专指设备族（GmbDevice / DaqDevice）。
// 运动参数不在本文件——那是型号的事，见 sqafGMB/SqafDevice.h 的 SqafMoveMeta。
// SerialPortInfo + 枚举 + PelcoFrame 帧词汇独立在 SerialProtocol.h（UI/协议词汇不拖设备栈
// 重依赖）。
// ============================================================

// ============================================================
// SerialParams — 云台串口连接参数（强类型：三枚举 + sp_parity——合法档位即枚举成员，
// 非法值编译不过）。持整个 SerialPortInfo：枚举给出的设备信息原样入参，身份比较由 info
// 自己定义（按 portName）。
// ============================================================
class SerialParams
{
public:
    SerialPortInfo portInfo;
    BaudRate baudRate = BaudRate::B9600; // 底型值 = sp_set_* 实收 int（connOpen qToUnderlying 直喂）
    DataBits dataBits = DataBits::D8;
    StopBits stopBits = StopBits::One; // libserialport 只收 1/2（无 1.5）——档位即枚举全集
    sp_parity parity = SP_PARITY_NONE;

    bool operator==(const SerialParams &o) const
    {
        return portInfo == o.portInfo && baudRate == o.baudRate && dataBits == o.dataBits && stopBits == o.stopBits &&
               parity == o.parity;
    }

    bool operator!=(const SerialParams &o) const { return !operator==(o); }
};

// ============================================================
// SerialConn — 串口连接资源聚合 + pcap 形制的 C 门面。
// 资源半边：{sp_port, 促断标志} 同生共死（促断标志单独存在会有寿命错位问题）。
// 门面半边：三静态函数模仿 pcap 三口——close 对位 pcap_close（兼删除器）、loop 对位
// pcap_loop（循环原料包成回调式）、breakLoop 对位 pcap_breakloop——SerialHandle 的
// conn 四口遂与 PcapHandle 逐口同形。
// 纯数据 + 静态函数，无析构无虚：拆解知识不住析构、唯一住删除器（= close）。新连接新
// 对象：促断标志随旧句柄湮灭，无复位纪律。
// ============================================================
struct SerialConn
{
    // C 回调形状（对位 pcap_handler：不透明 user 指针 + 数据块，函数指针无捕获）。
    using Handler = void (*)(void *user, const char *data, int len, RxTime at);

    static constexpr int kChunkBytes = 256;  // 单轮最大读取上限（纯机制容量——协议数字不进本层，
                                             //   帧长归 policy 的 onRX 管）
    static constexpr unsigned kPollMs = 100; // read_next 超时 = 促断标志轮询周期

    // 模仿 pcap_close（兼删除器——先串口 sp 双步拆、后 delete 小类携标志走；对未 open
    // 成功的端口 sp_close 是无害 no-op）。
    static void close(SerialConn *c)
    {
        sp_close(c->port);
        sp_free_port(c->port);
        delete c;
    }

    // 模仿 pcap_loop（循环式包成回调式）：带超时的阻塞读 + 促断标志边界检查，有数据才调
    // 回调（错误/超时的分派全在本壳内消化——回调侧无需再判）。read_next 到一个字节就返回
    // （等首字节 ≤kPollMs、到即携当下所有可用字节返回，绝不等凑满 buf）——组帧是 policy
    // 的事，本层不认识帧长，绝不等"凑一帧"才交（等帧读法 = 当前帧的集齐依赖下一帧字节
    // 到达，断流时永远差一口气）。返回值同 pcap_loop 词汇：-2 = 被 breakLoop 打断、-1 = I/O 错。
    static int loop(SerialConn *c, const Handler callback, void *user)
    {
        char buf[kChunkBytes];
        while (!c->break_.load(std::memory_order_relaxed))
        {
            const int n = sp_blocking_read_next(c->port, buf, kChunkBytes, kPollMs);
            if (n < 0)
                return -1;
            if (n > 0)
                // **到料时刻在这里盖**——libserialport 不提供任何时间戳（头文件里 time 只出现在
                // timeout_ms 形参上），串口驱动也只在 FIFO 有货时抬一次手，逐字节时刻根本不存在。
                // read_next 是"到一个字节就返回"，所以这一刻 ≈ 本块料**首字节**的到达时刻。
                callback(user, buf, n, std::chrono::system_clock::now());
        }
        return -2;
    }

    // 模仿 pcap_breakloop：置促断标志（atomic 内同步零锁），loop 在 ≤kPollMs 边界退出。
    static void breakLoop(SerialConn *c) { c->break_.store(true, std::memory_order_relaxed); }

    sp_port *const port = nullptr;   // 设备指针（构造即终身；open 装配，删除器双步拆）
    std::atomic<bool> break_{false}; // 运行期变量·跨线程（breakLoop[任意线程] 写 / loop[worker] 读
                                     //   ——两线程的账才上原子；与会话门铃 stopGate_ 不同物）

    // 运行期变量·worker 独占 [仅 worker]：跨 read 的帧重组缓冲（onRX 攒、随连接生灭——
    // 新连接新缓冲，"跨会话残留"结构性不存在）。非原子：单线程独占的运行态不上跨线程的账
    // （onTX 不碰它）。
    QByteArray buffer;

    // buffer[0] 那个字节的到料时刻 —— 摘帧时它就是**帧首字节**的时刻，即本族交给上层的 at。
    // **不做波特率反推**（理论上 7B@9600 能算出首字节时刻，但那是拿模型当观测，断流、
    // 驱动攒料、波特率填错都会让它悄悄飘掉——用户定：可靠性优先）。改用协议特性盖章：
    // **头字节一换就重盖**（缓冲由空转非空 / 重同步左移 / 摘帧后余料），取当下这块料的时刻。
    // 稳态下（read_next 一有字节就返回，7 字节分几块料进来）帧首那块料恰好带着帧首的时刻，
    // 所以稳态零偏差。残余偏差只出现在"一块料里裹着多帧"——9600 波特下不会发生，
    // 真发生了也不过是 7 ms 量级，明码接受。
    RxTime headAt{};
};

// ============================================================
// SerialHandle — 串口/云台协议栈具体类 = Pelco-D 成帧/裁决宿主（用词不造词：帧结构知识
// 全在 SerialProtocol.h 的 PelcoFrame——TX 构造即组包、RX kindOf 过关）。
// conn 四口经 SerialConn 门面与 PcapHandle 逐口同形；本官邸零成员（成帧缓冲住 conn）。
// ============================================================
class SerialHandle final : public Handle<SerialParams, SerialConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地

public:
    using Handle::Handle; // 构造零职责（(log, onData) 直达基类；本族零联动零自连）

    ~SerialHandle() override { stop(); } // 析构纪律：对象完整期 join（基类 dispatch 调纯虚裁决，join 前对象必须完整）

Q_SIGNALS:
    // 连接态信号（moc 兑现的虚派发发射体——基类 run 虚派发即发射）：唯一消费者 = UI 装饰。
    void connectionChanged(bool connected) override;

private:
    // ══ 句柄控制层（conn 四口——机制面：与 SerialConn 打交道，不懂协议）══

    // 真连接：找端口 → 句柄一到手即交删除器接管（此后任何失败路径 return 空，删除器自清
    // 半成品）→ 开 → 配参。
    [[nodiscard]] std::shared_ptr<SerialConn> connOpen(const SerialParams &params) override
    {
        sp_port *p = nullptr;
        if (sp_get_port_by_name(params.portInfo.portName.toLocal8Bit().constData(), &p) != SP_OK)
            return nullptr; // 空资源不包（删除器无条件解引用，聚合前判空归此）
        const std::shared_ptr<SerialConn> h(new SerialConn{p}, &SerialConn::close);
        const bool ok = sp_open(p, SP_MODE_READ_WRITE) == SP_OK &&
                        sp_set_baudrate(p, qToUnderlying(params.baudRate)) == SP_OK &&
                        sp_set_bits(p, qToUnderlying(params.dataBits)) == SP_OK &&
                        sp_set_parity(p, params.parity) == SP_OK &&
                        sp_set_stopbits(p, qToUnderlying(params.stopBits)) == SP_OK &&
                        sp_set_flowcontrol(p, SP_FLOWCONTROL_NONE) == SP_OK;
        return ok ? h : nullptr;
    }

    // [worker] 阻塞收循环（对仗 PcapHandle::connLoop）：-2 = 促断退出（clean）；其余负值 =
    // I/O 错 → 重连。conn 由 L 门担保非空，本口自解不判空；门面回调字节-only，遂绑 feed 桥
    // 捕获 conn 装进 user 指针（conn/sink/feed 皆本栈局部，门面 loop 全程同步阻塞在此）。
    [[nodiscard]] bool connLoop(std::shared_ptr<SerialConn> conn, Sink sink) override
    {
        // sink 返 true(exit) → 回调内置 break_ 标志：门面 loop 下一轮（≤kPollMs 边界）查到
        // 即返 -2（== clean）；置标志非阻塞、不中断本回调。
        DataCallback feed = [&conn, &sink](const QByteArray &b, const RxTime at) {
            if (sink(conn, b, at))
                SerialConn::breakLoop(conn.get());
        };
        return SerialConn::loop(conn.get(), onChunk, &feed) == -2;
    }

    // [任意线程] 促断（置标志，门面 loop 在 ≤kPollMs 边界退出 clean）。判空归此：空 =
    // 未连接 no-op。
    void connBreak(std::shared_ptr<SerialConn> h) const override
    {
        if (h)
            SerialConn::breakLoop(h.get());
    }

    // [任意线程] 原始发送原语：完整帧原样上线。判空归此：空 = 未连接，喊话 + 返 false；
    // 值传份额保活整个发送期。与门面 loop 的 blocking_read 并发安全：串口全双工，读写各自
    // 独立（Windows 上各持一套 OVERLAPPED）。
    [[nodiscard]] bool connSend(std::shared_ptr<SerialConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            log_.post("设备未连接，无法发送数据");
            return false;
        }
        return sp_blocking_write(h->port, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

    // [worker] SerialConn::loop 回调签名适配（对仗 PcapHandle::onPacket）：回译 user 为
    // sink，字节块零拷贝包成视图直交出口（视图寿命 = 本回调期，onRX append 进缓冲即深拷）。
    // 无前置判断：pcap 的 caplen != len 防截断是库特有双账，串口字节流 n 即真值；错误/超时
    // 已在门面 loop 壳内消化，本口仅于 n > 0 被调。
    static void onChunk(void *user, const char *data, const int len, const RxTime at)
    {
        // 视图生而 const：自出生即封写——非 const 访问 = detach 隐藏拷贝，编译期封死。
        const QByteArray view = QByteArray::fromRawData(data, len);
        (*static_cast<DataCallback *>(user))(view, at);
    }

    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    // ══ 协议决策层（RX/TX 两口——政策面：懂 Pelco-D，不碰句柄）══

    // [worker] RX 裁决：滑窗成帧，三支穷尽、各自单调（假使出现病态缓冲，代码也收敛向
    // 正确方向）：
    //   · 不足一帧（<7）：留缓冲等下次进料——唯一的"等"支（半帧头是合法在途，不许左移）；
    //   · 首窗不过关：左移一字节即 Drop——每进料泄 1，下次进料再审（噪声容错的滑窗表达）；
    //   · 首窗过关：摘首帧上抛 Decode（拷前 7 + 左移 7），余料留缓冲随后续进料消化——
    //     上抛恒为恰一完整已过关帧，不裹尾。
    // 协议数字唯一住协议层：定长/帧头/校验和全在 PelcoFrame::kindOf 一口，本口零协议知识；
    // 进料粒度可以是 1 字节，组帧对读法零假设。缓冲住 conn（本官邸零成员）。
    // **到料时刻随头字节走**（2026-09-28）：`at` 是本块料的时刻，而上层要的是**帧首字节**的时刻。
    // 三支里凡是换掉 buffer[0] 的（空缓冲进料 / 左移 / 摘帧后余料），都把 headAt 重盖成当下——
    // 见 SerialConn::headAt 的长注：不反推波特率，只认观测。
    [[nodiscard]] RXRuling onRX(const QByteArray &chunk, const RxTime at, std::shared_ptr<SerialConn> conn) override
    {
        QByteArray &buf = conn->buffer; // conn 因果必非空，本口自解不判
        if (buf.isEmpty())
            conn->headAt = at; // 新缓冲：首字节就在这块料里
        buf.append(chunk);
        if (buf.size() < PelcoFrame::Size)
            return {}; // 不足一帧：留缓冲等下次（"等"支——半帧头是合法在途，不许左移）
        if (!PelcoFrame::kindOf(buf)) // ≥7：判首窗（kindOf 自含长度门，整缓冲直喂）
        {
            buf.remove(0, 1);  // 首窗不过关：左移一字节即 Drop，下次进料再审
            conn->headAt = at; // 头字节换人 —— 新头的真实时刻无从观测，只能记当下
            return {};
        }
        const QByteArray frame = buf.first(PelcoFrame::Size); // 摘首帧：拷前 7；生而 const
        const RxTime frameAt = conn->headAt;                  // 本帧首字节的时刻（先取后改）
        buf.remove(0, PelcoFrame::Size);                      // 左移 7：余料留缓冲随后续进料消化
        conn->headAt = at;                                    // 余料的新头：同上
        return {RXRuling::Decode, false, frame, frameAt}; // const 后 move 无益——COW 份额拷出即交
    }

    // [主] TX 裁决：4B 词上 Pelco-D 信封成 7B 帧——构造 PelcoFrame 即组包，Encode 下行；
    // 长度不对即 payload 非法——Drop 报败，不猜不补。conn 一眼不看（信封是纯函数——地址
    // 固定、无学习态，故不判空不解引用：谁用谁判，本口不用）。
    [[nodiscard]] TXRuling onTX(const QByteArray &cmd, std::shared_ptr<SerialConn>) const override
    {
        if (cmd.size() != PelcoFrame::CommandSize)
            return {};
        const auto *p = reinterpret_cast<const quint8 *>(cmd.constData());
        return {TXRuling::Encode, PelcoFrame(p[0], p[1], p[2], p[3])};
    }
};

// ============================================================
// 本文件到此为止 = **串口族的连接机制与帧契约**（SerialHandle 四原语 + onRX 成帧 + onTX
// 信封），既无族根设备别名，**也无族级运动参数**。
// 原先住在此处的 SerialMoveMeta 已迁 sqafGMB/SqafDevice.h 并更名 SqafMoveMeta——理由同
// PcapAcqMeta 那笔（见 PcapHandle.h 尾注）：族根别名一退役，"传什么参数"就归各型号自己定，
// 族级身份是别名强加的。本族目前只有 sqaf 一台设备，那份参数从来就只有它在用。
// 原 `using SerialDevice = Device<SerialHandle, SerialMoveMeta>` 已退役：模板层改按**型号
// 规格**参数化（Device<HandleT, SpecT>）后，族级别名的 SpecType 只能是族级的，而规格是值
// 持有（下传派生即切片）——run 遂不可能经族基启动。故族基名对调用面已无用武之地：官邸
// SqafDevice 继承 GMBDevice<SerialHandle>（机制层实参为族级 GMBCollector，2026-09-16），调用面持具体官邸引用。
// 型号知识仍不外泄（UI 只说意图）：走官邸的 send* 直发与族口 collectorFor 造斗，见 sqafGMB/SqafDevice.h。
// ============================================================
