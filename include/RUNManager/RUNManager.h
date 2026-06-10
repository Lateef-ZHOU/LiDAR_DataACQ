#pragma once
#include <array>
#include <cmath>
#include <QCoroTask>
#include "AppConfig.h"
#include "Device/SerialDevice.h" // SerialDevice + SerialSession + SerialHandle
#include "Device/PcapDevice.h"   // PcapDevice + PcapSession + PcapHandle
#include "Device/SleepDevice.h"  // SleepDevice（可取消的定时等待）+ DeviceLock
#include "FrameProcessor/FrameProcessor.h"

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排
//
// 持有 ptz_ / daq_ 两台设备（各自是 DeviceManager<H,T> 子类——锁层下沉到
// 设备自身）。RUNManager 不再继承一个"管两台设备的大 DeviceManager"，而是
// 把锁操作打到具体设备上：ptz_.tryLock / daq_.submitTask / …。
// 这里只写"协程怎么编排 + 拿到 DAQ 字节后怎么投给 FrameProcessor"。
//
// 一模块一锁（占用的设备由模块决定，锁只有一把）：
//   · 单轴 / 多轴 RUN  —— 一把锁，授权 PTZ + DAQ 两台设备
//   · PTZ 设备测试     —— 一把锁，仅授权 PTZ（角度模式 / 方向模式）
//   · DAQ 设备测试     —— 一把锁，仅授权 DAQ
//
// ============================================================
// "运行模块" = start + stop + 协程体 + 锁成员
// ============================================================
// 每个运行模式构成一个完整模块：
//   · start  函数：只判协程槽空闲，启协程（拿锁/报错/收尾全在协程内）
//   · stop   函数：用本模块的锁成员调 设备.cancel(锁)（鉴权天然通过）；
//                  ctor 已把它连到本模块锁的 deviceLost 信号（断联连坐停机）
//   · 协程体：     acquire 阶段 设备.tryLock(本模块锁)；出口 设备.releaseLock
//   · 锁成员：     DeviceLockPtr，构造时造好、终生持久；占用与否看设备弱引用
//
// 跨模块 kill 的安全性：
//   · 模块 A 的 stop 只持模块 A 的锁成员；模块 B 的锁是另一个变量。
//   · A 的 stop 调 设备.cancel(A.lock)——B 的锁对设备 weak 不匹配，无法影响 B。
//   · 设备不暴露 currentLock，B 模块的锁不可能被 A 拿到——隔离落地为编译期事实。
//
// 中断信号路径（两种触发，殊途同归）：
//   · 手动 stop  → 设备.cancel(本模块锁) ┐
//   · 设备断联   → 设备经锁调本模块 stop ┘→ finishRun(null) → task.cb 闪 null
//     给 Awaiter → 协程恢复 → 走 cleanup 分支 → release。
//   断联连坐：单轴跑一半 PTZ 掉线，ptz_ 经锁调 stopFixedAxis，连 daq_ 一起停。
//
// ============================================================
// 文件拆分
// ============================================================
// start / stop / 多轴 stub / 构造 / 析构 / 成员声明都在这个头里。
// 每个 start 体很短（验状态 + 启协程），值得放在调用方一目了然的位置。
//
// 4 个 runXxxCoro 协程体——是真正的状态机逻辑，放在 RUNManager.cpp 里。
// ============================================================
class RUNManager : public QObject
{
    Q_OBJECT
public:
    explicit RUNManager(const AppStatusBar &statusBar,
                        VTK3DBase &hom3D, VTK3DBase &cdl3D,
                        QCP2DBase &hom2D, QCP2DBase &cdl2D,
                        QObject *parent = nullptr)
        : QObject(parent),
          ptz_(statusBar, this),
          daq_(statusBar, this),
          sleep_(statusBar, this),
          processor_(hom3D, cdl3D, hom2D, cdl2D), // 无 parent：要 moveToThread
          appStatus_(statusBar)
    {
        // 锁是持久成员（构造时造好），这里一次性把每把锁的 deviceLost 连到
        // 本模块的 stop。设备断联 → 对应设备调锁的 notifyDeviceLost → emit →
        // 本模块 stop 跑起来连坐停机。连接随对象终生存在，不在 coro 里反复连。
        connect(fixedAxisLock_.get(), &DeviceLock::deviceLost,
                this, &RUNManager::stopFixedAxis);
        connect(manualFourLock_.get(), &DeviceLock::deviceLost,
                this, &RUNManager::stopManualFourAxis);
        connect(offsetFourLock_.get(), &DeviceLock::deviceLost,
                this, &RUNManager::stopOffsetFourAxis);
        connect(daqTestLock_.get(), &DeviceLock::deviceLost,
                this, &RUNManager::stopDAQTest);
        connect(ptzTestLock_.get(), &DeviceLock::deviceLost,
                this, &RUNManager::stopPTZ);
    }

    ~RUNManager() override = default;

    // ── 设备只读访问（AppWindow 透过 handle() 连/断/发非 Plan 指令）──
    [[nodiscard]] const SerialDevice &ptz() const { return ptz_; }
    [[nodiscard]] const PcapDevice &daq() const { return daq_; }

    // ╔══ 模块一：单轴 / 多轴 RUN ════════════════════════════╗
    // start 只判一件事：协程槽是否空闲——若占着说明正在跑，幂等返回。
    // 拿锁 / 报错 / 收尾全在协程体里做，跟 release 路径对称。
    bool startFixedAxis(double hAngle, double vAngle, int durationSec)
    {
        if (!fixedAxisCoro_.isReady())
        {
            appStatus_.showMessage("单轴采集正在进行中");
            return false;
        }

        // gapSec（云台沉降等待）暂用配置默认值；save 暂固定 true。待 UI 接入
        // 后从 store_ 取真实值再透传。
        fixedAxisCoro_ = runFixedAxisCoro(hAngle, vAngle, durationSec,
                                          AppConfig::RUNFixedAxis::settleSec, /*save=*/true,
                                          fixedAxisLock_, QStringLiteral("FixedAxis"));
        appStatus_.showMessage("开始单轴运行");
        return true;
    }

    void stopFixedAxis()
    {
        // 一模块一锁：同一把锁授权 PTZ + DAQ + 沉降等待，逐个 cancel。
        // cancel 自己拦空 shared_ptr / 非当前锁，外面不用再 if 一道。
        // 这个函数同时被连到本模块锁的 deviceLost（断联连坐停机）。
        // sleep_ 也要 cancel：协程若正卡在沉降等待，必须立即作废它。
        ptz_.cancel(fixedAxisLock_);
        daq_.cancel(fixedAxisLock_);
        sleep_.cancel(fixedAxisLock_);
        appStatus_.showMessage("单轴采集已停止");
    }

    // ── 多轴扫描（手动 / 等距四轴）──────────────────────────
    // 三种扫描（单轴 / 手动四轴 / 等距四轴）是三个不同的"采集用户"：各自一把
    // 锁 + 一个协程槽 + 一个 stop，互不误杀。它们都吃 PTZ+DAQ+sleep，靠设备层
    // 互斥保证同一时刻只跑一个（谁先 tryLock 谁占住，后来者 acquire 即失败）。
    //
    // 手动 / 等距只差"4 个水平角怎么来"，故共用同一个 runFourAxisCoro 函数体，
    // 但各自灌进自己的槽、传自己的锁与指纹（tag）。
    bool startManualFourAxis(double h1, double h2, double h3, double h4,
                             double vAngle, int durationSec)
    {
        if (!manualFourCoro_.isReady())
        {
            appStatus_.showMessage("手动四轴采集正在进行中");
            return false;
        }
        manualFourCoro_ = runFourAxisCoro({h1, h2, h3, h4}, vAngle, durationSec,
                                          AppConfig::RUNFixedAxis::settleSec, /*save=*/true,
                                          manualFourLock_, QStringLiteral("ManualFour"));
        appStatus_.showMessage("开始手动四轴运行");
        return true;
    }
    void stopManualFourAxis()
    {
        ptz_.cancel(manualFourLock_);
        daq_.cancel(manualFourLock_);
        sleep_.cancel(manualFourLock_);
        appStatus_.showMessage("手动四轴采集已停止");
    }

    bool startOffsetFourAxis(double offset, double vAngle, int durationSec)
    {
        if (!offsetFourCoro_.isReady())
        {
            appStatus_.showMessage("等距四轴采集正在进行中");
            return false;
        }
        // 等距：offset 起，每轴 +90°，回绕到 [0, 360)
        const auto wrap = [](double a)
        { a = std::fmod(a, 360.0); return a < 0.0 ? a + 360.0 : a; };
        offsetFourCoro_ = runFourAxisCoro(
            {wrap(offset), wrap(offset + 90.0), wrap(offset + 180.0), wrap(offset + 270.0)},
            vAngle, durationSec, AppConfig::RUNFixedAxis::settleSec, /*save=*/true,
            offsetFourLock_, QStringLiteral("OffsetFour"));
        appStatus_.showMessage("开始等距四轴运行");
        return true;
    }
    void stopOffsetFourAxis()
    {
        ptz_.cancel(offsetFourLock_);
        daq_.cancel(offsetFourLock_);
        sleep_.cancel(offsetFourLock_);
        appStatus_.showMessage("等距四轴采集已停止");
    }

    // ╔══ 模块二：DAQ 设备测试（仅占 DAQ 锁）════════════════╗
    bool startDAQTest(int durationSec, bool save)
    {
        if (!daqTestCoro_.isReady())
        {
            appStatus_.showMessage("采集卡 测试正在进行中");
            return false;
        }
        daqTestCoro_ = runDAQTestCoro(durationSec, save);
        return true;
    }

    void stopDAQTest()
    {
        daq_.cancel(daqTestLock_);
        appStatus_.showMessage("采集卡 测试已停止");
    }

    // ╔══ 模块三：PTZ 设备测试（仅占 PTZ 锁）════════════════╗
    // 角度模式和方向模式共享 PTZ 测试槽位（同一时刻只能一种）。
    bool startPTZAngleTest(double hAngle, double vAngle)
    {
        if (!ptzTestCoro_.isReady())
        {
            appStatus_.showMessage("云台 角度测试正在进行中");
            return false;
        }
        ptzTestCoro_ = runPTZAngleTestCoro(hAngle, vAngle);
        return true;
    }

    bool startPTZDirecTest(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        if (!ptzTestCoro_.isReady())
        {
            appStatus_.showMessage("云台 方向测试正在进行中");
            return false;
        }
        ptzTestCoro_ = runPTZDirecTestCoro(dir, hSpeed, vSpeed); 
        return true;
    }

    void stopPTZ()
    {
        ptz_.cancel(ptzTestLock_);
    }

private:
    // ── 协程任务体（实现在 RUNManager.cpp）────────────────
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec, int gapSec, bool save,
                                       DeviceLockPtr lock, QString tag);
    // 手动 / 等距四轴共用一个函数体：4 个水平角在 start 里算好传进来；lock 与
    // tag 是"哪个用户在跑"的身份参数（手动 / 等距各传自己的），coro 据此 acquire
    // / cancel / 落盘分文件。
    QCoro::Task<bool> runFourAxisCoro(std::array<double, 4> hAngles, double vAngle,
                                      int durationSec, int gapSec, bool save,
                                      DeviceLockPtr lock, QString tag);
    QCoro::Task<bool> runDAQTestCoro(int durationSec, bool save);
    QCoro::Task<bool> runPTZAngleTestCoro(double hAngle, double vAngle);
    QCoro::Task<bool> runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed);

    // ── 三台设备（各自 DeviceManager<H,T> 子类，自带锁层）─────
    // 值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删。
    // sleep_ 只需一个：当前占用模式下只有单轴/多轴扫描用得到它，而它们同一
    // 时刻最多跑一种（DAQ/PTZ 测试可与扫描并发，但都不碰 sleep_）。日后若要
    // 多扫描并发各自等待，再多申请几个 SleepDevice 即可——彼此完全独立。
    SerialDevice ptz_;
    PcapDevice daq_;
    SleepDevice sleep_;  // 伪设备：单轴里"云台沉降"的可取消等待（统一 statusBar 构造）

    FrameProcessor processor_; // 拥有，不再是引用
    const AppStatusBar &appStatus_;

    // ── 各模块的协程变量 + 锁成员 ──────────────────────────
    // 命名套路：<模块>Coro_ 是协程变量（QCoro::Task<bool> 的 RAII 持有，
    // 不挂在成员上协程帧立刻销毁，仅此一个职能，没有"current/running"语义）；
    // <模块>Lock_ 是锁成员——一模块一锁，构造时造好、deviceLost 已在 ctor
    // 连到本模块 stop，终生持久。三个扫描模块（单轴 / 手动四轴 / 等距四轴）
    // 各一把，每把同时授权 PTZ + DAQ + sleep 三台；它们靠设备层互斥串行。
    //
    // 为什么持久而非每 run 新建？占用与否由设备的弱引用表达（tryLock 置、
    // release 清），不靠锁对象寿命；持久锁省掉 coro 里反复 make_shared +
    // connect + reset，identity 模型一字不动。
    //
    // 模块隔离：每个 stop 只 cancel 本模块的锁；空闲时设备弱引用为空，
    // isCurrentLock 不匹配 → cancel 自动 no-op，跨模块 kill 天然失效。
    QCoro::Task<bool> fixedAxisCoro_;
    DeviceLockPtr fixedAxisLock_ = std::make_shared<DeviceLock>();

    QCoro::Task<bool> manualFourCoro_;
    DeviceLockPtr manualFourLock_ = std::make_shared<DeviceLock>();

    QCoro::Task<bool> offsetFourCoro_;
    DeviceLockPtr offsetFourLock_ = std::make_shared<DeviceLock>();

    QCoro::Task<bool> daqTestCoro_;
    DeviceLockPtr daqTestLock_ = std::make_shared<DeviceLock>();

    QCoro::Task<bool> ptzTestCoro_;
    DeviceLockPtr ptzTestLock_ = std::make_shared<DeviceLock>();
};
