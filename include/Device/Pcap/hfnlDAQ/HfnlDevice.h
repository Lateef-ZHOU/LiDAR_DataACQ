#pragma once
#include <memory>
#include <QByteArray>
#include <QList>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 别名族根 PcapDevice = Device<PcapHandle, PcapCollector, PcapAcqMeta>（族级词汇随之而来）
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（HfnlCollector 判齐阈值直读）
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（形参结构体、创建与**所有权**都归本官邸——值成员）

// （常量店已独立成 HfnlConfig.h——型号夹宪法，夹内皆可读、夹外不可及；2026-07-06 修正案：
//   形参结构体只立在通用边界，夹内居民直读宪法，官邸不再摆渡参数。）

// ============================================================
// HfnlCollector — 国实卡原始帧收集器（worker 填、主线程接管）：裸累积，判齐 = 攒够
// HfnlConfig::allSpecByte。
//
// 判齐**逻辑**的唯一载体（数据表达不了），由下方官邸三私有虚之 makeCollector 出——
// 怎么收集是各卡自己的事：收集**逻辑**住此，**类型**上族级交付词汇 PcapCollector
//（协程交付/投帧口按族收窄的空占位基类）。曾名 HfnlResult，2026-07-07 随"Result 不形象"
// 裁决全族改名 Collector。
// ============================================================
class HfnlCollector final : public PcapCollector
{
public:
    HfnlCollector() { reserve(HfnlConfig::allSpecByte); }

private:
    // 双流选 raw（响应器已剥完 UDP 信封、站点交付整包 payload——parseData 用默认占位空产出）。
    // 纯吸收裁决（up/down 空；exit 由基类按 checkComplete 盖章）。
    [[nodiscard]] RxRuling doFeed(const QByteArray &raw, const QByteArray & /*data*/) override
    {
        append(raw);
        return {};
    }

    [[nodiscard]] bool checkComplete() const override { return size() >= HfnlConfig::allSpecByte; }
};

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官（B 方案继承延伸：一台 Device 一种 Task）
//
// 族根即模板实例（别名 PcapDevice = Device<PcapHandle, PcapCollector, PcapAcqMeta>，原族根
// 类已随"空继承级不留"裁决消亡），携带全部机制（锁骨架 / 状态机 / submitRun / 断联取消），
// 本类直接继承，补四件型号事：
//   ① 主动知识公开口 buildCommands / expectedDurationMs（消费者 = RunAwaiter 构造期现场
//      衍生——响应器统一后 Hook 已死，状态机零调用）：p0/p1 命令（与 meta 无关，固定双包）、
//      看门狗（采集时长 + 2s 余量，awaiter 自持）；+ 唯一私有虚 makeCollector（判齐容器
//      HfnlCollector，[主] startRun 现场衍生上架）；
//   ② **值持有 HfnlProcessor**（算 + 汇 + 六图 + 3D 上壳一体）——「由 Device 创建 Processer」
//      的彻底形态（原 HfnlDAQ 模块已裁撤）：图表与累积数据同设备共寿命，断线重连都在。
//      挂载归 AppWindow（经 processor() 出借 widget）；
//   ③ 参数下发口 sendParams——0xAA 参数词汇（原 HfnlTask::buildParams* 三件）与发送收口
//      本官邸：UI（DAQDock）只说意图与数值，成帧 + handle().send 直发、返 bool；
//   ④ 数据链路钩子 consumeData（Device<H,C,M> 私有虚的国实覆写——机制层 finishRun 摘出
//      meta 后自动派发，协程零投帧动作）：frameOf 取共寿帧视图、盖帧时刻，帧 + 参数直投
//      自家 processor_（管线词汇即 (FramePtr, PcapAcqMeta) 二元组）；采集/测试协程对
//      处理器与投帧一并零认知。
// （原"参数分发官邸"职责已随宪法独立而消亡：夹内居民直读 HfnlConfig.h，本类不再摆渡参数。）
// 加国耀 = 平行新增 LidarQDevice + 它自己的店与处理器（常发流无命令 + 帧重组判齐），
// 两实例可同连（各会话独立 BPF 过滤，端口/设备 IP 配得不同即互不干涉）。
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

    // 帧处理器出借（挂载口）：处理器是型号类型，族基 PcapDevice& 给不了——AppWindow 经
    // RUNManager::hfnl() 具体型号出借口取六图 widget 挂载。投帧走下方 consumeData
    // （机制层自动派发），不经此口。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + handle().send
    // 直发（以太/IP/UDP 全信封由 PcapHandle::send 政策口查参组包——2026-07-14 政策入驻），
    // 任一帧失败即 false（&& 短路）。词汇与 p0/p1 启动包同属这张卡的规范，随官邸走——族基
    // 给不了（国耀常发流无参数命令），调用方（DAQDock）经 hfnl() 到达；对仗 GMB 侧官邸
    // SqafDevice::send* 直发口。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return handle().send(buildParams(0x02, gain)) &&      // 0x02 = 增益
               handle().send(buildParams(0x03, maxValue)) &&  // 0x03 = 最大值
               handle().send(buildParams(0x04, durationSec)); // 0x04 = FFT 累积时长（秒）
    }

    // ── 主动知识公开口的国实实现（响应器统一：Hook 已死——唯一消费者 RunAwaiter 构造期
    //    现场衍生，随基类声明域公开；纯函数纪律不变）──
    // 启动命令：p0/p1 固定双包，与 meta 无关（国耀常发流则返空表）。
    [[nodiscard]] QList<QByteArray> buildCommands(const PcapAcqMeta &) const override { return acqCommands(); }
    // 看门狗 = 采集时长 + 2s 余量（awaiter 自持 QTimer；超时=取消本次 run，重试权归协程体）。
    [[nodiscard]] int expectedDurationMs(const PcapAcqMeta &meta) const override
    {
        return (meta.durationSec + 2) * 1000;
    }

private:
    // 判齐容器（唯一私有虚工厂，[主] startRun 现场衍生上架）：判齐是逻辑不是参数，与 meta 无关。
    [[nodiscard]] std::unique_ptr<PcapCollector> makeCollector(const PcapAcqMeta &) const override
    {
        return std::make_unique<HfnlCollector>();
    }

    // 数据链路钩子（Device<H,C,M> 私有虚的国实覆写，[主] finishRun 自动派发——meta 摘出后
    // 的第二春；协程 resume 之后才到这，重活趁协程挂起期做）：本官邸即最终解引用者，判空
    // 在此（取消路径成果为空 → 无帧可投）；frameOf 取共寿帧视图（与协程共享收集器，谁后
    // 释放都安全）、值拷 meta 盖帧时刻（此刻=帧完成时刻，落盘文件名用），直投自家处理器
    // ——管线词汇即 (FramePtr, PcapAcqMeta) 二元组，协程对整条链路零认知。
    void consumeData(const std::shared_ptr<const PcapCollector> &collector,
                     const std::shared_ptr<const PcapAcqMeta> &meta) override
    {
        // 判空 + 判齐都在最终解引用者：取消路径成果空 / 二次 finishRun meta 空 / 看门狗
        // 超时交付**半填**（isComplete 假——脏谱不入管线，协程侧只拿它区分超时与取消）。
        if (!collector || !meta || !collector->isComplete())
            return;
        PcapAcqMeta stamped = *meta;
        stamped.frameTime = QDateTime::currentDateTime();
        processor_.submit(CollectorBase::frameOf(collector), std::move(stamped));
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override buildStopCommand（用基类默认空
    // ——awaiter 递回空表，取消路径逐帧皮零次循环 no-op）。
    // TODO: 硬件支持后 override——解决"上次采集尾巴混进下次"的重入。

    // ── 采集启动命令（p0/p1 双包；原 HfnlTask::buildCommand，随"命令退化为数据"收口官邸）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义未
    // 逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——UDP/IP/以太全
    // 信封由响应器 PcapProcesser 的 TX 裁决查参组包。看门狗超时后的"重发"= 协程重试重新
    // submitRun 再发本双包（重发权归协程体——对齐 V6 RestartReceive 的语义）。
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
