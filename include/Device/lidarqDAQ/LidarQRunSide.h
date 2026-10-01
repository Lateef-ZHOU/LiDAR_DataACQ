#pragma once
#include <cstring>  // std::memcmp/std::memcpy（帧头核验 + 分片拷贝）
#include <optional>
#include <QByteArray>
#include <QList>
#include <QtEndian> // qFromBigEndian（帧号/包序字段解析）
#include <QtGlobal> // quint8/quint16（帧头字段）
#include <QDateTime>          // 首包盖 frameTime（fromStdTimePoint 收 RxTime）
#include "Device/DAQCollector.h"          // Collector 契约基类 + CollectorLike 钉扣

// ============================================================
// LidarQRunSide.h — 国耀采集卡型号夹的**运行侧**：协议常量 + 形状值类 + 收集器
// （2026-09-05 起规格并入收集器，见 RunBase.h 的 Collector 类注）。
// 文件名不叫 Config：Config 该是纯常量店，而本文件还装着两个有行为的类；名随其实。
// 内部的 `namespace LidarQConfig` 保持原名——那一段确实只是常量店。
// 官邸单独住 LidarQDevice.h（分家理由同 hfnlDAQ：重依赖只挂官邸一侧）。
//
// 本卡与 hfnlDAQ 的分歧：**有两种物理规格**（450×200 / 640×128 探测阵列），行×列×包长三数
// 互相牵制（包长要让 行×列×2 整除，两卡各配了不同的 UDP 包长），故装不进裸常量表——用
// LidarQGeometry 值类装一份规格，两枚预设是它的静态成员（构造期传给设备，不走模板参数：
// 数字不改变任何函数签名或成员布局，模板化只换来两份几乎相同的目标码）。
//
// 帧头 8 字节布局是协议级不变量（两卡共用，与规格无关）：
//   [0..3] 魔数 {0x47,0x59,0x4c,0x5a}
//   [4..5] 帧号 FrameID（大端 quint16）
//   [6..7] 包序 PacketIndex（大端 quint16，1-based，[1, packetsPerFrame()]）
// ============================================================
// 协议常量（编译期；两卡共用，与规格无关）。**只开这一次**：预设不在此处——它们是
// LidarQGeometry 的值，做成该类的静态成员，遂不必为了"常量在结构体前、预设在结构体后"
// 把本 namespace 劈成两半。
namespace LidarQConfig
{
inline constexpr quint8 HeaderSign[4] = {0x47, 0x59, 0x4c, 0x5a};
inline constexpr int HeaderSize = 8; // 4 魔数 + 2 帧号 + 2 包序
inline constexpr int FrameIdOffset = 4;
inline constexpr int PacketIndexOffset = 6;

// ── 参数配置命令字（0xAA 报文的第二字节；数值位一律大端 quint16）──────────────
// **本店只编码这一个**：累积时间。参考工程 DAQManager::SendDAQParamsConfig 发的
// `0xAA 0x01 <大端 quint16 秒>`，也是**它全工程唯一的下行报文**（450×200 与 640×128 两份
// 部署工程逐字节相同）。
inline constexpr quint8 CmdAccumulationTime = 0x01;
// 累积时间输入范围（型号页直读）：报文值字段是大端 quint16，故上限 65535 s；下限 1 s、默认 10 s 是界面取值。
inline constexpr int AccumSecDefault = 10;
inline constexpr int AccumSecMin = 1;
inline constexpr int AccumSecMax = 65535;

// **[不实现，只留档] 本卡最初的文档里还给了两个量**（2026-09-06 用户裁定删除）：
//     增益   0x02，默认 35，范围 0~100（范围本就待确认）
//     最大值 0x03，默认 65535，范围 0~65535
// 不实现的理由不是"码没证实"，而是**它们本身没用**：实用性不高、甚至带 bug，实际场景里从
// 未调整过。写进代码只会多两个没人动的旋钮和一条没人走的下行路。真要用时照上面两行补。
// （这两个量还曾被误记在国实卡的常量店里——那与 0xAA 报文格式被抄进国实卡是同一笔错误，
// 2026-09-06 一并清掉。）
//
// **于是两张采集卡的参数词汇现在只剩同一个量：累积时间**，而实现方式各不相同——
//   · 国实卡：它是"雷达曝光时长"，**本该编进启动命令**（功能预留，卡未实现）；
//   · 国耀卡：走本店这条独立的 0xAA 报文，与启动无关（本卡常发流，压根没有"启动"）。
// 同一个量、两种通路，正是"族口只装交集"为什么装不下它的原因：连它该走哪儿都不一样。

// ── 物理换算（频率 bin → 风速、距离门 → 距离）────────────────────────────────
// **两条都是占位**（2026-09-04 用户裁定：先按 1 写，把代码打通，实测/问到再回填）。参考工程
// 一个物理常量都没有——它的 VTKWSCNR2DPlot 是空壳，压根不算风速，故无值可抄。对照国实卡的
// 真值形态：HfnlConfig::homFreq2WsSlope = 500./1024.*1.55/2.（采样率 / FFT 点数 × 波长 / 2），
// homDBinDist = 150.——本卡的对应两数需要采样率、FFT 点数、激光波长、门宽才能算出。
inline constexpr double Freq2WsSlope = 1.0; // **占位**：bin → m/s 的斜率，待实测常量回填
inline constexpr double DBinDist = 1.0;     // **占位**：米/距离门，待实测回填（2D 距离轴 + 风廓线高度都用它）

// ── 绘图显示范围 ────────────────────────────────────────────────────────────
// 3D 功率谱值域：本卡谱元素是 quint16，物理上界就是 65535——**这一条不是占位**，是确定值。
inline constexpr qint64 Plt3dValMin = 0;
inline constexpr qint64 Plt3dValMax = 65535;
// CNR ±25 dB 是物理范围，与型号无关（同 HfnlConfig::plt2dCnr*）。
inline constexpr int Plt2dCnrMin = -25;
inline constexpr int Plt2dCnrMax = 25;
// 风羽图环长：**24 小时 ÷ 平均 20 s 一列**（用户 2026-10-01 定的平均间隔；一列 = 一次
// 风廓线反演 = 一轮波束）。从前记的是 ≈24h @ 10s/列 = 8640。
// 与角度图同一条道理：**时间宽度不确定，确定的是环长**——轮时长随停稳等待 / 累积时间变，
// 本数只按平均值预估，实际覆盖多久由 boundsX 现问数据。
inline constexpr int BarbMaxColumns = 4320;
} // namespace LidarQConfig

// ── LidarQGeometry：一张卡的规格（[主] 只读，随设备实例长持——同一张卡的规格终身不变，
//    不随 run 而变，故不进斗，挂在 Device 构造期）。──
struct LidarQGeometry
{
    int row = 0;        // 探测阵列行数
    int col = 0;        // 探测阵列列数
    int packetSize = 0; // 本卡的 UDP 包总长（含帧头；两卡各配了能整除的值，非共用常数）

    [[nodiscard]] constexpr int bytesPerFFT() const noexcept
    {
        return row * col * static_cast<int>(sizeof(quint16));
    }
    [[nodiscard]] constexpr int bytesPerPacket() const noexcept { return packetSize - LidarQConfig::HeaderSize; }
    // 现算不存：派生量只有一份账，改行/列/包长不会有第二处忘记同步。
    [[nodiscard]] constexpr int packetsPerFrame() const noexcept { return bytesPerFFT() / bytesPerPacket(); }

    // ── 物理/显示派生量（现算不存，同上：换 Freq2WsSlope / DBinDist 只改常量店一处）──
    // 零多普勒落在**中心 bin**——这是任何 FFT 多普勒谱的结构事实，不是待测常数，故截距由
    // 斜率推出（形制承自 HfnlConfig::homFreq2WsIntercept = -homSpecFreq*slope/2）。遂占位期
    // 只有斜率一个数是假的，真斜率一到，截距与量程自动跟对。
    [[nodiscard]] constexpr double freq2WsIntercept() const noexcept
    {
        return -col * LidarQConfig::Freq2WsSlope / 2.0;
    }
    // 风速显示量程：谱只有 col 个 bin，风速必落在 ±(col/2·slope) 内——量程随斜率自适应，
    // 不硬编 ±60（国实卡那两个数是真斜率下的物理范围，占位期照抄会把整条曲线画到框外）。
    [[nodiscard]] constexpr double wsAbsMax() const noexcept
    {
        return col * LidarQConfig::Freq2WsSlope / 2.0;
    }
    // 距离轴上界 = 门数 × 门距。
    [[nodiscard]] constexpr double distMax() const noexcept { return row * LidarQConfig::DBinDist; }

    // ── 两张卡的预设：**本型的值，故做本型的静态成员**（用法 LidarQGeometry::Geo450x200）。
    //    数值来自各自部署工程的 GlobalParams.h 实测，均整除：
    //      450×200 → 180000B/帧，1200B/包（1208−8），150 包/帧；
    //      640×128 → 163840B/帧，1280B/包（1288−8），128 包/帧。
    //    类内声明 + 类外定义：自身类型在类内尚不完整，定不了值。
    static const LidarQGeometry Geo450x200;
    static const LidarQGeometry Geo640x128;
};

inline constexpr LidarQGeometry LidarQGeometry::Geo450x200{.row = 450, .col = 200, .packetSize = 1208};
inline constexpr LidarQGeometry LidarQGeometry::Geo640x128{.row = 640, .col = 128, .packetSize = 1288};

// ── LidarQCollector：一次尝试的收集器（单缓冲，帧号匹配判"是不是我在收的那帧"）────────
// 对仗旧参考实现（Head/Middle/Tail 状态机 + 双缓冲 + 收完一帧后滞后一帧确认）：那一套是为
// "设备连续吐流、host 不能错过任何一帧"而设计的容错，本官邸的消费模型是"一次 run 收一帧"
// （外层协程 while(true) 循环即"再收下一帧"），双缓冲买的容错用不上，只留分配代价——遂
// 只留一个缓冲。也不设逐包命中位图：**用计数代替**，收满 packetsPerFrame() 个包即齐；
// 重复包（同一 idx 到达两次）会让计数虚高，但 UDP 同包重发概率不存在，真要防就得引回位图，
// 那份开销正是要避免的（2026-09-03 用户裁定：接受）。
// **换帧不清缓冲**（2026-09-04）：正常通路上"计数收满"即"每个分片位置都被本帧写过"，那一趟
// fill 白跑。代价是把无位图这一注**押得更实**：从前重复包凑满计数时，没收到的那片读到确定的
// 0（一眼可辨的空带）；现在读到的是上一帧同位置的字节——像真数据的陈旧数据。两者都是错的，
// 后者更难当场看出。缓冲仍在构造期整帧零填一次，故首帧之前不存在未初始化内存。
class LidarQCollector final : public DAQCollector
{
public:
    // geo 是形状（包长 / 包数 / 落位偏移全从它现算，官邸出生即定），其余是后处理参数。
    // 参数序与护栏同 HfnlCollector。
    // 缓冲整帧一次备齐并清零：本卡按包序**直接落位**（不是尾附），故必须先有位置可写——这与
    // HfnlCollector 的 reserve 是两种形制，同因"斗即 per-attempt，构造本身就是这轮从头收"。
    // **本处的清零是唯一一次**（换帧只清计数，见 feed），它保证首帧之前没有未初始化内存。
    explicit LidarQCollector(const LidarQGeometry &geo)
        : geo_(geo)
    {
        // 缓冲住族基（DAQCollector::buf_）：派生的初始化列表够不着基类成员，故在构造体里备齐。
        buf_ = QByteArray(geo.bytesPerFFT(), 0);
    }

    // [worker] 进料 + 判齐一口：长度 / 魔数 / 包序任一不合规即丢弃继续收（false）。
    // 帧号变了（含首包：frameId_ 出生态为空，天然判"变了"）即**弃旧启新**：计数归零，本帧
    // 从头收起。缓冲不清——理由与代价见类注。
    // 成品 ⟺ 盖过章（同 HfnlCollector）：`frameTime_` 是"收齐"那一刻的唯一记录。
    // 本斗的数据**此刻齐不齐**（同 HfnlCollector）。
    // **本卡是"为什么问状态而不是履历"的现成反例**：新帧来了 `feed` 只清计数**不清缓冲**
    // （见其注——正常通路上那趟 fill 是纯浪费）。于是万一计数真回退而新包正在落位，`buf_` 就是
    // 新旧混合的一帧；此时若拿"盖过章"当判据，它仍会喊"齐了"，处理器读到的是**撕裂的一帧**。
    // 按计数判则老老实实说"没齐"，数据到不了处理器。**两种判据的失效方向是反的**：状态谓词
    // 偏保守，履历标记偏危险。
    // （今天两者恒一致——判齐当场 CAS 摘桩，此后不再进料，缓冲遂被冻住。但那是靠外部不变量
    //  兜着，而按状态判连这条都不必倚赖。）
    [[nodiscard]] bool settled() const override { return count_ == geo_.packetsPerFrame(); }

    // 可变点：吃一口料。**齐没齐由 settled() 答，本口不答**（皮会再问一次）。
private: // NVI 可变点：派生只实现、不调用（公开的是基类那张非虚的皮 feed）
    void onFeed(const QByteArray &raw, const RxTime at) override
    {
        if (raw.size() != geo_.packetSize)
            return; // 长度不对：不认
        if (std::memcmp(raw.constData(), LidarQConfig::HeaderSign, sizeof(LidarQConfig::HeaderSign)) != 0)
            return; // 魔数不对：不认
        const auto *bytes = reinterpret_cast<const uchar *>(raw.constData());
        const quint16 frameId = qFromBigEndian<quint16>(bytes + LidarQConfig::FrameIdOffset);
        const quint16 packetIndex = qFromBigEndian<quint16>(bytes + LidarQConfig::PacketIndexOffset);
        if (packetIndex < 1 || packetIndex > geo_.packetsPerFrame())
            return; // 包序越界：不认

        if (!frameId_ || frameId != *frameId_) // 新帧（含首包）：弃旧启新
        {
            frameId_ = frameId;
            count_ = 0; // **只清计数，不清缓冲**：交付的前提是计数收满，收满即每个分片位置都被
                        // 本帧写过，旧字节无一幸存——那一趟 fill 在正常通路上是纯浪费。
        }
        // **首包盖章**（2026-09-28 用户定）：本卡的首包认**包序 1**，不认"缓冲空不空"——
        // 缓冲是定长且不清的（见上），根本没有"空"这个态；而包序是协议自己给的帧内定位，
        // 比任何我们自己攒的状态都可靠。用 at 不现读系统时间：at 是网卡驱动在收包中断里盖的
        // 章，是本链路最靠前的一份观测；而收到首包时这一帧在设备侧早已成形，末包只是搬完它。
        // 判据同 ts 管线：**每份观测都只会比事件晚，那就取最早的那一份。**
        // 代价明码：包序 1 丢了本帧就凑不齐（count_ 收不满），章的有无不影响任何结论。
        if (packetIndex == 1)
            frameTime_ = toQDateTime(at);
        const int base = (packetIndex - 1) * geo_.bytesPerPacket();
        std::memcpy(buf_.data() + base, raw.constData() + LidarQConfig::HeaderSize, geo_.bytesPerPacket());
        ++count_;
    }

public: // 恢复：本口之后仍是收集器的公开面


    // ── 型号自定读口：成品是整帧探测阵列的裸字节（行主序 quint16 数组，未来算法/绘图层
    //    自行按 geo 解释形状）。──
    [[nodiscard]] const QByteArray &frame() const noexcept { return buf_; }
    // 帧时刻——**本斗的产物，不是谁给的参数**：包序 1 那一拍由本斗盖章（取该包的到料时刻）。落盘文件名取它。
    [[nodiscard]] const QDateTime &frameTime() const noexcept { return frameTime_; }

    // ── 指示区：命令 / 时限 / 造下一只（[主]，纯函数纪律）──
    // 本卡常发流、无"开始采集"协议：设备到手即持续吐数据，run 要做的只是"去收一帧"，不是
    // "去触发一次采集"——buildStart 恒空表。累积时间是独立的直发口（见 LidarQDevice::
    // sendParams），不属于本 run 的启动流程。
    [[nodiscard]] QList<QByteArray> buildStart() const override { return {}; }
    // buildStop 不覆写（走基类默认的空表）：本卡无中止协议，同 Hfnl。
    // 单次尝试时限：**本卡不设表**（NoWatchdogMs）。理由与 MCZT 连续运动那一支不同——本卡的
    // run 是有终点的（一帧收满），但**看门狗到点能做的两件事对它都是空动作**：无停机协议
    // （buildStop 空表）、无启动命令（buildStart 空表），换斗重发即换一只空斗再什么都不发。
    // 而时限只能靠猜（本卡常发流，收满一帧全看 UDP 自然到达节奏，真实帧率接机才知道）：猜小了
    // 看门狗就周期性丢掉**正在收的**那一帧，run 永远收不满。占位常量在此不是白搭一笔，是活的
    // 隐患，故直接不设表。本卡 run 的出路遂只有三条：收满 / 取消 / 断联级联。
    [[nodiscard]] int timeoutMs() const override { return NoWatchdogMs; }
    // 造下一只：同参数、空收集区。**只读 const 成员**，故与 worker 的 feed 并发安全。
    [[nodiscard]] std::shared_ptr<DAQCollector> makeSelf() const override
    {
        return std::make_shared<LidarQCollector>(geo_);
    }

private:
    // ── 指示区（全 const：出生即定，多线程只读）──
    // **只剩本卡自有的这一件**（2026-09-06）：save / sessionTime / tag 三样是**落盘参数**，
    // 那是消费侧的事不是采集侧的事，已随 consume 搬到编排层给。
    const LidarQGeometry geo_; // 本卡形状：官邸出生即定，不经调用面

    // ── 收集区（[仅 worker] 可写）──
    QDateTime frameTime_;            // 判齐时写，此后只读
    std::optional<quint16> frameId_; // 当前正在收的帧号；空 = 还没见过任何帧
    // （分片直接落位的整帧缓冲住族基 DAQCollector::buf_，见构造体。）
    int count_ = 0;                  // 已收分片数（不设位图，重复包会虚高，见类注）
};
