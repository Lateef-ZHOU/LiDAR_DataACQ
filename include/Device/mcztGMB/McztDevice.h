#pragma once
#include <memory>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include "Device/DeviceBase/CollapsibleSection.h" // 设备页右栏分区
#include "Device/DeviceBase/PcapNetworkCard.h"    // 设备连接表单
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamLayout.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include "Params/RangeForLineEdit.h"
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
//      （回显与喂斗共用）。换世界角、画图、按 0.5 s 采样喂斗归族层与机制层（2026-09-13 / 09-16）。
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
    Q_PROPERTY(QObject *panSpeed READ panSpeedParam CONSTANT)
    Q_PROPERTY(QObject *tiltSpeed READ tiltSpeedParam CONSTANT)
    Q_PROPERTY(QObject *worldAzimuth READ worldAzimuthParam CONSTANT)
    Q_PROPERTY(QObject *worldElevation READ worldElevationParam CONSTANT)
    Q_PROPERTY(QObject *pan READ panParam CONSTANT)
    Q_PROPERTY(QObject *tilt READ tiltParam CONSTANT)
    Q_PROPERTY(QObject *panScan READ panScanParam CONSTANT)
    Q_PROPERTY(QObject *tiltScan READ tiltScanParam CONSTANT)
    Q_PROPERTY(QObject *mountAzimuth READ mountAzimuthParam CONSTANT)
    Q_PROPERTY(QObject *mountElevation READ mountElevationParam CONSTANT)
    Q_PROPERTY(QObject *mountRoll READ mountRollParam CONSTANT)

public:
    explicit McztDevice(QObject *parent = nullptr) : GMBDevice(parent)
    {
        // 连接按钮 → 本设备（**接线归设备不归界面**：两张皮都得有，放构造体才不漏）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &McztDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &McztDevice::close);
    }

    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] QObject *panSpeedParam() { return &panSpeed_; }
    [[nodiscard]] QObject *tiltSpeedParam() { return &tiltSpeed_; }
    [[nodiscard]] QObject *worldAzimuthParam() { return &worldAzimuth_; }
    [[nodiscard]] QObject *worldElevationParam() { return &worldElevation_; }
    [[nodiscard]] QObject *panParam() { return &pan_; }
    [[nodiscard]] QObject *tiltParam() { return &tilt_; }
    [[nodiscard]] QObject *panScanParam() { return &panScan_; }
    [[nodiscard]] QObject *tiltScanParam() { return &tiltScan_; }

private:
    // 云台族可变点之一：照目标位形造一只**族级收集器**（2026-09-16：型号不再有收集器类）。两轴同时定位，
    // **速度取本夹宪法默认值**——族口只给位形，因为 sqaf 的角度定位压根没有速度字段（族级验收条件）。
    // 型号交给收集器的只有：启动 / 停机指令（McztVocab::startOf / stopOf，与设备页直发同一份）、容差、时限。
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
        return std::make_shared<GMBCollector>(*target, McztConfig::angleTol, McztVocab::startOf(pan, tilt),
                                              McztVocab::stopOf(), McztConfig::expectedDurationMs);
    }

    // [worker] 族层常态灶的解析口。本云台 100~200Hz 自动上报，**不因有没有 run 而中断**，且一帧同报两轴：
    // 解一次（`McztVocab::decodeUplink`）交出实测位形——回显与喂斗共用，族层按 0.5 s 采样（2026-09-16）。
    // 上行帧里的两个速度量不再用：判到位改由族级收集器比较相邻两次采样的位形（用户：丢掉速度无伤）。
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
    // 设备页（2026-09-14）：族层 makeSections 要两块分区，本类现做现交——交出即归设备页，本类不管寿命。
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
    void onGoWorld()
    {
        const auto target = WorldModel::at(worldAzimuth_.value(), worldElevation_.value());
        if (!target)
        {
            log().post(QStringLiteral("目标角度不在世界系定义域内"));
            return;
        }
        // 世界角 → 云台角（减安装标定 + 逆运动学）走族口 gimbalOf，不造斗；速度取本页输入。
        const auto pose = gimbalOf(*target);
        if (!pose)
        {
            log().post(QStringLiteral("前往失败：这个世界角解不出云台位形"));
            return;
        }
        issue(McztPanMeta::position(pose->pan(), panSpeed_.value()),
              McztTiltMeta::position(pose->tilt(), tiltSpeed_.value()),
              QString("前往世界角（方位 %1°，高度 %2°）→ 云台（水平 %3°，俯仰 %4°）")
                  .arg(worldAzimuth_.value(), 0, 'f', 2)
                  .arg(worldElevation_.value(), 0, 'f', 2)
                  .arg(pose->pan(), 0, 'f', 2)
                  .arg(pose->tilt(), 0, 'f', 2));
    }
    void onGoPan()
    {
        issue(McztPanMeta::position(pan_.value(), panSpeed_.value()), McztTiltMeta::hold(),
              QString("前往水平 %1°").arg(pan_.value(), 0, 'f', 2));
    }
    void onGoTilt()
    {
        issue(McztPanMeta::hold(), McztTiltMeta::position(tilt_.value(), tiltSpeed_.value()),
              QString("前往垂直 %1°").arg(tilt_.value(), 0, 'f', 2));
    }
    void onPanScan()
    {
        issue(McztPanMeta::scan(panScan_.first(), panScan_.second(), panSpeed_.value()), McztTiltMeta::hold(),
              QString("水平扇扫 %1° → %2°").arg(panScan_.first(), 0, 'f', 2).arg(panScan_.second(), 0, 'f', 2));
    }
    void onPanRotate()
    {
        issue(McztPanMeta::rotate(panSpeed_.value()), McztTiltMeta::hold(),
              QString("水平循环 %1°/s").arg(panSpeed_.value(), 0, 'f', 1));
    }
    void onTiltScan()
    {
        issue(McztPanMeta::hold(), McztTiltMeta::scan(tiltScan_.lower(), tiltScan_.upper(), tiltSpeed_.value()),
              QString("垂直扇扫 %1° ~ %2°").arg(tiltScan_.lower(), 0, 'f', 2).arg(tiltScan_.upper(), 0, 'f', 2));
    }
    void onStopMotion() { issue(McztPanMeta::stop(), McztTiltMeta::stop(), QStringLiteral("停止")); }

private:
    // ── 本官邸那两份 .qml（2026-09-21：铭辰是第二台迁过来的）────────────────────────
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/McztConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/McztControl.qml"));
    }

    [[nodiscard]] CollapsibleSection *makeConnectionSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备连接"));
        section->addWidget(net_.makeForm()); // 连接参数归本设备值持有，这里只现做一个表单（接线在构造体）
        return section;
    }

    [[nodiscard]] CollapsibleSection *makeControlSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备控制"));
        const auto button = [&](const QString &text, void (McztDevice::*onClick)())
        {
            auto *btn = new QPushButton(text);
            connect(btn, &QPushButton::clicked, this, onClick);
            return btn;
        };

        section->addSubtitle(QStringLiteral("速度"));
        auto *speedForm = new QFormLayout;
        addParamRow(speedForm, panSpeed_);
        addParamRow(speedForm, tiltSpeed_);
        section->addLayout(speedForm);

        section->addSubtitle(QStringLiteral("前往"));
        auto *goForm = new QFormLayout;
        addParamRow(goForm, worldAzimuth_);
        addParamRow(goForm, worldElevation_);
        goForm->addRow(button(QStringLiteral("前往世界角"), &McztDevice::onGoWorld));
        addParamRow(goForm, pan_);
        addParamRow(goForm, tilt_);
        auto *axisButtons = new QHBoxLayout;
        axisButtons->addWidget(button(QStringLiteral("前往水平"), &McztDevice::onGoPan));
        axisButtons->addWidget(button(QStringLiteral("前往垂直"), &McztDevice::onGoTilt));
        goForm->addRow(axisButtons);
        section->addLayout(goForm);

        section->addSubtitle(QStringLiteral("扇扫与循环"));
        auto *scanForm = new QFormLayout;
        addParamRow(scanForm, panScan_);
        addParamRow(scanForm, tiltScan_);
        section->addLayout(scanForm);
        auto *scanButtons = new QGridLayout;
        scanButtons->addWidget(button(QStringLiteral("水平扇扫"), &McztDevice::onPanScan), 0, 0);
        scanButtons->addWidget(button(QStringLiteral("水平循环"), &McztDevice::onPanRotate), 0, 1);
        scanButtons->addWidget(button(QStringLiteral("垂直扇扫"), &McztDevice::onTiltScan), 1, 0);
        scanButtons->addWidget(button(QStringLiteral("停止"), &McztDevice::onStopMotion), 1, 1);
        section->addLayout(scanButtons);
        return section;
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

    // 世界系角度输入范围的事实源：世界模型（三正交轴虚拟云台）的关节作动范围。"云台够不够得着"由族基
    // gimbalOf 换位形、再由直发前的 withinTravel 把关（超行程不发），输入框只管世界系自身的定义域。
    static inline const WorldModel kWorld{};

    // ── 分区里的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    // 量程直读协议词典 McztVocab（方位 0~360°、俯仰 -2~+92°、速度 0~40 / 0~2 °/s），默认值读本夹宪法。
    // 范围由官邸按协议定，与 PanTiltModel 的位形范围互不抄数（2026-09-15 用户："小解耦"）。
    // 连接参数：**归设备不归页面**（设备页可以重建，填好的 IP 不该跟着没）。
    // 伺服支持完整 ARP：界面不填 MAC，由 Handle 的 ARP 学习补上。接线在构造体。
    PcapNetworkCard net_{IPv4ParamForLineEdit::parse(McztConfig::hostIPv4), McztConfig::hostPort,
                         IPv4ParamForLineEdit::parse(McztConfig::deviceIPv4), McztConfig::devicePort,
                         std::nullopt, log().poster()};
    // 速度用滑块（2026-09-21 用户）：协议本来就是量化的——码 0~400 / 0~20，分辨率 0.1 °/s，
    // 拿输入框敲一个连协议都表达不了的小数没有意义，一格一格拖反而快。步长即协议分辨率。
    DoubleParamForSlider panSpeed_{QStringLiteral("水平速度（°/s）"), McztConfig::panSpeedDefault,
                                   McztConfig::speedStep, McztVocab::PanSpeedMax, McztConfig::speedStep,
                                   log().poster()};
    DoubleParamForSlider tiltSpeed_{QStringLiteral("俯仰速度（°/s）"), McztConfig::tiltSpeedDefault,
                                    McztConfig::speedStep, McztVocab::TiltSpeedMax, McztConfig::speedStep,
                                    log().poster()};
    DoubleParamForLineEdit worldAzimuth_{QStringLiteral("世界方位（°）"), McztConfig::angleDefault,
                                         kWorld.axis(0).min(), kWorld.axis(0).max(), log().poster()};
    DoubleParamForLineEdit worldElevation_{QStringLiteral("世界高度（°）"), McztConfig::angleDefault,
                                           kWorld.axis(1).min(), kWorld.axis(1).max(), log().poster()};
    DoubleParamForLineEdit pan_{QStringLiteral("水平角（°）"), McztConfig::angleDefault, McztVocab::PanAngleMin,
                                McztVocab::PanAngleMax, log().poster()};
    DoubleParamForLineEdit tilt_{QStringLiteral("俯仰角（°）"), McztConfig::angleDefault, McztVocab::TiltAngleMin,
                                 McztVocab::TiltAngleMax, log().poster()};
    DualDoubleParamForLineEdit panScan_{QStringLiteral("水平扇扫（°）"),
                                        QStringLiteral("起点"), 30.0, McztVocab::PanAngleMin, McztVocab::PanAngleMax,
                                        QStringLiteral("终点"), 150.0, McztVocab::PanAngleMin, McztVocab::PanAngleMax,
                                        log().poster()};
    DoubleRangeForLineEdit tiltScan_{QStringLiteral("垂直扇扫（°）"), 10.0, 60.0, McztVocab::TiltAngleMin,
                                     McztVocab::TiltAngleMax, log().poster()};
};

