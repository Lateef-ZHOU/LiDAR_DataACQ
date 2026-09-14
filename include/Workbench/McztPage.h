#pragma once
#include <functional>
#include <memory>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>
#include "Algorithm/SO3.h"                // WorldModel（前往的目标是世界角）
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持前往协程）
#include "Device/mcztGMB/McztConfig.h"    // 型号夹宪法（网络默认值 / 角度默认值）
#include "Device/mcztGMB/McztDevice.h"
#include "Params/ParamForLineEdit.h"
#include "Workbench/AngleReadoutCard.h"
#include "Workbench/DevicePage.h"
#include "Workbench/PcapNetworkCard.h"

// ============================================================
// McztPage — 铭辰云台（铭辰科技 MCZT46）的设备页（2026-09-14）
//
// 图表：族层的角度时间窗（官邸出借）。右栏三张卡：网络、实时角度、前往。
// **前往只走族口 moveTo(世界角)**：本官邸的型号专有下单口（逐轴七档、速度、扇扫）已整批删除，
// 重建要等真正定下调用面的形状（见 McztDevice 类注）；速度取本夹宪法默认值。BIT 状态字尚未解读，暂不显示。
// 消息一律记进本台设备的日志；前往协程自持，与编排的互斥由设备锁天然保证。
// ============================================================
class McztPage final : public DevicePage
{
    Q_OBJECT

public:
    explicit McztPage(McztDevice &dev, QWidget *parent = nullptr)
        : DevicePage(dev, parent), dev_(dev), gotoParams(showMsg_)
    {
        addChart(dev_.angleChart(), QStringLiteral("角度时间窗"));
        auto *network = new PcapNetworkCard(IPv4ParamForLineEdit::parse(McztConfig::hostIPv4), McztConfig::hostPort,
                                            IPv4ParamForLineEdit::parse(McztConfig::deviceIPv4), McztConfig::devicePort,
                                            MAC{}, showMsg_); // 伺服 MAC 未知：连上后由 ARP 学到
        addRailCard(QStringLiteral("网络"), network);
        addRailCard(QStringLiteral("实时角度"), new AngleReadoutCard(dev_.angleChart()));
        addRailCard(QStringLiteral("前往"), buildGotoCard());

        // PMF：receiver = this → 本页析构自动断连。
        connect(network, &PcapNetworkCard::connectRequested, this, [this, network] { dev_.open(network->params()); });
        connect(network, &PcapNetworkCard::disconnectRequested, this, &McztPage::onDisconnect);
        connect(gotoParams.btnGo, &QPushButton::clicked, this, &McztPage::onGo);
        connect(gotoParams.btnStop, &QPushButton::clicked, this, &McztPage::onStop);
    }

private:
    // 世界系角度输入范围的事实源：世界模型（三正交轴虚拟云台）的关节作动范围。"云台够不够得着"由族口
    // moveTo 的逆运动学把关（够不着交空斗，前往即判败），输入框只管世界系自身的定义域。
    static inline const WorldModel kWorld{};

    // dev_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    McztDevice &dev_;
    const std::function<void(const QString &)> showMsg_ = [&l = dev_.log()](const QString &m) { l.post(m); };

    struct Goto
    {
        explicit Goto(const std::function<void(const QString &)> &m)
            : azimuth("世界方位（°）", McztConfig::angleDefault, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              elevation("世界高度（°）", McztConfig::angleDefault, kWorld.axis(1).min(), kWorld.axis(1).max(), m) {}
        DoubleParamForLineEdit azimuth;
        DoubleParamForLineEdit elevation;
        QPointer<QPushButton> btnGo = new QPushButton("前往");
        QPointer<QPushButton> btnStop = new QPushButton("停止");
    } gotoParams;

private slots:
    void onDisconnect() { dev_.close(); }
    void onGo() { startGoto(gotoParams.azimuth.value(), gotoParams.elevation.value()); }
    void onStop()
    {
        gotoCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("已停止");
    }

private:
    bool startGoto(const double azimuth, const double elevation)
    {
        if (gotoCoro_ && !gotoCoro_->done())
        {
            showMsg_("正在前往上一个目标");
            return false;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        gotoCoro_.reset(new DeviceCoro(runGotoCoro(azimuth, elevation)));
        return true;
    }

    DeviceCoro runGotoCoro(const double azimuth, const double elevation)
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
            showMsg_("前往失败：云台够不着 / 设备断开 / 已取消");
            co_return false;
        }
        showMsg_("到位");
        co_return true;
    }

    QWidget *buildGotoCard()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->setContentsMargins(0, 0, 0, 0);
        form->addRow(gotoParams.azimuth.label(), gotoParams.azimuth.edit());
        form->addRow(gotoParams.elevation.label(), gotoParams.elevation.edit());
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(gotoParams.btnGo);
        buttons->addWidget(gotoParams.btnStop);
        form->addRow(buttons);
        return item;
    }

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的协程 cancel 到 co_return，此时本页其余成员
    // 与设备都还活着（本页先于设备析构，见 WorkbenchWindow 的成员序）。
    std::unique_ptr<DeviceCoro> gotoCoro_;
};
