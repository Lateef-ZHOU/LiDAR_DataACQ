#pragma once
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 族级词汇 PcapHandle / PcapAcqMeta / ProfilePhase
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（判齐阈值 allSpecByte 直读）
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（创建与所有权归本官邸——值成员）

// ============================================================
// 国实采集卡型号夹的三件套（收集器 / 规格 / 官邸）——分工按 RunBase.h 的"参数 / 收集分家"：
//   · HfnlCollector = **一次尝试**的数据侧：裸累积 + 判齐 + 判齐当场投帧，成品自定读口；
//   · HfnlSpec      = **一次 run** 的参数侧：启动命令 + 时限 + 造斗（长持，看门狗换斗取材于它）；
//   · HfnlDevice    = 子夹最高长官：值持有处理器、出规格（makeSpec）、参数直发口。
// 加国耀 = 平行新增 LidarQ 三件套（常发流无命令 + 帧重组判齐），两实例可同连（各自独立 BPF）。
// ============================================================

// ── HfnlCollector：一次尝试的收集器（一斗 = 一次尝试，超时换斗即天生干净）──────────
// 料斗住在斗里（本型号无跨包状态成员，也无需要跨尝试存活的物理量——对照 SqafCollector 的
// 滑窗注记）：
//   · 空斗 = 该从头收（新尝试天生空斗），首包 reserve 即"已初始化"——写数据与置位是同一
//     个动作；换斗即换料斗，上一轮残留脏不到下一轮；
//   · 上轮残包若仍在路上会喂进新斗，判齐对此的鲁棒性系本官邸内政 [首建观察点；根治见
//     HfnlSpec::buildStop 的 TODO]；
//   · 斗是值语义 QByteArray（[仅 worker] 独占故免 shared 壳），判齐时 move 掏斗即成品。
class HfnlCollector final : public Collector
{
public:
    // meta 值拷一份（本斗的盖章底稿）、处理器按引用（官邸值成员，寿命盖过整个 run）。
    HfnlCollector(PcapAcqMeta meta, HfnlProcessor &processor)
        : meta_(std::move(meta)), processor_(processor) {}

    // [worker] 进料 + 判齐一口：攒够宪法 allSpecByte 即齐。
    // **判齐当场就地投**（型号侧副作用落"返 true 的那次"，见 RunBase.h Collector 契约）：
    // 值拷 meta 盖帧时刻（此刻 = 帧完成时刻，落盘文件名用）直投自家处理器。submit 是
    // [任意线程入口] 信号（QueuedConnection 派发到处理器 worker），本函数虽在 [worker] 亦可
    // 直发。move 掏斗即成品（偷指针零深拷）；处理器与使用端各持 COW 份额共享同一块成品。
    bool feed(const QByteArray &raw) override
    {
        if (buf_.isEmpty())                       // 空斗 = 本次尝试该从头收
            buf_.reserve(HfnlConfig::allSpecByte); // 首包预留即"已初始化"
        buf_.append(raw);
        if (buf_.size() < HfnlConfig::allSpecByte)
            return false; // 未攒够：继续收

        PcapAcqMeta stamped = meta_;
        stamped.frameTime = QDateTime::currentDateTime();
        frame_ = std::move(buf_); // 掏斗成品（掏空的料斗回空，本斗此后不再收）
        processor_.submit(frame_, std::move(stamped));
        return true; // 齐了：Device 随即 CAS 摘桩、投递交付
    }

    // ── 型号自定读口（契约里没有取件口：成品形制是型号知识）──
    // 摘桩后本斗只读，使用端 dynamic_pointer_cast 到本型再取。
    [[nodiscard]] const QByteArray &frame() const noexcept { return frame_; }

private:
    const PcapAcqMeta meta_;      // 盖章底稿（[主] 造斗时定，worker 只读）
    HfnlProcessor &processor_;    // 投帧落点（官邸值成员的引用，非空是构造期不变量）
    QByteArray buf_;              // [仅 worker] 跨包料斗
    QByteArray frame_;            // 成品（判齐那一拍写定，此后只读）
};

// ── HfnlSpec：一次 run 的采集参数（[主] const、随 run 长持）────────────────────────
class HfnlSpec final : public RunSpec<HfnlCollector>
{
public:
    HfnlSpec(PcapAcqMeta meta, HfnlProcessor &processor)
        : meta_(std::move(meta)), processor_(processor) {}

    // 启动命令：p0/p1 固定双包，与 meta 无关（国耀常发流则返空表）。看门狗换斗重发即再发本双包
    // （对齐 V6 RestartReceive 语义）。
    [[nodiscard]] QList<QByteArray> buildStart() const override { return acqCommands(); }

    // 停机命令不覆写（基类默认空表 = 无停机协议，连发口零次循环 no-op）：数采硬件暂无 abort
    // 字节协议。
    // TODO: 硬件支持后 override buildStop——解决"上次采集尾巴混进下次"的重入。

    // 单次尝试时限 = 采集时长 + 2s 余量：到点未齐即换新斗重发（重试是 Device 内政，不出协程）。
    [[nodiscard]] int timeoutMs() const override { return (meta_.durationSec + 2) * 1000; }

    // 造斗：每次尝试一只新的（料斗天生干净）。
    [[nodiscard]] HfnlCollector makeCollector() const override { return {meta_, processor_}; }

private:
    // ── 采集启动命令（p0/p1 双包）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义
    // 未逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——全信封由
    // PcapHandle::onTX 组包。
    [[nodiscard]] static QList<QByteArray> acqCommands()
    {
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray::fromRawData(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray::fromRawData(reinterpret_cast<const char *>(p1), sizeof p1)}; // 静态存储期，零拷贝视图安全
    }

    const PcapAcqMeta meta_;   // 本 run 的采集意图（UI 给）
    HfnlProcessor &processor_; // 转交给斗的投帧落点
};

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。模板层携带全部机制，本类补三件型号事：
//   ① 值持有 HfnlProcessor（算 + 汇 + 六图 + 3D 一体）：图表与累积数据同设备共寿命，断线
//      重连都在；挂载归 AppWindow（经 processor() 出借 widget）；
//   ② **规格出口 makeSpec**：创建权归官邸（官邸模式），UI 只说意图（meta），型号侧的引线
//      （此处是处理器）由本口就地绑上——调用面遂无须认识 HfnlProcessor；
//   ③ 参数下发口 sendParams：0xAA 参数词汇归本官邸，UI 只说意图与数值。
// 注：族根别名 PcapDevice 已退役——模板层按**型号规格**参数化后，族基的 SpecType 是族级的，
// 值持有即切片，故 run 不可能经族基启动。调用面改持具体官邸引用（型号知识仍不外泄：走
// makeSpec / sendParams 打包）。
// ============================================================
class HfnlDevice final : public Device<PcapHandle, HfnlSpec>
{
    Q_OBJECT

public:
    // 处理器与设备同生（GUI 线程构造）——statusBar 原样递给处理器：处理器是型号件，自己
    // 有资格持状态栏（statusBar 是 AppWindow 首成员，寿命盖过本设备）。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : Device(statusBar, parent), processor_(statusBar)
    {
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，模板层给不了。投帧走 HfnlCollector 判齐处
    // （斗就地投），不经此口。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 规格出口：把 UI 的意图（meta）与型号侧的引线（processor_）合成一份 run 参数。
    // 调用面拼写：`co_await RunAwaiter(daq, daq.makeSpec(meta))`。
    [[nodiscard]] HfnlSpec makeSpec(PcapAcqMeta meta) { return {std::move(meta), processor_}; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + 模板层 send
    // 下发（本层 onTX 默认直通，以太/IP/UDP 全信封由 PcapHandle::onTX 组包——两层信封各司
    // 其层），任一帧失败即 false。对仗 GMB 侧 SqafDevice::send* 直发口。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return send({buildParams(0x02, gain),          // 0x02 = 增益
                     buildParams(0x03, maxValue),      // 0x03 = 最大值
                     buildParams(0x04, durationSec)}); // 0x04 = FFT 累积时长（秒）
    }

private:
    // 0xAA 参数帧 payload 成帧（词汇内核）：AA + 命令字 + 大端 quint16 值。
    [[nodiscard]] static QByteArray buildParams(const quint8 cmd, const quint16 value)
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return {p, sizeof p};
    }

    HfnlProcessor processor_; // 值成员（声明即所有权）：析构先 quit+wait 停 worker 再亡图
};
