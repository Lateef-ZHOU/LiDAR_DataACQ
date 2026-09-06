#pragma once
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <QByteArray>
#include <QDateTime>
#include <QMetaObject>
#include <QString>
#include <QThread>
#include <QVector>
#include <Qt>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "Algorithm/RadialWind.h"  // 谱 → 逐门径向风速/CNR（原本类私有静态，已归位算法层）
#include "Algorithm/WindProfile.h"
#include "Device/Pcap/hfnlDAQ/HfnlRunSide.h" // 运行侧：谱维度/换算/量程 + 收集器 + 规格
#include "Device/Acq/AcqSaver.h" // 族级落盘：功率谱 / 径向风 / 风廓线（rawData 那条已处决）
#include "QCP2DBase.h"
#include "VTK3DController.h"
#include "VTKTab.h" // 3D 上壳（算 + 汇 + 图 + 上壳一体）
#include "Widgets/AppStatusBar.h" // showMessage（const 信号，跨线程安全）——本类直收状态栏
#include "WindBarbChart.h"

// ============================================================
// HfnlWorker — worker 线程承载者：状态 + 处理逻辑。
// 在 worker 线程内创建（HfnlProcessor::run() 体内），亲和性天然是 worker 线程，无
// moveToThread。持 widget 引用（主线程对象）：worker 只读指针调 invokeMethod 投事件到
// GUI，不访问 widget 内部状态。风廓线累积器是 worker 私有状态，无锁。
// ============================================================
class HfnlWorker : public QObject
{
    Q_OBJECT
public:
    // 算法常量（抽谱偏移 / 谱维度 / 物理换算）直读宪法 HfnlConfig——本类是型号夹居民。
    explicit HfnlWorker(VTK3DController &hom3D, VTK3DController &cdl3D,
                        QCP2DBase &hom2D, QCP2DBase &cdl2D,
                        WindBarbChart &homBarb, WindBarbChart &cdlBarb,
                        QObject *parent = nullptr)
        : QObject(parent), hom3D_(hom3D), cdl3D_(cdl3D), hom2D_(hom2D), cdl2D_(cdl2D),
          homBarb_(homBarb), cdlBarb_(cdlBarb) {}

    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    // **收两件份额**：斗（本次尝试的产物——帧字节 + 帧时刻）与规格（本次 run 的参数——落盘
    // 开关 / 会话键 / 世界朝向 / 风廓线相位）。两件都按份额收、都由本槽自解自判（代客解引用
    // 禁令——取材归消费端）。份额跨线程保活；斗上此时已无写者（判齐后 Handle worker 不再触
    // 斗），规格自出生即 const。
    void process(std::shared_ptr<const HfnlCollector> collector, std::shared_ptr<const HfnlSpec> spec);

private:
    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractHOM(const QByteArray &frame, const int &n, const int &offset);

    static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractCDL(const QByteArray &frame, const int &n, const int &offset);


    // ── 下游（主线程对象，worker 经引用读指针投事件）──
    VTK3DController &hom3D_;
    VTK3DController &cdl3D_;
    QCP2DBase &hom2D_;
    QCP2DBase &cdl2D_;
    WindBarbChart &homBarb_; // HOM 风羽图（80 档 @150m）
    WindBarbChart &cdlBarb_; // CDL 风羽图（400 档 @60m）

    // ── 风廓线累积器（仅 worker 线程访问，无锁；每路一个 beam 列，按 ProfilePhase 累积：
    //    First 清+起 / Middle 续 / Last 反演后整体 move 空）。Input 自持 ws → 无需平行数组兜寿命。
    QVector<WindProfile::Input> homBeams_; // HOM 各波束（方位/高度/径向风速）
    QVector<WindProfile::Input> cdlBeams_; // CDL 各波束
};

// ============================================================
// HfnlWorker — inline 实现
// ============================================================

// [worker 线程] 真正的处理逻辑。
//
// 边算边推：每算出一项就 invokeMethod 排到 GUI，frame/meta 从斗里就地取出——帧/meta 皆值
// 语义 COW 浅拷，lambda 与本函数互不干扰。
//
// 顺序：
//   1. extractHOM   → 3D HOM     → homSpec（原始帧不再落盘，见 AcqSaver 类注）
//   2. extractCDL   → 3D CDL     → cdlSpec
//   3. RadialWind(HOM) → 2D HOM ×2  → homWS / homCNR
//   4. RadialWind(CDL) → 2D CDL ×2  → cdlWS / cdlCNR
//   5. 落盘径向风
//   6. 按 spec->phase() 累积：None 不入组 / First 清空后入 / Middle 续入 /
//      Last 入组并就地反演两通道（move 出 batch → 喂图 + 按 spec->save() 落盘）。前 1-5 步与
//      phase 无关，所有帧都做（实时显示 + 落盘）。
inline void HfnlWorker::process(const std::shared_ptr<const HfnlCollector> collector,
                               const std::shared_ptr<const HfnlSpec> spec)
{
    if (!collector || !spec)
        return; // 防御：空份额（判空归消费端）
    const QByteArray frame = collector->frame(); // COW 份额，零深拷
    if (frame.isEmpty())
        return; // 防御：空帧丢弃（风廓线由 Last 帧的 phase 触发，不靠空帧标记）

    // 路径串在此算一次：**两半来自两个不同的东西**——目录名来自 run 的参数（规格），文件名
    // 来自这一帧的产物（斗）。本处是唯一同时握着两者的地方，故路径算在这儿，Saver 只管 IO。
    const QString sessionDir = AcqSaver::sessionDir(spec->sessionTime(), spec->tag());
    const QString fileStem = AcqSaver::fileStem(collector->frameTime());

    // 1. HOM 3D 谱 → 推 GUI → 异步落盘（立刻起线程，不等后续计算）
    const auto homSpec = extractHOM(frame, HfnlConfig::homSpecElement, HfnlConfig::homSpecElementIndex);
    QMetaObject::invokeMethod(&hom3D_, [&w = hom3D_, homSpec]
                              { w.updateSpectrum(homSpec); }, Qt::QueuedConnection);
    if (spec->save())
        AcqSaver::saveSpec(sessionDir, fileStem, homSpec, QStringLiteral("HOM"));

    // 2. CDL 3D 谱
    const auto cdlSpec = extractCDL(frame, HfnlConfig::cdlSpecElement, HfnlConfig::cdlSpecElementIndex);
    QMetaObject::invokeMethod(&cdl3D_, [&w = cdl3D_, cdlSpec]
                              { w.updateSpectrum(cdlSpec); }, Qt::QueuedConnection);
    if (spec->save())
        AcqSaver::saveSpec(sessionDir, fileStem, cdlSpec, QStringLiteral("CDL"));

    // 3. HOM 2D 风速 + CNR
    const auto [homWS, homCNR] = RadialWind::Calc(homSpec, HfnlConfig::homSpecDbin, HfnlConfig::homSpecFreq,
                                                 HfnlConfig::homFreq2WsSlope, HfnlConfig::homFreq2WsIntercept);
    QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, homWS]
                              { w.updateWS(homWS); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&hom2D_, [&w = hom2D_, homCNR]
                              { w.updateCNR(homCNR); }, Qt::QueuedConnection);

    // 4. CDL 2D 风速 + CNR
    const auto [cdlWS, cdlCNR] = RadialWind::Calc(cdlSpec, HfnlConfig::cdlSpecDbin, HfnlConfig::cdlSpecFreq,
                                                 HfnlConfig::cdlFreq2WsSlope, HfnlConfig::cdlFreq2WsIntercept);
    QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cdlWS]
                              { w.updateWS(cdlWS); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&cdl2D_, [&w = cdl2D_, cdlCNR]
                              { w.updateCNR(cdlCNR); }, Qt::QueuedConnection);

    // 5. 落盘径向风
    // 通道顺序 CDL 在前、HOM 在后——沿用改造前的 JSON 字段顺序，下游解析脚本不必改。
    if (spec->save())
        AcqSaver::saveRadialWind(sessionDir, fileStem, AcqSaver::timeStem(collector->frameTime()),
                                 {{QStringLiteral("CDL"), {cdlWS, cdlCNR}},
                                  {QStringLiteral("HOM"), {homWS, homCNR}}});

    // 6. 风廓线累积（按 phase）。None 帧（单轴 / DAQ 测试）到此为止，不入组、不反演。
    //    profile 相位下 world 必有值（None 才无方向，已被 RUNManager 隔离），故直接解引用。
    switch (spec->phase())
    {
    case ProfilePhase::None:
        break;
    case ProfilePhase::First:
        homBeams_.clear(); // 开新组：先清旧累积（含上一轮被取消遗留的半组）
        cdlBeams_.clear();
        homBeams_.push_back({*spec->world(), homWS});
        cdlBeams_.push_back({*spec->world(), cdlWS});
        break;
    case ProfilePhase::Middle:
        homBeams_.push_back({*spec->world(), homWS});
        cdlBeams_.push_back({*spec->world(), cdlWS});
        break;
    case ProfilePhase::Last:
        homBeams_.push_back({*spec->world(), homWS});
        cdlBeams_.push_back({*spec->world(), cdlWS});

        // 一组齐 → 两通道各自把自己的 beam 列 move 进 WindProfile::Calc（用完即弃）。时间键传
        // sessionTime 整个对象（本轮共用，与落盘 sessionDir 一致），由 chart 自己转 secs。
        if (auto result = WindProfile::Calc(std::move(homBeams_), HfnlConfig::homDBinDist))
        {
            QMetaObject::invokeMethod(&homBarb_,
                                      [&w = homBarb_, t = spec->sessionTime(), h = result->high, s = result->hSpeed, d = result->hDir]
                                      { w.appendColumn(t, h, s, d); }, Qt::QueuedConnection);
            if (spec->save()) // 落盘仅在采集落盘开启时；测试 / 不落盘采集只看不存
                AcqSaver::saveWindProfile(*result, sessionDir, QStringLiteral("HOM")); // 主人自解 optional，值份额裸传
        }
        if (auto result = WindProfile::Calc(std::move(cdlBeams_), HfnlConfig::cdlDBinDist))
        {
            QMetaObject::invokeMethod(&cdlBarb_,
                                      [&w = cdlBarb_, t = spec->sessionTime(), h = result->high, s = result->hSpeed, d = result->hDir]
                                      { w.appendColumn(t, h, s, d); }, Qt::QueuedConnection);
            if (spec->save())
                AcqSaver::saveWindProfile(*result, sessionDir, QStringLiteral("CDL"));
        }
        break;
    }
}

inline vtkSmartPointer<vtkUnsignedLongLongArray>
HfnlWorker::extractHOM(const QByteArray &frame, const int &n, const int &offset)
{
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame.constData()) + offset;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i)
    {
        const quint64 raw = qbswap(rawPtr[i]);
        const auto raw1 = static_cast<uint32_t>(raw >> 21 & 0x1FFFFFULL);
        const auto raw2 = static_cast<uint32_t>(raw & 0x1FFFFFULL);
        const qint64 val1 = static_cast<int>(raw1 << 11) >> 11;
        const qint64 val2 = static_cast<int>(raw2 << 11) >> 11;
        out[i] = val1 * val1 + val2 * val2;
    }
    return arr;
}

inline vtkSmartPointer<vtkUnsignedLongLongArray>
HfnlWorker::extractCDL(const QByteArray &frame, const int &n, const int &offset)
{
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame.constData()) + offset;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i)
    {
        out[i] = qbswap(rawPtr[i]) & 0x3FFFFFFFFFFULL;
    }
    return arr;
}


// ============================================================
// HfnlProcessor — 频谱处理 + 风廓线累积 + 数据汇（六图）拥有者（header-only）。
//
// 线程模型（零 moveToThread）：
//   · 继承 QThread 重写 run()：worker 在 run() 体内由局部 shared_ptr 持有 → 亲和性天然
//     正确；随后 exec() 起事件循环；析构 quit() 令 exec() 返回，run() 退出时局部
//     shared_ptr 在 worker 线程内 RAII 析构 worker——生与灭都在同一个 run() 栈帧；
//   · 投递走纯信号与槽：submit 直接就是信号，run() 建好 worker 后 PMF + QueuedConnection
//     接到 HfnlWorker::process（receiver=worker）——跨线程派发由连接负责，寿命由"receiver
//     析构即自动断连"兜底，worker 未建 / 已亡时发射即 no-op；
//   · process 串行执行，风廓线累积器是 worker 私有状态，无锁。
//
// 所有权树：官邸 HfnlDevice（值持有本类，与设备同生）→ HfnlProcessor →（run() 局部
// shared_ptr）→ HfnlWorker。挂载归上层（AppWindow 经 processor() 取六个 widget addTab）；
// 投帧从官邸 onRX 判齐当场进来（submit 是 [任意线程入口] 信号，官邸在 [worker] 直发）。
// 本类随卡走，是型号知识，故住 hfnlDAQ/。
// ============================================================
class HfnlProcessor : public QThread
{
    Q_OBJECT
public:
    // 拥有全部六路数据汇（谱的消费端一体：算 + 汇 + 图）：3D 控制器 ×2 + 2D 风速|CNR ×2 +
    // 风羽图 ×2。量程/维度自读宪法 HfnlConfig 装配；跨通用边界处照旧结构体（VTK3DConfig 等
    // 由本类现填，ChartWidget 层对型号零认知、只见数值）。本类 GUI 线程构造 → 图表天然 GUI
    // 亲和；worker 只经引用 invokeMethod 喂。
    // 状态栏直收（本类是型号件，有资格依赖应用件）：std::function 的类型消除不发生在官邸→
    // 本类这道型号内边界，下沉到 ChartWidget 那道真正通用的边界（见 showMsgOf）。
    explicit HfnlProcessor(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QThread(parent),
          hom3D_(VTK3DConfig{0, HfnlConfig::homSpecDbin, 0, HfnlConfig::homSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, showMsgOf(statusBar)),
          cdl3D_(VTK3DConfig{0, HfnlConfig::cdlSpecDbin, 0, HfnlConfig::cdlSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, showMsgOf(statusBar)),
          hom2D_{{HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist},
                 HfnlConfig::plt2dDistMin, HfnlConfig::plt2dHomDistMax,
                 HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax,
                 HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax, showMsgOf(statusBar)},
          cdl2D_{{HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist},
                 HfnlConfig::plt2dDistMin, HfnlConfig::plt2dCdlDistMax,
                 HfnlConfig::plt2dWsMin, HfnlConfig::plt2dWsMax,
                 HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax, showMsgOf(statusBar)},
          homBarb_{{HfnlConfig::homSpecDbin, HfnlConfig::barbMaxColumns},
                   HfnlConfig::plt2dHomDistMax, HfnlConfig::homSpecDbin,
                   HfnlConfig::homSpecDbin, showMsgOf(statusBar)},
          cdlBarb_{{HfnlConfig::cdlSpecDbin, HfnlConfig::barbMaxColumns},
                   HfnlConfig::plt2dCdlDistMax, 100, HfnlConfig::cdlSpecDbin, showMsgOf(statusBar)},
          hom3DTab_(hom3D_), cdl3DTab_(cdl3D_)
    {
        // 队列连接要 marshal 自定义参数类型——注册一次（Qt6 PMF connect 多半已自动注册，
        // 这里显式兜底，避免"Cannot queue arguments of type"运行期告警）。QByteArray 是
        // Qt 内建 metatype，免注册。
        qRegisterMetaType<std::shared_ptr<const HfnlCollector>>();
        qRegisterMetaType<std::shared_ptr<const HfnlSpec>>();
        start(); // → run()：worker 线程内建 worker 并 exec()
    }

    ~HfnlProcessor() override
    {
        quit(); // 令 run() 的 exec() 返回 → 局部 shared_ptr 析构 worker（连带自动断连）、线程收尾
        wait();
    }

    // 数据汇访问器：六个可挂载 widget（3D 上壳 VTKTab ×2 + 2D ×2 + 风羽 ×2）按引用出借给
    // 上层（AppWindow）addTab——图归本类拥有（与 worker 喂图引用同源，寿命由本类声明序统一
    // 保证；addTab reparent 不夺所有权，析构时自动从宿主摘除，无双删）。
    [[nodiscard]] VTKTab &hom3DTab() { return hom3DTab_; }
    [[nodiscard]] VTKTab &cdl3DTab() { return cdl3DTab_; }
    [[nodiscard]] QCP2DBase &hom2D() { return hom2D_; }
    [[nodiscard]] QCP2DBase &cdl2D() { return cdl2D_; }
    [[nodiscard]] WindBarbChart &homBarb() { return homBarb_; }
    [[nodiscard]] WindBarbChart &cdlBarb() { return cdlBarb_; }

signals:
    // [任意线程入口] 投递信号即对外 API——官邸的 onCollected 直接 submit(两件份额)，不阻塞
    // 调用方。**管线词汇是一斗一规格**：斗装本次尝试的产物（帧字节 + 帧时刻），规格装本次
    // run 的参数（落盘开关 / 会话键 / 世界朝向 / 相位）；官邸两件都不拆包，取材归本层。
    // （协程那一侧收的正是同一份斗——那一侧不需要规格，它本来就是规格的创建者。）
    // 风廓线触发不靠空帧标记：规格自带 ProfilePhase，worker 在 Last 帧就地 move 出本组累积
    // 反演两通道（见 process()）。
    // 跨线程路由 + 寿命兜底全交给 run() 里那条 QueuedConnection：receiver=worker →
    // ~HfnlWorker 自动断连，worker 已亡 / 未建时发射即 no-op。
    void submit(std::shared_ptr<const HfnlCollector> collector, std::shared_ptr<const HfnlSpec> spec);

protected:
    // [worker 线程] worker 由局部 shared_ptr 唯一持有，活过整个 exec()；建好即把 submit
    // 信号 PMF + QueuedConnection 接到 HfnlWorker::process。exec() 退出后局部 shared_ptr
    // 在本 worker 线程内 RAII 析构 worker。全程无裸 new/delete、无悬空捕获之忧。
    void run() override
    {
        const auto worker = std::make_shared<HfnlWorker>(hom3D_, cdl3D_, hom2D_, cdl2D_,
                                                         homBarb_, cdlBarb_);
        const auto connection = connect(this, &HfnlProcessor::submit, worker.get(), &HfnlWorker::process,
                Qt::QueuedConnection);
        exec();
    }

private:
    // 状态栏 → 通用图表层回调的成形点：ChartWidget / Params 层对 AppStatusBar 零认知（通用
    // 件不许反向依赖应用件），std::function 的类型消除只发生在这道通用边界。捕获的是
    // statusBar 引用的对象（AppWindow 首成员），寿命盖过本类连同全部图表。
    [[nodiscard]] static std::function<void(const QString &)> showMsgOf(const AppStatusBar &statusBar)
    {
        return [&s = statusBar](const QString &m) { s.showMessage(m); };
    }

    // run() 在 ctor 之后异步执行，故下游要存成员供 worker 取用。
    // 六路数据汇全部本类拥有（值成员，GUI 线程内构造 → GUI 亲和；worker 经引用 invokeMethod
    // 投事件）。析构序：~HfnlProcessor 先 quit+wait 停 worker，成员图表随后才亡——喂图引用
    // 与图同主，寿命结构性成立。
    VTK3DController hom3D_;
    VTK3DController cdl3D_;
    QCP2DBase hom2D_;
    QCP2DBase cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;

    // 3D 上壳（按引用装配上面的控制器，声明在后 → 析构先亡）。
    VTKTab hom3DTab_;
    VTKTab cdl3DTab_;
};
