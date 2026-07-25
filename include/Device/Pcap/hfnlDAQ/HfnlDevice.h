#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 别名族根 PcapDevice = Device<PcapHandle, PcapAcqMeta>（族级词汇随之而来）
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（onRX 判齐阈值 allSpecByte 直读）
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（创建与所有权归本官邸——值成员）

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。族根别名携带全部机制，本类补四件型号事：
//   ① 主动知识口 buildStartCommands / expectedDurationMs（p0/p1 固定双包；超时时限 =
//      采集时长 + 2s 余量）；
//   ② RX 政策 onRX：裸累积 + 判齐（攒够宪法 allSpecByte）+ 判齐当场就地投帧；
//   ③ 值持有 HfnlProcessor（算 + 汇 + 六图 + 3D 一体）：图表与累积数据同设备共寿命，
//      断线重连都在；挂载归 AppWindow（经 processor() 出借 widget）；
//   ④ 参数下发口 sendParams：0xAA 参数词汇归本官邸，UI 只说意图与数值。
// 加国耀 = 平行新增 LidarQDevice + 它自己的宪法与处理器（常发流无命令 + 帧重组判齐），
// 两实例可同连（各自独立 BPF 过滤，端口/设备 IP 配得不同即互不干涉）。
// ============================================================
class HfnlDevice final : public PcapDevice
{
    Q_OBJECT

public:
    // 处理器与设备同生（GUI 线程构造）——statusBar 原样递给处理器：处理器是型号件，自己
    // 有资格持状态栏（statusBar 是 AppWindow 首成员，寿命盖过本设备）。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : PcapDevice(statusBar, parent), processor_(statusBar)
    {
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，族基 PcapDevice& 给不了。投帧走下方 onRX
    // 判齐处（官邸就地投），不经此口。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + 族基 send
    // 下发（本层 onTX 默认直通，以太/IP/UDP 全信封由 PcapHandle::onTX 组包——两层信封各司
    // 其层），任一帧失败即 false。对仗 GMB 侧 SqafDevice::send* 直发口。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return send({buildParams(0x02, gain),          // 0x02 = 增益
                     buildParams(0x03, maxValue),      // 0x03 = 最大值
                     buildParams(0x04, durationSec)}); // 0x04 = FFT 累积时长（秒）
    }

    // ── 主动知识口（消费者 = RunAwaiter；纯函数纪律：同 meta 同输出）──
    // 启动命令：p0/p1 固定双包，与 meta 无关（国耀常发流则返空表）。
    [[nodiscard]] QList<QByteArray> buildStartCommands(std::shared_ptr<const PcapAcqMeta>) const override { return acqCommands(); }
    // 超时时限 = 采集时长 + 2s 余量：到点仍未收齐即上报超时，重来一轮归协程。
    [[nodiscard]] int expectedDurationMs(std::shared_ptr<const PcapAcqMeta> meta) const override
    {
        return (meta->durationSec + 2) * 1000; // 用者自解 meta->
    }

private:
    // [worker] RX 判齐口：裸累积 + 判齐 = 攒够宪法 allSpecByte（判齐是逻辑不是参数，meta
    // 只在判齐后盖帧时刻用）。空帧 = 未齐继续收；攒够即就地 consume（投处理器）+ 返回成品。
    // 料斗住在 rs 里，本官邸无跨包状态成员：
    //   · 空斗 = 该从头收（新 run 天生空斗）；首包 reserve 即"已初始化"——写数据与置位是
    //     同一个动作；斗随 rs 走，换 run 即换斗，旧残留脏不到下一个 run；
    //   · 重来一轮 = 新 run 新斗（天生干净）——但上轮残包若仍在路上会喂进新斗，判齐对
    //     此的鲁棒性系本官邸内政 [首建观察点；根治见下方停机命令 TODO]；
    //   · 斗是值语义 QByteArray（[仅 worker] 独占故免 shared 壳），判齐时 move 掏斗直接
    //     就是成品。
    [[nodiscard]] QByteArray onRX(const QByteArray &raw, std::shared_ptr<RunState> rs) override
    {
        QByteArray &buf = rs->run.buf; // 值斗直读直写——热路径零二级原子加载
        if (buf.isEmpty()) // 空斗 = 本 run 该从头收
            buf.reserve(HfnlConfig::allSpecByte); // 首包预留即"已初始化"
        buf.append(raw);
        if (buf.size() < HfnlConfig::allSpecByte)
            return {}; // 未攒够：空帧 = 未齐，继续收

        // 判齐——本官邸即消费者，就地投：值拷 meta 盖帧时刻（此刻 = 帧完成时刻，落盘文件
        // 名用）直投自家处理器。submit 是 [任意线程入口] 信号（QueuedConnection 派发到处理
        // 器 worker），本函数虽在 [worker] 亦可直发。move 掏斗即成品（偷指针零深拷，掏空的
        // 斗回空即"下 run 从头收"）；处理器与协程各持 COW 份额共享同一块成品。
        PcapAcqMeta stamped = *rs->run.meta; // 非空是等待器构造期不变量
        stamped.frameTime = QDateTime::currentDateTime();
        const QByteArray frame = std::move(buf); // 掏斗；const 封 detach
        processor_.submit(frame, std::move(stamped));
        return frame; // 非空 = 齐，返回的就是成品（与 processor 那份隐式共享，非深拷）
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override buildStopCommand（基类默认空表
    // ——取消路径连发口零次循环 no-op）。
    // TODO: 硬件支持后 override——解决"上次采集尾巴混进下次"的重入。

    // ── 采集启动命令（p0/p1 双包）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义
    // 未逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——全信封由
    // PcapHandle::onTX 组包。超时重来一轮即再发本双包（对齐 V6 RestartReceive 语义）。
    [[nodiscard]] static QList<QByteArray> acqCommands()
    {
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray::fromRawData(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray::fromRawData(reinterpret_cast<const char *>(p1), sizeof p1)}; // 静态存储期，零拷贝视图安全
    }

    // 0xAA 参数帧 payload 成帧（词汇内核）：AA + 命令字 + 大端 quint16 值。
    [[nodiscard]] static QByteArray buildParams(const quint8 cmd, const quint16 value)
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return {p, sizeof p};
    }

    HfnlProcessor processor_; // 值成员（声明即所有权）：析构先 quit+wait 停 worker 再亡图
};
