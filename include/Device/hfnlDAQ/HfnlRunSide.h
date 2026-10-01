#pragma once
#include <QByteArray>
#include <QDateTime>       // 首包盖 frameTime（fromStdTimePoint 收 RxTime）
#include <QList>
#include <QtGlobal>        // quint64（谱元素字节）/ qint64 + Q_INT64_C（3D 值域上界）
#include "Device/DAQCollector.h"          // Collector 契约基类 + CollectorLike 钉扣

// ============================================================
// HfnlRunSide.h — 国实卡型号夹的**运行侧**：常量店 + 收集器（2026-09-05 起规格并入其中）。
// 文件名不叫 Config：Config 该是纯常量店（同族 SqafConfig.h 那样），而本文件还装着两个有
// 行为的类；名随其实。内部的 `namespace HfnlConfig` 保持原名——那一段确实只是常量店。
// 夹内皆可读、夹外不可及（UI 型号页直读常量者除外：国实卡设备页）。
// 名字带型号前缀而非裸"DeviceConfig"：装配根同 TU 包含多家设备头，裸名 namespace 会静默
// 合并撞名。
//
// **为什么这两样在一起**：常量（判齐阈值 / 谱维度 / 采集参数量程）正是收集器的取材处。
// 原先此处还有一个 HfnlSpec（命令 / 时限 / 造斗），2026-09-05 整个并进 HfnlCollector——
// 合并史与"指示区 / 收集区"那条纪律见 RunBase.h 的 Collector 类注。
// **为什么官邸不在这儿**：HfnlDevice 值持有六路数据汇与 HfnlWorker（重依赖：图表 + 3D + 落盘），而
// HfnlWorker 反过来要运行侧的完整定义——若运行侧跟官邸同住，
// 就成了 官邸↔处理器 互相 include 的环（`#pragma once` 下先进者的后半段被跳过，正好是对方
// 要的那半）。整簇与官邸分家，处理器那条重依赖遂只挂在官邸一侧，环自然不成立。
// 本文件对下只依赖 RunBase.h / Qt，是型号夹里的叶子。
// ============================================================
namespace HfnlConfig {
    // ── 谱矩阵维度 + 帧内偏移（以 quint64 元素计）────────────────
    static constexpr int homSpecDbin = 80;
    static constexpr int homSpecFreq = 160;
    static constexpr int cdlSpecDbin = 400;
    static constexpr int cdlSpecFreq = 80;
    static constexpr int homSpecElement = homSpecDbin * homSpecFreq;
    static constexpr int cdlSpecElement = cdlSpecDbin * cdlSpecFreq;
    static constexpr int allSpecElement = homSpecElement + cdlSpecElement;
    static constexpr int homSpecElementIndex = 0;
    static constexpr int cdlSpecElementIndex = homSpecElementIndex + homSpecElement;

    // ── 物理换算（频率 → 风速、距离门 → 距离）────────────────────
    static constexpr double homFreq2WsSlope = 500. / 1024. * 1.55 / 2.;
    static constexpr double cdlFreq2WsSlope = 500. / 512. * 1.55 / 2.;
    static constexpr double homFreq2WsIntercept = -homSpecFreq * homFreq2WsSlope / 2.;
    static constexpr double cdlFreq2WsIntercept = -cdlSpecFreq * cdlFreq2WsSlope / 2.;
    static constexpr double homDBinDist = 150.;
    static constexpr double cdlDBinDist = 60.;

    // ── 包载荷字节结构（"UDP Packet 内部的样子"）────────────────
    // udpPacketByte 是 UDP 传输级常量（"UDP 这个层次"，本属接收层）；此处仅为算包数暂放，
    // 且包数目前无消费者（reassembly 未实现），待接收层落地时下沉。
    static constexpr int udpPacketByte = 1024;
    static constexpr int elementByte = sizeof(quint64);
    static constexpr int homSpecByte = elementByte * homSpecElement;
    static constexpr int cdlSpecByte = elementByte * cdlSpecElement;
    static constexpr int allSpecByte = homSpecByte + cdlSpecByte;
    static constexpr int homSpecPacket = homSpecByte / udpPacketByte;
    static constexpr int cdlSpecPacket = cdlSpecByte / udpPacketByte;
    static constexpr int allSpecPacket = homSpecPacket + cdlSpecPacket;

    // ── 采集参数默认值/范围 ─────────────────────────────────────────────────
    // **[2026-09-06] 增益 / 最大值六个常量已迁走**：它们是**国耀卡的**参数，早年误记在本卡
    // 名下（与那条 0xAA 参数报文是同一笔错误，且比本轮对话早得多）。现住 LidarQConfig。
    static constexpr int durationDefault = 1; // 曝光时长（秒）——语义见 durationSec_ 注
    static constexpr int durationMin = 1;
    static constexpr int durationMax = 3600; // 范围待确认

    // ── 绘图显示范围（随卡走；原 AppConfig::PLT3D*/PLT2D*——AppConfig 不再为型号内参数负责）──
    // 3D 功率谱值域：HOM 像素 = I²+Q²（I/Q 各 21bit）物理最大 ≈ 8.8×10¹²，CDL 像素 42bit
    // ≈ 4.4×10¹²——valMax 统一取整数上界 10¹³；轴量程即谱维度（0..dbin / 0..freq），直取帧常量。
    static constexpr qint64 plt3dValMin = 0;
    static constexpr qint64 plt3dValMax = Q_INT64_C(9999999999999);
    // 2D 风速|CNR：Dist 上限 = 门数 × 门距；WS ±60 m/s、CNR ±25 dB 为物理范围（两通道同）。
    // （距离范围那三个数已于 2026-09-27 删除：它们恒等于「门数 × 每门距离」，
    //   Wind2DPanel 自己就推得出来，摆在这儿是给同一个数开第二本账。）
    static constexpr int plt2dWsMin = -60;
    static constexpr int plt2dWsMax = 60;
    static constexpr int plt2dCnrMin = -25;
    static constexpr int plt2dCnrMax = 25;
    // 风羽图环长：**24 小时 ÷ 平均 20 s 一列**（用户 2026-10-01 定的平均间隔；一列 = 一次
    // 风廓线反演 = 一轮波束）。从前记的是 ≈24h @ 10s/列 = 8640。
    // 与角度图同一条道理：**时间宽度不确定，确定的是环长**——轮时长随停稳等待 / 累积时间变，
    // 本数只按平均值预估，实际覆盖多久由 boundsX 现问数据。
    static constexpr int barbMaxColumns = 4320;
} // namespace HfnlConfig

// ── HfnlCollector：**一次 run 的全部**——参数 + 命令 + 时限 + 攒料判齐 + 造下一只 ────────
// （2026-09-05 由原 HfnlCollector + HfnlSpec 合并，理由见 RunBase.h 的 Collector 类注。）
//
// **两区分明**（合并后最要紧的一条，由 const 兑现）：
//   · 指示区（const）= 本次 run 的参数：采集时长（时限的唯一来源）+ 落盘开关 / 会话键 / 标签
//     （判齐后消费端取材用）。出生即定，多线程只读——`makeSelf() const` 只读它，故主线程换斗
//     可以与 worker 进料并发。
//   · 收集区（非 const）= [仅 worker] 料斗与帧时刻。
//
// 料斗住在斗里（本型号无跨包状态成员）：空斗 = 该从头收（新尝试天生空斗），构造期 reserve 一次
// 备齐；换斗即换料斗，上一轮残留脏不到下一轮。上轮残包若仍在路上会喂进新斗，判齐对此的鲁棒性
// 系本官邸内政 [首建观察点；根治见 buildStop 的 TODO]。
class HfnlCollector final : public DAQCollector
{
public:
    // 参数序：本卡自有参数在前，后处理参数在后。类型互不相同（int / bool / QDateTime /
    // QString）使误序不易发生——这是舍弃具名初始化后唯一的护栏，改动本 ctor 时须保持它。
    explicit HfnlCollector(const int durationSec) : durationSec_(durationSec)
    {
        // 料斗容量构造期一次备齐：斗是 per-attempt 的，**构造本身就是"这轮从头收"**，故不必再
        // 用"斗空不空"去问一遍（那是收集器还长寿时的残留判断，每包白跑一次）。
        buf_.reserve(HfnlConfig::allSpecByte);
    }

    // ── 指示区：命令 / 时限 / 造下一只（[主]，纯函数纪律：同参数同输出）──
    // 启动命令：p0/p1 固定双包，现与参数无关。看门狗换斗重发即再发本双包（对齐 V6
    // RestartReceive 语义）。
    // **[预留] 曝光时长本该编在这里**：durationSec_ 的语义是"卡累积这么久再吐一张谱"，那是
    // 启动这次采集的参数。目前卡没实现这个功能（是采集卡落后于我们），故本口暂时不吃它，
    // 它眼下只兑现了 timeoutMs 那一半用途。卡跟上之后改的是 acqCommands，本口签名不变。
    [[nodiscard]] QList<QByteArray> buildStart() const override { return acqCommands(); }
    // buildStop 不覆写（走基类默认的空表 = 无停机协议）：数采硬件暂无 abort 字节协议。
    // TODO: 硬件支持后就地补一个同名口——解决"上次采集尾巴混进下次"的重入。
    // 单次尝试时限 = 采集时长 + 2s 余量：到点未齐即换新斗重发（重试是 Device 内政，不出协程）。
    [[nodiscard]] int timeoutMs() const override { return (durationSec_ + 2) * 1000; }
    // 造下一只：同参数、空收集区。**只读 const 成员**，故与 worker 的 feed 并发安全。
    [[nodiscard]] std::shared_ptr<DAQCollector> makeSelf() const override
    {
        return std::make_shared<HfnlCollector>(durationSec_);
    }

    // ── 收集区：[worker] 进料 + 判齐一口 ──
    // 攒够宪法 allSpecByte 即齐。盖帧时刻改在**首包**那一拍（落盘
    // 文件名用；本处是观察到"齐"的第一现场，故章由本斗盖，不留给下游"别忘了盖"的坑）。
    // **不掏斗**：判齐即 Device CAS 摘状态，worker 此后再不会喂这只斗，成品就是料斗本身。
    // 消费**不在此处**：收齐了由 Device 交付，编排层再经族口 `consume` 交回族层、投给 worker。
    // 成品 ⟺ 盖过章。`frameTime_` 正是"收齐"那一刻的唯一记录，故本口与 feed 的返回值同源。
    // 本斗的数据**此刻齐不齐**。问的是状态不是履历——因为消费端要读的正是数据本身，
    // "曾经齐过"对它没有意义（见 LidarQCollector::settled 的那条反例）。
    // 取件口 `frame()` 用的是同一个谓词：**一个条件，两处用**，谓词与取件不可能各说各话。
    // （不取 `frameTime_.isValid()`：那是"盖没盖过章"，与数据齐不齐是两件事——本卡两者恰好
    //  一致[buf_ 只增不减]，但统一按数据判，不给"章在数据不在"留缝。）
    // **盖章改在首包，用的是首包的到料时刻**（2026-09-28 用户定）。从前盖在"判齐那一拍"、
    // 且是现读系统时间，两处都偏晚：
    //   · **偏在链路上**：现读的是"我们处理到这里"的时刻，把内核缓冲 / 定时唤醒 / 线程调度
    //     全算了进去；而 `at` 是网卡驱动在收包中断里盖的章，是本链路最靠前的一份观测。
    //   · **偏在帧内**：收到首包时，这一帧在设备侧**早已成形**——末包只是把它搬完。
    //     判据同 ts 管线那一条：**每份观测都只会比事件晚，那就取最早的那一份。**
    // 代价明码：若首包丢了，本帧压根凑不齐（buf_ 长度判齐），章的有无不影响任何结论。
    // **frameTime 不能交给协程生成**（对照 sessionTime 想过一次）：sessionTime 是编排层的
    // **决定**（"这轮会话从此刻算起"），任何线程任何时刻定都对；frameTime 是**测量**（"这一帧
    // 在 T 开始"），有唯一正确值，只有 worker 在收到首包那一拍知道。协程恢复在跨线程队列投递之后，
    // 那时读表量到的是"主线程什么时候腾出手"——而主线程正是最忙的那个（六图 + VTK 3D 都在它
    // 上面画）。五十四裁把它搬进收集器用的就是这条理由，别搬回去。
    [[nodiscard]] bool settled() const override { return buf_.size() >= HfnlConfig::allSpecByte; }

    // 可变点：吃一口料。**齐没齐由 settled() 答，本口不答**（皮会再问一次）。
private: // NVI 可变点：派生只实现、不调用（公开的是基类那张非虚的皮 feed）
    void onFeed(const QByteArray &raw, const RxTime at) override
    {
        if (buf_.isEmpty())
            frameTime_ = toQDateTime(at); // **首包盖章**（2026-09-28）：见下方长注
        buf_.append(raw);
    }

public: // 恢复：本口之后仍是收集器的公开面


    // ── 型号自定读口（契约里没有取件口：成品形制是型号知识）──
    // **凑齐与否由料斗自答**：齐了给成品，没齐给空——不设第二个成员记"齐没齐"。返值而非
    // const&：没齐那支是空的临时量；QByteArray 隐式共享，齐的那支只递引用计数、零深拷。
    [[nodiscard]] QByteArray frame() const
    {
        return settled() ? buf_ : QByteArray{}; // 与判齐同一个谓词，不设第二份判据
    }
    // 帧时刻——**本斗的产物**：首包那一拍由本斗盖章（取首包的到料时刻）。落盘文件名 / 图表时间轴取它。
    [[nodiscard]] const QDateTime &frameTime() const noexcept { return frameTime_; }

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

    // ── 指示区（全 const：出生即定，多线程只读）──
    // **只剩本卡自有的这一件**（2026-09-06）：save / sessionTime / tag 三样是**落盘参数**，
    // 那是消费侧的事不是采集侧的事，已随 consume 搬到编排层给。
    // 本卡自有：**雷达曝光时长**（s）——卡累积这么久，再把一张谱发回来。
    // **它本该编进 buildStart**（曝光时长是启动这次采集的参数），只是**目前卡没实现这个功能**
    // ——是采集卡落后于我们，不是设计上不该有。功能预留，等卡跟上就往 acqCommands 里编。
    // 眼下它唯一实际的去处是 timeoutMs：曝光多久本来就是"这次尝试大致要跑多久"的最好估计，
    // 拿它算看门狗时限恰如其分。所以它不是占位常量，是一个**用途尚未全部兑现**的真参数。
    const int durationSec_;

    // ── 收集区（[仅 worker] 可写）──
    // （料斗即成品：缓冲住族基 DAQCollector::buf_，攒齐那一刻它就是帧，见 frame()。）
    QDateTime frameTime_; // 判齐时写，此后只读
};
