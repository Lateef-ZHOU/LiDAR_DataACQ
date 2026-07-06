#pragma once
#include <memory>
#include <QByteArray>
#include <QDateTime> // currentDateTime（submitFrame 的帧时刻）
#include <QList>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 族根 PcapDevice（Device<PcapHandle, PcapTask> + 虚工厂契约）
#include "Device/Pcap/hfnlDAQ/HfnlTask.h" // 本卡任务（命令由本官邸工厂填发；判齐直读宪法）
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（形参结构体、创建与**所有权**都归本官邸——值成员）

// （常量店已独立成 HfnlConfig.h——型号夹宪法，夹内皆可读、夹外不可及；2026-07-06 修正案：
//   形参结构体只立在通用边界，夹内居民直读宪法，官邸不再摆渡参数。本官邸自身已无店值
//   消费：p0/p1 与 0xAA 词汇是魔法字节，不含店值。）

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官（B 方案继承延伸：一台 Device 一种 Task）
//
// 族根 PcapDevice 携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消），本类补四件型号事：
//   ① makeAcqTask（族基虚工厂的国实实现）——上层持 PcapDevice& 调用；启动命令 p0/p1 在此
//      造好、作为 TaskBase 构造期数据随任务填发（命令词汇全体收口官邸），任务只剩判齐；
//   ② **值持有 HfnlProcessor**（算 + 汇 + 六图 + 3D 上壳一体）——「由 Device 创建 Processer」
//      的彻底形态（原 HfnlDAQ 模块已裁撤）：图表与累积数据同设备共寿命，断线重连都在。
//      挂载归 AppWindow（经 processor() 出借 widget）；
//   ③ 参数下发口 sendParams——0xAA 参数词汇（原 HfnlTask::buildParams* 三件）与发送收口
//      本官邸：UI（DAQDock）只说意图与数值，成帧 + handle().send 直发、返 bool；
//   ④ 帧汇点 submitFrame（族基虚汇点的国实实现）——帧 + 出处元数据 → HfnlProcessTask →
//      自家 processor_：投帧方（采集/测试协程）经族基到达，对处理器零认知。
// （原"参数分发官邸"职责已随宪法独立而消亡：夹内居民直读 HfnlConfig.h，本类不再摆渡参数。）
// 加国耀 = 平行新增 LidarQDevice + 它自己的店与处理器（常发流无命令 + 帧重组判齐），
// 两实例可同连（BPF 过滤器护栏要求端口/设备 IP 至少一处不同）。
// ============================================================
class HfnlDevice final : public PcapDevice
{
    Q_OBJECT

public:
    // 处理器与设备同生（GUI 线程构造：本类是 RUNManager 值成员、随 AppWindow 起）——statusBar
    // 原样递给处理器：处理器是型号件，自己有资格持状态栏，不在此处类型消除成 std::function
    // （statusBar 是 AppWindow 首成员，寿命盖过本设备）；量程/维度处理器自读宪法装配。
    explicit HfnlDevice(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : PcapDevice(statusBar, parent), processor_(statusBar)
    {
    }

    // 任务创建：命令现造现发（p0/p1 词汇 → TaskBase 构造期数据）。虚派发点即本工厂——
    // 族基收参数、官邸出命令与任务；国耀官邸同参数给空命令表 + 帧重组判齐，协程一字不改。
    [[nodiscard]] std::shared_ptr<PcapTask> makeAcqTask(const int durationSec) const override
    {
        return std::make_shared<HfnlTask>(acqCommands(), durationSec);
    }

    // 帧汇点（族基虚汇点的国实实现）：帧 + 出处元数据 → 自家处理管线（HfnlProcessTask →
    // processor_）。杀鸡取卵（takeFrame）在此完成；frameTime 取投帧时刻（与原协程侧行为一致）。
    void submitFrame(std::unique_ptr<const PcapResult> result, PcapAcqMeta meta) override
    {
        processor_.submit(std::make_shared<HfnlProcessTask>(
            ResultBase::takeFrame(std::move(result)), meta.save, std::move(meta.sessionTime),
            std::move(meta.tag), QDateTime::currentDateTime(), std::move(meta.world), meta.phase));
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，族基 PcapDevice& 给不了——AppWindow 经
    // RUNManager::hfnl() 具体型号出借口取六图 widget 挂载。投帧已族基化（submitFrame），
    // 不再走此口。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + handle().send
    // 直发（以太/IP/UDP 信封由会话的 PcapProtocol::wrap 在 pacSend 时上），任一帧失败即 false
    //（&& 短路）。词汇与 p0/p1 启动包同属这张卡的规范，随官邸走——族基给不了（国耀常发流
    // 无参数命令），调用方（DAQDock）经 hfnl() 到达；对仗 GMB 侧 SerialProtocol::build* + send。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return handle().send(buildParams(0x02, gain)) &&      // 0x02 = 增益
               handle().send(buildParams(0x03, maxValue)) &&  // 0x03 = 最大值
               handle().send(buildParams(0x04, durationSec)); // 0x04 = FFT 累积时长（秒）
    }

private:
    // ── 采集启动命令（p0/p1 双包；原 HfnlTask::buildCommand，随"命令退化为数据"收口官邸）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义未
    // 逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——UDP 信封由会话的
    // PcapProtocol::wrap 在 pacSend 时上。看门狗超时（onResendTimeout）原样重发本双包，
    // 对齐 V6 RestartReceive 的语义。
    [[nodiscard]] static QList<QByteArray> acqCommands()
    {
        static constexpr quint8 p0[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 32, 6, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        static constexpr quint8 p1[] = {0, 16, 103, 0, 177, 134, 170, 0, 204, 221, 238, 170, 54, 0, 0,
                                        0, 0,  0,   0, 0,   0,   0,   0, 0,   0,   0,   0,   0,  0};
        return {QByteArray(reinterpret_cast<const char *>(p0), sizeof p0),
                QByteArray(reinterpret_cast<const char *>(p1), sizeof p1)};
    }

    // 0xAA 参数帧 payload 成帧（词汇内核）：AA + 命令字 + 大端 quint16 值。
    [[nodiscard]] static QByteArray buildParams(const quint8 cmd, const quint16 value)
    {
        QByteArray p;
        p.append(static_cast<char>(0xAA));
        p.append(static_cast<char>(cmd));
        p.append(static_cast<char>(value >> 8 & 0xFF));
        p.append(static_cast<char>(value & 0xFF));
        return p;
    }

    HfnlProcessor processor_; // 值成员（声明即所有权）：析构先 quit+wait 停 worker 再亡图
};
