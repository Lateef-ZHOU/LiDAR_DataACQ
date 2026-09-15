#pragma once
#include <memory>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QString>
#include "Device/DeviceBase/CollapsibleSection.h" // 设备页右栏分区
#include "Device/DeviceBase/PcapNetworkCard.h"    // 设备连接表单
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForLineEdit.h"
#include "Params/RangeForLineEdit.h"
#include <optional>
#include <algorithm> // std::copy（四个量写进四格 optional）
#include <array>
#include <chrono>
#include <utility>
#include <vector>
#include <QByteArray>
#include "Algorithm/SO3.h"                // PanTiltModel（造斗收的目标位形）
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/GMBDevice.h"             // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/mcztGMB/McztConfig.h"  // 型号夹宪法
#include "Device/mcztGMB/McztRunSide.h" // 运行侧：运动参数 + 成帧 + 收集器 + 规格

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
//   ① 族口落地 makeMoveCollector：照目标位形造一只两轴定位斗，速度取本夹宪法默认值。
//      另有型号专有下单口 makeCollector(水平意图, 俯仰意图)（2026-09-14 UI 轮重建，逐轴独立）。
//   ② 常态灶的解析口 decodeStream：200Hz 自动上报**不因有没有 run 而中断**；一帧同报两轴，
//      解一次同时交出回显角与喂斗的四个量。写模型、刷状态栏、喂斗归族层与机制层（2026-09-13）。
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
// **2026-09-14 UI 轮已重建**：只立一个 makeCollector(McztPanMeta, McztTiltMeta)，两轴意图各给各的；
// 设备页据此下"前往水平 / 前往垂直 / 水平扇扫 / 水平循环 / 垂直扇扫"。告警复位、标零等仍待需要时再加。
//   ④ **设备页分区**（2026-09-14 用户裁定，由退场的 McztPage 搬来）：设备连接、设备控制两块现做现交，见类尾。
// ============================================================
class McztDevice final : public GMBDevice<PcapHandle, McztCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;

    // **型号专有下单口**（2026-09-14 UI 轮重建）：两轴各给一份意图，**逐轴独立**——协议的七档本就是
    // 逐轴的（前往水平 = 水平定位 + 俯仰保持；水平扇扫 / 循环、垂直扇扫同理）。族口 collectorFor 只会
    // "两轴同时定位"，这些它表达不了。扇扫 / 循环恒不判齐，只能取消。
    // **组包前查行程**（2026-09-15 用户：组包程序有义务检查数据是否超限）：本档用得到的定位角 / 扇扫两端要在协议量程内
    // （方位 0~360°、俯仰 −2°~+92°，官邸按协议定；族口 collectorFor 交来的位形照样过这一道），速度在 0~上限内；任一越界即不造斗、交空份额——等待器拒收、任务预览标"够不着"，是响的。
    // 成帧时的钳位（McztVocab::*2Code）仍在，那是发给电机的最后一道闸。
    [[nodiscard]] std::shared_ptr<McztCollector> makeCollector(const McztPanMeta &pan, const McztTiltMeta &tilt) const
    {
        if (!withinTravel(pan, tilt))
            return nullptr;
        return std::make_shared<McztCollector>(pan, tilt);
    }

private:
    // 云台族可变点之一：照目标造一只**两轴同时定位**的斗。**速度取本夹宪法默认值**——族口只
    // 给目标，因为 sqaf 的角度定位压根没有速度字段，带上它就有一族成员填不出（族级验收条件）。
    // 要指定速度、要单轴、要扇扫循环，都得由认识型号的那层下单——而那批具名口已整批删除
    // （见类注），重建等 UI 轮定了调用面的形状再说。
    [[nodiscard]] std::shared_ptr<McztCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 够不着：空份额往上走，失败路是响的（见族口那侧的注）
        return makeCollector(McztPanMeta::position(target->pan(), McztConfig::panSpeedDefault),
                             McztTiltMeta::position(target->tilt(), McztConfig::tiltSpeedDefault));
    }

    // 两轴意图都在本云台行程内（造斗与设备页直发共用这一道，组包前查）。
    [[nodiscard]] static bool withinTravel(const McztPanMeta &pan, const McztTiltMeta &tilt) noexcept
    {
        return withinLimits(pan, McztVocab::PanAngleMin, McztVocab::PanAngleMax, McztVocab::PanSpeedMax) &&
               withinLimits(tilt, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax, McztVocab::TiltSpeedMax);
    }

    // 一轴意图在不在本云台行程内：只查本档用得到的槽位（依据协议表 usesStart / usesEnd / usesSpeed）。
    [[nodiscard]] static bool withinLimits(const AxisMeta &m, const double angleMin, const double angleMax,
                                           const double speedMax) noexcept
    {
        const auto angleOk = [angleMin, angleMax](const double v) { return v >= angleMin && v <= angleMax; };
        if (McztVocab::usesStart(m.mode()) && !angleOk(m.start()))
            return false;
        if (McztVocab::usesEnd(m.mode()) && !angleOk(m.end()))
            return false;
        if (McztVocab::usesSpeed(m.mode()) && (m.speed() < 0.0 || m.speed() > speedMax))
            return false;
        return true;
    }

    // [worker] 族层常态灶的解析口。本云台 200Hz 自动上报，**不因有没有 run 而中断**，且一帧同报
    // 两轴：解一次（`McztVocab::decodeUplink`），同时交出回显用的 {pan, tilt} 与喂斗的四个量。
    // **喂斗的字节指向本官邸的 `uplink_`**（`fromRawData`，不拷）：机制层在同一次同步派发里就喂给
    // 斗，斗深拷取走；下一帧才覆写。**四格是 `std::optional<double>`**（2026-09-13 与 Sqaf 统一形制）；
    // 本卡一帧四量齐全，写进去的四格恒全有值。
    // **BIT 状态字仍不读**：去向是新 UI 的单设备窗口（用户 2026-09-13），届时从 raw 取。
    [[nodiscard]] std::pair<std::vector<double>, QByteArray> decodeStream(const QByteArray &raw) override
    {
        const auto u = McztVocab::decodeUplink(raw);
        if (!u)
        {
            reportBadFrame(raw); // 长度 / 帧头 / 帧尾 / 累加和任一不对：不回显、不喂斗，限流记一条带原始字节的日志
            return {};
        }
        if (!sawFrame_)
        {
            sawFrame_ = true;
            log().post(QStringLiteral("收到首帧上报，解帧正常"));
        }
        std::copy(u->begin(), u->end(), uplink_.begin());
        return {std::vector<double>{(*u)[McztVocab::SlotPan], (*u)[McztVocab::SlotTilt]},
                QByteArray::fromRawData(reinterpret_cast<const char *>(uplink_.data()),
                                        sizeof(std::optional<double>) * uplink_.size())};
    }

    // [仅 worker] 喂斗字节的落脚处：`fromRawData` 视图指向它，故必须是成员（局部量出了本口即亡）。
    std::array<std::optional<double>, 4> uplink_{}; // 下标见 McztVocab::Slot*

    // [worker] 解不开的上行帧：限流记日志（每 2 s 至多一条），带原始字节与按协议算出的累加和——实机接入时对照协议定位
    // （2026-09-15 实机首测：Wireshark 见上报持续到达，界面角度却不动，需分清"没进来"还是"解不开"）。
    void reportBadFrame(const QByteArray &raw)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - lastBadFrameLog_ < std::chrono::seconds(2))
            return;
        lastBadFrameLog_ = now;
        QString msg = QStringLiteral("上行帧解不开（%1 字节）：%2")
                          .arg(raw.size())
                          .arg(QString::fromLatin1(raw.toHex(' ').toUpper()));
        if (raw.size() == McztVocab::UpSize)
        {
            const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
            const quint8 expected = McztVocab::checksum(p + McztVocab::UpStatusOff, p + McztVocab::UpChecksumEnd);
            msg += QStringLiteral("；按实测规则算的累加和 %1，帧里是 %2")
                       .arg(expected, 2, 16, QLatin1Char('0'))
                       .arg(p[McztVocab::UpChecksumOff], 2, 16, QLatin1Char('0'));
        }
        log().post(msg);
    }

    bool sawFrame_ = false;                                   // [仅 worker] 首帧解开过没有（只为记一次日志）
    std::chrono::steady_clock::time_point lastBadFrameLog_{}; // [仅 worker] 上次记"解不开"的时刻（限流）

    // ════════════════════════════════════════════════════════════════════════════
    // 设备页（2026-09-14）：族层 makeSections 要两块分区，本类现做现交——交出即归设备页，本类不管寿命。
    //   · 设备连接 —— 网口参数 + 连接 / 断开（PcapNetworkCard，直接接 open / close）；
    //   · 设备控制 —— 速度、前往世界角（族基 gimbalOf + 直发）、前往水平 / 前往垂直、水平扇扫 / 水平循环 / 垂直扇扫、停止；
    //     族层在末尾补安装标定。
    // **两轴动作按逐轴意图直接成帧**（McztCollector::buildFrame 是静态口，不造斗），逐轴独立：动一根轴时另一根给 Hold。
    // 前往世界角经族口 gimbalOf 换成云台角再成帧；成帧前一律查行程（withinTravel，与造斗同一道）。
    // **水平扇扫用起点 / 终点两个独立输入，不用区间输入**：10→50 与 50→10 扫的是互补的两段（经过 0° 那段
    // 与不经过的那段），区间输入会把它们当成同一段（用户 2026-09-14）。垂直扇扫没有绕回问题，用区间输入。
    // **动作一律直发**（2026-09-15 用户裁定）：这里是测试用的控制，不起 run、不拿锁、不等到位——随时能被下一条
    // 命令（包括停止）打断，测试阶段要的正是这个；与在跑的任务也不互斥。任务里的自动控制仍走协程与锁。
    // BIT 状态字尚未解读，暂不显示。
    // ════════════════════════════════════════════════════════════════════════════
private slots:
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
    [[nodiscard]] CollapsibleSection *makeConnectionSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备连接"));
        auto *card = new PcapNetworkCard(IPv4ParamForLineEdit::parse(McztConfig::hostIPv4), McztConfig::hostPort,
                                         IPv4ParamForLineEdit::parse(McztConfig::deviceIPv4), McztConfig::devicePort,
                                         std::nullopt, log().poster()); // 伺服支持完整 ARP：界面不填 MAC，由 Handle 的 ARP 学习补上
        section->addWidget(card);
        connect(card, &PcapNetworkCard::connectRequested, this, &McztDevice::open);
        connect(card, &PcapNetworkCard::disconnectRequested, this, &McztDevice::close);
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
        speedForm->addRow(panSpeed_.label(), panSpeed_.edit());
        speedForm->addRow(tiltSpeed_.label(), tiltSpeed_.edit());
        section->addLayout(speedForm);

        section->addSubtitle(QStringLiteral("前往"));
        auto *goForm = new QFormLayout;
        goForm->addRow(worldAzimuth_.label(), worldAzimuth_.edit());
        goForm->addRow(worldElevation_.label(), worldElevation_.edit());
        goForm->addRow(button(QStringLiteral("前往世界角"), &McztDevice::onGoWorld));
        goForm->addRow(pan_.label(), pan_.edit());
        goForm->addRow(tilt_.label(), tilt_.edit());
        auto *axisButtons = new QHBoxLayout;
        axisButtons->addWidget(button(QStringLiteral("前往水平"), &McztDevice::onGoPan));
        axisButtons->addWidget(button(QStringLiteral("前往垂直"), &McztDevice::onGoTilt));
        goForm->addRow(axisButtons);
        section->addLayout(goForm);

        section->addSubtitle(QStringLiteral("扇扫与循环"));
        auto *scanForm = new QFormLayout;
        auto *panScanEdits = new QHBoxLayout;
        panScanEdits->addWidget(panScan_.firstEdit());
        panScanEdits->addWidget(panScan_.secondEdit());
        scanForm->addRow(panScan_.label(), panScanEdits);
        auto *tiltScanEdits = new QHBoxLayout;
        tiltScanEdits->addWidget(tiltScan_.lowerEdit());
        tiltScanEdits->addWidget(tiltScan_.upperEdit());
        scanForm->addRow(tiltScan_.label(), tiltScanEdits);
        section->addLayout(scanForm);
        auto *scanButtons = new QGridLayout;
        scanButtons->addWidget(button(QStringLiteral("水平扇扫"), &McztDevice::onPanScan), 0, 0);
        scanButtons->addWidget(button(QStringLiteral("水平循环"), &McztDevice::onPanRotate), 0, 1);
        scanButtons->addWidget(button(QStringLiteral("垂直扇扫"), &McztDevice::onTiltScan), 1, 0);
        scanButtons->addWidget(button(QStringLiteral("停止"), &McztDevice::onStopMotion), 1, 1);
        section->addLayout(scanButtons);
        return section;
    }

    // 直发一帧（不造斗、不起 run、不拿锁，见上方分区注）。组包前查行程，与 makeCollector 同一道 withinTravel：
    // 越界不发、记一条。发不出去时发送链自己记"未连接"。
    void issue(const McztPanMeta &pan, const McztTiltMeta &tilt, const QString &what)
    {
        if (!withinTravel(pan, tilt))
        {
            log().post(what + QStringLiteral("：超出协议量程（方位 0~360°、俯仰 −2°~+92°），未下发"));
            return;
        }
        if (send({McztCollector::buildFrame(pan, tilt)}))
            log().post(QStringLiteral("已下发：") + what);
    }

    // 世界系角度输入范围的事实源：世界模型（三正交轴虚拟云台）的关节作动范围。"云台够不够得着"由族基
    // gimbalOf 换位形、再由直发前的 withinTravel 把关（超行程不发），输入框只管世界系自身的定义域。
    static inline const WorldModel kWorld{};

    // ── 分区里的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    // 量程直读协议词典 McztVocab（方位 0~360°、俯仰 -2~+92°、速度 0~40 / 0~2 °/s），默认值读本夹宪法。
    // 范围由官邸按协议定，与 PanTiltModel 的位形范围互不抄数（2026-09-15 用户："小解耦"）。
    DoubleParamForLineEdit panSpeed_{QStringLiteral("水平速度（°/s）"), McztConfig::panSpeedDefault,
                                     McztConfig::speedStep, McztVocab::PanSpeedMax, log().poster()};
    DoubleParamForLineEdit tiltSpeed_{QStringLiteral("俯仰速度（°/s）"), McztConfig::tiltSpeedDefault,
                                      McztConfig::speedStep, McztVocab::TiltSpeedMax, log().poster()};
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

