#pragma once
#include <functional>
#include <memory>
#include <utility>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include "Algorithm/SO3.h"                // WorldModel（前往世界角的目标）
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持运动协程）
#include "Device/mcztGMB/McztConfig.h"    // 型号夹宪法（网口 / 速度 / 角度默认值）
#include "Device/mcztGMB/McztDevice.h"    // 官邸（连同 McztVocab 量程、两轴意图 McztPanMeta / McztTiltMeta）
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForLineEdit.h"
#include "Params/RangeForLineEdit.h"
#include "Workbench/AngleReadoutCard.h"
#include "Workbench/DevicePage.h"
#include "Workbench/MountingCard.h"
#include "Workbench/PcapNetworkCard.h"

// ============================================================
// McztPage — 铭辰云台（铭辰科技 MCZT46）的设备页（2026-09-14）
//
// 图表：族层的角度时间窗（官邸出借）。右栏：
//   · 设备连接 —— 网口参数 + 连接 / 断开（PcapNetworkCard）；
//   · 状态展示 —— 连接状态 + 实时角度（AngleReadoutCard）；
//   · 设备控制 —— 速度、前往世界角（族口 moveTo）、前往水平 / 前往垂直、水平扇扫 / 水平循环 / 垂直扇扫、
//                 停止、安装标定（MountingCard）。
// **两轴动作走型号专有下单口 makeCollector(水平意图, 俯仰意图)**，逐轴独立：动一根轴时另一根给 Hold。
// **水平扇扫用起点 / 终点两个独立输入，不用区间输入**：10→50 与 50→10 扫的是互补的两段（经过 0° 那段
// 与不经过的那段），区间输入会把它们当成同一段（用户 2026-09-14）。垂直扇扫没有绕回问题，用区间输入。
// 扇扫 / 循环恒不判齐，只能点停止结束。BIT 状态字尚未解读，暂不显示。
// ============================================================
class McztPage final : public DevicePage
{
    Q_OBJECT

public:
    explicit McztPage(McztDevice &dev, QWidget *parent = nullptr)
        : DevicePage(dev, parent), dev_(dev), control(showMsg_)
    {
        addChart(dev_.angleChart(), QStringLiteral("角度时间窗"));
        auto *network = new PcapNetworkCard(IPv4ParamForLineEdit::parse(McztConfig::hostIPv4), McztConfig::hostPort,
                                            IPv4ParamForLineEdit::parse(McztConfig::deviceIPv4), McztConfig::devicePort,
                                            MAC{}, showMsg_); // 伺服 MAC 未知：连上后由 ARP 学到
        addConnectionWidget(network);
        addStatusWidget(new AngleReadoutCard(dev_.angleChart()));
        addControlWidget(buildControl());

        // PMF：receiver = this → 本页析构自动断连。
        connect(network, &PcapNetworkCard::connectRequested, this, [this, network] { dev_.open(network->params()); });
        connect(network, &PcapNetworkCard::disconnectRequested, this, &McztPage::onDisconnect);
        connect(control.btnGoWorld, &QPushButton::clicked, this, &McztPage::onGoWorld);
        connect(control.btnGoPan, &QPushButton::clicked, this, &McztPage::onGoPan);
        connect(control.btnGoTilt, &QPushButton::clicked, this, &McztPage::onGoTilt);
        connect(control.btnPanScan, &QPushButton::clicked, this, &McztPage::onPanScan);
        connect(control.btnPanRotate, &QPushButton::clicked, this, &McztPage::onPanRotate);
        connect(control.btnTiltScan, &QPushButton::clicked, this, &McztPage::onTiltScan);
        connect(control.btnStop, &QPushButton::clicked, this, &McztPage::onStop);
    }

private:
    // 世界系角度输入范围的事实源：世界模型（三正交轴虚拟云台）的关节作动范围。"云台够不够得着"由族口
    // moveTo 的逆运动学把关（够不着交空斗，前往即判败），输入框只管世界系自身的定义域。
    static inline const WorldModel kWorld{};

    // 设备控制分区里的小标题。
    [[nodiscard]] static QLabel *subTitle(const QString &text)
    {
        auto *label = new QLabel(text);
        QFont bold = label->font();
        bold.setBold(true);
        label->setFont(bold);
        return label;
    }

    // dev_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    McztDevice &dev_;
    const std::function<void(const QString &)> showMsg_ = [&l = dev_.log()](const QString &m) { l.post(m); };

    // 量程直读协议词典 McztVocab（方位 0~360°、俯仰 -2~+92°、速度 0~40 / 0~2 °/s），默认值读本夹宪法。
    struct Control
    {
        explicit Control(const std::function<void(const QString &)> &m)
            : panSpeed("水平速度（°/s）", McztConfig::panSpeedDefault, McztConfig::speedStep, McztVocab::PanSpeedMax, m),
              tiltSpeed("俯仰速度（°/s）", McztConfig::tiltSpeedDefault, McztConfig::speedStep, McztVocab::TiltSpeedMax, m),
              worldAzimuth("世界方位（°）", McztConfig::angleDefault, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              worldElevation("世界高度（°）", McztConfig::angleDefault, kWorld.axis(1).min(), kWorld.axis(1).max(), m),
              pan("水平角（°）", McztConfig::angleDefault, McztVocab::PanAngleMin, McztVocab::PanAngleMax, m),
              tilt("俯仰角（°）", McztConfig::angleDefault, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax, m),
              panScan("水平扇扫（°）", "起点", 30.0, McztVocab::PanAngleMin, McztVocab::PanAngleMax,
                      "终点", 150.0, McztVocab::PanAngleMin, McztVocab::PanAngleMax, m),
              tiltScan("垂直扇扫（°）", 10.0, 60.0, McztVocab::TiltAngleMin, McztVocab::TiltAngleMax, m) {}
        DoubleParamForLineEdit panSpeed;
        DoubleParamForLineEdit tiltSpeed;
        DoubleParamForLineEdit worldAzimuth;
        DoubleParamForLineEdit worldElevation;
        DoubleParamForLineEdit pan;
        DoubleParamForLineEdit tilt;
        DualDoubleParamForLineEdit panScan;
        DoubleRangeForLineEdit tiltScan;
        QPointer<QPushButton> btnGoWorld = new QPushButton("前往世界角");
        QPointer<QPushButton> btnGoPan = new QPushButton("前往水平");
        QPointer<QPushButton> btnGoTilt = new QPushButton("前往垂直");
        QPointer<QPushButton> btnPanScan = new QPushButton("水平扇扫");
        QPointer<QPushButton> btnPanRotate = new QPushButton("水平循环");
        QPointer<QPushButton> btnTiltScan = new QPushButton("垂直扇扫");
        QPointer<QPushButton> btnStop = new QPushButton("停止");
    } control;

private slots:
    void onDisconnect() { dev_.close(); }

    void onGoWorld()
    {
        if (ready())
            run_.reset(new DeviceCoro(runGoWorld(control.worldAzimuth.value(), control.worldElevation.value())));
    }
    void onGoPan()
    {
        if (ready())
            run_.reset(new DeviceCoro(runAxes(
                dev_.makeCollector(McztPanMeta::position(control.pan.value(), control.panSpeed.value()),
                                   McztTiltMeta::hold()),
                QString("前往水平 %1°").arg(control.pan.value(), 0, 'f', 2), true)));
    }
    void onGoTilt()
    {
        if (ready())
            run_.reset(new DeviceCoro(runAxes(
                dev_.makeCollector(McztPanMeta::hold(),
                                   McztTiltMeta::position(control.tilt.value(), control.tiltSpeed.value())),
                QString("前往垂直 %1°").arg(control.tilt.value(), 0, 'f', 2), true)));
    }
    void onPanScan()
    {
        if (ready())
            run_.reset(new DeviceCoro(runAxes(
                dev_.makeCollector(McztPanMeta::scan(control.panScan.first(), control.panScan.second(),
                                                     control.panSpeed.value()),
                                   McztTiltMeta::hold()),
                QString("水平扇扫 %1° → %2°").arg(control.panScan.first(), 0, 'f', 2).arg(control.panScan.second(), 0, 'f', 2),
                false)));
    }
    void onPanRotate()
    {
        if (ready())
            run_.reset(new DeviceCoro(runAxes(
                dev_.makeCollector(McztPanMeta::rotate(control.panSpeed.value()), McztTiltMeta::hold()),
                QString("水平循环 %1°/s").arg(control.panSpeed.value(), 0, 'f', 1), false)));
    }
    void onTiltScan()
    {
        if (ready())
            run_.reset(new DeviceCoro(runAxes(
                dev_.makeCollector(McztPanMeta::hold(),
                                   McztTiltMeta::scan(control.tiltScan.lower(), control.tiltScan.upper(),
                                                      control.tiltSpeed.value())),
                QString("垂直扇扫 %1° ~ %2°").arg(control.tiltScan.lower(), 0, 'f', 2).arg(control.tiltScan.upper(), 0, 'f', 2),
                false)));
    }
    void onStop()
    {
        run_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("已停止");
    }

private:
    // 同一时刻只跑一个动作（一个槽）：上一个没结束就先点停止。
    [[nodiscard]] bool ready()
    {
        if (run_ && !run_->done())
        {
            showMsg_("上一个动作还在进行，先点停止");
            return false;
        }
        return true;
    }

    // 两轴意图下单：settles = 这个动作会不会自己到位（扇扫 / 循环不会，只能停止）。
    DeviceCoro runAxes(std::shared_ptr<McztCollector> collector, QString what, bool settles)
    {
        if ((co_await TryLock{dev_}).expired())
        {
            showMsg_("设备已被占用或未连接");
            co_return false;
        }
        showMsg_(settles ? what + QStringLiteral("…") : what + QStringLiteral("（持续运动，点停止结束）"));
        if ((co_await RunAwaiter{dev_, std::move(collector)}).empty())
        {
            showMsg_(what + QStringLiteral("：失败 / 设备断开 / 已停止"));
            co_return false;
        }
        showMsg_(what + QStringLiteral("：到位"));
        co_return true;
    }

    DeviceCoro runGoWorld(const double azimuth, const double elevation)
    {
        if ((co_await TryLock{dev_}).expired())
        {
            showMsg_("设备已被占用或未连接");
            co_return false;
        }
        const auto target = WorldModel::at(azimuth, elevation);
        if (!target)
        {
            showMsg_("目标角度不在世界系定义域内");
            co_return false;
        }
        showMsg_(QString("前往世界角（方位 %1°，高度 %2°）…").arg(azimuth, 0, 'f', 2).arg(elevation, 0, 'f', 2));
        if ((co_await RunAwaiter{dev_, dev_.moveTo(*target)}).empty())
        {
            showMsg_("前往失败：云台够不着 / 设备断开 / 已停止");
            co_return false;
        }
        showMsg_("到位");
        co_return true;
    }

    QWidget *buildControl()
    {
        auto *item = new QWidget;
        auto *v = new QVBoxLayout(item);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(6);

        v->addWidget(subTitle(QStringLiteral("速度")));
        auto *speedForm = new QFormLayout;
        speedForm->addRow(control.panSpeed.label(), control.panSpeed.edit());
        speedForm->addRow(control.tiltSpeed.label(), control.tiltSpeed.edit());
        v->addLayout(speedForm);

        v->addWidget(subTitle(QStringLiteral("前往")));
        auto *goForm = new QFormLayout;
        goForm->addRow(control.worldAzimuth.label(), control.worldAzimuth.edit());
        goForm->addRow(control.worldElevation.label(), control.worldElevation.edit());
        goForm->addRow(control.btnGoWorld);
        goForm->addRow(control.pan.label(), control.pan.edit());
        goForm->addRow(control.tilt.label(), control.tilt.edit());
        auto *axisButtons = new QHBoxLayout;
        axisButtons->addWidget(control.btnGoPan);
        axisButtons->addWidget(control.btnGoTilt);
        goForm->addRow(axisButtons);
        v->addLayout(goForm);

        v->addWidget(subTitle(QStringLiteral("扇扫与循环")));
        auto *scanForm = new QFormLayout;
        auto *panScanEdits = new QHBoxLayout;
        panScanEdits->addWidget(control.panScan.firstEdit());
        panScanEdits->addWidget(control.panScan.secondEdit());
        scanForm->addRow(control.panScan.label(), panScanEdits);
        auto *tiltScanEdits = new QHBoxLayout;
        tiltScanEdits->addWidget(control.tiltScan.lowerEdit());
        tiltScanEdits->addWidget(control.tiltScan.upperEdit());
        scanForm->addRow(control.tiltScan.label(), tiltScanEdits);
        v->addLayout(scanForm);
        auto *scanButtons = new QGridLayout;
        scanButtons->addWidget(control.btnPanScan, 0, 0);
        scanButtons->addWidget(control.btnPanRotate, 0, 1);
        scanButtons->addWidget(control.btnTiltScan, 1, 0);
        scanButtons->addWidget(control.btnStop, 1, 1);
        v->addLayout(scanButtons);

        v->addWidget(subTitle(QStringLiteral("安装标定")));
        v->addWidget(new MountingCard(dev_, showMsg_));
        return item;
    }

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的协程 cancel 到 co_return，此时本页其余成员
    // 与设备都还活着（本页先于设备析构，见 WorkbenchWindow 的成员序）。
    std::unique_ptr<DeviceCoro> run_;
};
