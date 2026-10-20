#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>

#include "Algorithm/Geometry/GimbalModel.h"                     // PanTiltModel（造斗收的目标位形）
#include "Device/Handle/PcapHandle.h"      // 连接机制 PcapHandle
#include "Device/Handle/PcapNetworkCard.h" // 设备连接表单
#include "Device/GMB/GMBDevice.h"                  // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/GMB/Mczt/McztConfig.h"         // 型号夹宪法
#include "Device/GMB/Mczt/McztRunSide.h"        // 运行侧：两轴意图 + 意图 → 指令

// ============================================================
// McztDevice.h — MCZT46 电机云台型号夹的**官邸**（运行侧住 McztRunSide.h，词典住
// McztVocab.h）。以太/IP/UDP 信封归 PcapHandle，MCZT 自己那层帧（EB90 / 累加和 / 146F）
// 整本归本夹。
//
// **同一套连接机制上的第二类设备**：DAQ/Hfnl / DAQ/LidarQ 是采集卡，本夹是云台，三者共用
// PcapHandle。正因为它，采集卡的共同语言（AcqSaver）不能挂在连接层上——**连接方式与设备族
// 是两根轴**（详见 Device/Handle/PcapHandle.h 文件尾注）。
// ============================================================

// ============================================================
// McztDevice — MCZT46 云台设备子类：子夹最高长官（职责对齐 SqafDevice）。四件事：
//   ① 族口落地 makeMoveCollector：照目标位形造一只**族级收集器**（两轴定位帧，速度取本台当前的速度设置
//      panSpeed_ / tiltSpeed_，出生值才是宪法默认）。
//      逐轴动作（扇扫 / 循环 / 停止）只走设备页直发，不造斗。
//   ② 常态灶的解析口 decodeStream：上报**不因有没有 run 而中断**；一帧同报两轴，解一次交出实测位形
//      （回显与喂斗共用）。换世界角、画图、喂斗归族层与机制层。
//   ③ **是一台 pan-tilt 云台**：族层写死用 `PanTiltModel` 反解与表达位形；本类不继承、不持有模型。
//      设备的真实行程是协议量程（McztVocab::*AngleMin/Max），成帧时的 *2Code 钳位是最后一道闸。
//   ④ **设备页**：显示名 / 副标题，以及设备连接、设备控制两块分区各交一份 .qml，见类尾。
//
// **两轴动作逐轴独立**：协议的七档是逐轴的——告警复位、标零、停止在协议表里都分方位 / 俯仰两个
// 位，上行的 BIT 状态字也分方位告警（10 位）与俯仰告警（11 位）。故动作口都按逐轴意图成帧
// （动一根轴时另一根给 Hold），不设"两轴同档同参"的便捷口。告警复位、标零两档协议有、本机没有客户，词典只留档位。
// ============================================================
class McztDevice final : public GMBDevice<PcapHandle, McztCollector>
{
    Q_OBJECT
    // ── QML 面：交给自己那两份 .qml（见 Mczt*.qml）──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership，
    // 而 Q_INVOKABLE 的返回值默认归 JS 所有——那会把设备成员删掉。
    Q_PROPERTY(QVariantMap angleConfiguration READ angleConfiguration CONSTANT)
    Q_PROPERTY(QObject *net READ netCard CONSTANT) // 连接参数（网卡 / 两端 IPv4 / 端口）
    // 两个速度：值留 C++——这是**本台的设置**（拖好了再按动作键，页面重建后还该在）。读它的有两处：
    // 设备页的几个动作槽，和**任务下单**（makeMoveCollector）——值住在官邸，别的模块才用得上（用户定）。
    // **按步长吸附归写口**（协议分辨率 0.1 °/s，界面拖到哪儿都得落在格点上）；松手才提交
    // 那一下归界面（见 SliderField.qml）——那是"别刷屏"，不是"值该是多少"。
    // **写口验锁**（被任务占用时拒，见 setSpeed）；被拒之后滑块自己弹回原值——那是 SliderField 的收口，
    // 它往滑块上写的那一笔不会再触发提交（Slider 的 moved 只认用户操作）。
    Q_PROPERTY(double panSpeed READ panSpeed WRITE setPanSpeed NOTIFY panSpeedChanged)
    Q_PROPERTY(double tiltSpeed READ tiltSpeed WRITE setTiltSpeed NOTIFY tiltSpeedChanged)
    Q_PROPERTY(double speedStep READ speedStep CONSTANT)
    Q_PROPERTY(double panSpeedMax READ panSpeedMax CONSTANT)
    Q_PROPERTY(double tiltSpeedMax READ tiltSpeedMax CONSTANT)
    // 族级那几个量：读口在 GMBDevice，Q_PROPERTY 只能落在这儿——Q_OBJECT 不能模板化。一律
    // CONSTANT：它们要么出生后不变（行程、定义域），要么只被界面自己改（标定角：界面提交 →
    // setMounting）——界面读一次当初值 / 当 validator 的上下限、此后自持，故无需通知。
    // **扇扫那两组角 C++ 侧零存储**——只在点「扇扫」那一刻读，故住界面，上下限直接复用下面这
    // 四个行程常量（本来就是同一批数：McztVocab::PanAngleMin/Max …）。
    Q_PROPERTY(double mountAzimuth READ mountAzimuth CONSTANT)
    Q_PROPERTY(double mountElevation READ mountElevation CONSTANT)
    Q_PROPERTY(double mountRoll READ mountRoll CONSTANT)
    Q_PROPERTY(double panMin READ panMin CONSTANT)
    Q_PROPERTY(double panMax READ panMax CONSTANT)
    Q_PROPERTY(double tiltMin READ tiltMin CONSTANT)
    Q_PROPERTY(double tiltMax READ tiltMax CONSTANT)
    Q_PROPERTY(bool slipRing READ hasSlipRing CONSTANT)

public:
    ~McztDevice() override { PreDestruction(); }

    // 行程交给族层（云台系目标角的输入框上下限用它）：协议量程，方位 0~360°、俯仰 −2°~+92°。
    // 角一律本机定义（俯仰：水平 = 0、抬头为正）：码↔角的换算在 McztVocab，这里、界面、任务都只见本机角。
    explicit McztDevice(QObject *parent = nullptr)
        : GMBDevice(McztVocab::PanAngleMin, McztVocab::PanAngleMax, McztVocab::TiltAngleMin,
                    McztVocab::TiltAngleMax, McztConfig::angleChartWindow, McztConfig::uplinkInterval, parent)
    {
        setObjectName(QStringLiteral("Mczt")); // ASCII 标识：落盘会话目录名用
        // 连接按钮 → 本设备（**接线归设备不归界面**：界面重建多少次都不必重接）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &McztDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &McztDevice::close);
        connect(&net_, &PcapNetworkCard::logMessage, &logSource(), &PcapHandle::logMessage);
    }

    // 族口：**本台方位轴带滑环**——可一直同向转，跨零不必回绕（任务页的轮末那一笔据此画）。
    [[nodiscard]] bool hasSlipRing() const noexcept final { return true; }

    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] double panSpeed() const noexcept { return panSpeed_; }
    [[nodiscard]] double tiltSpeed() const noexcept { return tiltSpeed_; }
    [[nodiscard]] static double speedStep() { return McztConfig::speedStep; }
    [[nodiscard]] static double panSpeedMax() { return McztVocab::PanSpeedMax; }
    [[nodiscard]] static double tiltSpeedMax() { return McztVocab::TiltSpeedMax; }
    void setPanSpeed(const double v) { if (setSpeed(panSpeed_, v, panSpeedMax(), QStringLiteral("水平速度"))) Q_EMIT panSpeedChanged(); }
    void setTiltSpeed(const double v) { if (setSpeed(tiltSpeed_, v, tiltSpeedMax(), QStringLiteral("俯仰速度"))) Q_EMIT tiltSpeedChanged(); }

Q_SIGNALS:
    void anglesReady(double time, double pan, double tilt, double azimuth, double elevation) override;
    void panSpeedChanged();
    void tiltSpeedChanged();

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<McztDevice, decltype(&McztDevice::PreDestruction)>);
        stopForDestruction();
        GMBDevice::PreDestruction();
    }

    // 速度写口内核：**按协议分辨率吸附 + 钳进量程**，验锁，再记一条。返"变了没"，由调用者发信号。
    // 下限是一格（0 速等于不动，协议里没有那个意思），上限各轴不同。
    // **验锁**（用户定；空令牌 = 空闲时过、被任务占用时拒，口径同安装标定 setMounting）：任务用的就是
    // 这两个速度，而计划里的斗在点「开始」那一刻就把指令成好了——途中再改，改掉的只是界面上的数，
    // 云台照旧按开始时的速度走，显示与事实分叉。
    bool setSpeed(double &slot, const double v, const double max, const QString &what)
    {
        const double step = speedStep();
        const double snapped = std::clamp(std::round(v / step) * step, step, max);
        if (qFuzzyCompare(snapped, slot))
            return false;
        if (!lockMatches({}))
        {
            Q_EMIT logSource().logMessage(QStringLiteral("设备正被占用，") + what + QStringLiteral("未改"));
            return false;
        }
        slot = snapped;
        Q_EMIT taskSettingChanged(); // 任务下单用本台当前速度（makeMoveCollector），任务页据此重算
        Q_EMIT logSource().logMessage(what + QStringLiteral("：%1 °/s").arg(snapped, 0, 'f', 1));
        return true;
    }

    // 云台族可变点之一：照目标位形造一只**族级收集器**。两轴同时定位，**速度取本台当前的速度设置**
    // （panSpeed_ / tiltSpeed_，用户定：就是设备页那两个滑块的值；出生值是宪法默认）。族口只给位形，
    // 因为 sqaf 的角度定位压根没有速度字段（族级验收条件），速度于是从官邸自己身上取。
    // 斗是在建计划时造的（点「开始」那一刻），指令当场成好 ⇒ 一个任务从头到尾用同一组速度；
    // 任务途中写口拒改（见 setSpeed）。
    // 型号交给收集器的只有：启动 / 停机指令（McztVocab::startOf / stopOf，与设备页直发同一份）、容差、
    // 驻留时长、时限。
    // **组包前查行程**（用户定）：位形变成的两轴意图要过 McztVocab::withinTravel（协议量程：方位 0~360°、
    // 俯仰 −2°~+92°、速度 0~上限），越界即不造斗、交空份额——等待器拒收、任务预览标"够不着"，是响的。
    // 成帧时的钳位（McztVocab::*2Code）仍在，那是发给电机的最后一道闸。
    [[nodiscard]] std::shared_ptr<McztCollector>
    makeMoveCollector(const PanTiltModel &target, const std::chrono::milliseconds hold) const override
    {
        const auto pan = McztPanMeta::position(target.pan(), panSpeed_);
        const auto tilt = McztTiltMeta::position(target.tilt(), tiltSpeed_);
        if (!McztVocab::withinTravel(pan, tilt)) // 与设备页直发同一道检查
            return nullptr;
        return std::make_shared<McztCollector>(target, McztConfig::angleTol, hold,
                                              McztVocab::startOf(pan, tilt), McztVocab::stopOf(),
                                              McztConfig::expectedDurationMs);
    }

    // [worker] 族层常态灶的解析口。本云台 100 Hz 自动上报，**不因有没有 run 而中断**，且一帧同报两轴：
    // 解一次（`McztVocab::decodeUplink`）交出实测位形——回显与喂斗共用，**每一口都交**。
    // 上行帧里的两个速度量不用：判到位由族级收集器按"进容差圈后稳住多久"判。
    // **BIT 状态字按协议记报警日志**（用户定）：帧验过之后读状态字，变化时记"报警 / 解除"（见 logStatusChange）。
    // 解不开的帧直接丢弃（不回显、不喂斗、不记日志）。
    [[nodiscard]] std::optional<PanTiltModel> decodeStream(const QByteArray &raw) override
    {
        const auto u = McztVocab::decodeUplink(raw);
        if (!u)
            return std::nullopt; // 长度 / 帧头 / 帧尾 / 累加和任一不对：不回显、不喂斗
        logStatusChange(McztVocab::uplinkStatus(raw));
        return PanTiltModel((*u)[McztVocab::SlotPan], (*u)[McztVocab::SlotTilt]);
    }

    // [worker] BIT 状态字 → 报警日志（协议：故障 / 限位 / 告警各占一位）。**只在变化时记**——上报 100 Hz，
    // 逐帧记会淹没日志：新置位的记"云台报警"，清除的记"报警解除"。出生态全零 = 无报警，故上电即带着的
    // 报警在首帧就记。
    // **协议表没列的位也记**：没名字的按原始值记一条「未列位 0xNNNN」。不认没列的位，就分不清
    // "伺服没置位"与"置了我们不认的位"（实机遇到过：俯仰压到限位却一条报警都没有）——这种"看不见"
    // 本身就是缺陷，设备的异常状态至少要是**响的**。
    void logStatusChange(const quint16 status)
    {
        const auto names = [](const quint16 bits)
        {
            quint16 named = 0;
            for (const auto &[bit, name] : McztVocab::StatusNames)
                named |= bit;
            QStringList list;
            for (const auto &[bit, name] : McztVocab::StatusNames)
                if (bits & bit)
                    list << QString::fromUtf8(name);
            if (const auto rest = static_cast<quint16>(bits & ~named); rest != 0)
                list << QStringLiteral("未列位 0x%1").arg(rest, 4, 16, QLatin1Char('0'));
            return list.join(QStringLiteral("、"));
        };
        const QString raised = names(static_cast<quint16>(status & ~status_));
        const QString cleared = names(static_cast<quint16>(status_ & ~status));
        status_ = status;
        if (!raised.isEmpty())
            Q_EMIT logSource().logMessage(QStringLiteral("云台报警：") + raised);
        if (!cleared.isEmpty())
            Q_EMIT logSource().logMessage(QStringLiteral("报警解除：") + cleared);
    }

    quint16 status_ = 0; // [仅 worker] 上一帧的 BIT 状态字（只为判变化）

    // ════════════════════════════════════════════════════════════════════════════
    // 设备页：族层 sectionUrls 要两块分区，本类各交一份 .qml 的 URL。
    //   · 设备连接 —— 网口参数 + 连接 / 断开（PcapNetworkCard，直接接 open / close）；
    //   · 设备控制 —— 两个速度、水平扇扫 / 俯仰扇扫 / 水平循环、停止。
    //     （前往云台角 / 前往世界角 / 安装标定是族级的，在族层那块"状态与定位"分区里。）
    // **两轴动作按逐轴意图直接成帧**（McztVocab::buildFrame 是自由函数，不造斗），逐轴独立：动一根轴时
    // 另一根给 Hold。成帧前一律查行程（withinTravel，与造斗同一道）。
    // **水平扇扫用起点 / 终点两个独立输入，不用区间输入**（用户定）：10→50 与 50→10 扫的是互补的两段
    // （经过 0° 那段与不经过的那段），区间输入会把它们当成同一段。俯仰扇扫没有绕回问题，用区间输入。
    // **动作一律直发**（用户定）：这里是测试用的控制，不起 run、不拿锁、不等到位——随时能被下一条
    // 命令（包括停止）打断，测试阶段要的正是这个。任务里的自动控制走协程与锁。
    // **但验锁**：验锁统一在 `Device::send`（canEngage）——设备页传空令牌 = "我不持锁"，设备空闲且
    // 已连接才放行，被任务占着一律拒并记日志（连停止也拒：任务的停止走任务页）。
    // BIT 状态字：报警 / 解除写进本台日志（decodeStream 里按变化记），不单独显示。
    // ════════════════════════════════════════════════════════════════════════════
// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽（McztControl.qml 与族层的
// GimbalSection.qml；按名绑定的耦合关在型号夹内部——QML 与官邸同作者、一起改）。
public:
    using GMBDevice::setMounting;
    Q_INVOKABLE QVariantMap worldAngles(double azimuth, double elevation) const
    {
        return GMBDevice::worldAngles(azimuth, elevation);
    }

public Q_SLOTS:
    // 族级动作的转发槽（Q_OBJECT 不能模板化，实现在 GMBDevice，这里只把它们摆上 QML 的台面）。
    // 值全从界面当实参递进来（**不反摸**）。标定三个角一次进来，因为标定是一件事、三个角是它的
    // 三个分量（用户定）。
    void onGoGimbal(const double pan, const double tilt) { goGimbal(pan, tilt); }
    void onGoWorld(const double azimuth, const double elevation) { goWorld(azimuth, elevation); }
    bool setMounting(const double azimuth, const double elevation, const double roll)
    {
        return GMBDeviceBase::setMounting(WorldModel(azimuth, elevation, roll), {});
    }
    void onStopMotion() { stopMotion(); }

    // 起点 / 终点**不互相约束**：方位是环面，150° → 30° 是合法的反向扫。
    // （俯仰扇扫则要 lo ≤ hi——同是"两个框"，约束却相反，这正是不把它抽成一个控件的理由。）
    void onPanScan(const double from, const double to)
    {
        issue(McztPanMeta::scan(from, to, panSpeed_), McztTiltMeta::hold(),
              QString("水平扇扫 %1° → %2°").arg(from, 0, 'f', 2).arg(to, 0, 'f', 2));
    }
    void onPanRotate()
    {
        issue(McztPanMeta::rotate(panSpeed_), McztTiltMeta::hold(),
              QString("水平循环 %1°/s").arg(panSpeed_, 0, 'f', 1));
    }
    void onTiltScan(const double lower, const double upper)
    {
        issue(McztPanMeta::hold(), McztTiltMeta::scan(lower, upper, tiltSpeed_),
              QString("俯仰扇扫 %1° ~ %2°").arg(lower, 0, 'f', 2).arg(upper, 0, 'f', 2));
    }

private:
    // ── 族级动作的"怎么发"（NVI 可变点）────────────────────────────────────────────
    // 两轴同时定位，速度取本页那两个滑块。组包前查行程与造斗同一道 McztVocab::withinTravel。
    void issueGoTo(const PanTiltModel &target, const QString &what) override
    {
        issue(McztPanMeta::position(target.pan(), panSpeed_),
              McztTiltMeta::position(target.tilt(), tiltSpeed_), what);
    }
    void issueStop() override { issue(McztPanMeta::stop(), McztTiltMeta::stop(), QStringLiteral("停止")); }

    // ── 本官邸自述：显示名 / 副标题 / 两块分区 ────────────────────────
    [[nodiscard]] QString displayName() const override { return QStringLiteral("铭辰云台"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("网口 · UDP"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/McztConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/McztControl.qml"));
    }

    // 直发一帧（不造斗、不起 run、不拿锁，见上方分区注）。组包前查行程，与造斗同一道 McztVocab::withinTravel：
    // 越界不发、记一条。验锁与连接由 `send`（canEngage）判，拒发时它自己记日志。
    void issue(const McztPanMeta &pan, const McztTiltMeta &tilt, const QString &what)
    {
        if (!McztVocab::withinTravel(pan, tilt))
        {
            Q_EMIT logSource().logMessage(what + QStringLiteral("：超出协议量程（方位 0~360°、俯仰 −2°~+92°），未下发"));
            return;
        }
        if (send(McztVocab::startOf(pan, tilt), {})) // 空令牌 = 我不持锁；成帧与造斗交给族级收集器的启动指令同一份
            Q_EMIT logSource().logMessage(QStringLiteral("已下发：") + what);
    }

    // ── 分区里的设置（值由本类保管，界面读写属性）──
    // 量程直读协议词典 McztVocab（方位 0~360°、俯仰 -2~+92°、速度 0~40 / 0~2 °/s），默认值读本夹宪法。
    // 范围由官邸按协议定，模型层没有范围、这组数只住官邸（用户定："小解耦"）。
    // 连接参数：**归设备不归页面**（设备页可以重建，填好的 IP 不该跟着没）。
    // 伺服支持完整 ARP：界面不填 MAC，由 Handle 的 ARP 学习补上。接线在构造体。
    PcapNetworkCard net_{McztConfig::hostIPv4, McztConfig::hostPort,
                         McztConfig::deviceIPv4, McztConfig::devicePort,
                         std::nullopt, kPcapReadTimeout, kPcapKernelBufferBytes};
    // 速度用滑块（用户定）：协议本来就是量化的——码 0~400 / 0~20，分辨率 0.1 °/s，拿输入框敲一个
    // 连协议都表达不了的小数没有意义，一格一格拖反而快。步长即协议分辨率。
    // 两个速度（°/s）。出生即全速——默认值就是各自的协议上限。
    double panSpeed_ = McztConfig::panSpeedDefault;
    double tiltSpeed_ = McztConfig::tiltSpeedDefault;
};
