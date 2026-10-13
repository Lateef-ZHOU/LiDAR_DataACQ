#pragma once
#include <algorithm>
#include <chrono>
#include <memory>
#include <utility>
#include <QList>
#include <QVector>

#include "Algorithm/Geometry/GimbalModel.h"         // WorldModel（世界朝向即一台三正交轴虚拟云台的位姿）
#include "Device/GMB/GMBDevice.h"      // GMBDeviceBase::gimbalOf / collectorFor（换算、造斗都归设备族）

// ============================================================
// RunPlan.h — 一次采集运行的**计划**：世界目标 → 已校验的云台收集器（按输入顺序）。
//
// **职责只有一件半**：把界面给的世界角逐个换成云台位形（族基 `gimbalOf`），再**按输入顺序**逐个
// 造斗（族口 `collectorFor`，官邸查行程），摆成协程收得下的形状。**几何一点都不在这儿**。
// 目标几个由任务形状定（定轴 1、四轴 kBeams），入口核对；本类不认识形状。
//
// **计划持的是斗，不是角度**：下单这件事在建表那一刻就做完了，协程按序取用即可。
// "够不着"在**任何东西动起来之前**就报——任一只造不出即无效计划；协程体不认识世界角，
// 它只管"把这只斗交给等待器"。
// **斗是原型不是一次性的**：`Device::start` 照 `makeSelf()` 现造本次那只，故同一只原型可以被
// 反复下单（四轴循环每轮都用同一批）。
// **行进顺序由人工排**（用户定）：计划照界面输入的先后原样走，族基不替任务排序（它不碰角度
// 数值）。任务页的计划表列出每束换算后的云台角，供人工排成水平角单调（无滑环的云台跨不过 360°；
// 而世界方位角升序 ≠ 云台水平角升序，安装一旋转圆序就被转了相位）。将来要自动排，归官邸。
// **遍历顺序与同步位不在这儿**——那是任务的形状，归协程体的走法（AcqTask::nextBeam / syncAt）。
//
// 参考系与符号约定见 WorldModel / PanTiltModel 的类注，本文件不复述。
// ============================================================

namespace RunPlanDetail
{
    // 一束的落子：位形与斗（空 = 超出本台行程、官邸拒收）。
    struct Beam
    {
        PanTiltModel config;
        std::shared_ptr<const GMBCollector> collector;
    };

    // 计划与任务页的计划预览共用的一步（**同一段代码**，用户定）：逐束换位形 → 按输入顺序逐束造斗。
    // **本函数自己不做任何几何**：它只把 UI 的输入形状（一批方位角 + 一个共用高度角）翻译成
    // 设备族口收得下的形状，剩下的全是设备族的事。每束都算到底、不在第一个失败处停：预览要逐束标出
    // 哪一束够不着。
    // **收非 const 引用**：造斗不是只读动作（族口 `collectorFor` 要读官邸的可变出生属性）。
    // extraHold = 任务页的"停稳等待"：交给族口 collectorFor，叠在型号驻留上一起判到位。
    [[nodiscard]] inline QList<Beam> layout(const QVector<double> &worldAzimuths, const double worldElevation,
                                            GMBDeviceBase &gmb, const std::chrono::milliseconds extraHold)
    {
        QList<Beam> beams; // 按 UI 输入的先后 = 行进顺序（人工排）
        beams.reserve(worldAzimuths.size());
        for (const double az : worldAzimuths)
        {
            Beam beam;
            beam.config = gmb.gimbalOf(WorldModel(az, worldElevation)); // 世界角 → 位形
            beam.collector = gmb.collectorFor(beam.config, extraHold);  // 位形 → 斗（超行程 → 空斗）
            beams.push_back(std::move(beam));
        }
        return beams;
    }

    // 每束都有斗，计划才成立。
    [[nodiscard]] inline bool complete(const QList<Beam> &beams)
    {
        return std::all_of(beams.cbegin(), beams.cend(), [](const Beam &b) { return b.collector != nullptr; });
    }
} // namespace RunPlanDetail

// ── RunPlan：N 个世界目标共用一个高度角，按输入顺序固化（行进顺序人工排）。
class RunPlan final
{
public:
    RunPlan(const QVector<double> &worldAzimuths, const double worldElevation, GMBDeviceBase &gmb,
            const std::chrono::milliseconds extraHold)
    {
        auto beams = RunPlanDetail::layout(worldAzimuths, worldElevation, gmb, extraHold);
        if (!RunPlanDetail::complete(beams))
            return; // 任一束造不出 → 无效
        for (auto &beam : beams)
            targets_.push_back(std::move(beam.collector));
        valid_ = true;
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    // 第 i 束那只斗（i ∈ [0, 束数)，按输入顺序）。遍历顺序归协程体。
    [[nodiscard]] const std::shared_ptr<const GMBCollector> &operator[](const int i) const
    {
        return targets_[i];
    }

private:
    QList<std::shared_ptr<const GMBCollector>> targets_;
    bool valid_ = false;
};
