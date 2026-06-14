#pragma once
#include <array>
#include <cmath>
#include "AppConfig.h"
#include "RUNManager/RunCoro.h"
#include "RUNManager/RunPlan.h" // 世界系↔云台系 坐标变换（消费站点标定 α₀/β/γ）
#include "Device/SerialDevice.h" // SerialDevice + SerialSession + SerialHandle
#include "Device/PcapDevice.h"   // PcapDevice + PcapSession + PcapHandle
#include "Device/SleepDevice.h"  // SleepDevice（可取消的定时等待）+ DeviceLock
#include "FrameProcessor/FrameProcessor.h"

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排
//
// 持有 ptz_ / daq_ 两台设备（各自是 Device<H,T> 子类——锁骨架在非模板 DeviceBase
// 里，状态机在 Device<H,T>）。RUNManager 不再继承一个"管两台设备的大管理器"，而是
// 把锁操作打到具体设备上：ptz_.tryLock / daq_.submitTask / …。
// 这里只写"协程怎么编排 + 拿到 DAQ 字节后怎么投给 FrameProcessor"。
//
// 一模块一锁（占用的设备由模块决定，锁只有一把）：
//   · 单轴 / 多轴 RUN  —— 一把锁，授权 PTZ + DAQ 两台设备
//   · PTZ 设备测试     —— 一把锁，仅授权 PTZ（角度模式 / 方向模式）
//   · DAQ 设备测试     —— 一把锁，仅授权 DAQ
//
// ============================================================
// "运行模块" = start + stop + 协程体（锁是协程内 per-run，不再是成员）
// ============================================================
// 每个运行模式构成一个完整模块：
//   · start  函数：只判协程槽空闲，启协程（new 锁 / 拿锁 / 报错 / 收尾全在协程内）
//   · stop   函数：调本模块协程的 RunCoro::cancel()——直接 poke promise.cancel
//                  唤醒当前挂起的等待器取消（空闲 / 已结束协程自动 no-op）
//   · 协程体：     acquire 阶段 Locker 现场 new 锁 + 逐台 tryLock；出口 ~Locker
//                  releaseLock 并销毁锁
//
// 跨模块 kill 的安全性：
//   · 每个 stop 只调本模块自己那个 Coro_ 成员的 cancel；模块 B 的协程是另一个变量。
//   · cancel 只能停本协程当前所挂的设备（promise.currentDevice_），够不到别的模块。
//   · 隔离落地为编译期事实——RUNManager 各模块的 RunCoro 成员物理隔离。
//
// 中断信号路径（两种触发，殊途同归汇到 promise.cancel）：
//   · 手动 stop  → 本模块 Coro_.cancel()        ┐
//   · 设备断联   → 设备经 lock_(weak).requestCancel ┘→ promise.cancel → 当前设备.cancel
//     → finishRun(null) → Task.deliver 闪 null 给 Awaiter → 协程恢复 → co_return → ~Locker。
//   断联连坐：单轴跑一半 PTZ 掉线，ptz_ 经本 run 共享锁 requestCancel，唤醒挂在 DAQ
//   上的等待器，协程退出，~Locker 连 daq_ / sleep_ 一起释放并销毁锁。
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
        // 取消两条路殊途同归到 promise.cancel：手动 stop 经 RunCoro::cancel 直接 poke；
        // 断联经设备 weak 锁的 requestCancel（promise 首挂时登记，见 enterAwait）。
        // RUNManager ctor 无需再 connect 任何信号，也不再持有任何锁成员。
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
                                          QStringLiteral("FixedAxis"));
        appStatus_.showMessage("开始单轴采集");
        return true;
    }

    void stopFixedAxis()
    {
        // 不碰设备：直接 poke 本模块协程的 promise.cancel，唤醒当前挂起的等待器，
        // 由它给在跑的那台设备下 cancel → 协程恢复拿 null → co_return → Locker 释放锁。
        fixedAxisCoro_.cancel();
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
                                          QStringLiteral("ManualFour"));
        appStatus_.showMessage("开始自定四轴采集");
        return true;
    }
    void stopManualFourAxis()
    {
        manualFourCoro_.cancel();
        appStatus_.showMessage("自定四轴采集已停止");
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
            QStringLiteral("OffsetFour"));
        appStatus_.showMessage("开始等距四轴采集");
        return true;
    }
    void stopOffsetFourAxis()
    {
        offsetFourCoro_.cancel();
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
        daqTestCoro_.cancel();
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
        ptzTestCoro_.cancel();
    }

private:
    // ── 协程任务体（实现在 RUNManager.cpp）────────────────
    // 返回 RunCoro（协程惯用法，自身即返回类型）：movability 在 RunCoro 自己身上，
    // 按值灌进下面的协程槽，重赋值即移动赋值（停旧帧 + 接管新帧）。
    RunCoro runFixedAxisCoro(double hAngle, double vAngle, int durationSec,
                             int gapSec, bool save, QString tag);
    // 手动 / 等距四轴共用一个函数体：4 个水平角在 start 里算好传进来；tag 是"哪个
    // 用户在跑"的身份参数（手动 / 等距各传自己的），coro 据此落盘分文件。锁由协程内
    // Locker 现场创建（per-run），不再从外面传。
    RunCoro runFourAxisCoro(std::array<double, 4> hAngles, double vAngle,
                            int durationSec, int gapSec, bool save,
                            QString tag);
    RunCoro runDAQTestCoro(int durationSec, bool save);
    RunCoro runPTZAngleTestCoro(double hAngle, double vAngle);
    RunCoro runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed);

    // ── 三台设备（各自 Device<H,T> 子类，自带锁骨架）─────
    // 值成员 + parent=this：QObject 析构时各自先从父链摘除，无双删。
    // sleep_ 只需一个：当前占用模式下只有单轴/多轴扫描用得到它，而它们同一
    // 时刻最多跑一种（DAQ/PTZ 测试可与扫描并发，但都不碰 sleep_）。日后若要
    // 多扫描并发各自等待，再多申请几个 SleepDevice 即可——彼此完全独立。
    SerialDevice ptz_;
    PcapDevice daq_;
    SleepDevice sleep_;  // 伪设备：单轴里"云台沉降"的可取消等待（统一 statusBar 构造）

    FrameProcessor processor_; // 拥有，不再是引用
    const AppStatusBar &appStatus_;

    // ── 各模块的协程变量 ───────────────────────────────────
    // 命名套路：<模块>Coro_ 是协程槽，按值持有 RunCoro——start 重赋值（移动赋值）时，
    // RunCoro 自己整套停掉旧帧（teardown：cancel → destroy）再接管新帧；默认空槽（h_ 为
    // null，isReady 真）。锁不再是成员——每次 run 由协程内 Locker 现场 new 一把 per-run
    // 锁，随协程出口而亡（与 Task 对称）。
    //
    // 模块隔离 + 取消：每个 stop 直接 poke 本模块协程的 promise.cancel（RunCoro::cancel），
    // 只动本协程，天然不跨模块；空 / 已结束协程 → no-op。断联连坐则经设备的 weak 锁 →
    // requestCancel 唤醒登记在那把 per-run 锁上的 promise。
    RunCoro fixedAxisCoro_;
    RunCoro manualFourCoro_;
    RunCoro offsetFourCoro_;
    RunCoro daqTestCoro_;
    RunCoro ptzTestCoro_;
};
