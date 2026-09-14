#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <QDateTime>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QWidget>
#include <QtGlobal>
#include "AppConfig.h"                     // 网络连接默认值（本卡暂无自家默认值，先借采集卡通用那一份）
#include "Device/Acq/AcqSaver.h"           // sessionDir（会话目录名由调用侧算好交 consume）
#include "Device/DeviceBase/DeviceCoro.h"  // DeviceCoro / TryLock / RunAwaiter（自持采集测试协程）
#include "Device/lidarqDAQ/LidarQDevice.h" // 官邸（连同本夹宪法 LidarQConfig）
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Workbench/DevicePage.h"
#include "Workbench/DirectoryPicker.h"
#include "Workbench/PcapNetworkCard.h"

// ============================================================
// LidarQPage — 国耀采集卡的设备页（2026-09-14；两种规格各一台，共用本页）
//
// 图表：官邸出借的三张（功率谱 3D、风速 / CNR、风羽图）。右栏：设备连接（网口）、状态展示（连接状态）、
// 设备控制（累积时间 + 下发 / 保存数据 / 保存目录 / 开始 · 停止采集）。
// **累积时间**：本卡是常发流，族口 acquire(sec) 带下来的值它忽略，只认参数下发报文。两处会发：
//   · "下发累积时间"按钮——空闲时单独发一次（验锁：有任务锁着就不发）；
//   · 测试协程拿到锁之后、进入采集循环之前，经验锁的 sendParams 再发一次——漏了这句，界面上的累积时间
//     对本卡静默无效。
// 测试没有云台：朝向传空、同步位恒假，故触发不了风廓线反演。消息一律记进本台设备的日志。
// ============================================================
class LidarQPage final : public DevicePage
{
    Q_OBJECT

public:
    explicit LidarQPage(LidarQDevice &dev, QWidget *parent = nullptr)
        : DevicePage(dev, parent), dev_(dev), test(showMsg_)
    {
        addChart(dev_.spec3D(), QStringLiteral("功率谱 3D"));
        addChart(dev_.wind2D(), QStringLiteral("风速 | CNR"));
        addChart(dev_.barb(), QStringLiteral("风羽图"));
        // TODO[接机]：本卡的网口默认值尚未核实，暂借 AppConfig::DAQNetwork（国实卡那一份）。
        auto *network = new PcapNetworkCard(
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4), AppConfig::DAQNetwork::hostPort,
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4), AppConfig::DAQNetwork::devicePort,
            MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC), showMsg_);
        addConnectionWidget(network);
        addControlWidget(buildControl());

        // PMF：receiver = this → 本页析构自动断连。
        connect(network, &PcapNetworkCard::connectRequested, this, [this, network] { dev_.open(network->params()); });
        connect(network, &PcapNetworkCard::disconnectRequested, this, &LidarQPage::onDisconnect);
        connect(test.btnSendParams, &QPushButton::clicked, this, &LidarQPage::onSendParams);
        connect(test.btnStart, &QPushButton::clicked, this, &LidarQPage::onTestStart);
        connect(test.btnStop, &QPushButton::clicked, this, &LidarQPage::onTestStop);
    }

private:
    // dev_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    LidarQDevice &dev_;
    const std::function<void(const QString &)> showMsg_ = [&l = dev_.log()](const QString &m) { l.post(m); };
    DirectoryPicker *saveDir_ = nullptr; // 右栏控件（归本页所有）

    struct Test
    {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              accumSec("累积时间（s）", LidarQConfig::AccumSecDefault, LidarQConfig::AccumSecMin,
                       LidarQConfig::AccumSecMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit accumSec;
        QPointer<QPushButton> btnSendParams = new QPushButton("下发累积时间");
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test;

private slots:
    void onDisconnect() { dev_.close(); }

    // 空闲时单独下发（空令牌：空闲时过，被任务锁着则拒绝）。
    void onSendParams()
    {
        const int sec = test.accumSec.value();
        if (dev_.sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(sec), {}))
            showMsg_(QString("已下发累积时间 %1 秒").arg(sec));
        else
            showMsg_("累积时间未下发：设备正被占用或未连接");
    }

    void onTestStart()
    {
        startTest(test.accumSec.value(), test.save.value() ? std::optional<QString>(saveDir_->path()) : std::nullopt);
    }
    void onTestStop()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        showMsg_("测试已停止");
    }

private:
    bool startTest(const int accumSec, std::optional<QString> saveRoot)
    {
        if (testCoro_ && !testCoro_->done())
        {
            showMsg_("测试正在进行中");
            return false;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        testCoro_.reset(new DeviceCoro(runTestCoro(accumSec, std::move(saveRoot))));
        return true;
    }

    // saveRoot 空 = 不落盘。
    DeviceCoro runTestCoro(int accumSec, std::optional<QString> saveRoot)
    {
        const auto lock = co_await TryLock{dev_}; // sendParams 与 consume 都要出示令牌，故留住
        if (lock.expired())
        {
            showMsg_("设备已被占用或未连接");
            co_return false;
        }
        // 拿到锁之后、进入采集循环之前下发一次累积时间（本卡忽略 acquire 带下来的值）。
        if (!dev_.sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(accumSec), lock))
        {
            showMsg_("累积时间下发失败（未连接？）");
            co_return false;
        }
        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            showMsg_(QString("开始采集（累积 %1 秒）%2")
                         .arg(accumSec)
                         .arg(saveRoot ? QStringLiteral("，落盘到 ") + QDir::toNativeSeparators(*saveRoot)
                                       : QStringLiteral("，不落盘")));
            const auto framed = co_await RunAwaiter{dev_, dev_.acquire(accumSec)};
            if (framed.empty())
            {
                showMsg_("采集失败 / 设备断开 / 已取消");
                co_return false;
            }
            dev_.consume(lock, framed[0].collector, std::nullopt, saveRoot,
                         AcqSaver::sessionDir(sessionTime, QStringLiteral("LidarQTest")), /*sync=*/false);
        }
    }

    QWidget *buildControl()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->setContentsMargins(0, 0, 0, 0);
        auto *accumRow = new QHBoxLayout;
        accumRow->addWidget(test.accumSec.edit(), 1);
        accumRow->addWidget(test.btnSendParams);
        form->addRow(test.accumSec.label(), accumRow);
        form->addRow(test.save.checkBox());
        saveDir_ = new DirectoryPicker(QDir::currentPath());
        form->addRow(QStringLiteral("保存目录"), saveDir_);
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
