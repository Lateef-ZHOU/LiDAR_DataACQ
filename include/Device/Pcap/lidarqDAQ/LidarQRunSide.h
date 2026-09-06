#pragma once
#include <cstring>  // std::memcmp/std::memcpy（帧头核验 + 分片拷贝）
#include <optional>
#include <QByteArray>
#include <QList>
#include <QtEndian> // qFromBigEndian（帧号/包序字段解析）
#include <QtGlobal> // quint8/quint16（帧头字段）
#include <QDateTime>          // 判齐那一拍盖 frameTime
#include <QString>
#include "Algorithm/SO3.h"           // Actuation（本帧世界朝向作动量）
#include "Device/Acq/ProfilePhase.h" // ProfilePhase（风廓线组相位）
#include "Device/RunBase.h"          // Collector / RunSpec 两契约基类

// ============================================================
// LidarQRunSide.h — 国耀采集卡型号夹的**运行侧**：协议常量 + 规格值类 + 收集器 + 规格。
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

// 单次尝试看门狗周期：本卡常发流、无"启动"可等，收满一帧全靠 UDP 自然到达节奏——真实
// 帧率未知，此数是安全起见给的宽松占位（远大于预期一帧的到达耗时），**接机测出实际帧率
// 后必须回填**，同 HfnlConfig::gainMax 等"范围待确认"标记同类性质。
inline constexpr int WatchdogMs = 2000; // 范围待确认——占位，接机校准

// ── 参数配置命令字（0xAA 报文的第二字节）────────────────────────────────────
// **只有这一个是证实过的**：参考工程 DAQManager::SendDAQParamsConfig 发的
// `0xAA 0x01 <大端 quint16 秒>`，而那是**全工程唯一的下行报文**（450×200 与 640×128 两份
// 部署工程逐字节相同）。增益 / 最大值之类在参考实现里根本不存在，故本店不为它们编码——
// 真码接机问到了再往这儿加，在此之前调用方走 LidarQDevice::sendParams 现给命令字。
inline constexpr quint8 CmdAccumulationTime = 0x01;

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
// 风羽图时间窗容量（≈24h @ 10s/列，同国实卡）。
inline constexpr int BarbMaxColumns = 8640;
} // namespace LidarQConfig

// ── LidarQGeometry：一张卡的规格（[主] 只读，随设备实例长持——同一张卡的规格终身不变，
//    不随 run 而变，故不挂在 Spec 上，挂在 Device 构造期）。──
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
    //    类内声明 + 类外定义：自身类型在类内尚不完整，定不了值（同 SqafDevice::kModel 先例）。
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
class LidarQCollector final : public Collector
{
public:
    // **只吃 geo 一件**：那是攒料真正要用的东西（包长 / 包数 / 落位偏移全从它现算）。从前还
    // 值拷一份 AcqMeta 带在身上，那份 meta 在 feed 里一个字段都不被读，纯粹是替处理器捎带的
    // 乘客；参数归规格之后，这只斗身上只剩形状与自己产出的两样：料斗与帧时刻。
    // 缓冲整帧一次备齐并清零：本卡按包序**直接落位**（不是尾附），故必须先有位置可写
    // ——这与 HfnlCollector 的 reserve 是两种形制，
    // 同因"斗即 per-attempt，构造本身就是这轮从头收"。**本处的清零是唯一一次**（换帧只清
    // 计数，见 feed），它保证首帧之前没有未初始化内存。
    explicit LidarQCollector(const LidarQGeometry &geo)
        : geo_(geo), buf_(geo.bytesPerFFT(), '\0')
    {
    }

    // [worker] 进料 + 判齐一口：长度 / 魔数 / 包序任一不合规即丢弃继续收（false）。
    // 帧号变了（含首包：frameId_ 出生态为空，天然判"变了"）即**弃旧启新**：计数归零，本帧
    // 从头收起。缓冲不清——理由与代价见类注。
    bool feed(const QByteArray &raw) override
    {
        if (raw.size() != geo_.packetSize)
            return false; // 长度不对：不认
        if (std::memcmp(raw.constData(), LidarQConfig::HeaderSign, sizeof(LidarQConfig::HeaderSign)) != 0)
            return false; // 魔数不对：不认
        const auto *bytes = reinterpret_cast<const uchar *>(raw.constData());
        const quint16 frameId = qFromBigEndian<quint16>(bytes + LidarQConfig::FrameIdOffset);
        const quint16 packetIndex = qFromBigEndian<quint16>(bytes + LidarQConfig::PacketIndexOffset);
        if (packetIndex < 1 || packetIndex > geo_.packetsPerFrame())
            return false; // 包序越界：不认

        if (!frameId_ || frameId != *frameId_) // 新帧（含首包）：弃旧启新
        {
            frameId_ = frameId;
            count_ = 0; // **只清计数，不清缓冲**：交付的前提是计数收满，收满即每个分片位置都被
                        // 本帧写过，旧字节无一幸存——那一趟 fill 在正常通路上是纯浪费。
        }
        const int base = (packetIndex - 1) * geo_.bytesPerPacket();
        std::memcpy(buf_.data() + base, raw.constData() + LidarQConfig::HeaderSize, geo_.bytesPerPacket());
        ++count_;
        if (count_ != geo_.packetsPerFrame())
            return false; // 未收满：继续收
        frameTime_ = QDateTime::currentDateTime(); // 盖章：此刻 = 帧完成时刻（同 HfnlCollector）
        return true; // 齐了
    }

    // ── 型号自定读口：成品是整帧探测阵列的裸字节（行主序 quint16 数组，未来算法/绘图层
    //    自行按 geo 解释形状）。──
    [[nodiscard]] const QByteArray &frame() const noexcept { return buf_; }
    // 帧时刻——**本斗的产物，不是谁给的参数**：判齐那一拍由本斗盖章。落盘文件名取它。
    [[nodiscard]] const QDateTime &frameTime() const noexcept { return frameTime_; }

private:
    const LidarQGeometry geo_;       // 本次尝试的形状（随斗走，随收集器构造期定）
    QDateTime frameTime_;            // [worker 判齐时写，此后只读] 帧完成时刻
    std::optional<quint16> frameId_; // 当前正在收的帧号；空 = 还没见过任何帧
    QByteArray buf_;                 // 分片直接落位的整帧缓冲（单缓冲）
    int count_ = 0;                  // 已收分片数（不设位图，重复包会虚高，见类注）
};

// ── LidarQSpec：一次 run 的采集参数（[主] const、随 run 长持）───────────────────────
// 本卡常发流、无"开始采集"协议：设备到手即持续吐数据，run 要做的只是"去收一帧"，不是
// "去触发一次采集"——buildStart 恒空表。累积时间是独立的直发口（见 LidarQDevice::
// sendAccumulationTime），不属于本 run 的启动流程，故不进 buildStart。
class LidarQSpec final : public RunSpec<LidarQCollector>
{
public:
    // **一次 run 的全部参数都在这儿**（2026-09-05：原先后四项打包成一个 AcqMeta 由本类持有、
    // 再值拷进每一只斗；处决理由见 HfnlSpec 的同位注）。geo 来自官邸（本卡出生即定的形状，
    // 不经调用面），其余来自调用点。本卡不像国实卡那样另有"采集时长"——常发流的时限是常量。
    // 参数序与默认值同 HfnlSpec：world/phase 有默认，测试采集只写前三个。
    LidarQSpec(const LidarQGeometry &geo, const bool save, QDateTime sessionTime, QString tag,
               std::optional<Actuation> world = {}, const ProfilePhase phase = ProfilePhase::None)
        : geo_(geo), save_(save), sessionTime_(std::move(sessionTime)), tag_(std::move(tag)),
          world_(std::move(world)), phase_(phase) {}

    // ── 后处理参数只读口（消费端经 Device::onCollected 拿到本规格后取材）──
    [[nodiscard]] bool save() const noexcept { return save_; }
    [[nodiscard]] const QDateTime &sessionTime() const noexcept { return sessionTime_; }
    [[nodiscard]] const QString &tag() const noexcept { return tag_; }
    [[nodiscard]] const std::optional<Actuation> &world() const noexcept { return world_; }
    [[nodiscard]] ProfilePhase phase() const noexcept { return phase_; }

    [[nodiscard]] QList<QByteArray> buildStart() const override { return {}; } // 常发流：无命令
    // buildStop 不覆写（基类默认空表）：本卡无中止协议，同 Hfnl。

    // 单次尝试时限：本卡真实帧率未知，占位取 LidarQConfig::WatchdogMs（范围待确认，接机
    // 测出实际帧率后回填）。到点未收满即换斗重收——重试是 Device 内政，不出协程。
    [[nodiscard]] int timeoutMs() const override { return LidarQConfig::WatchdogMs; }

    // 造斗：**只递形状**——斗不吃 run 参数，它只产出（见其类注）。
    [[nodiscard]] LidarQCollector makeCollector() const override { return LidarQCollector(geo_); }

private:
    // 全部 const：一次 run 的参数出生即定（本类是态①，两扇赋值门随 const 成员自动焊死）。
    const LidarQGeometry geo_;             // 本卡形状：官邸出生即定，不经调用面
    const bool save_;                      // 落盘开关
    const QDateTime sessionTime_;          // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    const QString tag_;                    // 会话标签（落盘目录后缀）
    const std::optional<Actuation> world_; // 本帧世界朝向作动量；非定向帧为空
    const ProfilePhase phase_;             // 风廓线组相位
};
