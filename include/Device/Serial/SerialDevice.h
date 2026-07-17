#pragma once
#include <atomic>
#include <memory>
#include <numeric>
#include <optional>
#include <libserialport.h>
#include <QBuffer>
#include <QByteArray>
#include <QIODevice>
#include <QList>
#include <QString>
#include "Device/DeviceBase.h"  // DeviceBase / Device / DeviceLock
#include "Device/HandleBase.h" // Handle<> / RXRuling / TXRuling / DataCallback
#include "Device/Serial/SerialInfo.h" // SerialPortInfo + SerialParams + availablePorts（UI 层轻量入口，独立文件）
#include "Algorithm/SO3.h" // Actuation（SerialMoveMeta::value——角度目标 / 带符号速度的作动量词汇）

// ============================================================
// SerialDevice.h — 串口 / 云台 的完整设备栈（Param + Handle + Meta + Device，一文件）
//
//   SerialParams（参数） + SerialConn（资源聚合 + pcap 形制 C 门面——纯数据 + 静态三口，拆解住删除器）
//     → SerialHandle（协议栈具体类 [四十三续 Session/Handle 合并]：libserialport conn 四口 +
//       onRX 成帧 + onTX 信封——Pelco-D 知识完整载体）
//       → SerialMoveMeta（运行词汇） + SerialDevice = Device<SerialHandle, SerialMoveMeta>（别名族根，官邸直接继承）
//
// 连接/协议/运行层的通用行为已分别收进 Handle<>/DeviceCore-Device<H,M>
// （见 HandleBase.h / DeviceBase.h——四十六修三单模板根 Handle<>），本文件里的具体类因此很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h）。SerialPortInfo + 枚举独立在 SerialInfo.h
// （UI 组合框的轻量入口，不必为了一个数据结构拖进本文件后半段的设备栈重依赖）。
// ============================================================

// （SerialParams 住 SerialInfo.h——参数内嵌 Info、同属连接前知识；SerialMoveMeta 原住
//   SerialCollector.h，收集器家族随删减令处决后迁本文件别名之前——判到位逻辑进官邸 onRX。）

// ============================================================
// SerialConn — 串口连接资源聚合 + **pcap 形制的 C 门面**（四十五修正案 + 修二）
//
// 资源半边（修正案）：{sp_port, 促断标志} 同生共死——"促断标志显然需要和串口本身同生
// 共死，自己单独存在会有很多奇怪的问题"[用户]（四十五续"门铃即促断"随之废除——会话级
// 门铃兼任促断的票务复杂度 [多票剩余/清票兜底/换参串票] 即病状）。
// 门面半边（修二）：三静态函数模仿 pcap 三口——"模仿 pcap 的函数，把循环式写成回调式，
// 回调也整成 C 回调"[用户]：close 对位 pcap_close（兼删除器）、loop 对位 pcap_loop
// （libserialport 的循环原料在此包成回调式——pcap 库内亦如此：带超时的阻塞读 + 促断
// 标志边界检查）、breakLoop 对位 pcap_breakloop。SerialHandle 的 conn 四口遂与 PcapHandle
// 逐口同形。
// **纯数据 + 静态函数，无析构无虚**：拆解知识不住析构、唯一住删除器（= close，注入
// shared_ptr——四十五续判例不破）。新连接新对象：促断标志随旧句柄湮灭，无复位纪律
// （三十三续判例回归）。
// ============================================================
struct SerialConn
{
    // C 回调形状（对位 pcap_handler：不透明 user 指针 + 数据块，函数指针无捕获）。
    using Handler = void (*)(void *user, const char *data, int len);

    static constexpr int kChunkBytes = 256;  // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100; // read_next 超时 = 促断标志轮询周期

    // 模仿 pcap_close（兼删除器——先后释放 [用户定序]：先串口 sp 双步拆、后 delete 小类
    // 携标志走；对未 open 成功的端口 sp_close 是无害 no-op）。
    static void close(SerialConn *c)
    {
        sp_close(c->port);
        sp_free_port(c->port);
        delete c;
    }

    // 模仿 pcap_loop（循环式包成回调式）：库内循环 = 带超时的阻塞读 + 促断标志边界检查，
    // 有数据才调回调（错误/超时的分派全在本壳内消化——回调侧无需再判，pcap 侧的
    // caplen != len 截断判在串口无对应物：字节流没有"标称长/实收长"双账，n 即真值）。
    // 返回值同 pcap_loop 词汇：-2 = 被 breakLoop 打断、-1 = I/O 错。
    static int loop(SerialConn *c, const Handler callback, void *user)
    {
        char buf[kChunkBytes];
        while (!c->break_.load(std::memory_order_relaxed))
        {
            const int n = sp_blocking_read_next(c->port, buf, kChunkBytes, kPollMs);
            if (n < 0)
                return -1;
            if (n > 0)
                callback(user, buf, n);
        }
        return -2;
    }

    // 模仿 pcap_breakloop：置促断标志（atomic 内同步零锁），loop 在 ≤kPollMs 边界退出。
    static void breakLoop(SerialConn *c) { c->break_.store(true, std::memory_order_relaxed); }

    sp_port *port = nullptr;         // open 装配（找到即入住，删除器双步拆）
    std::atomic<bool> break_{false}; // breakLoop → loop 退出（与会话门铃 stopGate_ 不同物）

    // [仅 worker] 跨 read 的帧重组缓冲（2026-07-18 从 SerialHandle::buffer_ 迁入——"handle 子类
    // 状态全进 conn"[用户]）：连接级 worker 独占状态本就该住连接对象（onRX 攒、随连接生灭，
    // 新连接新缓冲，"跨会话残留"从此结构性不存在——原成员靠成帧扫 sync 兜残留的挂账消解）。
    // 非原子：onRX 独占（worker），onTX 不碰——单线程访问无需同步。
    QByteArray buffer;
};

// ============================================================
// SerialHandle — 串口/云台协议栈具体类（四十三续 Session/Handle 合并：原 SerialSession
// 类消亡，**遗留接口全在此实现**——句柄控制层 conn 四口 + 协议决策层 RX/TX 两口，
// 一类收口）= **Pelco-D 信封知识的完整载体**
//
// ── 句柄控制层（机制面，原 SerialSession）────
// conn 四口：connOpen（找端口/开/配参——句柄一到手即交删除器接管 [四十五续]）/ connLoop
// （回调式——SerialConn::loop 门面已把循环原料包成 pcap_loop 同形 [修二]，本口与
// PcapHandle::connLoop 逐字对仗）/ connBreak（促断——SerialConn::breakLoop 门面对位
// pcap_breakloop）/ connSend（完整帧直发）。句柄即状态（三十三续）：上下架/promote 保活
// 全在 Handle<> 机件——[任意线程] 到手的句柄引用已被 promote 续命，与 worker 拆资源零竞态。
//
// ── 协议件（原 SerialHandle）──── **本官邸零成员**（2026-07-18）
// RX 成帧 onRX [取 conn.buffer 重组 + tryExtractFrame；重组缓冲住 SerialConn，新连接新缓冲、
// 跨会话残留结构性不存在] + TX 信封 onTX [makeFrame，纯函数不看 conn] + 两条长度契约
// [FrameSize / CommandSize——SqafDevice 切帧 / 出词取用]。SyncByte 双栖 [TX 写头 / RX 扫头]
// 随信封知识同住。本族零属地联动（UI 装饰直连本类信号——moc 兑现的虚派发体）。
// ============================================================
class SerialHandle final : public Handle<SerialParams, SerialConn>
{
    Q_OBJECT // 虚派发信号的 moc 兑现地（四十六修三）

public:
    using Handle::Handle; // 构造零职责（(statusBar, onData) 直达基类；本族零联动零自连）

    ~SerialHandle() override { stop(); } // 析构纪律：对象完整期 join（基类 dispatch 调纯虚裁决，join 前对象必须完整）

signals:
    // 连接态信号（moc 兑现的虚派发发射体——基类 run 虚派发即发射）：本族无属地联动，
    // 唯一消费者 = UI 装饰（GMBDock 直连本 PMF）。
    void connectionChanged(bool connected) override;

    // ── 两条公开长度契约（信封的对外全部知识——字节的**含义**不在此列）──
    static constexpr int FrameSize = 7;   // RX 上抛步长（帧定长）：语义消费者按此切帧
    static constexpr int CommandSize = 4; // TX 词汇 payload 定长 {cmd1, cmd2, d1, d2}

private:
    // ══ 句柄控制层（conn 四口 [Handle<> 声明]——机制面：与 SerialConn 打交道，不懂协议；
    //    SerialConn 门面使本节与 PcapHandle 逐口同形）══

    // 真连接：找端口 → **句柄一到手即交删除器接管**（四十五续："删除操作统一用智能指针
    // 完成，不要自己拷贝代码实现"[用户]——失败自清从纪律变结构：此后任何失败路径
    // return 空，删除器自清半成品）→ 开 → 配参。
    [[nodiscard]] std::shared_ptr<SerialConn> connOpen(const SerialParams &params) override
    {
        sp_port *p = nullptr;
        if (sp_get_port_by_name(params.portInfo.portName.toLocal8Bit().constData(), &p) != SP_OK)
            return nullptr; // 空资源不包（删除器无条件解引用，聚合前判空归此）
        const std::shared_ptr<SerialConn> h(new SerialConn{p}, &SerialConn::close);
        const bool ok = sp_open(p, SP_MODE_READ_WRITE) == SP_OK &&
                        sp_set_baudrate(p, params.baudRate) == SP_OK && sp_set_bits(p, params.dataBits) == SP_OK &&
                        sp_set_parity(p, params.parity) == SP_OK && sp_set_stopbits(p, params.stopBits) == SP_OK &&
                        sp_set_flowcontrol(p, SP_FLOWCONTROL_NONE) == SP_OK;
        return ok ? h : nullptr;
    }

    // [worker] 阻塞收循环：回调式（SerialConn::loop 门面——对仗 PcapHandle::connLoop 的
    // pcap_loop 调用）：-2 = 促断退出（clean）；其余负值 = I/O 错 → 重连。**收 shared_ptr、
    // 取自己的 conn.get() 喂门面**（2026-07-18 全栈裁：调用点不替下游解引用——run 传 h 原物；
    // conn 由 L 门担保非空、本口不判空）。**sink 收 (conn,bytes)**——门面回调字节-only，遂绑一个
    // **feed 桥**捕获 conn（每连接一次）装进 user 指针，onChunk 仍字节-only（conn/sink/feed 皆本栈
    // 局部，门面 loop 全程同步阻塞在此）。
    [[nodiscard]] bool connLoop(std::shared_ptr<SerialConn> conn, Sink sink) override
    {
        // sink 返 true(exit) → **回调内置 break_ 标志**（SerialConn::breakLoop 对位 pcap_breakloop）：
        // 门面 loop 下一轮（≤kPollMs 边界）查到即返 -2（== clean）；置标志非阻塞、不中断本回调。
        DataCallback feed = [&conn, &sink](const QByteArray &b) {
            if (sink(conn, b))
                SerialConn::breakLoop(conn.get());
        };
        return SerialConn::loop(conn.get(), onChunk, &feed) == -2;
    }

    // [任意线程] 促断（SerialConn::breakLoop 门面对位 pcap_breakloop——置标志，门面 loop
    // 在 ≤kPollMs 边界退出 clean）。判空归此：空 = 未连接 no-op。
    void connBreak(std::shared_ptr<SerialConn> h) const override
    {
        if (h)
            SerialConn::breakLoop(h.get());
    }

    // [任意线程] 原始发送原语（四十六修五 sendRaw→connSend 改名——句柄控制层统一前缀）：
    // 完整帧原样上线。判空归此（谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返
    // false；值传份额保活整个发送期。与门面 loop 的 blocking_read 并发安全：串口全双工，
    // 读写各自独立（Windows 上各持一套 OVERLAPPED）。
    [[nodiscard]] bool connSend(std::shared_ptr<SerialConn> h, const QByteArray &data) const override
    {
        if (!h)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return sp_blocking_write(h->port, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

    // [worker] SerialConn::loop 回调签名适配（对仗 PcapHandle::onPacket）：回译 user 为
    // **sink**（四十六修四——本对象不入回调），字节块零拷贝包成视图直交出口（视图寿命
    // = 本回调期，onRX append 进缓冲即深拷）。**无前置判断**（用户问"pcap 那边回调
    // 需要判断一下再 dispatch，这里不需要？"——不需要：pcap 的 caplen != len 防截断
    // 采集 [snaplen 裁剪的库特有双账]，串口字节流无双账，n 即真值；错误/超时的分派已在
    // 门面 loop 壳内消化，本口仅于 n > 0 被调）。
    static void onChunk(void *user, const char *data, const int len)
    {
        (*static_cast<DataCallback *>(user))(QByteArray::fromRawData(data, len));
    }

    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    // ══ 协议决策层（RX/TX 两口 [Handle<> 声明]——政策面：懂 Pelco-D，不碰句柄；联动
    //    纯虚已随属地化消亡 [四十六修三]，本族原空体 override 一并湮灭）══

    // [worker] RX 裁决（基类纯虚的本族实现——裁决归此、动作归基类 [四十一续]）：**一次
    // 进料抽一帧**（"目前可以认只有单包"[用户]——每进料恰一裁决，裁决循环已撤）：append
    // 进 **conn 的重组缓冲** 后 QBuffer 伪装 QIODevice 复用 tryExtractFrame 抽一帧返 Decode；
    // 无帧可抽（半帧未齐）返 Drop。余帧/半帧留缓冲随下次进料消化（角度回传流连续，延迟
    // 一个 read 周期）。缓冲住 conn（2026-07-18——本官邸零成员）：新连接新缓冲，跨会话残留
    // 结构性不存在。成帧零参政策——无取材（conn 只用它的 buffer 字段）。
    [[nodiscard]] RXRuling onRX(const QByteArray &chunk, std::shared_ptr<SerialConn> conn) override
    {
        conn->buffer.append(chunk); // 解自己收的 conn->（官邸解引用；conn 因果必非空，本口不判）
        QBuffer cur(&conn->buffer);
        cur.open(QIODevice::ReadOnly);
        const auto frame = tryExtractFrame(&cur);
        conn->buffer.remove(0, cur.pos()); // 丢弃已消费前缀（含跳过的噪声），余帧/半帧留到下次
        if (!frame)
            return {};
        return {RXRuling::Decode, false, *frame};
    }

    // [主] TX 裁决（基类纯虚的本族实现——真信封政策 [修正案二]）：4B 词上 Pelco-D 信封
    // 成 7B 帧（FF + 地址 + 校验和）Encode 下行。长度不对即 payload 非法——Drop 报败，
    // 不猜不补。**conn 一眼不看**（收 shared_ptr 与基类签名对齐，但 Pelco-D 信封是纯函数——
    // 地址固定、无学习态、无需 conn，故不判空不解引用：谁用谁判，本口不用）。
    [[nodiscard]] TXRuling onTX(const QByteArray &cmd, std::shared_ptr<SerialConn>) const override
    {
        if (cmd.size() != CommandSize)
            return {};
        const auto *p = reinterpret_cast<const quint8 *>(cmd.constData());
        return {TXRuling::Encode, true, makeFrame(p[0], p[1], p[2], p[3])};
    }

    // 7 字节帧 + 校验（TX 信封内核，send 与官邸词汇测试共用）：FF 01 cmd1 cmd2 d1 d2 sum
    // （地址固定 0x01；sum = (0x01+cmd1+cmd2+d1+d2) & 0xff，写 byte6）。
    [[nodiscard]] static QByteArray makeFrame(const quint8 cmd1, const quint8 cmd2,
                                              const quint8 d1 = 0, const quint8 d2 = 0)
    {
        quint8 b[FrameSize] = {SyncByte, 0x01, cmd1, cmd2, d1, d2, 0};
        b[6] = std::accumulate(b + 1, b + 6, 0u) & 0xff;
        return {reinterpret_cast<const char *>(b), FrameSize};
    }

    // 成帧 + 完整性校验（消耗字节流）：从 QIODevice 找 sync → peek 余下 6B → 校验和。
    // 成功：消费 7B 返回合法原始帧；坏 sync：消费跳过续扫（垃圾容错——串口噪声本职）；
    // 数据不足：留字节返 nullopt 等下次。
    // read(1) 扫 sync 比 peek(7)+skip 省 6 倍拷贝；成帧后 peek(6)+skip(6) 避免吃了又退。
    [[nodiscard]] static std::optional<QByteArray> tryExtractFrame(QIODevice *dev)
    {
        if (dev->bytesAvailable() < FrameSize)
            return std::nullopt; // 数据不够，连 buffer 都不必构造
        QByteArray buffer(FrameSize, Qt::Uninitialized);
        while (dev->bytesAvailable() >= FrameSize)
        {
            if (dev->read(buffer.data(), 1) != 1)
                return std::nullopt;
            if (static_cast<quint8>(buffer[0]) != SyncByte)
                continue;
            if (dev->peek(buffer.data() + 1, FrameSize - 1) != FrameSize - 1)
                return std::nullopt;
            const auto *p = reinterpret_cast<const unsigned char *>(buffer.constData());
            const auto sum = std::accumulate(p + 1, p + 6, 0u) & 0xff;
            if (p[6] != sum)
                continue;
            dev->skip(FrameSize - 1);
            return buffer;
        }
        return std::nullopt;
    }

    static constexpr quint8 SyncByte = 0xff; // 帧头（TX makeFrame 写 / RX tryExtractFrame 扫——双栖同住）

    // （原 buffer_ 成员已迁 SerialConn::buffer——本官邸从此零成员，纯政策。）
};

// ============================================================
// SerialMoveMeta — 一次云台运动的运行参数（**唯一事实源**，对仗 PcapAcqMeta；原住
// SerialCollector.h，收集器家族随删减令处决后迁此）：协程只表达意图（哪种运动、什么量值），
// 命令 / 看门狗由 Device::start 经官邸公开 build 口就地衍生 [四十续回迁]、判到位由官邸
// onRX 以它为参照。两种互不相交形态用 mode 标注——种类分派收在官邸实现里。
// ============================================================
struct SerialMoveMeta
{
    enum class Mode
    {
        Angle, // 按角度定位：value = 目标作动量（[0]=水平角 [1]=俯仰角）
        Direc, // 按方向连续运动：value = 带符号速度（符号即方向、绝对值即速度，全零=停止）
    };

    Actuation value;
    Mode mode = Mode::Angle;
};

// ============================================================
// SerialDevice — 串口 / 云台 族根 = 模板实例本身（**别名声明，不设类**；对齐 Pcap）
//
//   DeviceBase（锁骨架/非模板） ← DeviceCore<H,M>（状态机件） ← Device<H,M>（编排+看门狗）
//     ← SerialDevice(=别名) ← SqafDevice（型号官邸）
//
// 族根即 `Device<SerialHandle, SerialMoveMeta>`。命令 / 看门狗由 Device::start 经官邸公开
// build 口从唯一事实源 SerialMoveMeta 就地衍生 [四十续回迁]；语义解析 + 判到位在官邸
// onRX（收集器家族已随删减令处决——种类分派 Angle/Direc 收在官邸实现里）。
// 族名只为调用面留（ptz() 出借、RunAwaiter<SerialDevice>、Locker）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的转发信号。
// ============================================================
using SerialDevice = Device<SerialHandle, SerialMoveMeta>;
