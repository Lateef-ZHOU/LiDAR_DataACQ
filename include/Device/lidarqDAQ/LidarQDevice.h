#pragma once
#include <optional>
#include <QDateTime>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QPushButton>
#include "AppConfig.h"                             // 网络连接默认值
#include "Device/Acq/AcqSaver.h"                   // sessionDir（会话目录名由调用侧算好交 consume）
#include "Device/Acq/DirectoryPicker.h"            // 保存目录
#include "Device/DeviceBase/CollapsibleSection.h"  // 设备页右栏分区
#include "Device/DeviceBase/DeviceCoro.h"          // DeviceCoro / TryLock / RunAwaiter（自持采集测试协程）
#include "Device/DeviceBase/PcapNetworkCard.h"     // 设备连接表单
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include <functional>
#include <memory>
#include <QByteArray>
#include <QString>
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/DAQDevice.h"             // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/lidarqDAQ/LidarQWorker.h" // 本卡的 [工作线程] 帧处理逻辑 LidarQWorker
#include "QCP2DBase.h"     // 2D 风速 | CNR
#include "VTK3DBase.h"     // 3D 功率谱
#include "WindBarbChart.h" // 风羽图
#include "Device/lidarqDAQ/LidarQRunSide.h"   // 运行侧：帧头布局 + 规格预设 + 收集器

// ============================================================
// LidarQDevice.h — 国耀采集卡型号夹的**官邸**（运行侧的收集器与规格住 LidarQRunSide.h，
// 分家理由同 hfnlDAQ：重依赖只挂官邸一侧，运行侧那一簇不背它）。
//
// 帧处理 LidarQWorker 已落地（2026-09-04）：管线与国实卡同形（谱 → 3D / 径向风 → 2D /
// 风廓线 → 风羽图 + 三类落盘），**但两个物理常量是占位**（LidarQConfig::Freq2WsSlope /
// DBinDist = 1，待实测回填）——参考工程给不了值：其 VTKWSCNR2DPlot.h/.cpp 是**空壳**
// （14/27 字节，只有一行 include），压根不算风速，两份 GlobalParams.h 里一个物理常量都没有。
// 占位期风速数值无物理意义，**但管线是真的**：真常量一到只改常量店一处。
// ============================================================

// ============================================================
// LidarQDevice — 国耀采集卡设备子类：子夹最高长官。规格构造期一次性传入本卡规格
// （LidarQGeometry），终身不变——两张卡是两个 LidarQDevice 实例，靠构造期传入的预设区分
// （LidarQGeometry::Geo450x200 / Geo640x128），不是两个类型。补三件型号事：
//   ① 族口可变点 makeAcqCollector：照出生属性 geo 造斗（族口带下来的累积时间本卡忽略，见 ②）；
//   ② 参数配置直发口 sendParams：0xAA 词，独立配置，不进 run 的启动流程——**拿到锁之后、进入
//      采集循环之前调一次**（2026-09-13 用户裁定；累积时间也改由这里下发，族口 acquire 带下来的
//      值本卡忽略）。不必每次收一帧就重发（该硬件无"开始"这个动作可挂靠，累积时间也不是"每帧"的
//      参数）。**验锁**，理由见该函数注。**收裸命令字而非一串具名口**，理由亦见该函数注。
//   ③ **设备页**（2026-09-14 用户裁定，由退场的 LidarQPage 搬来）：`charts()` 借出三张图；族层要的两块分区
//      （设备连接、设备控制）现做现交，交出即归设备页。采集测试协程与它的参数随之住这里。累积时间两处会发：
//      "下发累积时间"按钮（空闲时单独发一次，验锁）；测试协程拿到锁之后、进入采集循环之前再发一次。
// ============================================================
class LidarQDevice final : public DAQDevice<PcapHandle, LidarQCollector>
{
    Q_OBJECT

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 天然 GUI 亲和）。量程 / 维度自 geo 与常量店现算
    // ——**两张卡的量程不同，故不能是编译期常量表**，这正是 LidarQGeometry 走构造期参数的兑现处。
    LidarQDevice(const LidarQGeometry &geo, QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<LidarQWorker>(geo)), geo_(geo),
          spec3D_(VTK3DConfig{0, geo.row, 0, geo.col,
                              LidarQConfig::Plt3dValMin, LidarQConfig::Plt3dValMax}, log().poster()),
          wind2D_{{geo.row, LidarQConfig::DBinDist},
                  0, static_cast<int>(geo.distMax()),
                  -static_cast<int>(geo.wsAbsMax()), static_cast<int>(geo.wsAbsMax()),
                  LidarQConfig::Plt2dCnrMin, LidarQConfig::Plt2dCnrMax, log().poster()},
          barb_{{geo.row, LidarQConfig::BarbMaxColumns},
                static_cast<int>(geo.distMax()), geo.row, geo.row, log().poster()}
    {
        // 接线（形制与理由全文见 HfnlDevice 的同位注）。
        auto &w = static_cast<LidarQWorker &>(*worker());
        connect(&w, &LidarQWorker::specReady, &spec3D_, &VTK3DBase::updateSpectrum);
        connect(&w, &LidarQWorker::wsReady, &wind2D_, &QCP2DBase::updateWS);
        connect(&w, &LidarQWorker::cnrReady, &wind2D_, &QCP2DBase::updateCNR);
        connect(&w, &LidarQWorker::profileReady, &barb_, &WindBarbChart::appendColumn);

        // 设备页标签页的标题（设备页取 windowTitle）。
        spec3D_.setWindowTitle(QStringLiteral("功率谱 3D"));
        wind2D_.setWindowTitle(QStringLiteral("风速 | CNR"));
        barb_.setWindowTitle(QStringLiteral("风羽图"));
    }

    // **第一句停机**。注意它买的东西已经变了（2026-09-12 worker 改发信号之后）：
    // 不再是"防悬垂"——worker 已经不持任何图表引用，而信号连接在接收者析构时由 Qt 自动
    // 断开（connect / disconnect / emit 都走同一把锁）。它买的是**确定性**：线程先停，图表死的
    // 时候就一拍发射都不会有，于是不必把拆机的正确性厕在 Qt 的连接锁上。
    // （worker 本身的寿命不归本类管——族层以 shared_ptr 持有它，在停线程之后才析构。）
    ~LidarQDevice() override { stopWorker(); }

    // 设备页的图表：三张全借出（归本类值持有；设备页析构时摘还，无双删）。
    [[nodiscard]] QList<QWidget *> charts() override { return {&spec3D_, &wind2D_, &barb_}; }

    // ── 参数配置直发口（唯一一个；不进 buildStart，见类注）─────────────────────────
    // 用法（拿到锁之后、进入采集循环之前）：`daq.sendParams(LidarQConfig::CmdAccumulationTime, seconds, lock);`
    //
    // **本口收裸命令字，而不是按参数名开一串具名口**——因为本卡的命令字表只证实了一个
    // （0x01 累积时间，见 LidarQConfig::CmdAccumulationTime）。参考工程全工程只发那一个包，
    // 增益 / 最大值之类在它那儿根本不存在；若照国实卡的表填 0x02 / 0x03，那是**猜**，而且
    // 是从一张已经对不上的表上猜——国实卡的累积时长是 0x04，本卡是 0x01，唯一能对照的那项
    // 就已经不一致。
    // 官邸在此提供的是**已证实的报文格式**（0xAA + 命令字 + 大端 quint16），不是编造的命令字
    // 语义。真码接机核出来后，往 LidarQConfig 里加具名常量即可，本口无需改动。
    //
    // **验锁**（2026-09-13）：发出去的是卡上的**常设值**——一旦被别处改掉，正在跑的 run 就在错的设置
    // 下采集，而且不响。形制同 GMBDeviceBase::setMounting：`lockMatches`（空闲，或出示的正是持有者的
    // 令牌）。返 false = 被别人锁着没发，或没连上发不出。
    [[nodiscard]] bool sendParams(const quint8 cmd, const quint16 value,
                                  const std::weak_ptr<const DeviceLock> &lock) const
    {
        if (!this->lockMatches(lock))
            return false; // 有人持锁、且不是出示者：此刻有 run 依赖卡上的设置
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return send({QByteArray(p, sizeof p)});
    }

    // 族口 prepare：拿到锁之后发一次累积时间（本卡忽略 acquire 带下来的值）。报文只装得下 quint16，越界不发、交 false。
    [[nodiscard]] bool prepare(const int accumSec, const std::weak_ptr<const DeviceLock> &lock) override
    {
        if (accumSec < LidarQConfig::AccumSecMin || accumSec > LidarQConfig::AccumSecMax)
            return false;
        return sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(accumSec), lock);
    }

private:
    // 采集卡族口之一（NVI 可变点）：造斗零参（形状 geo 是官邸出生属性）。
    // **族口带下来的累积时间本口忽略**（2026-09-13 用户指出原实现严重错误）：从前本口在造斗时
    // `sendParams` 发累积时间，再用 `sentAccum_` 记"发过的值"免得按帧率重发。那条路**不验锁**
    // ——造斗口谁都能调，发出去的却是卡上的常设值；参数直发口又是公开的，别处一发，缓存即与卡上
    // 实际值脱钩，此后同值不再重发。发参与缓存一并撤掉；累积时间改由直发口 `sendParams` 在拿到锁之后、进入采集循环之前
    // 单独发一次（用户同日定）。
    [[nodiscard]] std::shared_ptr<LidarQCollector> makeAcqCollector(int /*accumSec*/) override
    {
        return std::make_shared<LidarQCollector>(geo_);
    }

private slots:
    // 空闲时单独下发累积时间（空令牌：空闲时过，被任务锁着则拒绝）。
    void onSendParams()
    {
        const int sec = accumSec_.value();
        if (sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(sec), {}))
            log().post(QString("已下发累积时间 %1 秒").arg(sec));
        else
            log().post(QStringLiteral("累积时间未下发：设备正被占用或未连接"));
    }

    // 采集测试的两个按钮。同一时刻只跑一个测试；与编排的互斥由设备锁天然保证，UI 不做门控。
    void onTestStart()
    {
        if (testCoro_ && !testCoro_->done())
        {
            log().post(QStringLiteral("测试正在进行中"));
            return;
        }
        std::optional<QString> saveRoot; // 空 = 不落盘
        if (save_.value())
            saveRoot = saveDir_->path();
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        testCoro_.reset(new DeviceCoro(runTestCoro(accumSec_.value(), std::move(saveRoot))));
    }
    void onTestStop()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        log().post(QStringLiteral("测试已停止"));
    }

private:
    // 设备页分区（族层 makeSections 取用）：现做现交，交出即归设备页。
    [[nodiscard]] CollapsibleSection *makeConnectionSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备连接"));
        // TODO[接机]：本卡的网口默认值尚未核实，暂借 AppConfig::DAQNetwork（国实卡那一份）。
        auto *card = new PcapNetworkCard(
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4), AppConfig::DAQNetwork::hostPort,
            IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4), AppConfig::DAQNetwork::devicePort,
            MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC), log().poster());
        section->addWidget(card);
        connect(card, &PcapNetworkCard::connectRequested, this, &LidarQDevice::open);
        connect(card, &PcapNetworkCard::disconnectRequested, this, &LidarQDevice::close);
        return section;
    }

    [[nodiscard]] CollapsibleSection *makeControlSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备控制"));
        auto *form = new QFormLayout;
        auto *send = new QPushButton(QStringLiteral("下发累积时间"));
        auto *accumRow = new QHBoxLayout;
        accumRow->addWidget(accumSec_.edit(), 1);
        accumRow->addWidget(send);
        form->addRow(accumSec_.label(), accumRow);
        form->addRow(save_.checkBox());
        saveDir_ = new DirectoryPicker(QDir::currentPath());
        form->addRow(saveDir_); // 不带标签：路径吃长度，整行给输入框（2026-09-14 用户）
        auto *start = new QPushButton(QStringLiteral("开始采集"));
        auto *stop = new QPushButton(QStringLiteral("停止采集"));
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(start);
        buttons->addWidget(stop);
        form->addRow(buttons);
        section->addLayout(form);
        connect(send, &QPushButton::clicked, this, &LidarQDevice::onSendParams);
        connect(start, &QPushButton::clicked, this, &LidarQDevice::onTestStart);
        connect(stop, &QPushButton::clicked, this, &LidarQDevice::onTestStop);
        return section;
    }

    // 采集测试协程（只占本卡的锁）：循环采集直到停止。测试没有云台：朝向传空、同步位恒假，触发不了风廓线反演。
    DeviceCoro runTestCoro(const int accumSec, const std::optional<QString> saveRoot)
    {
        const auto lock = co_await TryLock{QStringLiteral("设备控制"), *this}; // sendParams 与 consume 都要出示令牌，故留住
        if (lock.expired())
        {
            log().post(QStringLiteral("设备已被占用或未连接"));
            co_return false;
        }
        // 拿到锁之后、进入采集循环之前准备一次（族口 prepare：本卡在此下发累积时间）。
        if (!prepare(accumSec, lock))
        {
            log().post(QStringLiteral("累积时间下发失败（未连接？）"));
            co_return false;
        }
        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            log().post(QString("开始采集（累积 %1 秒）%2")
                           .arg(accumSec)
                           .arg(saveRoot ? QStringLiteral("，落盘到 ") + QDir::toNativeSeparators(*saveRoot)
                                         : QStringLiteral("，不落盘")));
            const auto framed = co_await RunAwaiter{*this, acquire(accumSec)};
            if (framed.empty())
            {
                log().post(QStringLiteral("采集失败 / 设备断开 / 已取消"));
                co_return false;
            }
            consume(lock, framed[0].collector, std::nullopt, saveRoot,
                    AcqSaver::sessionDir(sessionTime, objectName() + QStringLiteral("Test")), /*sync=*/false);
        }
    }

    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变

    // ── 三路数据汇（值成员，GUI 线程内构造 → GUI 亲和；worker 的信号经队列连接喂到这里）──
    VTK3DBase spec3D_;
    QCP2DBase wind2D_;
    WindBarbChart barb_;

    // ── 设备控制的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    IntParamForLineEdit accumSec_{QStringLiteral("累积时间（s）"), LidarQConfig::AccumSecDefault,
                                  LidarQConfig::AccumSecMin, LidarQConfig::AccumSecMax, log().poster()};
    BoolForCheckBox save_{QStringLiteral("保存数据"), false, log().poster()};
    QPointer<DirectoryPicker> saveDir_; // 归设备页；只由同一分区里的"开始采集"读

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return，此时本类其余成员与各基类都还活着。
    std::unique_ptr<DeviceCoro> testCoro_;
};
