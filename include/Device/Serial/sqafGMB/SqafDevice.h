#pragma once
#include <cmath> // lround（速度分量 → 整数速度字节）
#include <memory>
#include <QByteArray>
#include <QList>
#include "Algorithm/SO3.h" // PanTiltModel / Actuation（装配模型 + 作动量词汇）
#include "Device/Serial/SerialDevice.h" // 族根 SerialDevice（设备栈 + 虚工厂契约）
#include "Device/Serial/sqafGMB/SerialProtocol.h" // Pelco-D 词典（build*——命令在工厂期就地造好随任务填发）

// ============================================================
// SqafConfig — sqaf 云台常量店（编译期常量；官邸模式，对齐 HfnlConfig）
//
// 店立在子夹最高长官 SqafDevice 的前面：读店的只有官邸——命令由官邸从词典造好、连同任务期
// 常量经族根虚工厂随任务实例**实参填发**（SerialTask::Config 已随命令退化消亡——单字段不立表），
// 任务对店与词典零认知。UI 面板（GMBDock 型号页旋钮范围）是店的直读者——面板不是 Device
// 创建的子类，不走分发。
// 原 SerialProtocol::k*（"协议期常量随词典走"的旧裁决）整体归店：店持数值事实，词典只留
// 词汇与成帧内核；哪些上限是协议定死的字节事实，就地注明出处。
// ============================================================
namespace SqafConfig {
    // ── 预置位 / 速度（范围是 Pelco-D 数据字节的协议事实）──────
    static constexpr int presetDefault = 1; // 预置位编号默认
    static constexpr int presetMin = 1;
    static constexpr int presetMax = 255;   // data 字节上限 0xFF（协议定死）
    static constexpr int speedDefault = 63; // 速度默认 = 协议上限（全速）
    static constexpr int speedMin = 1;
    static constexpr int speedMax = 63;     // Pelco-D 速度字节上限 0x3F（协议定死，无需"待确认"）
    static constexpr int speedStep = 1;

    // ── 轴作动范围（°）：限位真身在电机，此处是"这台云台"的数值事实──
    static constexpr double panMin = 0.0;   // 水平轴——SqafDevice::kModel 构造即取此
    static constexpr double panMax = 360.0;
    static constexpr double tiltMin = 0.0;  // 俯仰轴
    static constexpr double tiltMax = 90.0;
    static constexpr double angleDefault = 0.0; // 云台角输入框默认值（°，两轴共用）

    // ── 任务期常量（官邸工厂实参填发）──────────────────────────
    static constexpr double angleTol = 0.05;        // 角度到位判差阈值（°）。TODO: 待调（接机）
    static constexpr int expectedDurationMs = 5000; // 完成看门狗：单次云台动作预期时长上限
} // namespace SqafConfig

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（对仗 HfnlDevice 之于 hfnlDAQ）
//
// 族根 SerialDevice 携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消 / buildStopCommand），
// 本类补两件型号事：
//   ① makeAngleTask / makeDirecTask（族根虚工厂的 sqaf 实现）——上层持 SerialDevice& 调用；
//      命令在工厂期从词典 SerialProtocol 就地造好、连同到位阈值/看门狗时长随任务填发
//      （虚派发点即工厂：族基收参数、官邸出命令与任务，任务只剩判到位语义）；
//   ② 装配模型 kModel 与参数分发官邸——常量店 SqafConfig 只有本类读。
// 换异构云台 = 平行新增型号夹与官邸（族基收口，编排层不动）；换同构云台 = 只改店内 pan*/tilt*。
// ============================================================
class SqafDevice final : public SerialDevice
{
    Q_OBJECT

public:
    using SerialDevice::SerialDevice;

    // 云台装配模型（「用哪个约定」的唯一落点；原 SerialTask::kModel）：三个欧拉角不足以定朝向，
    // 还需「轴序/内外旋/符号」——本质是一个轴矩阵（GimbalModel）。轴向/符号由 PanTiltModel 类型
    // 固定（pan 绕 -ẑ、tilt 绕 x̂，ENU），作动范围取常量店。
    static const PanTiltModel kModel;

    // 任务创建：命令 + 常量现造现发（词典 + 店 → 任务 ctor 实参）。定位双包从词典取词
    //（4B payload，词不是帧——信封归会话 wrap）；target 同时作为判到位语义参数进任务。
    [[nodiscard]] std::shared_ptr<SerialTask> makeAngleTask(Actuation target) const override
    {
        QList<QByteArray> commands{SerialProtocol::buildLongitude(target[0]),
                                   SerialProtocol::buildLatitude(target[1])};
        return std::make_shared<SerialAngleTask>(std::move(commands), SqafConfig::expectedDurationMs,
                                                 std::move(target), SqafConfig::angleTol);
    }

    [[nodiscard]] std::shared_ptr<SerialTask> makeDirecTask(Actuation velocity) const override
    {
        // Actuation→整数速度是此处的速率解释（符号即方向、绝对值即速度，全零 = 停止）；
        // 方向位合成 / 停止判定在词典 SerialProtocol::buildMove。任务不留速度——完成判据
        //（速度归零）不含任务参数。
        const int vh = static_cast<int>(std::lround(velocity[0]));
        const int vv = static_cast<int>(std::lround(velocity[1]));
        return std::make_shared<SerialDirecTask>(QList<QByteArray>{SerialProtocol::buildMove(vh, vv)},
                                                 SqafConfig::expectedDurationMs);
    }
};

inline const PanTiltModel SqafDevice::kModel{SqafConfig::panMin, SqafConfig::panMax,
                                             SqafConfig::tiltMin, SqafConfig::tiltMax};
