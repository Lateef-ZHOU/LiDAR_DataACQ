#pragma once
#include <functional>
#include <memory>
#include <QByteArray>
#include <QDateTime>
#include <QMetaObject>
#include <QString>
#include <QThread>
#include <QVector>
#include <Qt>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>

#include "Algorithm/RadialWind.h"  // 谱 → 逐门径向风速/CNR（算法层，与国实卡共用同一份）
#include "Algorithm/WindProfile.h" // 多波束 → 风廓线（同上）
#include "Device/Acq/AcqSaver.h"  // 族级落盘：功率谱 / 径向风 / 风廓线（rawData 那条已处决）
#include "Device/Pcap/lidarqDAQ/LidarQRunSide.h" // 运行侧：常量 + 规格 + 收集器
#include "QCP2DBase.h"
#include "VTK3DController.h"
#include "VTKTab.h"                // 3D 上壳（算 + 汇 + 图 + 上壳一体）
#include "Widgets/AppStatusBar.h"  // showMessage（const 信号，跨线程安全）
#include "WindBarbChart.h"

// ============================================================
// LidarQProcessor.h — 国耀采集卡的帧处理器（对仗 hfnlDAQ/HfnlProcessor.h）。
//
// **与国实卡的三处实质差异**（不是抄一遍改名）：
//   ① **单通道**：本卡一帧就是一张 row×col 的谱（row=距离门 / col=频率 bin），没有 HOM/CDL
//      之分——参考工程 `vtkImage->SetDimensions(FFT_COL, FFT_ROW, 1)` 与国实卡的
//      `(colMax, rowMax)` 同构，轴向由此确定，不是猜的。故三路数据汇而非六路。
//   ② **元素是 quint16 且不做字节序转换**：参考工程只对帧头（帧号/包序）`qFromBigEndian`，
//      载荷一路 `memcpy` 后直接按 quint16 解释。国实卡那边 `extractHOM/CDL` 的 `qbswap` +
//      位域拆解是它自家的 21bit I/Q 打包格式，**照抄到本卡会算出垃圾**。本卡的抽谱只做
//      一件事：加宽到显示口径 quint64（VTK3DController 硬绑该类型）。
//   ③ **物理常量是占位**：斜率与门距见 LidarQConfig::Freq2WsSlope / DBinDist（=1 的占位，
//      待实测回填）。占位期风速数值无物理意义，但**管线是真的**——真常量一到只改常量店。
//
// 本文件不从 HfnlProcessor 抽公共基类（2026-09-04 用户裁定暂缓，且五十二裁已查明两条 Qt 硬
// 约束：moc 不支持类模板里的信号；quit()/wait() 搬不进基类析构——基类析构跑在派生类成员
// 图表已亡之后，worker 可能仍持着它们的引用）。真正可共享的那部分是**算法**，已归位
// Algorithm/RadialWind.h 与 WindProfile.h，两卡直接共用，没有复制的数值代码。
// ============================================================

// ============================================================
// LidarQWorker — worker 线程承载者：状态 + 处理逻辑。
// 在 worker 线程内创建（LidarQProcessor::run() 体内），亲和性天然是 worker 线程，无
// moveToThread。持 widget 引用（主线程对象）：worker 只读指针调 invokeMethod 投事件到 GUI，
// 不访问 widget 内部状态。风廓线累积器是 worker 私有状态，无锁。
// ============================================================
class LidarQWorker : public QObject
{
    Q_OBJECT
public:
    // geo 值拷一份：抽谱的元素数、拟合的行列数、风廓线的门距都从它现算——本卡两种规格靠
    // 它区分（不是两个类型，见 LidarQRunSide.h）。
    LidarQWorker(const LidarQGeometry &geo, VTK3DController &spec3D, QCP2DBase &wind2D,
                 WindBarbChart &barb, QObject *parent = nullptr)
        : QObject(parent), geo_(geo), spec3D_(spec3D), wind2D_(wind2D), barb_(barb) {}

    // [worker 线程] 真正的处理逻辑（边算边推）。实现见类外。
    // **收两件份额**：斗（本次尝试的产物）与规格（本次 run 的参数）。两件都按份额收、都由
    // 本槽自解自判（代客解引用禁令）。形制同国实卡的 HfnlWorker::process。
    void process(std::shared_ptr<const LidarQCollector> collector, std::shared_ptr<const LidarQSpec> spec);

private:
    // 帧字节（行主序 quint16，**主机序，不 swap**）→ 显示口径 quint64 数组。
    [[nodiscard]] static vtkSmartPointer<vtkUnsignedLongLongArray>
    extractSpectrum(const QByteArray &frame, int n);

    const LidarQGeometry geo_; // 本卡规格（随 worker 长持，与设备同）

    // ── 下游（主线程对象，worker 经引用读指针投事件）──
    VTK3DController &spec3D_;
    QCP2DBase &wind2D_;
    WindBarbChart &barb_;

    // ── 风廓线累积器（仅 worker 线程访问，无锁；按 ProfilePhase 累积：First 清+起 /
    //    Middle 续 / Last 反演后整体 move 空）。Input 自持 ws → 无需平行数组兜寿命。
    QVector<WindProfile::Input> beams_;
};

// ============================================================
// LidarQWorker — inline 实现
// ============================================================

// [worker 线程] 顺序：
//   1. 抽谱（加宽）→ 3D → 异步落盘（rawSpec）
//   2. RadialWind → 2D 风速 + CNR → 落盘径向风
//   3. 按 spec->phase() 累积风廓线：None 不入组 / First 清空后入 / Middle 续入 /
//      Last 入组并就地反演（move 出 batch → 喂风羽图 + 按 spec->save() 落盘）。前 1-2 步与
//      phase 无关，所有帧都做（实时显示 + 落盘）。
// **原始帧不落盘**：本卡的帧本就是谱本身（抽谱只做加宽），与 rawSpec 是同一份信息；族级
// rawData 那条已整体处决（见 AcqSaver 类注）。
// **落盘标签 "CDL"**：本卡只有一路，本不需要名字区分，但名义上这一路就叫 CDL（用户 2026-09-04
// 定名）——遂与国实卡的通道名对齐：`Rawspec/CDL_<ts>.bin` 与 `Windprofile/CDL_<session>.txt`。
// ⚠ **与国实卡同名，落盘目录相同则会撞车**：sessionDir 由 sessionTime + tag 现算，两卡若被同一
//   次 RUN 以同一 tag 驱动，谱文件靠 frameTime 毫秒尚能错开，但**风廓线那份文件名里没有
//   frameTime**（`Windprofile/CDL_<sessionDir>.txt`），会**互相覆盖**。当前无害——LidarQ 还没接
//   进 RUNManager，两卡不会同时跑；多设备 UI 重做时必须解决（给 tag 加设备标识，或让 sessionDir
//   带上型号）。
// **径向风照落**（2026-09-04 更正）：从前以为那条是国实卡专属（HOM/CDL 四列硬编 JSON 键），
// 实为把参考工程的缺失当成了本卡的属性——参考是早期版本没写这些图，不代表卡没有这些量。
// 族级 AcqSaver::saveRadialWind 现收通道名单，本卡传一路即可。
inline void LidarQWorker::process(const std::shared_ptr<const LidarQCollector> collector,
                                 const std::shared_ptr<const LidarQSpec> spec)
{
    if (!collector || !spec)
        return; // 防御：空份额（判空归消费端）
    // 帧取 const& 而非拷值：frame() 返成员的 const 引用，而斗的份额活过整个本函数（形参按值
    // 持有），引用遂全程有效。QByteArray 拷贝本不是深拷（隐式共享，只递原子引用计数），但
    // 本处连那一次计数都不必——**没有写需求就不必成为第二个所有者**。
    const QByteArray &frame = collector->frame();
    if (frame.isEmpty())
        return;

    // 路径串在此算一次：**两半来自两个不同的东西**——目录名来自 run 的参数（规格），文件名
    // 来自这一帧的产物（斗）。本处是唯一同时握着两者的地方，故路径算在这儿，Saver 只管 IO。
    const QString sessionDir = AcqSaver::sessionDir(spec->sessionTime(), spec->tag());
    const QString fileStem = AcqSaver::fileStem(collector->frameTime());

    // 1. 谱 → 推 GUI → 异步落盘（立刻起线程，不等后续计算）
    // 局部名 specArray 而非 spec：后者已是本函数的规格形参（一次 run 的参数），两者不是一回事。
    const auto specArray = extractSpectrum(frame, geo_.row * geo_.col);
    QMetaObject::invokeMethod(&spec3D_, [&w = spec3D_, specArray]
                              { w.updateSpectrum(specArray); }, Qt::QueuedConnection);
    if (spec->save())
        AcqSaver::saveSpec(sessionDir, fileStem, specArray, QStringLiteral("CDL"));

    // 2. 2D 风速 + CNR（斜率是占位，见 LidarQConfig::Freq2WsSlope——管线真、数值假）
    const auto [ws, cnr] = RadialWind::Calc(specArray, geo_.row, geo_.col,
                                            LidarQConfig::Freq2WsSlope, geo_.freq2WsIntercept());
    QMetaObject::invokeMethod(&wind2D_, [&w = wind2D_, ws] { w.updateWS(ws); }, Qt::QueuedConnection);
    QMetaObject::invokeMethod(&wind2D_, [&w = wind2D_, cnr] { w.updateCNR(cnr); }, Qt::QueuedConnection);
    if (spec->save())
        AcqSaver::saveRadialWind(sessionDir, fileStem, AcqSaver::timeStem(collector->frameTime()),
                                 {{QStringLiteral("CDL"), {ws, cnr}}});

    // 3. 风廓线累积（按 phase）。None 帧（单轴 / 测试）到此为止，不入组、不反演。
    //    profile 相位下 world 必有值（None 才无方向，已被编排层隔离），故直接解引用。
    switch (spec->phase())
    {
    case ProfilePhase::None:
        break;
    case ProfilePhase::First:
        beams_.clear(); // 开新组：先清旧累积（含上一轮被取消遗留的半组）
        beams_.push_back({*spec->world(), ws});
        break;
    case ProfilePhase::Middle:
        beams_.push_back({*spec->world(), ws});
        break;
    case ProfilePhase::Last:
        beams_.push_back({*spec->world(), ws});
        // 一组齐 → beam 列 move 进 WindProfile::Calc（用完即弃）。时间键传 sessionTime 整个
        // 对象（本轮共用，与落盘 sessionDir 一致），由 chart 自己转 secs。
        if (auto result = WindProfile::Calc(std::move(beams_), LidarQConfig::DBinDist))
        {
            QMetaObject::invokeMethod(&barb_,
                                      [&w = barb_, t = spec->sessionTime(), h = result->high,
                                       s = result->hSpeed, d = result->hDir]
                                      { w.appendColumn(t, h, s, d); }, Qt::QueuedConnection);
            if (spec->save()) // 落盘仅在采集落盘开启时；测试 / 不落盘采集只看不存
                AcqSaver::saveWindProfile(*result, sessionDir, QStringLiteral("CDL"));
        }
        break;
    }
}

// 加宽即全部：本卡载荷是**主机序 quint16 裸数组**（参考工程只对帧头 qFromBigEndian，载荷
// memcpy 后直接当 quint16 用），无位域打包、无字节序转换可做。加宽的唯一理由是显示口径——
// VTK3DController 硬绑 vtkUnsignedLongLongArray；450×200 一帧多占 720KB，无所谓。
inline vtkSmartPointer<vtkUnsignedLongLongArray>
LidarQWorker::extractSpectrum(const QByteArray &frame, const int n)
{
    const auto *rawPtr = reinterpret_cast<const quint16 *>(frame.constData());
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i)
        out[i] = rawPtr[i];
    return arr;
}

// ============================================================
// LidarQProcessor — 频谱处理 + 风廓线累积 + 数据汇（三图）拥有者（header-only）。
//
// 线程形制与国实卡逐字相同（未抽基类，理由见文件头注）：
//   · 本类是 QThread 子类，GUI 线程构造 → 三路图表天然 GUI 亲和；
//   · run() 在 worker 线程内建 worker，把 submit 信号 PMF + QueuedConnection 接到
//     LidarQWorker::process（receiver=worker）——跨线程派发由连接负责，寿命由"receiver 析构
//     即自动断连"兜底，worker 未建 / 已亡时发射即 no-op；
//   · process 串行执行，风廓线累积器是 worker 私有状态，无锁。
//
// 所有权树：官邸 LidarQDevice（值持有本类，与设备同生）→ LidarQProcessor →（run() 局部
// shared_ptr）→ LidarQWorker。挂载归上层（取 widget addTab）；投帧从官邸 onCollected 交付
// 当场进来（submit 是 [任意线程入口] 信号，官邸在 [主] 直发）。
// ============================================================
class LidarQProcessor : public QThread
{
    Q_OBJECT
public:
    // 三路数据汇（谱的消费端一体：算 + 汇 + 图）：3D 控制器 + 2D 风速|CNR + 风羽图。
    // 量程/维度自 geo 与常量店现算——**两张卡的量程不同，故不能是编译期常量表**，这正是
    // LidarQGeometry 走构造期参数的兑现处。
    LidarQProcessor(const LidarQGeometry &geo, const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QThread(parent), geo_(geo),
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
        // 队列连接要 marshal 自定义参数类型——注册一次（显式兜底，避免"Cannot queue
        // arguments of type"运行期告警）。
        qRegisterMetaType<std::shared_ptr<const LidarQCollector>>();
        qRegisterMetaType<std::shared_ptr<const LidarQSpec>>();
        start(); // → run()：worker 线程内建 worker 并 exec()
    }

    // quit+wait 必须写在**本类**（不能上提基类）：基类析构跑在本类成员图表已亡之后，那时
    // worker 可能仍在跑并持着它们的引用——五十二裁查明的两条 Qt 硬约束之一。
    ~LidarQProcessor() override
    {
        quit(); // 令 run() 的 exec() 返回 → 局部 shared_ptr 析构 worker（连带自动断连）
        wait();
    }

    // 数据汇访问器：三个可挂载 widget 按引用出借给上层 addTab——图归本类拥有（与 worker
    // 喂图引用同源，寿命由本类声明序统一保证；addTab reparent 不夺所有权）。
    [[nodiscard]] VTKTab &spec3DTab() { return spec3DTab_; }
    [[nodiscard]] QCP2DBase &wind2D() { return wind2D_; }
    [[nodiscard]] WindBarbChart &barb() { return barb_; }

signals:
    // [任意线程入口] 投递信号即对外 API——官邸的 onCollected 直接 submit(两件份额)，不阻塞
    // 调用方。**管线词汇是一斗一规格**：斗装本次尝试的产物、规格装本次 run 的参数
    // （形制同国实卡，见 HfnlProcessor::submit 的注）。
    void submit(std::shared_ptr<const LidarQCollector> collector, std::shared_ptr<const LidarQSpec> spec);

protected:
    // [worker 线程] worker 由局部 shared_ptr 唯一持有，活过整个 exec()。
    void run() override
    {
        const auto worker = std::make_shared<LidarQWorker>(geo_, spec3D_, wind2D_, barb_);
        const auto connection = connect(this, &LidarQProcessor::submit, worker.get(),
                                        &LidarQWorker::process, Qt::QueuedConnection);
        exec();
    }

private:
    // 状态栏 → 通用图表层回调的成形点：ChartWidget 层对 AppStatusBar 零认知（通用件不许反向
    // 依赖应用件），std::function 的类型消除只发生在这道通用边界。捕获的是 statusBar 引用的
    // 对象（AppWindow 首成员），寿命盖过本类连同全部图表。
    [[nodiscard]] static std::function<void(const QString &)> showMsgOf(const AppStatusBar &statusBar)
    {
        return [&s = statusBar](const QString &m) { s.showMessage(m); };
    }

    // run() 在 ctor 之后异步执行，故下游要存成员供 worker 取用。
    // 三路数据汇全部本类拥有（值成员，GUI 线程内构造 → GUI 亲和；worker 经引用 invokeMethod
    // 投事件）。析构序：~LidarQProcessor 先 quit+wait 停 worker，成员图表随后才亡——喂图引用
    // 与图同主，寿命结构性成立。
    const LidarQGeometry geo_;
    VTK3DController spec3D_;
    QCP2DBase wind2D_;
    WindBarbChart barb_;

    // 3D 上壳（按引用装配上面的控制器，声明在后 → 析构先亡）。
    VTKTab spec3DTab_;
};
