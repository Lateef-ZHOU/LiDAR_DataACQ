#pragma once
#include <array>
#include <functional>
#include <memory>
#include <QDateTime>
#include <QFormLayout>
#include <QObject>
#include <QPointer>
#include <QPushButton>
#include <QString>
#include <QTabWidget>
#include <QWidget>
#include <QtGlobal>
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Device/DeviceCoro.h" // DeviceCoro / TaskAwaiter（自持测试协程）；Locker 随 DeviceBase.h 来
#include "RUNManager/RUNManager.h" // installProcessor（帧通路装/卸——设备实体归编排层拥有，配对引用经 ctor 注入）
#include "Device/Pcap/PcapDevice.h" // 族基设备引用（配对的那台卡；虚工厂 makeAcqTask）
#include "Device/Pcap/hfnlDAQ/HfnlTask.h" // 同夹型号常量（采集参数 k* + 0xAA 词汇 buildParams*）
#include "Device/Pcap/hfnlDAQ/FrameProcessor.h" // 处理器 + 六路数据汇（含 ProcessTask，测试协程投帧）
#include "VTKTab.h" // 3D 上层 UI（按引用装配 processor_ 的控制器）

// ============================================================
// HfnlDAQ — 国实采集卡的型号 UI 模块（连接后装配：参数/测试页 + 六张图 + 帧处理器）
//
// 动机：参数页的字段、测试页的旋钮、显示哪些图、图的维度——全是**型号知识**（这张卡有增益/
// 最大值/累积时长，出 HOM+CDL 两路谱），不该出生在 AppWindow/DAQDock 的静态成员里。本类把
// 它们收成一个模块：AppWindow 在 PcapDevice **首次连接**时惰性创建本类（此前用户面前只有
// 网络配置页和空图区），构造期把两页挂进 DAQDock 的 TabWidget、六图挂进中央图表 Tab、
// 帧处理器装进 RUNManager；此后随连接态 setPanelsVisible 显隐（不销毁——采集中断线重连，
// 图和累积数据都还在）。换卡（国耀 LidarQ）= 平行新增一个这样的模块 + 自己的 processor。
//
// 采集测试协程**自持**（testCoro_ 槽 + Locker(daq)，帧直投自家 processor_）——设备自测试是
// 型号内政，不经 RUNManager（那里只留采集编排）；与采集 RUN 的互斥由设备锁天然保证。
//
// ── 所有权 / 析构序 ─────────────────────────────────────
//   六路数据汇（3D 控制器 + 2D + 风羽图）**全归 processor_ 拥有**（谱的消费端一体：算 + 汇 +
//   图，量程由同夹 HfnlTask 常量注入）——本类只把 widget 挂上宿主 Tab（addTab 会 reparent，
//   但所有权仍在 processor_ 的值成员）。AppWindow 把本类声明为最末成员（unique_ptr），保证
//   先于两个宿主析构：图表析构时自动从宿主摘除，无双删。类内声明序 = 构造序（析构逆序）：
//     processor_（含六汇；析构先 quit+wait 停 worker 再亡图）→ VTKTab×2（引用 processor_
//     拥有的 3D 控制器，须先于它亡）→ testCoro_（最先亡：先把在跑的测试 cancel 干净）。
//   ~HfnlDAQ 首事是把处理器从 RUNManager 卸下（RUNManager 声明在前、死在后，引用安全）。
// ============================================================
class HfnlDAQ final : public QObject
{
    Q_OBJECT

public:
    // device = 本模块配对的那台卡（多卡同连时各模块打各的实例，不摸"那台 DAQ"的全局概念）。
    HfnlDAQ(const std::function<void(const QString &)> &showMsg, RUNManager &runManager,
            PcapDevice &device, QTabWidget &dockTabs, QTabWidget &chartTabs)
        : params(showMsg), test(showMsg), // params/test 声明在 public 段（先于私有数据），初始化列表按声明序
          runManager_(runManager), device_(device), dockTabs_(&dockTabs), chartTabs_(&chartTabs), showMsg_(showMsg),
          processor_(showMsg), // 六路数据汇（3D 控制器 + 2D + 风羽图）随处理器一体构造，量程取自 HfnlTask
          hom3D_(processor_.hom3DController()), cdl3D_(processor_.cdl3DController())
    {
        // ── 挂载：两页进 DAQDock 的 TabWidget、六图进中央图表 Tab（记 index 供显隐）。
        //    图归 processor_ 拥有，本类只借引用挂载（addTab reparent 不夺所有权）──
        dockIdx_ = {dockTabs.addTab(buildParamsTab(), "采集参数"),
                    dockTabs.addTab(buildTestTab(), "采集测试")};
        chartIdx_ = {chartTabs.addTab(&hom3D_, "HOM 功率谱 3D"),
                     chartTabs.addTab(&cdl3D_, "CDL 功率谱 3D"),
                     chartTabs.addTab(&processor_.hom2D(), "HOM 风速 | CNR"),
                     chartTabs.addTab(&processor_.cdl2D(), "CDL 风速 | CNR"),
                     chartTabs.addTab(&processor_.homBarb(), "HOM 风羽图"),
                     chartTabs.addTab(&processor_.cdlBarb(), "CDL 风羽图")};

        // PMF：receiver=this → 连接寿命挂在 this 上，析构自动断连。
        connect(params.btnSend, &QPushButton::clicked, this, &HfnlDAQ::onSendParams);
        connect(test.btnStart, &QPushButton::clicked, this, &HfnlDAQ::onTestStart);
        connect(test.btnStop, &QPushButton::clicked, this, &HfnlDAQ::onTestStop);

        // 帧通路接通：协程的 daqResult 从此有处可投。
        runManager_.installProcessor(&processor_);
    }

    ~HfnlDAQ() override { runManager_.installProcessor(nullptr); } // 先断帧通路，再拆图/处理器

    // [主] 连接态 → 页与图的显隐（宿主 Tab 不删页，index 恒定；QPointer 防宿主先亡的窗口期）。
    void setPanelsVisible(const bool on) const
    {
        if (dockTabs_)
            for (const int i : dockIdx_)
                dockTabs_->setTabVisible(i, on);
        if (chartTabs_)
            for (const int i : chartIdx_)
                chartTabs_->setTabVisible(i, on);
    }

    // ── 采集参数（默认值/范围 = HfnlTask 高层协议常量，直读）────
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", HfnlTask::kGainDefault, HfnlTask::kGainMin, HfnlTask::kGainMax, m),
              maxValue("最大值", HfnlTask::kMaxValueDefault, HfnlTask::kMaxValueMin, HfnlTask::kMaxValueMax, m),
              duration("累积时长（s）", HfnlTask::kDurationDefault, HfnlTask::kDurationMin, HfnlTask::kDurationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params;

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", HfnlTask::kDurationDefault, HfnlTask::kDurationMin, HfnlTask::kDurationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test;

private slots:
    // 词典取词（HfnlTask::buildParams*）→ pacSend 上信封（意图在 UI，词在规范类）。
    void onSendParams()
    {
        const auto &h = device_.handle();
        h.send(HfnlTask::buildParamsGain(static_cast<quint16>(params.gain.value()))) &&
            h.send(HfnlTask::buildParamsMaxValue(static_cast<quint16>(params.maxValue.value()))) &&
            h.send(HfnlTask::buildParamsDuration(static_cast<quint16>(params.duration.value())));
    }

    // 采集测试：开始/停止 → 自持测试协程（仅占 DAQ 锁；帧直投自家 processor_）
    void onTestStart() { startTest(test.duration.value(), test.save.value()); }
    void onTestStop() { stopTest(); }

private:
    // ── 自持采集测试（start/stop/协程体三件套，照抄 RUNManager 的运行模块模式）──
    bool startTest(const int durationSec, const bool save)
    {
        if (!testCoro_.isReady())
        {
            showMsg_("采集卡 测试正在进行中");
            return false;
        }
        testCoro_ = runTestCoro(durationSec, save);
        return true;
    }

    void stopTest()
    {
        testCoro_.cancel();
        showMsg_("采集卡 测试已停止");
    }

    // 采集测试协程（仅占 DAQ 锁）：循环采集，帧直投本模块的 processor_（不经 RUNManager——
    // 它的 installProcessor 观测口是给采集 RUN 用的）。
    DeviceCoro runTestCoro(int durationSec, bool save)
    {
        Locker locker(device_);
        if (!locker)
        {
            showMsg_("采集卡 已被占用或 设备 未连接");
            co_return false;
        }

        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            showMsg_(QString("开始采集 (%1 秒)%2...")
                         .arg(durationSec)
                         .arg(save ? "（落盘）" : "（不落盘）"));
            auto daqResult = co_await TaskAwaiter<PcapDevice>(
                device_, locker.lock(), device_.makeAcqTask(durationSec));
            if (!daqResult)
            {
                showMsg_("采集卡 任务失败 / 测试取消");
                co_return false;
            }
            processor_.submit(std::make_shared<ProcessTask>(
                ResultBase::takeFrame(std::move(daqResult)), save, sessionTime,
                QStringLiteral("DAQTest")));
        }
    }

    QWidget *buildParamsTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(params.gain.label(), params.gain.edit());
        form->addRow(params.maxValue.label(), params.maxValue.edit());
        form->addRow(params.duration.label(), params.duration.edit());
        form->addRow(params.btnSend);
        return item;
    }

    QWidget *buildTestTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        form->addRow(test.duration.label(), test.duration.edit());
        form->addRow(test.save.checkBox());
        form->addRow(test.btnStart);
        form->addRow(test.btnStop);
        return item;
    }

    RUNManager &runManager_;
    PcapDevice &device_;             // 配对的那台卡（族基引用；测试协程/参数下发全打它）
    QPointer<QTabWidget> dockTabs_;  // 宿主：DAQDock 的页容器（本类只挂/显隐，不拥有）
    QPointer<QTabWidget> chartTabs_; // 宿主：AppWindow 中央图表 Tab
    const std::function<void(const QString &)> showMsg_; // 状态栏消息口（测试协程/守卫用）

    // ── 帧处理器（拥有全部六路数据汇：3D 控制器 ×2 + 2D ×2 + 风羽 ×2）与 3D 上层 UI ──
    FrameProcessor processor_;
    VTKTab hom3D_; // 在 processor_ 之后：按引用装配其 3D 控制器，析构先亡
    VTKTab cdl3D_;

    std::array<int, 2> dockIdx_{};  // 参数/测试页在宿主里的 index
    std::array<int, 6> chartIdx_{}; // 六图在中央 Tab 里的 index

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经设备
    // finishRun 闪 null），此时 processor_/图表都还活着，收尾路径不踩尸体。
    DeviceCoro testCoro_;
};
