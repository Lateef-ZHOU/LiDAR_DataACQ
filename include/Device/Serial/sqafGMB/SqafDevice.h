#pragma once
#include <cmath> // lround（速度分量 → 整数速度字节）
#include <memory>
#include <QByteArray>
#include <QList>
#include "Algorithm/SO3.h" // PanTiltModel / Actuation（装配模型 + 作动量词汇）
#include "Device/Serial/SerialDevice.h" // 族根 SerialDevice（设备栈 + 虚工厂契约）
#include "Device/Serial/sqafGMB/SerialProtocol.h" // Pelco-D 词典（build*——命令在工厂期就地造好随任务填发）
#include "Device/Serial/sqafGMB/SqafConfig.h" // 型号夹宪法（任务期常量 / kModel 作动范围直读）

// （常量店已独立成 SqafConfig.h——型号夹宪法，夹内皆可读、夹外不可及；UI 型号页
//   直读者 GMBDock 亦改直包宪法头，不再借道本官邸。）

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（对仗 HfnlDevice 之于 hfnlDAQ）
//
// 族根 SerialDevice 携带全部机制（锁骨架 / 状态机 / submitTask / 断联取消 / buildStopCommand），
// 本类补两件型号事：
//   ① makeAngleTask / makeDirecTask（族根虚工厂的 sqaf 实现）——上层持 SerialDevice& 调用；
//      命令在工厂期从词典 SerialProtocol 就地造好、连同到位阈值/看门狗时长随任务填发
//      （虚派发点即工厂：族基收参数、官邸出命令与任务，任务只剩判到位语义）；
//   ② 装配模型 kModel（作动范围取宪法 SqafConfig——宪法已独立成文件，夹内皆可读）。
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
