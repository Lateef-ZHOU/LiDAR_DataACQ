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
#include "AppConfig.h" // PLT* 显示范围（谱维度/门距推导）——本类是 AppWindow 装配职责的型号切片，与其同权直读
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Device/DeviceCoro.h" // DeviceCoro / TaskAwaiter（自持测试协程）；Locker 随 DeviceBase.h 来
#include "RUNManager/RUNManager.h" // 参数下发（daq().handle().send）+ 设备引用出借口 daq()（设备实体归编排层拥有）
#include "Device/Pcap/hfnlDAQ/FrameProcessor.h" // 含 ProcessTask（测试协程投帧）
#include "QCP2DBase.h"
#include "VTKTab.h"
#include "WindBarbChart.h"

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
// ── 所有权 / 析构序（对齐原 AppWindow 的声明序纪律）──────
//   本类值持有六图与处理器；addTab 会把图 reparent 给宿主 TabWidget，但**所有权仍在本类**
//   ——AppWindow 把本类声明为最末成员（unique_ptr），保证先于两个宿主析构：值成员析构时
//   自动从宿主摘除，无双删。类内声明序 = 构造序（析构逆序）：
//     2D/风羽 4 图 → processor_（喂图 worker，析构 quit+wait 先停）→ VTKTab×2（引用
//     processor_ 拥有的 3D 控制器，须先于它亡）。
//   ~HfnlDAQ 首事是把处理器从 RUNManager 卸下（RUNManager 声明在前、死在后，引用安全）。
// ============================================================
class HfnlDAQ final : public QObject
{
    Q_OBJECT

public:
    HfnlDAQ(const std::function<void(const QString &)> &showMsg, RUNManager &runManager,
            QTabWidget &dockTabs, QTabWidget &chartTabs)
        : params(showMsg), test(showMsg), // params/test 声明在 public 段（先于私有数据），初始化列表按声明序
          runManager_(runManager), dockTabs_(&dockTabs), chartTabs_(&chartTabs), showMsg_(showMsg),
          hom2D_{{PcapTask::homSpecDbin, PcapTask::homDBinDist},
                 AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax,
                 AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax,
                 AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax, showMsg},
          cdl2D_{{PcapTask::cdlSpecDbin, PcapTask::cdlDBinDist},
                 AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax,
                 AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax,
                 AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax, showMsg},
          homBarb_{{PcapTask::homSpecDbin, kBarbMaxColumns},
                   AppConfig::PLT2DHOM::distMax, PcapTask::homSpecDbin,
                   PcapTask::homSpecDbin, showMsg},
          cdlBarb_{{PcapTask::cdlSpecDbin, kBarbMaxColumns},
                   AppConfig::PLT2DCDL::distMax, 100, PcapTask::cdlSpecDbin, showMsg},
          processor_(showMsg, hom2D_, cdl2D_, homBarb_, cdlBarb_),
          hom3D_(processor_.hom3DController()), cdl3D_(processor_.cdl3DController())
    {
        // ── 挂载：两页进 DAQDock 的 TabWidget、六图进中央图表 Tab（记 index 供显隐）──
        dockIdx_ = {dockTabs.addTab(buildParamsTab(), "采集参数"),
                    dockTabs.addTab(buildTestTab(), "采集测试")};
        chartIdx_ = {chartTabs.addTab(&hom3D_, "HOM 功率谱 3D"),
                     chartTabs.addTab(&cdl3D_, "CDL 功率谱 3D"),
                     chartTabs.addTab(&hom2D_, "HOM 风速 | CNR"),
                     chartTabs.addTab(&cdl2D_, "CDL 风速 | CNR"),
                     chartTabs.addTab(&homBarb_, "HOM 风羽图"),
                     chartTabs.addTab(&cdlBarb_, "CDL 风羽图")};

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

    // ── 采集参数（默认值/范围 = PcapTask 高层协议常量，直读）────
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", PcapTask::kGainDefault, PcapTask::kGainMin, PcapTask::kGainMax, m),
              maxValue("最大值", PcapTask::kMaxValueDefault, PcapTask::kMaxValueMin, PcapTask::kMaxValueMax, m),
              duration("累积时长（s）", PcapTask::kDurationDefault, PcapTask::kDurationMin, PcapTask::kDurationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params;

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", PcapTask::kDurationDefault, PcapTask::kDurationMin, PcapTask::kDurationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test;

private slots:
    // 词典取词（PcapTask::buildParams*）→ pacSend 上信封（意图在 UI，词在规范类）。
    void onSendParams()
    {
        const auto &h = runManager_.daq().handle();
        h.send(PcapTask::buildParamsGain(static_cast<quint16>(params.gain.value()))) &&
            h.send(PcapTask::buildParamsMaxValue(static_cast<quint16>(params.maxValue.value()))) &&
            h.send(PcapTask::buildParamsDuration(static_cast<quint16>(params.duration.value())));
    }

    // 采集测试：开始/停止 → 自持测试协程（仅占 DAQ 锁；帧直投自家 processor_）
    void onTestStart() { startTest(test.duration.value(), test.save.value()); }
    void onTestStop() { stopTest(); }

private:
    static constexpr int kBarbMaxColumns = 8640; // 风羽图时间窗容量（≈24h @ 10s/列）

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
        Locker locker(runManager_.daq());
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
                runManager_.daq(), locker.lock(), std::make_shared<PcapTask>(durationSec));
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
    QPointer<QTabWidget> dockTabs_;  // 宿主：DAQDock 的页容器（本类只挂/显隐，不拥有）
    QPointer<QTabWidget> chartTabs_; // 宿主：AppWindow 中央图表 Tab
    const std::function<void(const QString &)> showMsg_; // 状态栏消息口（测试协程/守卫用）

    // ── 绘图模块（值持有；声明序 = 原 AppWindow 的析构纪律，见类头注释）──
    QCP2DBase hom2D_;
    QCP2DBase cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;
    FrameProcessor processor_; // 帧处理器（拥有两路 3D 控制器；喂上面四图）
    VTKTab hom3D_;             // 在 processor_ 之后：按引用装配其 3D 控制器，析构先亡
    VTKTab cdl3D_;

    std::array<int, 2> dockIdx_{};  // 参数/测试页在宿主里的 index
    std::array<int, 6> chartIdx_{}; // 六图在中央 Tab 里的 index

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return（经设备
    // finishRun 闪 null），此时 processor_/图表都还活着，收尾路径不踩尸体。
    DeviceCoro testCoro_;
};
