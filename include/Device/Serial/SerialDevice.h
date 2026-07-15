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
#include "Device/HandleBase.h" // HandleBase / SessionBase / DataCallback
#include "Device/Serial/SerialInfo.h" // SerialPortInfo + SerialParams + availablePorts（UI 层轻量入口，独立文件）
#include "Algorithm/SO3.h" // Actuation（SerialMoveMeta::value——角度目标 / 带符号速度的作动量词汇）

// ============================================================
// SerialDevice.h — 串口 / 云台 的完整设备栈（Param + Handle + Meta + Device，一文件）
//
//   SerialParams（参数） + SerialConn（连接句柄）
//     → SerialHandle（协议栈具体类 [四十三续 Session/Handle 合并]：libserialport 四原语 +
//       onSink 成帧 + onSend 信封——Pelco-D 知识完整载体）
//       → SerialMoveMeta（运行词汇） + SerialDevice = Device<SerialHandle, SerialMoveMeta>（别名族根，官邸直接继承）
//
// 连接件/协议件/运行层的通用行为已分别收进 Session<>/HandleBase<>/DeviceCore-Device<H,M>
// （见 SessionBase.h / HandleBase.h / DeviceBase.h），本文件里的具体类因此很薄——遂
// 合并一文件，减少文件数量（对仗 PcapDevice.h）。SerialPortInfo + 枚举独立在 SerialInfo.h
// （UI 组合框的轻量入口，不必为了一个数据结构拖进本文件后半段的设备栈重依赖）。
// ============================================================

// （SerialParams 住 SerialInfo.h——参数内嵌 Info、同属连接前知识；SerialMoveMeta 原住
//   SerialCollector.h，收集器家族随删减令处决后迁本文件别名之前——判到位逻辑进官邸 onSink。）

// ============================================================
// SerialConn — 串口连接句柄（shared_ptr 载体：端口资源 + 促断标志）。**新连接新对象**：
// 上次促断标志随旧句柄湮灭，"open 复位点"纪律结构性消亡。拆解知识住析构（sp 双步拆）
// ——自家类型析构自带，默认删除器即拆资源（对比 pcap_t 外来不透明类型须注入 &pcap_close）。
// ============================================================
struct SerialConn
{
    ~SerialConn()
    {
        if (!port)
            return; // open 装配路径担保非空；判空只为析构自洽，不依赖装配侧承诺
        sp_close(port);
        sp_free_port(port);
    }

    sp_port *port = nullptr;         // open 装配成功才入住（构造后即赋，不半开）
    std::atomic<bool> break_{false}; // breakLoop → loop 退出（atomic 内同步）
};

// ============================================================
// SerialHandle — 串口/云台协议栈具体类（四十三续 Session/Handle 合并：原 SerialSession
// 类消亡，**遗留接口全在此实现**——连接件四原语 + 协议件三裁决，一类收口）=
// **Pelco-D 信封知识的完整载体**
//
// ── 连接件（原 SerialSession）────
// 四原语：open（找端口/开/配参，产句柄）/ loop（阻塞收循环，字节块直进 dispatch）/
// breakLoop（置句柄内标志）/ sendRaw（完整帧直发）。句柄即状态（三十三续）：上下架/
// promote 保活全在 Session 模板层——doSend [任意线程] 到手的句柄引用已被 promote 续命，
// 与 worker 拆资源零竞态。
//
// ── 协议件（原 SerialHandle）────
// RX 成帧 onSink [buffer_ 成员 + tryExtractFrame；跨会话残留由成帧扫 sync 自愈兜底] +
// TX 信封 onSend [makeFrame] + 两条长度契约 [FrameSize / CommandSize——SqafDevice 切帧 /
// 出词取用]。SyncByte 双栖 [TX 写头 / RX 扫头] 随信封知识同住。联动空体（无连接期初始
// 化；UI 装饰直连 SessionBase 真信号）。参数 = 原始参数（端口名/波特率本就是 sp_ 词汇）。
// ============================================================
class SerialHandle final : public HandleBase<SerialParams, SerialConn>
{
public:
    using HandleBase::HandleBase; // 构造零职责（(statusBar, onData) 直达基类）

    ~SerialHandle() override { stop(); } // 析构纪律：对象完整期 join（dispatch 调纯虚裁决，join 前对象必须完整）

    // ── 两条公开长度契约（信封的对外全部知识——字节的**含义**不在此列）──
    static constexpr int FrameSize = 7;   // RX 上抛步长（帧定长）：语义消费者按此切帧
    static constexpr int CommandSize = 4; // TX 词汇 payload 定长 {cmd1, cmd2, d1, d2}

private:
    // ══ 连接件遗留接口（四原语 [Session 声明]）══

    // 真连接：找端口 → 开 → 配参 → 包成句柄（失败自清纪律：任一步败即 close 收拾半成品，
    // 返回空；促断标志住新句柄——天然全新，无复位动作）。
    [[nodiscard]] std::shared_ptr<SerialConn> open(const SerialParams &params) override
    {
        sp_port *p = nullptr;
        if (sp_get_port_by_name(params.portInfo.portName.toLocal8Bit().constData(), &p) != SP_OK)
            return nullptr;
        const bool ok = sp_open(p, SP_MODE_READ_WRITE) == SP_OK &&
                        sp_set_baudrate(p, params.baudRate) == SP_OK && sp_set_bits(p, params.dataBits) == SP_OK &&
                        sp_set_parity(p, params.parity) == SP_OK && sp_set_stopbits(p, params.stopBits) == SP_OK &&
                        sp_set_flowcontrol(p, SP_FLOWCONTROL_NONE) == SP_OK;
        if (!ok)
        {
            sp_close(p); // 对未 open 成功的端口是无害 no-op
            sp_free_port(p);
            return nullptr;
        }
        auto c = std::make_shared<SerialConn>();
        c->port = p; // 装配完成才入住（句柄不半开）
        return c;
    }

    // [worker] 阻塞收循环：read_next 一有数据就直进 dispatch（裁决派发——fromRawData
    //   零拷贝视图，onSink append 进缓冲即深拷，视图寿命恰好覆盖）；
    //   返回 0=超时空转（轮询 break_）；<0=I/O 错 → 重连。
    [[nodiscard]] bool loop(std::shared_ptr<SerialConn> c) override
    {
        QByteArray buf(kChunkBytes, Qt::Uninitialized);
        while (!c->break_.load(std::memory_order_relaxed))
        {
            const int n = sp_blocking_read_next(c->port, buf.data(), kChunkBytes, kPollMs);
            if (n < 0)
                return false;
            if (n > 0)
                dispatch(QByteArray::fromRawData(buf.constData(), n));
        }
        return true;
    }

    // [任意线程] 置标志，loop 在 ≤kPollMs 内退出（clean）。判空归此：空 = 未连接 no-op；
    // 零锁（atomic 内同步）。
    void breakLoop(std::shared_ptr<SerialConn> c) const override
    {
        if (c)
            c->break_.store(true, std::memory_order_relaxed);
    }

    // [任意线程] 原始发送原语（四十三续 send→sendRaw 改名）：完整帧原样上线。判空归此
    // （谁解引用谁判空，喊话随判断走）：空 = 未连接，喊话 + 返 false；值传份额保活整个
    // 发送期。与 loop 的 blocking_read 并发安全：串口全双工，读写各自独立（Windows 上
    // 各持一套 OVERLAPPED）。
    [[nodiscard]] bool sendRaw(std::shared_ptr<SerialConn> c, const QByteArray &data) const override
    {
        if (!c)
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return sp_blocking_write(c->port, data.constData(), data.size(), kSendTimeoutMs) ==
               static_cast<int>(data.size());
    }

    static constexpr int kChunkBytes = 256;         // 单轮最大读取（7B 帧绰绰有余）
    static constexpr unsigned kPollMs = 100;        // read_next 超时 = break_ 轮询周期
    static constexpr unsigned kSendTimeoutMs = 500; // 写超时（7B@9600 约 7ms，宽裕）

    // ══ 协议件遗留接口（三裁决 [HandleBase 声明]）══

    // [主，自连槽] 联动：本族无连接期初始化需求——空体即申告（UI 装饰直连 SessionBase
    // 真信号，不经此）。
    void onConnectionChanged(bool /*connected*/) override {}

    // [worker] RX 裁决（基类纯虚的本族实现——裁决归此、动作归基类 [四十一续]）：**一次
    // 进料抽一帧**（"目前可以认只有单包"[用户]——每进料恰一裁决，裁决循环已撤）：append
    // 进缓冲后 QBuffer 伪装 QIODevice 复用 tryExtractFrame 的 cursor 逻辑抽一帧返 Decode；
    // 无帧可抽（半帧未齐）返 Drop。余帧/半帧留缓冲随下次进料消化（角度回传流连续，延迟
    // 一个 read 周期）。buffer_ 跨会话残留不设清零机制——成帧扫 sync + 校验和天然容错
    // （串口噪声本职），残留字节至多被当噪声跳过。成帧零参政策——无取材。
    [[nodiscard]] RXRuling onSink(const QByteArray &chunk) override
    {
        buffer_.append(chunk);
        QBuffer cur(&buffer_);
        cur.open(QIODevice::ReadOnly);
        const auto frame = tryExtractFrame(&cur);
        buffer_.remove(0, cur.pos()); // 丢弃已消费前缀（含跳过的噪声），余帧/半帧留到下次
        if (!frame)
            return {};
        return {RXRuling::Decode, false, *frame};
    }

    // [主] TX 裁决（基类纯虚的本族实现——真信封政策 [修正案二]）：4B 词上 Pelco-D 信封
    // 成 7B 帧（FF + 地址 + 校验和）Encode 下行。长度不对即 payload 非法——Drop 报败，
    // 不猜不补。
    [[nodiscard]] TxRuling onSend(const QByteArray &cmd) const override
    {
        if (cmd.size() != CommandSize)
            return {};
        const auto *p = reinterpret_cast<const quint8 *>(cmd.constData());
        return {TxRuling::Encode, true, makeFrame(p[0], p[1], p[2], p[3])};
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

    QByteArray buffer_; // [仅 worker] 跨 read 的帧重组缓冲（onSink 独占——send [主] 不碰）
};

// ============================================================
// SerialMoveMeta — 一次云台运动的运行参数（**唯一事实源**，对仗 PcapAcqMeta；原住
// SerialCollector.h，收集器家族随删减令处决后迁此）：协程只表达意图（哪种运动、什么量值），
// 命令 / 看门狗由 Device::start 经官邸公开 build 口就地衍生 [四十续回迁]、判到位由官邸
// onSink 以它为参照。两种互不相交形态用 mode 标注——种类分派收在官邸实现里。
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
// onSink（收集器家族已随删减令处决——种类分派 Angle/Direc 收在官邸实现里）。
// 族名只为调用面留（ptz() 出借、RunAwaiter<SerialDevice>、Locker）。
// 本层对 UI 零认知：连断由 Dock 经 Device 代理 open/close、装饰接线连 const handle() 的转发信号。
// ============================================================
using SerialDevice = Device<SerialHandle, SerialMoveMeta>;
