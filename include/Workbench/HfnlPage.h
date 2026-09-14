#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <QDateTime>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QWidget>
#include <QtGlobal>
#include "AppConfig.h"                    // 网络连接默认值
#include "Device/Acq/AcqSaver.h"          // sessionDir（落盘目录由调用侧算好交 consume）
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持采集测试协程）
#include "Device/hfnlDAQ/HfnlDevice.h"    // 官邸（连同本夹宪法 HfnlConfig）
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Workbench/DevicePage.h"

// ============================================================
// HfnlPage — 国实采集卡的设备页（2026-09-14，由旧 DAQDock 搬来）
//
// 图表：官邸出借的六张（3D ×2、风速 / CNR ×2、风羽 ×2）。右栏两张卡：网络、采集测试。
// 消息（含参数控件的校验提示）一律记进本台设备的日志。
// 测试协程自持：只占本卡的锁；测试没有云台，朝向传空、同步位恒假，故触发不了风廓线反演。
// ============================================================
class HfnlPage final : public DevicePage
{
    Q_OBJECT

public:
    explicit HfnlPage(HfnlDevice &dev, QWidget *parent = nullptr)
        : DevicePage(dev, parent), dev_(dev), network(showMsg_), test(showMsg_)
    {
        addChart(dev_.hom3D(), QStringLiteral("HOM 功率谱 3D"));
        addChart(dev_.cdl3D(), QStringLiteral("CDL 功率谱 3D"));
        addChart(dev_.hom2D(), QStringLiteral("HOM 风速 | CNR"));
        addChart(dev_.cdl2D(), QStringLiteral("CDL 风速 | CNR"));
        addChart(dev_.homBarb(), QStringLiteral("HOM 风羽图"));
        addChart(dev_.cdlBarb(), QStringLiteral("CDL 风羽图"));
        addRailCard(QStringLiteral("网络"), buildNetworkCard());
        addRailCard(QStringLiteral("采集测试"), buildTestCard());

        // PMF：receiver = this → 本页析构自动断连。
        connect(network.btnConnect, &QPushButton::clicked, this, &HfnlPage::onConnect);
        connect(network.btnDisconnect, &QPushButton::clicked, this, &HfnlPage::onDisconnect);
        connect(test.btnStart, &QPushButton::clicked, this, &HfnlPage::onTestStart);
        connect(test.btnStop, &QPushButton::clicked, this, &HfnlPage::onTestStop);
    }

private:
    // dev_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    HfnlDevice &dev_;
    const std::function<void(const QString &)> showMsg_ = [&l = dev_.log()](const QString &m) { l.post(m); };

    // IPv4 / MAC：AppConfig 存可读书写形式，就地用 Param 静态 parse 转成原生值。
    struct Network
    {
        explicit Network(const std::function<void(const QString &)> &m)
            : networkInterface("网卡", {}, m),
              hostIPv4("本机 IPv4", m, IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4)),
              hostPort("本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin,
                       AppConfig::DAQNetwork::hostPortMax, m),
              deviceMAC("设备 MAC", m, MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC)),
              deviceIPv4("设备 IPv4", m, IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4)),
              devicePort("设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
                         AppConfig::DAQNetwork::devicePortMax, m) {}
        NetworkInterfaceListForComboBox networkInterface;
        IPv4ParamForLineEdit hostIPv4;
        IntParamForLineEdit hostPort;
        MACParamForLineEdit deviceMAC;
        IPv4ParamForLineEdit deviceIPv4;
        IntParamForLineEdit devicePort;
        QPointer<QPushButton> btnConnect = new QPushButton("连接");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开");
    } network;

    struct Test
    {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", HfnlConfig::durationDefault, HfnlConfig::durationMin, HfnlConfig::durationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test;

private slots:
    void onConnect()
    {
        dev_.open(PcapParams{network.networkInterface.value(), network.hostIPv4.value(),
                             network.deviceIPv4.value(), network.deviceMAC.value(),
                             static_cast<quint16>(network.hostPort.value()),
                             static_cast<quint16>(network.devicePort.value())});
    }
    void onDisconnect() { dev_.close(); }
    void onTestStart() { startTest(test.duration.value(), test.save.value()); }
    void onTestStop() { stopTest(); }

private:
    bool startTest(const int durationSec, const bool save)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("测试正在进行中");
            return false;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        testCoro_.reset(new DeviceCoro(runTestCoro(durationSec, save)));
        return true;
    }

    void stopTest()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("测试已停止");
    }

    // 采集测试协程（只占本卡的锁）：循环采集直到停止。
    DeviceCoro runTestCoro(int durationSec, bool save)
    {
        const auto lock = co_await TryLock{dev_}; // consume 要出示令牌，故留住
        if (lock.expired())
        {
            showMsg_("设备已被占用或未连接");
            co_return false;
        }
        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            showMsg_(QString("开始采集（%1 秒）%2").arg(durationSec).arg(save ? "，落盘" : "，不落盘"));
            const auto framed = co_await RunAwaiter{dev_, dev_.acquire(durationSec)};
            if (framed.empty())
            {
                showMsg_("采集失败 / 设备断开 / 已取消");
                co_return false;
            }
            // 测试采集没有云台：pose 传空 = 朝向未知；同步位恒假，自己触发不了风廓线反演。
            dev_.consume(lock, framed[0].collector, std::nullopt, save,
                         AcqSaver::sessionDir(sessionTime, QStringLiteral("DAQTest")), /*sync=*/false);
        }
    }

    QWidget *buildNetworkCard()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->setContentsMargins(0, 0, 0, 0);
        form->addRow(network.networkInterface.label(), network.networkInterface.combo());
        form->addRow(network.hostIPv4.label(), network.hostIPv4.edit());
        form->addRow(network.hostPort.label(), network.hostPort.edit());
        form->addRow(network.deviceMAC.label(), network.deviceMAC.edit());
        form->addRow(network.deviceIPv4.label(), network.deviceIPv4.edit());
        form->addRow(network.devicePort.label(), network.devicePort.edit());
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(network.btnConnect);
        buttons->addWidget(network.btnDisconnect);
        form->addRow(buttons);
        return item;
    }

    QWidget *buildTestCard()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->setContentsMargins(0, 0, 0, 0);
        form->addRow(test.duration.label(), test.duration.edit());
        form->addRow(test.save.checkBox());
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(test.btnStart);
        buttons->addWidget(test.btnStop);
        form->addRow(buttons);
        return item;
    }

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return，此时本页其余成员
    // 与设备都还活着（本页先于设备析构，见 WorkbenchWindow 的成员序）。
    std::unique_ptr<DeviceCoro> testCoro_;
};
