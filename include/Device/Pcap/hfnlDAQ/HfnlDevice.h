#pragma once
#include <memory>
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
//   ① 主动知识公开口 buildStartCommands / expectedDurationMs：p0/p1 命令（与 meta 无关，固定
//      双包）、**重发节拍**（采集时长 + 2s 余量——看门狗到点即重发 p0/p1，不是取消）。
//      消费者 = Device 的 onPreStart（发命令 + 起表）/ onPostStop（停表 + 发停机命令）。
//      + RX 政策 onRX（裸累积 + 判齐 = 攒够宪法 allSpecByte——原 HfnlCollector 职责收编；
//      **料斗住在形参 rs 里**，本官邸无跨包状态成员）；
//   ② **值持有 HfnlProcessor**（算 + 汇 + 六图 + 3D 上壳一体）——「由 Device 创建 Processer」
//      的彻底形态（原 HfnlDAQ 模块已裁撤）：图表与累积数据同设备共寿命，断线重连都在。
//      挂载归 AppWindow（经 processor() 出借 widget）；
//   ③ 参数下发口 sendParams——0xAA 参数词汇（原 HfnlTask::buildParams* 三件）与发送收口
//      本官邸：UI（DAQDock）只说意图与数值，成帧 + 族基 send 下发、返 bool；
//   ④ **投帧就在 onRX 里**（原数据链路钩子 consumeData 已随"consume 可由 onRX 完成"[用户]
//      处决）：判齐当场盖帧时刻 + 值拷 meta 直投自家 processor_（管线词汇即
//      (QByteArray, PcapAcqMeta) 二元组 [三十五裁裸值化]）——submit 是 [任意线程入口] 信号，[worker] 直发合法，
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

    // 参数下发（UI 一钮三帧：增益 / 最大值 / FFT 累积时长）：0xAA 词汇就地成帧 + 族基 send
    // 下发（本层 onTX 默认直通 → 以太/IP/UDP 全信封由 PcapHandle::onTX 裁决组包——两层信封
    // 各司其层），任一帧失败即 false（&& 短路）。词汇与 p0/p1 启动包同属这张卡的规范，随官邸
    // 走——族基给不了（国耀常发流无参数命令），调用方（DAQDock）经 hfnl() 到达；对仗 GMB 侧
    // 官邸 SqafDevice::send* 直发口（**两边同步改走族基 send**，见其注）。
    bool sendParams(const quint16 gain, const quint16 maxValue, const quint16 durationSec) const
    {
        return send(buildParams(0x02, gain)) &&      // 0x02 = 增益
               send(buildParams(0x03, maxValue)) &&  // 0x03 = 最大值
               send(buildParams(0x04, durationSec)); // 0x04 = FFT 累积时长（秒）
    }

    // ── 主动知识公开口的国实实现（Hook 已死——唯一消费者 Device::start 就地衍生
    //    [四十续回迁]，随基类声明域公开；纯函数纪律不变）──
    // 启动命令：p0/p1 固定双包，与 meta 无关（国耀常发流则返空表）。
    [[nodiscard]] QList<QByteArray> buildStartCommands(std::shared_ptr<const PcapAcqMeta>) const override { return acqCommands(); }
    // 重发节拍 = 采集时长 + 2s 余量（Device::onPreStart 上表）：到点即**重发 p0/p1 + 置
    // restart 位（worker 下一包清斗从头收）**——不是取消，重试权在设备层 [三十八裁重启位]。
    [[nodiscard]] int expectedDurationMs(std::shared_ptr<const PcapAcqMeta> meta) const override
    {
        return (meta->durationSec + 2) * 1000; // 用者自解 meta->（全栈裁补：onPreStart 透传，不代解）
    }

private:
    // [worker] RX 判齐口（原 HfnlCollector 职责收编；返回 QByteArray——空=未齐 / 非空=齐+成品
    // [三十五裁裸值]）：
    // 裸累积 + 判齐 = 攒够宪法 allSpecByte——判齐是逻辑不是参数，与 meta 无关（meta 只在判齐后盖
    // 帧时刻用）。未满即返空帧继续收；**攒够即就地 consume（投处理器）+ 返回成品**（原
    // consumeData 钩子的活随其处决前移至此——"子类判断数据已经收集完成，自己就已经可以着手
    // consume"[用户]）。
    //
    // **料斗住在 rs 里，不再是本官邸成员**（2026-07-17 用户裁："RunState 里没有原始数据……
    // 如果让 worker 线程在其他地方存储的话，就会遇到状态同步问题"）。原 buf_ 成员 + onInit
    // 虚口 + needInit 原子位这三件套一并消亡，换来：
    //   · **空斗 = 该从头收**：新 run 天生空斗；看门狗重发 = 置 restart 位、基类 dispatch_
    //     代清斗（三十八裁——载体不换，主线程仍不碰斗）。**首包 reserve 即"已初始化"**——
    //     写数据与置位是同一个动作（"数据自身代表着 needInit 语义"[用户]）；
    //   · 主线程碰不到斗（普通成员、worker 独占）⇒ 原先"主线程想清 [仅 worker] 缓冲就是数据
    //     竞争"的撞点结构性消失；
    //   · 斗随 rs 走 ⇒ 换 run 即换斗，旧残留没有机会脏到下一个 run；
    //   · **斗是值语义 QByteArray**（2026-07-19 十九裁运行期参数模板化：RunT 默认即它——
    //     [仅 worker] 线程安全已定 ⇒ shared 壳免，每 run 的造斗 heap 亦免；三十五裁帧词汇
    //     裸值化后判齐时 move 掏斗**直接就是成品**，连"上抬 shared 壳"那次 heap 也免）。
    [[nodiscard]] QByteArray onRX(const QByteArray &raw, std::shared_ptr<RunState> rs) override
    {
        QByteArray &buf = rs->collector; // 解自己收的 rs->；值斗直读直写——热路径零二级原子加载（十六/十九裁）
        if (buf.isEmpty()) // 空斗 = 本 run 该从头收（新 run 天生空 / 看门狗重启位由 dispatch_ 代清——三十八裁）
            buf.reserve(HfnlConfig::allSpecByte); // 首包预留即"已初始化"——写数据与置位是同一个动作
        buf.append(raw);
        if (buf.size() < HfnlConfig::allSpecByte)
            return {}; // 未攒够：空帧 = 未齐，继续收

        // 判齐——**本官邸即消费者，就地投**：值拷 meta 盖帧时刻（此刻=帧完成时刻，落盘文件
        // 名用）直投自家处理器。processor_.submit 是 **[任意线程入口] 信号**（run() 里那条
        // QueuedConnection 派发到处理器 worker），故本函数虽在 [worker] 亦可直发——比原先
        // 跳一趟主线程再转投少一次线程跳，且盖帧时刻取在判齐当场、更准。
        // **move 掏斗即成品**（十九裁值斗 + 三十五裁裸值：原"斗搬进 shared<const> 上抬"的那次
        // heap 也免——QByteArray move 偷指针零深拷，掏空的斗回空即"下 run 从头收"），处理器与
        // 协程各持 COW 份额共享同一块成品；本 run 就此结束（基类 dispatch_ 判齐后摘弱桩止
        // 后续喂、投弱递交 [三十八裁]——斗随 rs 亡；看门狗只置 restart 位不碰斗）。
        PcapAcqMeta stamped = *rs->meta; // 非空是 RunState 的构造期不变量（start 门卫判过）
        stamped.frameTime = QDateTime::currentDateTime();
        const QByteArray frame = std::move(buf); // 掏斗；const 封 detach（三十五裁）
        processor_.submit(frame, std::move(stamped));
        return frame; // 非空 = 齐，返回的就是成品（与 processor 那份隐式共享，非深拷）
    }

    // 中止命令：数采硬件暂无 abort 字节协议，故不 override buildStopCommand（用基类默认空
    // ——衍生空表落地，取消路径 Device 连发口零次循环 no-op）。
    // TODO: 硬件支持后 override——解决"上次采集尾巴混进下次"的重入。

    // ── 采集启动命令（p0/p1 双包；原 HfnlTask::buildCommand，随"命令退化为数据"收口官邸）──
    // 字节序列按位保真搬自 V6 的 DAQNPCapture::SendStartReceive（现场标定的魔法字节，含义未
    // 逆向；两包仅第 12/13 字节不同：{32,6} vs {54,0}）。此处只出 payload——UDP/IP/以太全
    // 信封由 PcapHandle::onTX 裁决组包。看门狗到点即**同 meta 重发本双包**（置 restart 位
    // 再走一次 onPreStart [三十八裁]——对齐 V6 RestartReceive 的语义）。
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
    // （原 buf_ [仅 worker] 收集缓冲已随"收集器住进 RunState"消亡——本官邸从此**无跨包状态**，
    //   料斗跟着 run 走，见 onRX。）
};
