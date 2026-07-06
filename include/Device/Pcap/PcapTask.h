#pragma once
#include <memory>
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include "Algorithm/SO3.h" // Actuation（出处元数据里的世界朝向作动量）
#include "Device/TaskBase.h"

// ============================================================
// PcapTask / PcapResult — 数采**族基类**（Task/Result 契约的 Pcap 切面，机制层）
//
// B 方案（继承延伸）的收口点：一台 Device 一种 Task——每张卡一个设备子类
// （HfnlDevice / LidarQDevice…），各自的任务/结果派生本对基类。`Device<PcapHandle, PcapTask>`
// 只实例化**一次**，全部卡共用（cachedTask_ / submitTask / Awaiter 都收族基类型）；
// RUNManager 经 PcapDevice::makeAcqTask 虚工厂拿任务，对具体型号零认知。
//
// 族基只放**跨卡共有**的采集语义：采集时长 → 完成看门狗（须比实际采集宽几秒，对齐 resend）。
// 命令（国实 p0/p1 双包 vs 国耀常发流空表）已退化为 TaskBase 构造期数据——由各卡官邸的
// makeAcqTask 造好填发；判齐（裸累积判字节 vs 帧重组）仍随型号虚化：makeResult 在此声明
// 纯虚（判完成是**逻辑**，数据表达不了；ResultType 族内统一为 PcapResult）。
// ============================================================

// ============================================================
// ProfilePhase / PcapAcqMeta — 采集出处词汇（设备族**运载不解读**）
//
// 一帧的出处（哪次会话、什么标签、哪个世界方向、风廓线组里的哪一段）出生在编排/测试协程，
// 消费在型号官邸的处理管线（HfnlProcessTask）——中间隔着族基虚汇点 PcapDevice::submitFrame，
// 故词汇定义落族根（2026-07-06 用户裁"帧改道"：换来采集协程完全族基化，多卡直接复用）。
// ============================================================

// ProfilePhase — 本帧在「一组风廓线波束」里的位置（决定处理管线的风廓线累积行为）：
//   None   —— 不参与风廓线（单轴采集 / DAQ 测试）：既不入组、也不反演。
//   First  —— 一组的首束：先清空旧累积，再存本帧（开新组）。
//   Middle —— 中间束：直接存。
//   Last   —— 末束：存本帧，随即反演 + 落盘 + 喂风羽图。
// 取代原先「轮末 submit(nullptr)」标记——nullptr 不携带 save 等信息，改由 Last 帧自带。
enum class ProfilePhase
{
    None,
    First,
    Middle,
    Last
};

// PcapAcqMeta — 一帧采集的出处元数据（submitFrame 的随帧实参，官邸拼进自家 HfnlProcessTask）。
// 尾两字段带默认：测试投帧只填前三项，world/phase 留空即"不参与风廓线"。
struct PcapAcqMeta
{
    bool save = false;                // 落盘开关
    QDateTime sessionTime;            // 本轮会话时间键（落盘目录 / 图表时间轴分组）
    QString tag;                      // 会话标签（落盘目录后缀："DAQTest" / 采集页指纹…）
    std::optional<Actuation> world{}; // 本帧世界朝向作动量（[0]=方位角 [1]=高度角，°）；非定向帧为空
    ProfilePhase phase = ProfilePhase::None; // 风廓线组相位
};

// PcapResult — 族基：暂无跨卡共同实现，占型号维度（HfnlResult 裸累积 / LidarQResult 帧重组
// 各自 doFeed/checkComplete）。字节的取走口是 ResultBase::takeFrame（族无关）。
class PcapResult : public ResultBase
{
public:
    // 只读视图：用于 peek（大小、空判等），不夺所有权。
    [[nodiscard]] const QByteArray &rawFrame() const { return *this; }
};

class PcapTask : public TaskBase<PcapResult>
{
public:
    using ResultType = PcapResult;

    // 型号虚化：结果容器的判齐方式随卡走（返回族基指针；worker 经 const 视图调用）。
    [[nodiscard]] virtual std::unique_ptr<PcapResult> makeResult() const = 0;

protected:
    // 命令由官邸工厂造好传入；看门狗 = 采集时长 + 2s 余量（超时即重发命令/重置等待）。
    // （原 durationSec 成员随之退休：唯一消费者就是这条换算，无外部读者。）
    PcapTask(QList<QByteArray> commands, const int sec)
        : TaskBase(std::move(commands), (sec + 2) * 1000) {}
};
