#pragma once
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include "Algorithm/Sim/LidarForward.h"     // Detector / Environment / Degradation
#include "Chart/Spec3D/Spec3DChart.h"       // 3D 功率谱
#include "Chart/Wind2DChart.h"              // 2D 风速 | CNR
#include "Chart/WindBarbChart.h"            // 风羽图
#include "Device/DAQ/DAQDevice.h"           // 采集卡族两层
#include "Device/DAQ/Sim/SimCardRunSide.h"  // 宪法 + 收集器
#include "Device/DAQ/Sim/SimCardWorker.h"   // [工作线程] 加宽 + 反演
#include "Device/DAQ/Sim/WindFieldSource.h" // 虚拟风场源
#include "Device/GMB/GMBDevice.h"           // GMBDeviceBase：架在哪台云台上、采样时问它此刻的指向
#include "Device/Handle/SimCardHandle.h"    // 连接机制：钟 + 采样器

// ============================================================
// SimCardDevice —— 虚拟采集卡的官邸
//
// 与国耀卡官邸同形：族层管设置、测试采集、投帧；本类摆三张图、接 worker 的信号、填造斗与两份 .qml。
// 多出来的是两样：
//   · **架在哪台云台上**（连接参数，10-09 用户定）：装配根把云台名单交进来，页面选一台，连接时把"此刻的世界指向"
//     的问口做成交给句柄；采样时句柄现问。卡不依赖云台运转（真卡从不需要云台参与），只是数据受此刻指向影响。
//   · **场景**：风场（WindFieldSource，页面编辑它）、探测器属性、环境与折减、随机种子——数字样机里"世界"的参数，
//     不是设备设置：真机跑着的时候大气也在变，所以改了不验锁、不发 taskSettingChanged。页面改一次就把整份快照
//     写进一只带锁的盒子，句柄采样时经问口取（盒子以份额交给句柄的闭包，跨线程保活）。
// ============================================================
class SimCardDevice final : public DAQDevice<SimCardHandle, SimCardCollector>
{
    Q_OBJECT
    // ── 族级三项设置 + 三张图（与国耀卡逐条相同）──
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    Q_PROPERTY(QObject *spec3D READ spec3DChart CONSTANT)
    Q_PROPERTY(QObject *wind2D READ wind2DChart CONSTANT)
    Q_PROPERTY(QObject *barb READ barbChart CONSTANT)
    // ── 架在哪台云台上：名单（显示名）+ 选中的下标；连接时才生效 ──
    Q_PROPERTY(QStringList mountNames READ mountNames CONSTANT)
    Q_PROPERTY(int mount READ mount WRITE setMount NOTIFY mountChanged)
    // ── 场景：风场源是对象（页面直接编辑它），其余是数 ──
    Q_PROPERTY(QObject *field READ fieldSource CONSTANT)
    Q_PROPERTY(double cnrAt1km READ cnrAt1km WRITE setCnrAt1km NOTIFY sceneChanged)
    Q_PROPERTY(double extinction READ extinction WRITE setExtinction NOTIFY sceneChanged)
    Q_PROPERTY(double overlapRange READ overlapRange WRITE setOverlapRange NOTIFY sceneChanged)
    Q_PROPERTY(double floorCounts READ floorCounts WRITE setFloorCounts NOTIFY sceneChanged)
    Q_PROPERTY(double peakWidth READ peakWidth WRITE setPeakWidth NOTIFY sceneChanged)
    Q_PROPERTY(double temperature READ temperature WRITE setTemperature NOTIFY sceneChanged)
    Q_PROPERTY(double lowC READ lowC WRITE setLowC NOTIFY sceneChanged)
    Q_PROPERTY(double highC READ highC WRITE setHighC NOTIFY sceneChanged)
    Q_PROPERTY(double dbPerDegBelow READ dbPerDegBelow WRITE setDbPerDegBelow NOTIFY sceneChanged)
    Q_PROPERTY(double dbPerDegAbove READ dbPerDegAbove WRITE setDbPerDegAbove NOTIFY sceneChanged)
    Q_PROPERTY(double penaltyDb READ penaltyDb NOTIFY sceneChanged) // 只读：当前环境折减，页面回显
    Q_PROPERTY(int seed READ seed WRITE setSeed NOTIFY sceneChanged)
    Q_PROPERTY(int rows READ rows CONSTANT)
    Q_PROPERTY(int cols READ cols CONSTANT)
    Q_PROPERTY(double gateSpacing READ gateSpacing CONSTANT)

public:
    using Mounts = std::vector<std::reference_wrapper<GMBDeviceBase>>;

    // mounts = 可以架上去的云台（装配根交，次序即页面次序）；出生选中虚拟云台（没有就选第一台）。
    explicit SimCardDevice(Mounts mounts, QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<SimCardWorker>(), SimCardConfig::AccumSecDefault), mounts_(std::move(mounts)),
          spec3D_(Spec3DConfig{0, SimCardConfig::geometry.row, 0, SimCardConfig::geometry.col,
                              LidarQConfig::Plt3dValMin, LidarQConfig::Plt3dValMax},
                  log().poster()),
          wind2D_{{SimCardConfig::geometry.row, SimCardConfig::gateSpacingM},
                  -static_cast<int>(SimCardConfig::geometry.wsAbsMax()),
                  static_cast<int>(SimCardConfig::geometry.wsAbsMax()), DAQDeviceBase::kPlt2dCnrMin,
                  DAQDeviceBase::kPlt2dCnrMax},
          barb_{{SimCardConfig::geometry.row, DAQDeviceBase::kBarbMaxColumns, DAQDeviceBase::kBarbWindowSec,
                 SimCardConfig::geometry.row * SimCardConfig::gateSpacingM}}
    {
        setObjectName(QStringLiteral("SimCard")); // ASCII 标识：落盘会话目录名用
        for (int i = 0; i < static_cast<int>(mounts_.size()); ++i)
            if (mounts_[i].get().device().objectName() == QStringLiteral("SimGimbal"))
                mount_ = i;
        box_ = std::make_shared<SceneBox>(buildScene());
        auto &w = static_cast<SimCardWorker &>(*worker());
        connect(&w, &SimCardWorker::specReady, &spec3D_, &Spec3DChart::updateSpectrum);
        connect(&w, &SimCardWorker::wsReady, &wind2D_, &Wind2DChart::updateWS);
        connect(&w, &SimCardWorker::cnrReady, &wind2D_, &Wind2DChart::updateCNR);
        connect(&w, &SimCardWorker::profileReady, &barb_, &WindBarbChart::appendColumn);
        connect(&field_, &WindFieldSource::changed, this, &SimCardDevice::onFieldChanged);
    }
    // 先停句柄：它的采样线程会经问口回到场景盒子（份额，本就安全）与所架的云台（装配根的成员，活得比本类长），
    // 但本类的成员死之前把线程停掉才是确定性的；随后拆测试协程、停 worker 线程，与国耀卡同序。
    ~SimCardDevice() override
    {
        close();
        cancelTest();
        stopWorker();
    }

    [[nodiscard]] QList<QQuickItem *> chartItems() override { return {spec3D_.item(), wind2D_.item(), barb_.item()}; }
    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimCardCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] int accumMin() const noexcept override { return SimCardConfig::AccumSecMin; }
    [[nodiscard]] int accumMax() const noexcept override { return SimCardConfig::AccumSecMax; }
    void setSave(const bool v) { if (assignSave(v)) Q_EMIT saveChanged(); }
    void setSaveDir(const QUrl &folder) { if (assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (assignAccum(v)) Q_EMIT accumChanged(); }
    [[nodiscard]] QObject *spec3DChart() { return &spec3D_; }
    [[nodiscard]] QObject *wind2DChart() { return &wind2D_; }
    [[nodiscard]] QObject *barbChart() { return &barb_; }
    [[nodiscard]] QStringList mountNames() const
    {
        QStringList names;
        for (const auto &m : mounts_)
            names << m.get().device().displayName();
        return names;
    }
    [[nodiscard]] int mount() const noexcept { return mount_; }
    void setMount(const int i)
    {
        if (i == mount_ || i < 0 || i >= static_cast<int>(mounts_.size()))
            return;
        mount_ = i;
        log().post(QStringLiteral("架在：") + mounts_[i].get().device().displayName() + QStringLiteral("（下次连接生效）"));
        Q_EMIT mountChanged();
    }
    [[nodiscard]] QObject *fieldSource() { return &field_; }
    [[nodiscard]] double cnrAt1km() const noexcept { return det_.cnrAt1kmDb; }
    [[nodiscard]] double extinction() const noexcept { return det_.extinctionDbPerKm; }
    [[nodiscard]] double overlapRange() const noexcept { return det_.overlapRangeM; }
    [[nodiscard]] double floorCounts() const noexcept { return det_.floorCounts; }
    [[nodiscard]] double peakWidth() const noexcept { return det_.peakWidthBins; }
    [[nodiscard]] double temperature() const noexcept { return env_.temperatureC; }
    [[nodiscard]] double lowC() const noexcept { return deg_.lowC; }
    [[nodiscard]] double highC() const noexcept { return deg_.highC; }
    [[nodiscard]] double dbPerDegBelow() const noexcept { return deg_.dbPerDegBelow; }
    [[nodiscard]] double dbPerDegAbove() const noexcept { return deg_.dbPerDegAbove; }
    [[nodiscard]] double penaltyDb() const { return deg_.penaltyDb(env_); }
    [[nodiscard]] int seed() const noexcept { return static_cast<int>(seed_); }
    [[nodiscard]] static int rows() { return SimCardConfig::geometry.row; }
    [[nodiscard]] static int cols() { return SimCardConfig::geometry.col; }
    [[nodiscard]] static double gateSpacing() { return SimCardConfig::gateSpacingM; }
    void setCnrAt1km(const double v) { assignScene(det_.cnrAt1kmDb, v, QStringLiteral("1 km 处 CNR（dB）")); }
    void setExtinction(const double v) { assignScene(det_.extinctionDbPerKm, v, QStringLiteral("消光（dB/km）")); }
    void setOverlapRange(const double v) { assignScene(det_.overlapRangeM, v, QStringLiteral("重叠距离（m）")); }
    void setFloorCounts(const double v) { assignScene(det_.floorCounts, v, QStringLiteral("噪声底（计数）")); }
    void setPeakWidth(const double v) { assignScene(det_.peakWidthBins, v, QStringLiteral("谱峰宽（频点）")); }
    void setTemperature(const double v) { assignScene(env_.temperatureC, v, QStringLiteral("温度（℃）")); }
    void setLowC(const double v) { assignScene(deg_.lowC, v, QStringLiteral("舒适区下限（℃）")); }
    void setHighC(const double v) { assignScene(deg_.highC, v, QStringLiteral("舒适区上限（℃）")); }
    void setDbPerDegBelow(const double v) { assignScene(deg_.dbPerDegBelow, v, QStringLiteral("低温折减（dB/℃）")); }
    void setDbPerDegAbove(const double v) { assignScene(deg_.dbPerDegAbove, v, QStringLiteral("高温折减（dB/℃）")); }
    void setSeed(const int v)
    {
        const auto s = static_cast<unsigned>(v);
        if (s == seed_)
            return;
        seed_ = s;
        publishScene();
        log().post(QStringLiteral("随机种子：%1").arg(v));
        Q_EMIT sceneChanged();
    }

Q_SIGNALS:
    void saveChanged();
    void saveDirChanged();
    void accumChanged();
    void mountChanged();
    void sceneChanged();

public:
    // 族口 prepare：虚拟卡没有常设值要下发，累积秒数随启动命令进句柄；只验范围。
    [[nodiscard]] bool prepare(const int accumSec, const std::shared_ptr<const DeviceLock> &) override
    {
        return accumSec >= SimCardConfig::AccumSecMin && accumSec <= SimCardConfig::AccumSecMax;
    }

public Q_SLOTS:
    // 连接 = 把卡架到选中的云台上、起采样器。指向的问口捕获那台云台的引用（装配根的成员，活得比本类长，且本类
    // 析构先停句柄）；场景的问口捕获盒子的份额。已连着同一台则 open 返假（Handle::start 的门卫），记一条。
    void onConnect()
    {
        if (mounts_.empty())
        {
            log().post(QStringLiteral("没有可架的云台，虚拟采集卡无法连接"));
            return;
        }
        GMBDeviceBase &g = mounts_[mount_].get();
        SimCardParams p;
        p.mount = g.device().objectName();
        p.worldPose = [&g] { return g.currentWorld(); };
        p.scene = [box = box_] {
            const std::lock_guard lock(box->gate);
            return box->scene;
        };
        if (!open(p))
            log().post(QStringLiteral("虚拟采集卡已在运行"));
    }
    void onDisconnect() { close(); }
    void onTestStart() { startTest(); }
    void onTestStop() { stopTest(); }

private:
    // 场景盒子：页面写、句柄线程读，一把锁；以份额交给句柄的闭包。
    struct SceneBox
    {
        explicit SceneBox(SimScene s) : scene(std::move(s)) {}
        std::mutex gate;
        SimScene scene;
    };

    // 探测器与折减的出生值：页面初值从这两口取，一份账。
    [[nodiscard]] static LidarForward::Detector defaultDetector()
    {
        const LidarQGeometry &g = SimCardConfig::geometry;
        return {.rows = g.row,
                .cols = g.col,
                .gateSpacingM = SimCardConfig::gateSpacingM,
                .freq2WsSlope = LidarQConfig::Freq2WsSlope,
                .freq2WsIntercept = g.freq2WsIntercept(),
                .cnrAt1kmDb = SimCardConfig::cnrAt1kmDefault,
                .extinctionDbPerKm = SimCardConfig::extinctionDefault,
                .overlapRangeM = SimCardConfig::overlapRangeDefault,
                .floorCounts = SimCardConfig::floorCountsDefault,
                .peakWidthBins = SimCardConfig::peakWidthDefault,
                .accumFrames = 0, // 句柄按每次的累积秒数填
                .maxCounts = SimCardConfig::maxCounts};
    }
    [[nodiscard]] static LidarForward::Degradation defaultDegradation()
    {
        return {.lowC = SimCardConfig::lowCDefault,
                .highC = SimCardConfig::highCDefault,
                .dbPerDegBelow = SimCardConfig::dbPerDegBelowDefault,
                .dbPerDegAbove = SimCardConfig::dbPerDegAboveDefault};
    }
    [[nodiscard]] SimScene buildScene() const
    {
        return {field_.field(), det_, penaltyDb(), SimCardConfig::framesPerSec, seed_};
    }
    void publishScene()
    {
        const std::lock_guard lock(box_->gate);
        box_->scene = buildScene();
    }
    void assignScene(double &slot, const double v, const QString &what)
    {
        if (slot == v)
            return;
        slot = v;
        publishScene();
        log().post(what + QStringLiteral("：%1").arg(v));
        Q_EMIT sceneChanged();
    }
    void onFieldChanged()
    {
        publishScene();
        log().post(QStringLiteral("风场：") + field_.describe());
    }

    [[nodiscard]] std::shared_ptr<SimCardCollector> makeAcqCollector(const int accumSec) override
    {
        return std::make_shared<SimCardCollector>(accumSec);
    }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("虚拟采集卡"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("仿真 · 风场 → 功率谱"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimCardConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimCardControl.qml")); }

    // ── 可架的云台与选中项 ──
    const Mounts mounts_;
    int mount_ = 0;

    // ── 三路数据汇（GUI 线程内构造；worker 的信号经队列连接喂到这里）──
    Spec3DChart spec3D_;
    Wind2DChart wind2D_;
    WindBarbChart barb_;

    // ── 场景（页面编辑的那一份）与交给句柄的盒子 ──
    WindFieldSource field_;
    LidarForward::Detector det_ = defaultDetector();
    LidarForward::Environment env_{SimCardConfig::temperatureDefault};
    LidarForward::Degradation deg_ = defaultDegradation();
    unsigned seed_ = SimCardConfig::seedDefault;
    std::shared_ptr<SceneBox> box_;
};
