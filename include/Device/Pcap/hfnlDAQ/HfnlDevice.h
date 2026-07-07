#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 别名族根 PcapDevice = Device<PcapHandle, PcapTask>（族级具体任务 PcapTask 随之而来）
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（HfnlResult 判齐阈值直读）
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（形参结构体、创建与**所有权**都归本官邸——值成员）

// （常量店已独立成 HfnlConfig.h——型号夹宪法，夹内皆可读、夹外不可及；2026-07-06 修正案：
//   形参结构体只立在通用边界，夹内居民直读宪法，官邸不再摆渡参数。）

// ============================================================
// HfnlResult — 国实卡原始帧（worker 填、主线程接管）：裸累积，判齐 = 攒够 HfnlConfig::allSpecByte。
//
// 随 HfnlTask 消亡迁入官邸文件（2026-07-06：makeResult 虚派发点上移设备后，任务收敛为族级
// 具体类，型号夹不再有任务子类）——本卡只剩这一个 Result，是判齐**逻辑**的唯一载体，由下方
// 官邸的 makeResult 工厂出。Result = 收集器（Collector）：官邸出给 Device<H,T> 状态机的
// 收数容器，怎么收集是各卡自己的事——收集**逻辑**住此，**类型**上族级交付词汇 PcapResult
//（协程/改道口按族收窄的空占位基类）。
//（原 Q_DECLARE_METATYPE(HfnlResult*) 系化石随删：结果全程 unique_ptr 经 deliver 直调交付，
// 从不排队 marshal。）
// ============================================================
class HfnlResult final : public PcapResult
{
public:
    HfnlResult() { reserve(HfnlConfig::allSpecByte); }

private:
    void doFeed(const QByteArray &data) override { append(data); }

    [[nodiscard]] bool checkComplete() const override { return size() >= HfnlConfig::allSpecByte; }
};

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官（B 方案继承延伸：一台 Device 一种 Task）
//
// 族根即模板实例（别名 PcapDevice = Device<PcapHandle, PcapTask>，原族根类只剩一条虚工厂
// 已随"空继承级不留"裁决消亡），携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消），
// 本类直接继承，补四件型号事：
//   ① 任务/容器双工厂——makeAcqTask（**非虚**：工厂虚不虚看消费拓扑，RUNManager 用具体
//      成员、DAQDock 经 hfnl()，无族基造任务点——对齐 StdSleepDevice；p0/p1 命令造好随
//      **族级具体任务**填发）+ makeResult（判齐容器 HfnlResult，Device<H,T> 私有虚的国实
//      实现，[worker] 每次重发出新鲜容器）；
//   ② **值持有 HfnlProcessor**（算 + 汇 + 六图 + 3D 上壳一体）——「由 Device 创建 Processer」
//      的彻底形态（原 HfnlDAQ 模块已裁撤）：图表与累积数据同设备共寿命，断线重连都在。
//      挂载归 AppWindow（经 processor() 出借 widget）；
//   ③ 参数下发口 sendParams——0xAA 参数词汇（原 HfnlTask::buildParams* 三件）与发送收口
//      本官邸：UI（DAQDock）只说意图与数值，成帧 + handle().send 直发、返 bool；
//   ④ 成果改道口 submitFrame（Device<H,T> 公开虚的国实覆写）——takeFrame 杀鸡取卵后，
//      从任务原件摘采集参数、盖帧时刻，帧 + 参数直投自家 processor_（管线词汇即
//      (FramePtr, PcapAcqMeta) 二元组）；投帧方（采集/测试协程）对处理器零认知。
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

    // 任务创建（非虚——无族基造任务点，见类注①）：命令现造现发（p0/p1 词汇 → TaskBase
    // 构造期数据）+ 采集参数同期填齐（参数并入任务——任务即一次采集的完整描述），任务即
    // 族级具体 PcapTask。国耀官邸自出同名工厂给空命令表，调用点在各自的具体出借口后面。
    [[nodiscard]] std::shared_ptr<PcapTask> makeAcqTask(const int durationSec, PcapAcqMeta meta) const
    {
        return std::make_shared<PcapTask>(acqCommands(), durationSec, std::move(meta));
    }

    // 成果改道口（Device<H,T> 公开虚的国实实现）：杀鸡取卵（takeFrame，result 按值交回、
    // 调用方手里无残留）后，从**任务原件**摘采集参数、盖帧时刻（改道此刻=帧完成时刻，
    // 落盘文件名用），帧 + 参数直投自家处理器——管线词汇即 (FramePtr, PcapAcqMeta) 二元组。
    // [主] 协程恢复处经设备引用虚派发到此（协程自持任务 shared 到此交回）。
    void submitFrame(std::unique_ptr<const PcapResult> result, std::shared_ptr<const PcapTask> task) override
    {
        PcapAcqMeta meta = task->meta();
        meta.frameTime = QDateTime::currentDateTime();
        processor_.submit(ResultBase::takeFrame(std::move(result)), std::move(meta));
    }

    // 帧处理器出借（挂载口）：处理器是型号类型，族基 PcapDevice& 给不了——AppWindow 经
    // RUNManager::hfnl() 具体型号出借口取六图 widget 挂载。投帧走 submitFrame 虚派发，
    // 不经此口。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + handle().send
    // 直发（以太/IP/UDP 信封由会话的 PcapProtocol::wrap 在 pacSend 时上），任一帧失败即 false
    //（&& 短路）。词汇与 p0/p1 启动包同属这张卡的规范，随官邸走——族基给不了（国耀常发流
    // 无参数命令），调用方（DAQDock）经 hfnl() 到达；对仗 GMB 侧官邸 SqafDevice::send* 直发口。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return handle().send(buildParams(0x02, gain)) &&      // 0x02 = 增益
               handle().send(buildParams(0x03, maxValue)) &&  // 0x03 = 最大值
               handle().send(buildParams(0x04, durationSec)); // 0x04 = FFT 累积时长（秒）
    }

private:
    // 收集器工厂（Device<H,T> 私有虚的国实实现，[worker] 调）：判齐是逻辑不是参数——
    // 问设备不问任务（任务已是族级具体类，零型号知识），每次看门狗重发出一个新鲜容器。
    [[nodiscard]] std::unique_ptr<PcapResult> makeResult(const std::shared_ptr<const PcapTask> &) const override
    {
        return std::make_unique<HfnlResult>();
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override buildStopCommand（用基类默认空）。
    // TODO: 硬件支持后 override——解决"上次采集尾巴混进下次"的重入。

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
