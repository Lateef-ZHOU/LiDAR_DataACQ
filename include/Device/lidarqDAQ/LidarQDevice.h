#pragma once
#include <functional>
#include <optional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/DAQDevice.h"             // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/lidarqDAQ/LidarQWorker.h" // 本卡处理器（值成员，含三路数据汇）
#include "Device/lidarqDAQ/LidarQRunSide.h"   // 运行侧：帧头布局 + 规格预设 + 收集器 + 规格

// ============================================================
// LidarQDevice.h — 国耀采集卡型号夹的**官邸**（运行侧的收集器与规格住 LidarQRunSide.h，
// 分家理由同 hfnlDAQ：重依赖只挂官邸一侧，运行侧那一簇不背它）。
//
// 帧处理 LidarQWorker 已落地（2026-09-04）：管线与国实卡同形（谱 → 3D / 径向风 → 2D /
// 风廓线 → 风羽图 + 三类落盘），**但两个物理常量是占位**（LidarQConfig::Freq2WsSlope /
// DBinDist = 1，待实测回填）——参考工程给不了值：其 VTKWSCNR2DPlot.h/.cpp 是**空壳**
// （14/27 字节，只有一行 include），压根不算风速，两份 GlobalParams.h 里一个物理常量都没有。
// 占位期风速数值无物理意义，**但管线是真的**：真常量一到只改常量店一处。
// ============================================================

// ============================================================
// LidarQDevice — 国耀采集卡设备子类：子夹最高长官。规格构造期一次性传入本卡规格
// （LidarQGeometry），终身不变——两张卡是两个 LidarQDevice 实例，靠构造期传入的预设区分
// （LidarQGeometry::Geo450x200 / Geo640x128），不是两个类型。补两件型号事：
//   ① 斗出口 makeCollector：收一次 run 的全部参数（本卡形状 geo 是官邸出生属性，不经调用面）；
//   ② 参数配置直发口 sendParams：0xAA 词，独立配置，不进 run 的启动流程——**拿到锁之后、进入
//      采集循环之前调一次**（2026-09-13 用户裁定；累积时间也改由这里下发，族口 acquire 带下来的
//      值本卡忽略）。不必每次收一帧就重发（该硬件无"开始"这个动作可挂靠，累积时间也不是"每帧"的
//      参数）。**验锁**，理由见该函数注。**收裸命令字而非一串具名口**，理由亦见该函数注。
// ============================================================
class LidarQDevice final : public DAQDevice<PcapHandle, LidarQCollector>
{
    Q_OBJECT

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 天然 GUI 亲和）。量程 / 维度自 geo 与常量店现算
    // ——**两张卡的量程不同，故不能是编译期常量表**，这正是 LidarQGeometry 走构造期参数的兑现处。
    LidarQDevice(const LidarQGeometry &geo, const AppStatusBar &statusBar, QObject *parent = nullptr)
        : DAQDevice(statusBar, parent, std::make_shared<LidarQWorker>(geo)), geo_(geo),
          spec3D_(VTK3DConfig{0, geo.row, 0, geo.col,
                              LidarQConfig::Plt3dValMin, LidarQConfig::Plt3dValMax}, showMsgOf(statusBar)),
          wind2D_{{geo.row, LidarQConfig::DBinDist},
                  0, static_cast<int>(geo.distMax()),
                  -static_cast<int>(geo.wsAbsMax()), static_cast<int>(geo.wsAbsMax()),
                  LidarQConfig::Plt2dCnrMin, LidarQConfig::Plt2dCnrMax, showMsgOf(statusBar)},
          barb_{{geo.row, LidarQConfig::BarbMaxColumns},
                static_cast<int>(geo.distMax()), geo.row, geo.row, showMsgOf(statusBar)},
          spec3DTab_(spec3D_)
    {
        // 接线（形制与理由全文见 HfnlDevice 的同位注）。
        auto &w = static_cast<LidarQWorker &>(*worker());
        connect(&w, &LidarQWorker::specReady, &spec3D_, &VTK3DController::updateSpectrum);
        connect(&w, &LidarQWorker::wsReady, &wind2D_, &QCP2DBase::updateWS);
        connect(&w, &LidarQWorker::cnrReady, &wind2D_, &QCP2DBase::updateCNR);
        connect(&w, &LidarQWorker::profileReady, &barb_, &WindBarbChart::appendColumn);
    }

    // **第一句停机**。注意它买的东西已经变了（2026-09-12 worker 改发信号之后）：
    // 不再是"防悬垂"——worker 已经不持任何图表引用，而信号连接在接收者析构时由 Qt 自动
    // 断开（connect / disconnect / emit 都走同一把锁）。它买的是**确定性**：线程先停，图表死的
    // 时候就一拍发射都不会有，于是不必把拆机的正确性厕在 Qt 的连接锁上。
    // （worker 本身的寿命不归本类管——族层以 shared_ptr 持有它，在停线程之后才析构。）
    ~LidarQDevice() override { stopWorker(); }

    // 数据汇访问器：三个可挂载 widget 按引用出借给上层 addTab（图归本类拥有）。
    [[nodiscard]] VTKTab &spec3DTab() { return spec3DTab_; }
    [[nodiscard]] QCP2DBase &wind2D() { return wind2D_; }
    [[nodiscard]] WindBarbChart &barb() { return barb_; }

    // ── 参数配置直发口（唯一一个；不进 buildStart，见类注）─────────────────────────
    // 用法（拿到锁之后、进入采集循环之前）：`daq.sendParams(LidarQConfig::CmdAccumulationTime, seconds, lock);`
    //
    // **本口收裸命令字，而不是按参数名开一串具名口**——因为本卡的命令字表只证实了一个
    // （0x01 累积时间，见 LidarQConfig::CmdAccumulationTime）。参考工程全工程只发那一个包，
    // 增益 / 最大值之类在它那儿根本不存在；若照国实卡的表填 0x02 / 0x03，那是**猜**，而且
    // 是从一张已经对不上的表上猜——国实卡的累积时长是 0x04，本卡是 0x01，唯一能对照的那项
    // 就已经不一致。
    // 官邸在此提供的是**已证实的报文格式**（0xAA + 命令字 + 大端 quint16），不是编造的命令字
    // 语义。真码接机核出来后，往 LidarQConfig 里加具名常量即可，本口无需改动。
    //
    // **验锁**（2026-09-13）：发出去的是卡上的**常设值**——一旦被别处改掉，正在跑的 run 就在错的设置
    // 下采集，而且不响。形制同 GMBDeviceBase::setMounting：`lockMatches`（空闲，或出示的正是持有者的
    // 令牌）。返 false = 被别人锁着没发，或没连上发不出。
    [[nodiscard]] bool sendParams(const quint8 cmd, const quint16 value,
                                  const std::weak_ptr<const DeviceLock> &lock) const
    {
        if (!this->lockMatches(lock))
            return false; // 有人持锁、且不是出示者：此刻有 run 依赖卡上的设置
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return send({QByteArray(p, sizeof p)});
    }

private:
    // 采集卡族口之一（NVI 可变点）：造斗零参（形状 geo 是官邸出生属性）。
    // **族口带下来的累积时间本口忽略**（2026-09-13 用户指出原实现严重错误）：从前本口在造斗时
    // `sendParams` 发累积时间，再用 `sentAccum_` 记"发过的值"免得按帧率重发。那条路**不验锁**
    // ——造斗口谁都能调，发出去的却是卡上的常设值；参数直发口又是公开的，别处一发，缓存即与卡上
    // 实际值脱钩，此后同值不再重发。发参与缓存一并撤掉；累积时间改由直发口 `sendParams` 在拿到锁之后、进入采集循环之前
    // 单独发一次（用户同日定）。
    [[nodiscard]] std::shared_ptr<LidarQCollector> makeAcqCollector(int /*accumSec*/) override
    {
        return std::make_shared<LidarQCollector>(geo_);
    }

    // 状态栏 → 通用图表层回调的成形点（通用件不许反向依赖应用件，类型消除只发生在这道边界）。
    [[nodiscard]] static std::function<void(const QString &)> showMsgOf(const AppStatusBar &statusBar)
    {
        return [&s = statusBar](const QString &m) { s.showMessage(m); };
    }

    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变

    // ── 三路数据汇（值成员，GUI 线程内构造 → GUI 亲和；worker 经引用 invokeMethod 投事件）──
    VTK3DController spec3D_;
    QCP2DBase wind2D_;
    WindBarbChart barb_;
    VTKTab spec3DTab_; // 3D 上壳（按引用装配上面的控制器，声明在后 → 析构先亡）
};
