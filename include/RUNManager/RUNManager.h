#pragma once
#include <QCoroTask>
#include "DeviceManager.h"
#include "PLTManager/DataProcessor.h"

// ============================================================
// RUNManager — 单/多轴采集 + 设备独立测试 的协程编排
//
// 继承 DeviceManager：所有设备访问 / 鉴权 / Lock 分发都在那一层。
// 这里只写"协程怎么编排 + 拿到 DAQ 字节后怎么投给 DataProcessor"。
//
// 锁的占用模式：
//   · 单轴 / 多轴 RUN  —— 同时占 PTZ + DAQ 锁
//   · PTZ 设备测试     —— 仅占 PTZ 锁（角度模式 / 方向模式）
//   · DAQ 设备测试     —— 仅占 DAQ 锁
//
// ============================================================
// "运行模块" = start + stop + 协程体 + 锁成员
// ============================================================
// 每个运行模式构成一个完整模块：
//   · start  函数：tryLockXXX → 存到本模块的锁成员 → 启协程（存 Task）
//   · stop   函数：用本模块的锁成员调 cancelXXX（鉴权天然通过）
//   · 协程体：     正常 / 中断两条出口都 releaseLockXXX → reset 锁成员
//   · 锁成员：     shared_ptr<XxxLock>，启动期间非空，结束/未启时为 null
//
// 跨模块 kill 的安全性：
//   · 模块 A 的 stop 只持模块 A 的锁成员；模块 B 的锁是另一个变量。
//   · A 的 stop 调 cancelXXX(A.lock.get())——B 的锁对 DM weak 不匹配，
//     无法影响 B 的运行。
//   · DM 不暴露 currentXXXLock，B 模块的锁不可能被 A 拿到——隔离落地为
//     编译期事实，不靠运行期检查。
//
// 中断信号路径：stop → cancelXXX(本模块锁) → DM 鉴权通过 → finishRun(null)
//   → task.cb 闪 null 给 Awaiter → 协程恢复 → 走 cleanup 分支 → release+reset。
//
// ============================================================
// 文件拆分
// ============================================================
// start / stop / 多轴 stub / 构造 / 析构 / dispatchFrame 模板 / 成员声明
// 都在这个头里。每个 start 体很短（验状态 + 拿锁 + 存协程帧），值得放在
// 调用方一目了然的位置。
//
// 4 个 runXxxCoro 协程体——是真正的状态机逻辑，放在 RUNManager.cpp 里。
// ============================================================
class RUNManager : public DeviceManager
{
    Q_OBJECT
public:
    explicit RUNManager(const AppStatusBar &statusBar, DataProcessor &processor,
                        QObject *parent = nullptr)
        : DeviceManager(statusBar, parent),
          processor_(processor), appStatus_(statusBar)
    {
    }

    ~RUNManager() override = default;

    // ╔══ 模块一：单轴 / 多轴 RUN ════════════════════════════╗
    bool startFixedAxis(double hAngle, double vAngle, int durationSec)
    {
        if (!currentRun_.isReady())
        {
            appStatus_.showMessage("已有运行计划在执行，无法重复启动");
            return false;
        }
        fixedAxisPTZ_ = tryLockPTZ();
        if (!fixedAxisPTZ_)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            return false;
        }
        fixedAxisDAQ_ = tryLockDAQ();
        if (!fixedAxisDAQ_)
        {
            appStatus_.showMessage("DAQ 已被占用或未连接");
            fixedAxisPTZ_.reset();
            return false;
        }
        currentRun_ = runFixedAxisCoro(hAngle, vAngle, durationSec);
        return true;
    }

    void stopFixedAxis()
    {
        if (fixedAxisPTZ_)
            cancelPTZ(fixedAxisPTZ_.get());
        if (fixedAxisDAQ_)
            cancelDAQ(fixedAxisDAQ_.get());
    }

    // 多轴模式：等单轴 demo 验证通过后再实现
    bool startManualFourAxis(double, double, double, double, double, int) { return false; }
    void stopManualFourAxis() { stopFixedAxis(); }
    bool startOffsetFourAxis(double, double, int) { return false; }
    void stopOffsetFourAxis() { stopFixedAxis(); }

    // ╔══ 模块二：DAQ 设备测试（仅占 DAQ 锁）════════════════╗
    bool startDAQTest(int durationSec, bool save)
    {
        if (!currentDAQTest_.isReady())
        {
            appStatus_.showMessage("DAQ 测试正在运行");
            return false;
        }
        daqTestDAQ_ = tryLockDAQ();
        if (!daqTestDAQ_)
        {
            appStatus_.showMessage("DAQ 已被占用或未连接");
            return false;
        }
        currentDAQTest_ = runDAQTestCoro(durationSec, save);
        return true;
    }

    void stopDAQTest()
    {
        if (daqTestDAQ_)
            cancelDAQ(daqTestDAQ_.get());
    }

    // ╔══ 模块三：PTZ 设备测试（仅占 PTZ 锁）════════════════╗
    // 角度模式和方向模式共享 PTZ 测试槽位（同一时刻只能一种）。
    bool startPTZAngleTest(double hAngle, double vAngle)
    {
        if (!currentPTZTest_.isReady())
        {
            appStatus_.showMessage("PTZ 测试正在运行");
            return false;
        }
        ptzTestPTZ_ = tryLockPTZ();
        if (!ptzTestPTZ_)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            return false;
        }
        currentPTZTest_ = runPTZAngleTestCoro(hAngle, vAngle);
        return true;
    }

    bool startPTZDirecTest(PelcoD::Direction dir, int hSpeed, int vSpeed)
    {
        if (!currentPTZTest_.isReady())
        {
            appStatus_.showMessage("PTZ 测试正在运行");
            return false;
        }
        ptzTestPTZ_ = tryLockPTZ();
        if (!ptzTestPTZ_)
        {
            appStatus_.showMessage("PTZ 已被占用或未连接");
            return false;
        }
        currentPTZTest_ = runPTZDirecTestCoro(dir, hSpeed, vSpeed);
        return true;
    }

    void stopPTZ()
    {
        if (ptzTestPTZ_)
            cancelPTZ(ptzTestPTZ_.get());
    }

private:
    // ── 协程任务体（实现在 RUNManager.cpp）────────────────
    QCoro::Task<bool> runFixedAxisCoro(double hAngle, double vAngle, int durationSec);
    QCoro::Task<bool> runDAQTestCoro(int durationSec, bool save);
    QCoro::Task<bool> runPTZAngleTestCoro(double hAngle, double vAngle);
    QCoro::Task<bool> runPTZDirecTestCoro(PelcoD::Direction dir, int hSpeed, int vSpeed);

    // ── DAQ 字节移交 DataProcessor 线程（模板，留在头里）──
    // 用 lambda 形式的 invokeMethod：Qt6 支持，参数 (frame, save) 不用注册
    // 元类型。frame 用 shared_ptr 包一份字节，跨线程零拷贝。
    template <typename Result>
    void dispatchFrame(std::unique_ptr<Result> result, bool save)
    {
        auto frame = std::make_shared<const QByteArray>(
            ResultBase::takeBytes(std::move(result)));
        QMetaObject::invokeMethod(&processor_,
                                  [this, frame, save]
                                  { processor_.processFrame(frame, save); },
                                  Qt::QueuedConnection);
    }

    DataProcessor &processor_;
    const AppStatusBar &appStatus_;

    // ── 各模块的协程槽 + 锁成员 ──────────────────────────
    // 锁的"宿主"在这一层：start 时存进来，coro 末尾 reset。模块隔离意味着
    // 每个 stop 函数只能 cancel 本模块的锁，跨模块 kill 自动失效。
    QCoro::Task<bool> currentRun_;
    std::shared_ptr<PTZLock> fixedAxisPTZ_;
    std::shared_ptr<DAQLock> fixedAxisDAQ_;

    QCoro::Task<bool> currentDAQTest_;
    std::shared_ptr<DAQLock> daqTestDAQ_;

    QCoro::Task<bool> currentPTZTest_;
    std::shared_ptr<PTZLock> ptzTestPTZ_;
};
