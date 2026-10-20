#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QTimer>
#include <QUrl>
#include <QVector>

#include "Algorithm/Sim/LidarForward.h"     // Detector / Environment / Degradation
#include "Algorithm/Sim/WindField.h"        // 风场值类：每拍出一张
#include "Algorithm/Wind/RangeGate.h"       // 门 → 斜距：真值列的高度
#include "Device/DAQ/DAQDevice.h"           // 采集卡族两层
#include "Device/DAQ/Sim/SimCardRunSide.h"  // 宪法 + 收集器
#include "Device/DAQ/Sim/SimCardWorker.h"   // [工作线程] 反演、出图与落盘；double 转换在 Collector
#include "Device/DAQ/Sim/WindFieldSource.h" // 虚拟风场源
#include "Device/GMB/GMBDevice.h"           // GMBDeviceBase：架在哪台云台上、采样时问它此刻的指向
#include "Device/Handle/SimCardHandle.h"    // 连接机制：钟 + 采样器

// ============================================================
// SimCardDevice —— 虚拟采集卡的官邸
//
// 族层管设置、测试采集、投帧；本类发布谱、风产品与风场真值，接 worker 信号。
// 多出来的是两样：
//   · **架在哪台云台上**（10-09 用户定）：装配根把云台名单交进来，页面选一台，把"此刻的世界指向"的问口做成交给句柄；
//     采样时句柄现问。卡不依赖云台运转（真卡从不需要云台参与），只是数据受此刻指向影响。**连接 = 架到选中的云台上、起采样器**
//     （2026-10-15 用户定：主线上不出生即起——虚拟设备不一定用，默认起会白占资源；精简分支由装配根出生时连）。风场不是可选的
//     外部源、是本官邸自己的场景参数（按节拍生成、自己交给句柄），所以没有"选风场源"。连着换云台即刻重架（写口验锁，任务运行中
//     拒绝），没连时下次连接生效；分区见 SimCardField.qml（主线：选云台 + 风场参数 + 连接 / 断开）。
//   · **场景**：风场（WindFieldSource，页面编辑它，时域变化住它）、探测器属性、环境与折减、随机种子——数字样机里"世界"的参数，
//     不是设备设置：真机跑着的时候大气也在变，所以改了不验锁、不发 taskSettingChanged。**官邸按节拍出场景**
//     （10-13 用户定）：每拍从页面现状生成一张 **const 快照**换上去（原子指针，无锁），同一拍的风场再按门距竖直取样
//     追进「风场真值」风羽图一列——图上最新那列就是句柄下次采样问到的风场（所见即源）。句柄采样时经问口取当下那张
//     的份额，拿到即是某一时刻的定格；指针槽以份额交给句柄的闭包，跨线程保活。页面的改动在下一拍进快照（最多迟一拍）。
//     节拍出生即跑、不随连接起停：大气一直在，连不连卡只决定采不采。真值列的时刻盖生成那一刻的墙钟——虚拟传感器的
//     到料盖章，与串口句柄盖章同类。**真累积**（10-15 用户定：族基要求累积时间，虚拟卡就得名实相符）：快照带单调钟时刻追进
//     场景史，句柄到点按累积窗整批取、每张按覆盖时长折成帧数各合成再求和——窗内风场怎么变就怎么积；指向只问到点一次。
// ============================================================
class SimCardDevice final : public DAQDevice<SimCardHandle, SimCardCollector>
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap truthConfiguration READ truthConfiguration CONSTANT)
    Q_PROPERTY(QVariantMap plotConfiguration READ plotConfiguration CONSTANT)
    // ── 族级设置与四张图；新高度面与其余采集卡共用实现 ──
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    // ── 架在哪台云台上：名单（主名称、副名称）+ 选中的下标；QML 组合显示 ──
    Q_PROPERTY(QVariantList mountOptions READ mountOptions CONSTANT)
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
    [[nodiscard]] QVariantMap truthConfiguration() const
    {
        return {{"heightBins", rows()}, {"maxHeight", rows() * gateSpacing()},
                {"windowSeconds", SimCardConfig::truthWindowSec},
                {"columnSeconds", std::chrono::duration<double>(SimCardConfig::fieldTick).count()}};
    }
    // 页面初建时也可取当前业务快照，沿用生成时刻；不另存一份图表输入。
    Q_INVOKABLE void publishTruth()
    {
        const auto history = slot_->history.load();
        if (!history || history->empty()) return;
        const WindField &field = history->back().scene->field;
        const int rows = SimCardConfig::geometry.row;
        QVector<double> height(rows), speed(rows), dir(rows);
        for (int k = 0; k < rows; ++k)
        {
            height[k] = RangeGate::rangeOf(k, SimCardConfig::gateSpacingM);
            const WindField::Layer layer = field.layerAt(height[k]);
            speed[k] = layer.speed;
            dir[k] = layer.dirDeg;
        }
        Q_EMIT truthReady(fieldTime_.toMSecsSinceEpoch() / 1000.0, height, speed, dir);
    }
    [[nodiscard]] QVariantMap plotConfiguration() const
    {
        return chartSpecification(SimCardConfig::geometry.row, SimCardConfig::geometry.col, SimCardConfig::gateSpacingM,
                                  -static_cast<int>(SimCardConfig::geometry.wsAbsMax()), static_cast<int>(SimCardConfig::geometry.wsAbsMax()), LidarQConfig::Plt3dValMax);
    }

    using Mounts = std::vector<std::reference_wrapper<GMBDeviceBase>>;

    // mounts = 可以架上去的云台（装配根交，次序即页面次序）；出生选中虚拟云台（没有就选第一台），连接时才架上去起采样器。
    explicit SimCardDevice(Mounts mounts, QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<SimCardWorker>(), SimCardConfig::AccumSecDefault), mounts_(std::move(mounts))
    {
        connectConsumer(this);
        setObjectName(QStringLiteral("SimCard")); // ASCII 标识：落盘会话目录名用
        for (int i = 0; i < static_cast<int>(mounts_.size()); ++i)
            if (mounts_[i].get().device().objectName() == QStringLiteral("SimGimbal"))
                mount_ = i;
        slot_ = std::make_shared<SceneSlot>();
        tick_.setInterval(SimCardConfig::fieldTick);
        connect(&tick_, &QTimer::timeout, this, &SimCardDevice::onTick);
        onTick(); // 出生先出业务快照；页面初建经 publishTruth 取得同一拍的真值列
        tick_.start();
        auto &w = static_cast<SimCardWorker &>(*worker());
        connect(&w, &SimCardWorker::specReady, this, &SimCardDevice::specReady);
        connect(&w, &SimCardWorker::wsReady, this, &SimCardDevice::wsReady);
        connect(&w, &SimCardWorker::cnrReady, this, &SimCardDevice::cnrReady);
        connect(&w, &SimCardWorker::profileReady, this,
                [this](const QDateTime &time, const QVector<double> &height,
                       const QVector<double> &speed, const QVector<double> &direction) {
                    Q_EMIT profileReady(time.toMSecsSinceEpoch() / 1000.0, height, speed, direction);
                });
        connect(&field_, &WindFieldSource::changed, this, &SimCardDevice::onFieldChanged);
    }

    ~SimCardDevice() override { PreDestruction(); }

    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimCardCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] int accumMin() const noexcept override { return SimCardConfig::AccumSecMin; }
    [[nodiscard]] int accumMax() const noexcept override { return SimCardConfig::AccumSecMax; }
    void setSave(const bool v) { if (assignSave(v)) Q_EMIT saveChanged(); }
    void setSaveDir(const QUrl &folder) { if (assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (assignAccum(v)) Q_EMIT accumChanged(); }
    [[nodiscard]] QVariantList mountOptions() const
    {
        QVariantList options;
        for (const auto &m : mounts_)
        {
            const auto &device = m.get().device();
            options << QVariantMap{{"name", device.displayName()}, {"subtitle", device.subtitle()}};
        }
        return options;
    }
    [[nodiscard]] int mount() const noexcept { return mount_; }
    // 换云台：连着就即刻重架，没连就记下、下次连接生效；设备被占用（任务或单卡测试）时（锁着）拒绝，界面按 value 弹回；没变 / 越界也不动。
    void setMount(const int i)
    {
        if (i == mount_ || i < 0 || i >= static_cast<int>(mounts_.size()))
            return;
        if (!lockMatches({}))
        {
            Q_EMIT logSource().logMessage(QStringLiteral("设备正被「%1」占用，不能换云台").arg(holder()));
            return;
        }
        mount_ = i;
        if (isOpen())
            mountAndStart();
        else
            Q_EMIT logSource().logMessage(QStringLiteral("架在：%1 · %2（连接时生效）")
                                             .arg(mounts_[i].get().device().displayName(), mounts_[i].get().device().subtitle()));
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
    void setFloorCounts(const double v) { assignScene(det_.floorCounts, v, QStringLiteral("单帧噪声底（计数）")); }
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
        Q_EMIT logSource().logMessage(QStringLiteral("随机种子：%1").arg(v));
        Q_EMIT sceneChanged();
    }

Q_SIGNALS:
    void onConsume(const std::shared_ptr<const SimCardCollector> &frame) const final;
    void truthReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction);
    void specReady(const QVector<double> &values);
    void wsReady(const QVector<double> &values);
    void cnrReady(const QVector<double> &values);
    void profileReady(double time, const QVector<double> &height, const QVector<double> &speed, const QVector<double> &direction);
    void saveChanged();
    void saveDirChanged();
    void accumChanged();
    void mountChanged();
    void sceneChanged();

public:
    // 族口 prepare（[主]，拿到锁之后、进采集循环之前；任务与单卡测试都走这里，返假即整个收场并记日志）：虚拟卡没有常设值要
    // 下发，累积秒数随启动命令进句柄，这里只验范围。**再用句柄同一个指向问口（所架云台的 currentWorld）查一次**：没有指向
    // （云台没连上 / 还没回报）就当场失败、记清原因（2026-10-15 用户定）——否则句柄到点采不了、看门狗无限重发，用户只在本页
    // 日志里看得到，在任务页什么也看不出。开采之后云台才断的，仍由句柄到点记一条、看门狗重发（任务那边会因云台放锁整体收场）。
    [[nodiscard]] bool prepare(const int accumSec, const std::shared_ptr<const DeviceLock> &) override
    {
        if (accumSec < SimCardConfig::AccumSecMin || accumSec > SimCardConfig::AccumSecMax)
            return false;
        if (mounts_.empty())
        {
            Q_EMIT logSource().logMessage(QStringLiteral("没有可架的云台，不能开始采集"));
            return false;
        }
        GMBDeviceBase &g = mounts_[mount_].get();
        if (!g.currentWorld())
        {
            Q_EMIT logSource().logMessage(QStringLiteral("所架云台「%1 · %2」没有指向（未连接或还没回报），不能开始采集")
                                             .arg(g.device().displayName(), g.device().subtitle()));
            return false;
        }
        return true;
    }

public Q_SLOTS:
    void onConnect() { mountAndStart(); }
    void onDisconnect() { close(); }
    void onTestStart() { startTest(); }
    void onTestStop() { stopTest(); }

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<SimCardDevice, decltype(&SimCardDevice::PreDestruction)>);
        stopForDestruction();
        tick_.stop();
        DAQDevice::PreDestruction();
    }

    // 场景史：官邸每拍追一张（带单调钟时刻），句柄到点按累积窗整批取。写者只有主线程：每拍把"旧史去掉过期的 + 新张"
    // 做成一份新的 const 向量原子换上去（无锁，读者取份额后自己切窗）；史最长 = 最大累积秒数再多一拍，每秒一张。
    struct SceneSlot
    {
        using History = std::vector<SimSceneStamp>;
        std::atomic<std::shared_ptr<const History>> history;
        // 最近 window 内的各张（升序）外加覆盖窗口起点的那一张：窗内风场怎么变，句柄就怎么积。
        [[nodiscard]] std::vector<SimSceneStamp> recent(const std::chrono::steady_clock::duration window) const
        {
            const auto h = history.load();
            if (!h || h->empty())
                return {};
            const auto begin = std::chrono::steady_clock::now() - window;
            auto it = std::upper_bound(h->begin(), h->end(), begin,
                                       [](const std::chrono::steady_clock::time_point t, const SimSceneStamp &s) { return t < s.at; });
            if (it != h->begin())
                --it; // 第一张 at > 起点的前一张覆盖着起点
            return {it, h->end()};
        }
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
    // 场景参数的写口只改值、记日志：下一拍进快照。
    void assignScene(double &slot, const double v, const QString &what)
    {
        if (slot == v)
            return;
        slot = v;
        Q_EMIT logSource().logMessage(what + QStringLiteral("：%1").arg(v));
        Q_EMIT sceneChanged();
    }
    void onFieldChanged() { Q_EMIT logSource().logMessage(QStringLiteral("风场：") + field_.describe()); }

    // [主] 风场节拍：一拍出一张风场，两个去处——追进场景史一张（句柄到点按窗取），真值图追一列（按门距竖直取样：
    // 高度角 90°，高度 = 斜距 × sin 90°，门 → 斜距与反演同一处）。列的时刻盖生成这一刻（墙钟），史里的时刻是单调钟。
    void onTick()
    {
        const QDateTime now = QDateTime::currentDateTime();
        const auto at = std::chrono::steady_clock::now();
        const WindField field = field_.field(at, seed_); // 时域按单调钟、起伏按页面的种子
        {
            const auto old = slot_->history.load();
            auto next = std::make_shared<SceneSlot::History>();
            const auto keepFrom = at - std::chrono::seconds(SimCardConfig::AccumSecMax) - SimCardConfig::fieldTick;
            if (old)
                for (const SimSceneStamp &s : *old)
                    if (s.at >= keepFrom)
                        next->push_back(s);
            next->push_back({at, std::make_shared<const SimScene>(
                                     SimScene{field, det_, penaltyDb(), SimCardConfig::framesPerSec, seed_})});
            slot_->history.store(std::move(next));
        }
        fieldTime_ = now;
        publishTruth();
    }

    [[nodiscard]] std::shared_ptr<SimCardCollector> makeAcqCollector(const int accumSec, DAQContext context) override
    {
        return std::make_shared<SimCardCollector>(accumSec, std::move(context));
    }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("虚拟采集卡"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("仿真 · 风场 → 功率谱"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimCardField.qml")); // 架设与风场（精简分支另有一份，见该文件头注）
    }
    [[nodiscard]] QUrl controlQml() const override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SimCardControl.qml")); }

    // ── 可架的云台与选中项 ──
    // 连接 = 架到选中的云台上、起采样器。不自己 close：交 Handle::start 的门卫——SimCardParams 只比 mount，同一台已连着就返假（与真设备、
    // 虚拟云台同参再连一样什么都不动；先断后连会经 onConnectionChanged 打断在跑的任务），换了云台它自己先停再起（setMount 已验锁）。
    // 指向的问口捕获那台云台的引用（装配根的成员，活得比本类长，
    // 且本类析构先停句柄）；场景的问口捕获指针槽的份额，取当下那张 const 快照。
    void mountAndStart()
    {
        if (mounts_.empty())
        {
            Q_EMIT logSource().logMessage(QStringLiteral("没有可架的云台，虚拟采集卡起不来"));
            return;
        }
        GMBDeviceBase &g = mounts_[mount_].get();
        SimCardParams p;
        p.mount = g.device().objectName();
        p.worldPose = [&g] { return g.currentWorld(); };
        p.scenes = [slot = slot_](const std::chrono::steady_clock::duration window) { return slot->recent(window); };
        if (open(p))
            Q_EMIT logSource().logMessage(QStringLiteral("架在：%1 · %2").arg(g.device().displayName(), g.device().subtitle()));
        else
            Q_EMIT logSource().logMessage(QStringLiteral("虚拟采集卡已在运行")); // 同一台已连着：Handle::start 的门卫挡下，什么都不动
    }
    const Mounts mounts_;
    int mount_ = 0;

    // ── 场景（页面编辑的那一份）与交给句柄的指针槽 ──
    QDateTime fieldTime_; // 当前场景的生成时刻，首列补发沿用它
    WindFieldSource field_;
    LidarForward::Detector det_ = defaultDetector();
    LidarForward::Environment env_{SimCardConfig::temperatureDefault};
    LidarForward::Degradation deg_ = defaultDegradation();
    unsigned seed_ = SimCardConfig::seedDefault;
    std::shared_ptr<SceneSlot> slot_;
    QTimer tick_; // [主] 风场节拍（SimCardConfig::fieldTick）：出生即跑；声明在最末，最先亡
};
