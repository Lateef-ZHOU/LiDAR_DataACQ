#pragma once
#include <memory>
#include <utility> // std::exchange（onRX 判齐成品 move 交出顺手清零）
#include <QByteArray>
#include <QList>
#include <QtGlobal> // quint8、quint16（命令词汇字节）
#include "Device/Pcap/PcapDevice.h" // 别名族根 PcapDevice = Device<PcapHandle, PcapAcqMeta>（族级词汇随之而来）
#include "Device/Pcap/hfnlDAQ/HfnlConfig.h" // 型号夹宪法（onRX 判齐阈值 allSpecByte 直读）
#include "Device/Pcap/hfnlDAQ/HfnlProcessor.h" // 本卡帧处理器（形参结构体、创建与**所有权**都归本官邸——值成员）

// （常量店已独立成 HfnlConfig.h——型号夹宪法，夹内皆可读、夹外不可及；2026-07-06 修正案：
//   形参结构体只立在通用边界，夹内居民直读宪法，官邸不再摆渡参数。）
// （HfnlCollector 已随删减令处决——裸累积 + 判齐 = 攒够 HfnlConfig::allSpecByte 收进下方
//   官邸 onRX，缓冲做官邸成员。）

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官（B 方案继承延伸：一台 Device 一种 Task）
//
// 族根即模板实例（别名 PcapDevice = Device<PcapHandle, PcapAcqMeta>，原族根
// 类已随"空继承级不留"裁决消亡），携带全部机制（锁骨架 / 状态机 / 运行提交 / 超时兜底），
// 本类直接继承，补四件型号事：
//   ① 主动知识公开口 buildCommands / expectedDurationMs：p0/p1 命令（与 meta 无关，固定
//      双包）、看门狗（采集时长 + 2s 余量，Device 看门狗上表）。**消费现状**：只有
//      expectedDurationMs 仍被 Device::start 衍生上表；**buildCommands 暂无消费者**——基类
//      已不硬编码 onStart/onStop [用户]，待本官邸自连 runChanged 自行发（TODO，见
//      DeviceBase 的 runChanged 注）。**在此之前 p0/p1 发不出去，采集不会启动。**+ RX 政策 onRX
//      （裸累积 + 判齐 = 攒够宪法 allSpecByte——原 HfnlCollector 职责收编，缓冲做本官邸
//      成员 [仅 worker]）；
//   ② **值持有 HfnlProcessor**（算 + 汇 + 六图 + 3D 上壳一体）——「由 Device 创建 Processer」
//      的彻底形态（原 HfnlDAQ 模块已裁撤）：图表与累积数据同设备共寿命，断线重连都在。
//      挂载归 AppWindow（经 processor() 出借 widget）；
//   ③ 参数下发口 sendParams——0xAA 参数词汇（原 HfnlTask::buildParams* 三件）与发送收口
//      本官邸：UI（DAQDock）只说意图与数值，成帧 + handle().send 直发、返 bool；
//   ④ **投帧就在 onRX 里**（原数据链路钩子 consumeData 已随"consume 可由 onRX 完成"[用户]
//      处决）：判齐当场盖帧时刻 + 值拷 meta 直投自家 processor_（管线词汇即
//      (FramePtr, PcapAcqMeta) 二元组）——submit 是 [任意线程入口] 信号，[worker] 直发合法，
//      比原先跳一趟主线程再转投少一次线程跳；采集/测试协程对处理器与投帧一并零认知。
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
    // RUNManager::hfnl() 具体型号出借口取六图 widget 挂载。投帧走下方 onRX 判齐处
    // （官邸就地投），不经此口。
    [[nodiscard]] HfnlProcessor &processor() { return processor_; }

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + handle().send
    // 直发（以太/IP/UDP 全信封由 PcapHandle::onTX 裁决组包——四十一续修正案二 TX 裁决器），
    // 任一帧失败即 false（&& 短路）。词汇与 p0/p1 启动包同属这张卡的规范，随官邸走——族基
    // 给不了（国耀常发流无参数命令），调用方（DAQDock）经 hfnl() 到达；对仗 GMB 侧官邸
    // SqafDevice::send* 直发口。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return handle().send(buildParams(0x02, gain)) &&      // 0x02 = 增益
               handle().send(buildParams(0x03, maxValue)) &&  // 0x03 = 最大值
               handle().send(buildParams(0x04, durationSec)); // 0x04 = FFT 累积时长（秒）
    }

    // ── 主动知识公开口的国实实现（Hook 已死——唯一消费者 Device::start 就地衍生
    //    [四十续回迁]，随基类声明域公开；纯函数纪律不变）──
    // 启动命令：p0/p1 固定双包，与 meta 无关（国耀常发流则返空表）。
    [[nodiscard]] QList<QByteArray> buildCommands(const PcapAcqMeta &) const override { return acqCommands(); }
    // 看门狗 = 采集时长 + 2s 余量（Device 看门狗上表；超时=取消本次 run，重试权归协程体）。
    [[nodiscard]] int expectedDurationMs(const PcapAcqMeta &meta) const override
    {
        return (meta.durationSec + 2) * 1000;
    }

private:
    // [worker] RX 政策口（原 HfnlCollector 职责收编）：裸累积 + 判齐 = 攒够宪法 allSpecByte
    // ——判齐是逻辑不是参数，与 meta 无关；meta 地址兼 run 身份戳（同 run 同对象、新 run 新
    // make_shared），首包见新戳即清缓冲——原"新鲜容器上架"的等价物，跨 run 残留自清。
    // 未满 Drop 继续收（默认 {Drop}）；**攒够即就地 consume + Decode 交成品**（原 consumeData
    // 钩子的活随其处决前移至此——"子类判断数据已经收集完成，自己就已经可以着手 consume"[用户]）。
    [[nodiscard]] RXRuling onRX(const QByteArray &raw,
                                const std::shared_ptr<const PcapAcqMeta> &meta) override
    {
        if (!meta)
            return {}; // 谁解引用谁判空（判齐后盖帧时刻要读 *meta）
        // run 身份戳只借 meta 的对象地址，不解引用。
        if (lastRun_ != meta.get())
        {
            lastRun_ = meta.get();
            buf_.clear();
            buf_.reserve(HfnlConfig::allSpecByte);
        }
        buf_.append(raw);
        if (buf_.size() < HfnlConfig::allSpecByte)
            return {}; // 未攒够：Drop 继续收

        // 判齐——**本官邸即消费者，就地投**：值拷 meta 盖帧时刻（此刻=帧完成时刻，落盘文件
        // 名用）直投自家处理器。processor_.submit 是 **[任意线程入口] 信号**（run() 里那条
        // QueuedConnection 派发到处理器 worker），故本函数虽在 [worker] 亦可直发——比原先
        // 跳一趟主线程再转投少一次线程跳，且盖帧时刻取在判齐当场、更准。
        auto frame = std::make_shared<const QByteArray>(std::exchange(buf_, {}));
        PcapAcqMeta stamped = *meta;
        stamped.frameTime = QDateTime::currentDateTime();
        processor_.submit(frame, std::move(stamped));
        return {RXRuling::Decode, false, *frame}; // 成果同时交协程（QByteArray 隐式共享，非深拷）
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override buildStopCommand（用基类默认空
    // ——衍生空表落地，取消路径 Device 连发口零次循环 no-op）。
    // TODO: 硬件支持后 override——解决"上次采集尾巴混进下次"的重入。

    // ── 采集启动命令（p0/p1 双包；原 HfnlTask::buildCommand，随"命令退化为数据"收口官邸）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义未
    // 逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——UDP/IP/以太全
    // 信封由 PcapHandle::onTX 裁决组包。看门狗超时后的"重发"= 协程重试重新发起
    // run 再发本双包（重发权归协程体——对齐 V6 RestartReceive 的语义）。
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

    QByteArray buf_;                // [仅 worker] 收集缓冲（onRX 独占——原 HfnlCollector 的容器）
    const void *lastRun_ = nullptr; // [仅 worker] run 身份戳（meta 对象地址——新 run 首包清缓冲）
};
