#pragma once
#include <memory>
#include <QString>
#include <QStringList>
#include "Device/DeviceBase/PcapNetworkCard.h"    // 设备连接表单
#include "Params/ParamForLineEdit.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <array>
#include <utility>
#include <vector>
#include <QByteArray>
#include "Algorithm/SO3.h"                // PanTiltModel（造斗收的目标位形）
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/GMBDevice.h"             // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/mcztGMB/McztConfig.h"  // 型号夹宪法
#include "Device/mcztGMB/McztRunSide.h" // 运行侧：两轴意图 + 意图 → 指令

// ============================================================
// McztDevice.h — MCZT46 电机云台型号夹的**官邸**（运行侧住 McztRunSide.h，词典住
// McztVocab.h）。以太/IP/UDP 信封归 PcapHandle，MCZT 自己那层帧（EB90 / 累加和 / 146F）
// 整本归本夹。
//
// **同一套连接机制上的第二类设备**：hfnlDAQ / lidarqDAQ 是采集卡，本夹是云台，三者共用
// PcapHandle。正因为它，采集卡的共同语言（AcqSaver）不能挂在连接层上——**连接方式与设备族
// 是两根轴**（详见 Device/DeviceBase/PcapHandle.h 文件尾注）。
// ============================================================

// ============================================================
// McztDevice — MCZT46 云台设备子类：子夹最高长官（职责对齐 SqafDevice）。补四件（④ 见文末）：
//   ① 族口落地 makeMoveCollector：照目标位形造一只**族级收集器**（两轴定位帧，速度取本夹宪法默认值）。
//      逐轴动作（前往水平 / 扇扫 / 循环 / 停止）只走设备页直发，不造斗（2026-09-16 型号收集器删除）。
//   ② 常态灶的解析口 decodeStream：上报**不因有没有 run 而中断**；一帧同报两轴，解一次交出实测位形
//      （回显与喂斗共用）。换世界角、画图、喂斗归族层与机制层（2026-09-13 / 09-16；节拍已于 09-25 删除，每口都喂）。
//   ③ **是一台 pan-tilt 云台**：族层写死用 `PanTiltModel` 反解与表达位形（2026-09-13）。演进两步：
//      2026-09-12 由 `static const PanTiltModel kModel` + `model()` 改为继承，2026-09-13 连继承也删了
//      ——继承来的那台模型零读者。设备的真实行程住 McztVocab 两个 *2Code 的钳位里。
//
// **2026-09-12 整批删除：五个 make*（通用 / 定位 / 扇扫 / 方位循环 / 停止）+ 两个 send*
// （告警复位 / 标零）。** 七口零外部调用者，唯一使用者是 makeMoveCollector 调 makePosition，
// 遂就地内联。删的理由是**不够灵活、够不着需求**（用户裁定）：它们一律"两轴同档同参"，而
// 协议的七档是**逐轴独立**的——告警复位、标零、停止在协议表里都分方位/俯仰两个位，上行的
// BIT 状态字也分方位告警(10 位)与俯仰告警(11 位)。"两轴一起"是这批口自己加的限制，不是
// 协议的。真需求（单轴复位、一轴定位另一轴扇扫、按 BIT 位分轴处置）一个都表达不了。
// 重建等 UI 轮：那时才知道调用面真正要什么形状，现在补一批新的仍是猜。
// **2026-09-14 UI 轮曾重建型号专有造斗口** makeCollector(McztPanMeta, McztTiltMeta)；2026-09-16 随型号收集器一并删除
// ——设备页的"前往水平 / 前往垂直 / 水平扇扫 / 水平循环 / 垂直扇扫"只直发。告警复位、标零等仍待需要时再加。
//   ④ **设备页分区**（2026-09-14 用户裁定，由退场的 McztPage 搬来）：设备连接、设备控制两块现做现交，见类尾。
// ============================================================
class McztDevice final : public GMBDevice<PcapHandle>
{
    Q_OBJECT
    // ── QML 面（2026-09-21）：本官邸的参数对象交给自己那两份 .qml（见 qml/Mczt*.qml）──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership，
    // 而 Q_INVOKABLE 的返回值默认归 JS 所有——那会把设备成员删掉。
    Q_PROPERTY(QObject *angleChart READ angleChartObj CONSTANT)
    Q_PROPERTY(QObject *net READ netCard CONSTANT) // 连接参数（网卡 / 两端 IPv4 / 端口）
    // ⚙两个速度滑块已摊平（2026-09-29，本卡最后两个参数对象）。值留 C++：这是**设置**
    // （拖好了再按动作键），而且 makeMoveCollector / 任务下单那条路也要读它，那一刻没有界面事件。
    // **按步长吸附归写口**（协议分辨率 0.1 °/s，界面拖到哪儿都得落在格点上）；滑停才提交
    // 那一下归界面（见 qml/SliderField.qml）——那是"别刷屏"，不是"值该是多少"。
    Q_PROPERTY(double panSpeed READ panSpeed WRITE setPanSpeed NOTIFY panSpeedChanged)
    Q_PROPERTY(double tiltSpeed READ tiltSpeed WRITE setTiltSpeed NOTIFY tiltSpeedChanged)
    Q_PROPERTY(double speedStep READ speedStep CONSTANT)
    Q_PROPERTY(double panSpeedMax READ panSpeedMax CONSTANT)
    Q_PROPERTY(double tiltSpeedMax READ tiltSpeedMax CONSTANT)
    // ⚙族级那几个已摊平（2026-09-29）：读口在 GMBDevice，Q_PROPERTY 只能落在这儿
    // ——Q_OBJECT 不能模板化。一律 CONSTANT：C++ 出生后就不再改这些量，界面拿它当初值 / 当
    // validator 的上下限，改动之后归界面自持（绑定被首次提交打断，那正是交接的那一刻）。
    // **扇扫那两组角同样摊平且 C++ 侧零存储**——只在点「扇扫」那一刻读，故住界面，
    // 上下限直接复用下面这四个行程常量（本来就是同一批数：McztVocab::PanAngleMin/Max …）。
    Q_PROPERTY(double mountAzimuth READ mountAzimuth CONSTANT)
    Q_PROPERTY(double mountElevation READ mountElevation CONSTANT)
    Q_PROPERTY(double mountRoll READ mountRoll CONSTANT)
    Q_PROPERTY(double panMin READ panMin CONSTANT)
    Q_PROPERTY(double panMax READ panMax CONSTANT)
    Q_PROPERTY(double tiltMin READ tiltMin CONSTANT)
    Q_PROPERTY(double tiltMax READ tiltMax CONSTANT)
    Q_PROPERTY(double azimuthMin READ azimuthMin CONSTANT)
    Q_PROPERTY(double azimuthMax READ azimuthMax CONSTANT)
    Q_PROPERTY(double elevationMin READ elevationMin CONSTANT)
    Q_PROPERTY(double elevationMax READ elevationMax CONSTANT)

public:
    // 行程交给族层（云台系目标角的输入框上下限用它）：协议量程，方位 0~360°、俯仰 −2°~+92°。
    explicit McztDevice(QObject *parent = nullptr)
        : GMBDevice(McztVocab::PanAngleMin, McztVocab::PanAngleMax, McztVocab::TiltAngleMin,
                    McztVocab::TiltAngleMax, parent)
    {
        // 连接按钮 → 本设备（**接线归设备不归界面**：两张皮都得有，放构造体才不漏）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &McztDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &McztDevice::close);
    }

    // 族口：**本台方位轴带滑环**——可一直同向转，跨零不必回绕（任务页的轮末那一笔据此画）。
    [[nodiscard]] bool hasSlipRing() const noexcept final { return true; }

    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] double panSpeed() const noexcept { return panSpeed_; }
    [[nodiscard]] double tiltSpeed() const noexcept { return tiltSpeed_; }
    [[nodiscard]] static double speedStep() { return McztConfig::speedStep; }
    [[nodiscard]] static double panSpeedMax() { return McztVocab::PanSpeedMax; }
    [[nodiscard]] static double tiltSpeedMax() { return McztVocab::TiltSpeedMax; }
    void setPanSpeed(const double v) { if (setSpeed(panSpeed_, v, panSpeedMax(), QStringLiteral("水平速度"))) emit panSpeedChanged(); }
    void setTiltSpeed(const double v) { if (setSpeed(tiltSpeed_, v, tiltSpeedMax(), QStringLiteral("俯仰速度"))) emit tiltSpeedChanged(); }

signals:
    void panSpeedChanged();
    void tiltSpeedChanged();

private:
    // 速度写口内核：**按协议分辨率吸附 + 钳进量程**，再记一条。返"变了没"，由调用者发信号。
    // 下限是一格（0 速等于不动，协议里没有那个意思），上限各轴不同。
    bool setSpeed(double &slot, const double v, const double max, const QString &what)
    {
        const double step = speedStep();
        const double snapped = std::clamp(std::round(v / step) * step, step, max);
        if (qFuzzyCompare(snapped, slot))
            return false;
        slot = snapped;
        log().post(what + QStringLiteral("：%1 °/s").arg(snapped, 0, 'f', 1));
        return true;
    }

    // 云台族可变点之一：照目标位形造一只**族级收集器**（2026-09-16：型号不再有收集器类）。两轴同时定位，
    // **速度取本夹宪法默认值**——族口只给位形，因为 sqaf 的角度定位压根没有速度字段（族级验收条件）。
    // 型号交给收集器的只有：启动 / 停机指令（McztVocab::startOf / stopOf，与设备页直发同一份）、容差、驻留时长、时限。
    // **组包前查行程**（2026-09-15 用户）：位形变成的两轴意图要过 McztVocab::withinTravel（协议量程：方位 0~360°、
    // 俯仰 −2°~+92°、速度 0~上限），越界即不造斗、交空份额——等待器拒收、任务预览标"够不着"，是响的。
    // 成帧时的钳位（McztVocab::*2Code）仍在，那是发给电机的最后一道闸。
    [[nodiscard]] std::shared_ptr<GMBCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 解不出位形：空份额往上走，失败路是响的（见族口那侧的注）
        const auto pan = McztPanMeta::position(target->pan(), McztConfig::panSpeedDefault);
        const auto tilt = McztTiltMeta::position(target->tilt(), McztConfig::tiltSpeedDefault);
        if (!McztVocab::withinTravel(pan, tilt)) // 与设备页直发同一道检查
            return nullptr;
        return std::make_shared<GMBCollector>(*target, McztConfig::angleTol, McztConfig::settleHold,
                                              McztVocab::startOf(pan, tilt), McztVocab::stopOf(),
                                              McztConfig::expectedDurationMs);
    }

    // [worker] 族层常态灶的解析口。本云台 100~200Hz 自动上报，**不因有没有 run 而中断**，且一帧同报两轴：
    // 解一次（`McztVocab::decodeUplink`）交出实测位形——回显与喂斗共用，**每一口都交**（2026-09-25 族层节拍删除）。
    // 上行帧里的两个速度量不再用：判到位由族级收集器按"进容差圈后稳住多久"判（用户：丢掉速度无伤）。
    // **BIT 状态字按协议记报警日志**（2026-09-16 用户）：帧验过之后读状态字，变化时记"报警 / 解除"（见 logStatusChange）。
    // 解不开的帧直接丢弃（不回显、不喂斗）。
    [[nodiscard]] std::optional<PanTiltModel> decodeStream(const QByteArray &raw) override
    {
        const auto u = McztVocab::decodeUplink(raw);
        if (!u)
            return std::nullopt; // 长度 / 帧头 / 帧尾 / 累加和任一不对：不回显、不喂斗
        logStatusChange(McztVocab::uplinkStatus(raw));
        return PanTiltModel::at((*u)[McztVocab::SlotPan], (*u)[McztVocab::SlotTilt]);
    }

    // [worker] BIT 状态字 → 报警日志（协议：故障 / 限位 / 告警各占一位）。**只在变化时记**——上报 100~200Hz，逐帧记会
    // 淹没日志：新置位的记"云台报警"，清除的记"报警解除"。出生态全零 = 无报警，故上电即带着的报警在首帧就记。
    // **协议表没列的位也记**（2026-09-20 实机反查：俯仰压到限位却一条报警都没有，而当时"没列的位不认"，
    // 于是分不清是伺服没置位、还是置了我们不认的位——这种"看不见"本身就是缺陷）。没名字的按原始值记一条
    // 「未列位 0xNNNN」，至少让设备的异常状态是**响的**。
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
            log().post(QStringLiteral("云台报警：") + raised);
        if (!cleared.isEmpty())
            log().post(QStringLiteral("报警解除：") + cleared);
    }

    quint16 status_ = 0; // [仅 worker] 上一帧的 BIT 状态字（只为判变化）

    // ════════════════════════════════════════════════════════════════════════════
    // 设备页（2026-09-14 立、2026-09-21 整页 QML）：族层 sectionUrls 要两块分区，本类各交一份 .qml 的 URL。
    //   · 设备连接 —— 网口参数 + 连接 / 断开（PcapNetworkCard，直接接 open / close）；
    //   · 设备控制 —— 速度、前往世界角（族基 gimbalOf + 直发）、前往水平 / 前往垂直、水平扇扫 / 水平循环 / 垂直扇扫、停止；
    //     族层在末尾补安装标定。
    // **两轴动作按逐轴意图直接成帧**（McztVocab::buildFrame 是自由函数，不造斗），逐轴独立：动一根轴时另一根给 Hold。
    // 前往世界角经族口 gimbalOf 换成云台角再成帧；成帧前一律查行程（withinTravel，与造斗同一道）。
    // **水平扇扫用起点 / 终点两个独立输入，不用区间输入**：10→50 与 50→10 扫的是互补的两段（经过 0° 那段
    // 与不经过的那段），区间输入会把它们当成同一段（用户 2026-09-14）。垂直扇扫没有绕回问题，用区间输入。
    // **动作一律直发**（2026-09-15 用户裁定）：这里是测试用的控制，不起 run、不拿锁、不等到位——随时能被下一条
    // 命令（包括停止）打断，测试阶段要的正是这个。任务里的自动控制仍走协程与锁。
    // **但验锁**（2026-09-16 用户）：验锁统一在 `Device::send`（canEngage）——设备页传空令牌 = "我不持锁"，设备空闲且
    // 已连接才放行，被任务占着一律拒并记日志（连停止也拒：任务的停止走任务页）。
    // BIT 状态字：报警 / 解除写进本台日志（decodeStream 里按变化记），暂不单独显示。
    // ════════════════════════════════════════════════════════════════════════════
// **动作对 QML 公开**（2026-09-21）：本页已迁 QML，那两份 .qml 直接按名调这些槽
// （qml/McztConnection.qml / qml/McztControl.qml；按名绑定的耦合关在型号夹内部——
// QML 与官邸同作者、同目录、一起改）。
public slots:
    // 族级那三个动作的转发槽（Q_OBJECT 不能模板化，实现在 GMBDevice，这里只把它们摆上 QML 的台面）。
    // 三个转发槽：值全从界面当实参递进来（**不反摸**）。标定三个角一次进来，
    // 因为标定是一件事、三个角是它的三个分量（用户 2026-09-29）。
    void onGoGimbal(const double pan, const double tilt) { goGimbal(pan, tilt); }
    void onGoWorld(const double azimuth, const double elevation) { goWorld(azimuth, elevation); }
    void onApplyMounting(const double azimuth, const double elevation, const double roll)
    {
        applyMounting(azimuth, elevation, roll);
    }
    void onStopMotion() { stopMotion(); }

    // 起点 / 终点**不互相约束**：方位是环面，150° → 30° 是合法的反向扫。
    // （垂直扇扫则要 lo ≤ hi——同是"两个框"，约束却相反，这正是不把它抽成一个控件的理由。）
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
              QString("垂直扇扫 %1° ~ %2°").arg(lower, 0, 'f', 2).arg(upper, 0, 'f', 2));
    }


private:
    // ── 族级动作的"怎么发"（NVI 可变点）────────────────────────────────────────────
    // 两轴同时定位，速度取本页那两个滑块。组包前查行程与造斗同一道 McztVocab::withinTravel。
    void issueGoTo(const std::optional<PanTiltModel> &target, const QString &what) override
    {
        if (!target)
        {
            log().post(what + QStringLiteral("：解不出云台位形，未下发"));
            return;
        }
        issue(McztPanMeta::position(target->pan(), panSpeed_),
              McztTiltMeta::position(target->tilt(), tiltSpeed_), what);
    }
    void issueStop() override { issue(McztPanMeta::stop(), McztTiltMeta::stop(), QStringLiteral("停止")); }

    // ── 本官邸那两份 .qml（2026-09-21：铭辰是第二台迁过来的）────────────────────────
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/McztConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/McztControl.qml"));
    }

    // 直发一帧（不造斗、不起 run、不拿锁，见上方分区注）。组包前查行程，与造斗同一道 McztVocab::withinTravel：
    // 越界不发、记一条。验锁与连接由 `send`（canEngage）判，拒发时它自己记日志。
    void issue(const McztPanMeta &pan, const McztTiltMeta &tilt, const QString &what)
    {
        if (!McztVocab::withinTravel(pan, tilt))
        {
            log().post(what + QStringLiteral("：超出协议量程（方位 0~360°、俯仰 −2°~+92°），未下发"));
            return;
        }
        if (send(McztVocab::startOf(pan, tilt), {})) // 空令牌 = 我不持锁；成帧与造斗交给族级收集器的启动指令同一份
            log().post(QStringLiteral("已下发：") + what);
    }

    // ── 分区里的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    // 量程直读协议词典 McztVocab（方位 0~360°、俯仰 -2~+92°、速度 0~40 / 0~2 °/s），默认值读本夹宪法。
    // 范围由官邸按协议定，与 PanTiltModel 的位形范围互不抄数（2026-09-15 用户："小解耦"）。
    // 连接参数：**归设备不归页面**（设备页可以重建，填好的 IP 不该跟着没）。
    // 伺服支持完整 ARP：界面不填 MAC，由 Handle 的 ARP 学习补上。接线在构造体。
    PcapNetworkCard net_{IPv4ParamForLineEdit::parse(McztConfig::hostIPv4), McztConfig::hostPort,
                         IPv4ParamForLineEdit::parse(McztConfig::deviceIPv4), McztConfig::devicePort,
                         std::nullopt, McztConfig::readTimeout, McztConfig::kernelBufferBytes,
                         log().poster()};
    // 速度用滑块（2026-09-21 用户）：协议本来就是量化的——码 0~400 / 0~20，分辨率 0.1 °/s，
    // 拿输入框敲一个连协议都表达不了的小数没有意义，一格一格拖反而快。步长即协议分辨率。
    // 两个速度（°/s）。出生即全速——原先那两只滑块的默认值就是各自协议上限。
    double panSpeed_ = McztConfig::panSpeedDefault;
    double tiltSpeed_ = McztConfig::tiltSpeedDefault;
};

