#pragma once
#include <QByteArray>
#include "Device/DeviceBase.h"   // DeviceBase / Device / DeviceLock
#include "Task/GMBTask.h"        // GMBTask / GMBResult
#include "Handle/SerialHandle.h" // SerialHandle（含 SerialSession / GMBParams）
#include "Protocol/PelcoD.h"

// ============================================================
// SerialDevice — 串口 / 云台（锁骨架 + 状态机）
//
//   DeviceBase（锁骨架/非模板） ← Device<H,T>（状态机） ← SerialDevice
// 句柄那套（GMBParams / SerialSession / SerialHandle）在 Handle/SerialHandle.h。
// 本层对 UI 零认知：按钮接线由 AppWindow（上层）经 handle() 完成。
// ============================================================
class SerialDevice : public Device<SerialHandle, GMBTask>
{
    Q_OBJECT

public:
    using Device::Device;

    // ── 云台装配模型（「用哪个约定」的唯一落点；换云台只改这里）──
    // 三个欧拉角不足以定朝向，还需「轴序/内外旋/符号」——本质是一个轴矩阵（GimbalModel）。这套知识属于
    // 物理云台，故由 GMB 设备持有。角↔朝向 / 世界↔云台变换 / 标定全经此 kModel；下发任务仍收欧拉角。
    static const GimbalModel kModel;

    // ── GMB 非 Plan 类指令（preset / 查询）────────────────
    // 业务上由 AppWindow 透过 rawSend 直接发，不走 startRun 状态机
    [[nodiscard]] static QByteArray buildPresetting(const quint8 preset, const bool setFlag)
    {
        return PelcoD::makeFrame(0x00, setFlag ? 0x03 : 0x07, 0x00, preset);
    }
    [[nodiscard]] static QByteArray buildQueryLongitude()
    {
        return PelcoD::makeFrame(0x00, 0x51);
    }
    [[nodiscard]] static QByteArray buildQueryLatitude()
    {
        return PelcoD::makeFrame(0x00, 0x53);
    }

private:
    // [worker] 实时状态栏更新——独立于 Plan 流程（有无 Task 在跑都刷），每包都跑。
    // AppStatusBar 的 setter 是 signal，自动 hop 到主线程，跨线程安全。
    // 本设备解析自己的数据流：回调缓冲布局 [cur_h, cur_v, prev_h, prev_v]（SerialSession::onFrame
    // 填），实时显示只取 cur 两轴。谁用谁解析——放在消费方（本 Device），不外摊给会话 / 结果类。
    void onDataReceived(const QByteArray &raw) override
    {
        if (raw.size() < static_cast<qsizetype>(2 * sizeof(double)))
            return;
        const auto *p = reinterpret_cast<const double *>(raw.constData());
        statusBar_.setGMBReceiveStatus({p[0], p[1]}); // Actuation{[0]=水平角, [1]=俯仰角}
    }
};

// 我们这台云台的装配模型：双轴 pan 绕 -ẑ（方位真北顺时针为正，作动 [0,360)）、tilt 绕 x̂
//（抬头为正，作动 [0,90]），ENU。即 R = Rz(-az)·Rx(el)。换云台 = 改此一处的关节列表（轴向 + 作动范围）。
inline const GimbalModel SerialDevice::kModel = GimbalModel::fromJoints({
    {{0.0, 0.0, -1.0}, 0.0, 360.0}, // pan
    {{1.0, 0.0, 0.0}, 0.0, 90.0},   // tilt
});
