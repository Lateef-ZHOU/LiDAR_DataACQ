#pragma once
#include <memory>
#include <QByteArray>
#include <QString>
#include <QUrl>

#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/Handle/PcapHandle.h"      // 连接机制 PcapHandle
#include "Device/Handle/PcapNetworkCard.h" // 设备连接表单
#include "Device/DAQ/LidarQ/LidarQRunSide.h"    // 运行侧：帧头布局 + 规格预设 + 收集器
#include "Device/DAQ/LidarQ/LidarQWorker.h"     // 本卡的 [工作线程] 帧处理逻辑 LidarQWorker
#include "Chart/Surface/SurfaceChart.h"
#include "Chart/Spec3D/Spec3DChart.h"                         // 3D 功率谱
#include "Chart/Wind2DChart.h"                       // 2D 风速 | CNR
#include "Chart/WindBarbChart.h"                     // 风羽图

// ============================================================
// LidarQDevice.h — 国耀采集卡型号夹的**官邸**（运行侧的收集器与规格住 LidarQRunSide.h，
// 分家理由同 Hfnl：重依赖只挂官邸一侧，运行侧那一簇不背它）。
//
// 帧处理 LidarQWorker 的管线与国实卡同形（谱 → 3D / 径向风 → 2D / 风廓线 → 风羽图 + 三类落盘），
// **但两个物理常量是占位**（LidarQConfig::Freq2WsSlope / DBinDist = 1，待实测回填）——参考工程
// 给不了值：其 VTKWSCNR2DPlot.h/.cpp 是**空壳**（只有一行 include），压根不算风速，两份
// GlobalParams.h 里一个物理常量都没有。占位期风速数值无物理意义，**但管线是真的**：真常量一到
// 只改常量店一处。
// ============================================================

// ============================================================
// LidarQDevice — 国耀采集卡设备子类：子夹最高长官。构造期一次性传入本卡规格（LidarQGeometry），
// 终身不变——两张卡是两个 LidarQDevice 实例，靠构造期传入的预设区分
// （LidarQGeometry::Geo450x200 / Geo640x128），不是两个类型。三件型号事：
//   ① 族口可变点 makeAcqCollector：照出生属性 geo 造斗（族口带下来的累积时间本卡忽略，见 ②）；
//   ② 参数配置直发口 sendParams：0xAA 词，独立配置，不进 run 的启动流程。累积时间由族口 prepare
//      经它下发——**拿到锁之后、进入采集循环之前发一次**（用户定），不必每收一帧就重发（该硬件无
//      "开始"这个动作可挂靠，累积时间也不是"每帧"的参数）。**验锁**、**收裸命令字而非一串具名口**，
//      理由都见该函数注。
//   ③ **设备页**：`chartItems()` 借出三张图、`chartsQml()` 交绘图区那份 QML；族层要的两块分区
//      （设备连接、设备控制）与显示名 / 副标题交各自的 .qml 与两句话。三项设置与采集测试住族层
//      （DAQDevice），本类只摆属性、信号与一行转发槽。累积时间两处会发：「下发」按钮（空闲时单独发一次，
//      验锁）；族层的测试协程与编排层的任务经族口 prepare，拿到锁之后、进入采集循环之前再发一次。
// ============================================================
class LidarQDevice final : public DAQDevice<PcapHandle, LidarQCollector>
{
    Q_OBJECT
    // ── QML 面：连接参数 / 采集设置 / 三张图交给自己那三份 .qml ──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership。
    // 三项设置（落盘开关 / 落盘目录 / 累积时间）的值与写口在族层（DAQDevice，assign*），本类只摆属性与信号。
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    // 累积时间：普通属性 + 一对 CONSTANT 边界（族口 accumMin / accumMax），界面用 IntField.qml；「下发」按钮也用它。
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    Q_PROPERTY(QObject *surface READ surfaceChart CONSTANT)
    Q_PROPERTY(QObject *spec3D READ spec3DChart CONSTANT)
    Q_PROPERTY(QObject *wind2D READ wind2DChart CONSTANT)
    Q_PROPERTY(QObject *barb READ barbChart CONSTANT)

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 天然 GUI 亲和）。量程 / 维度自 geo 与常量店现算
    // ——**两张卡的量程不同，故不能是编译期常量表**，这正是 LidarQGeometry 走构造期参数的兑现处。
    LidarQDevice(const LidarQGeometry &geo, QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<LidarQWorker>(geo), LidarQConfig::AccumSecDefault), geo_(geo),
          net_(LidarQConfig::HostIPv4, LidarQConfig::HostPort, LidarQConfig::DeviceIPv4, LidarQConfig::DevicePort,
               LidarQConfig::DeviceMAC, // 占位值，待接机核实（见常量店）
               kPcapReadTimeout, kPcapKernelBufferBytes, log().poster()),
          surface_(geo.row, geo.col, LidarQConfig::Plt3dValMax),
          spec3D_(Spec3DConfig{0, geo.row, 0, geo.col,
                              LidarQConfig::Plt3dValMin, LidarQConfig::Plt3dValMax}, log().poster()),
          wind2D_{{geo.row, LidarQConfig::DBinDist},
                  -static_cast<int>(geo.wsAbsMax()), static_cast<int>(geo.wsAbsMax()),
                  DAQDeviceBase::kPlt2dCnrMin, DAQDeviceBase::kPlt2dCnrMax},
          barb_{{geo.row, DAQDeviceBase::kBarbWindowSec, DAQDeviceBase::kBarbColumnSec, geo.row * LidarQConfig::DBinDist}}
    {
        setObjectName(QStringLiteral("LidarQ%1").arg(geo.row)); // ASCII 标识（LidarQ450 / LidarQ640）：落盘会话目录名用
        // 连接按钮 → 本设备（**接线归设备不归界面**：界面重建多少次都不必重接）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &LidarQDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &LidarQDevice::close);

        // 接线（形制与理由全文见 HfnlDevice 的同位注）。
        auto &w = static_cast<LidarQWorker &>(*worker());
        connect(&w, &LidarQWorker::specReady, &surface_, &SurfaceChart::updateSpectrum);
        connect(&w, &LidarQWorker::specReady, &spec3D_, &Spec3DChart::updateSpectrum);
        connect(&w, &LidarQWorker::wsReady, &wind2D_, &Wind2DChart::updateWS);
        connect(&w, &LidarQWorker::cnrReady, &wind2D_, &Wind2DChart::updateCNR);
        connect(&w, &LidarQWorker::profileReady, &barb_, &WindBarbChart::appendColumn);

    }

    // **析构体里显式停机**（紧随 cancelTest）：买的是确定性而不是防悬垂（理由全文见 HfnlDevice 的同位注）。
    ~LidarQDevice() override
    {
        cancelTest(); // 测试协程持本设备引用、还会往 worker 投帧：第一句先拆它
        stopWorker();
    }

    // 设备页的图表全借出（归本类值持有；设备页析构时摘还，无双删）。
    [[nodiscard]] QList<QQuickItem *> chartItems() override
    {
        return {surface_.item(), spec3D_.item(), wind2D_.item(), barb_.item()};
    }
    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] int accumMin() const noexcept override { return LidarQConfig::AccumSecMin; }
    [[nodiscard]] int accumMax() const noexcept override { return LidarQConfig::AccumSecMax; }
    // 三个写口是族层的（assign*，返"变了没"）；信号名归本类，故各一行转发（Q_OBJECT 不能模板化）。
    void setSave(const bool v) { if (assignSave(v)) Q_EMIT saveChanged(); }
    void setSaveDir(const QUrl &folder) { if (assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (assignAccum(v)) Q_EMIT accumChanged(); }
    [[nodiscard]] QObject *surfaceChart() { return &surface_; }
    [[nodiscard]] QObject *spec3DChart() { return &spec3D_; }
    [[nodiscard]] QObject *wind2DChart() { return &wind2D_; }
    [[nodiscard]] QObject *barbChart() { return &barb_; }

Q_SIGNALS:
    void saveChanged();
    void saveDirChanged();
    void accumChanged();

public:
    // 族口 prepare：拿到锁之后发一次累积时间（本卡忽略 acquire 带下来的值）。报文只装得下 quint16，越界不发、交 false。
    [[nodiscard]] bool prepare(const int accumSec, const std::shared_ptr<const DeviceLock> &lock) override
    {
        if (accumSec < LidarQConfig::AccumSecMin || accumSec > LidarQConfig::AccumSecMax)
            return false;
        return sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(accumSec), lock);
    }

private:
    // ── 参数配置直发口（唯一一个；不进 buildStart，见类注）─────────────────────────
    // 两个调用者都在本类：族口 prepare（拿到锁之后、进入采集循环之前）与「下发」按钮的槽（空闲时、空令牌）。
    //
    // **本口收裸命令字，而不是按参数名开一串具名口**——因为本卡的命令字表只证实了一个
    // （0x01 累积时间，见 LidarQConfig::CmdAccumulationTime）。参考工程全工程只发那一个包，
    // 增益 / 最大值之类在它那儿根本不存在（本卡文档里的那两个命令字见 LidarQRunSide 的说明）；填上去就是**猜**。
    // 官邸在此提供的是**已证实的报文格式**（0xAA + 命令字 + 大端 quint16），不是编造的命令字
    // 语义。真码接机核出来后，往 LidarQConfig 里加具名常量即可，本口无需改动。
    //
    // **验锁**：发出去的是卡上的**常设值**——一旦被别处改掉，正在跑的 run 就在错的设置下采集，
    // 而且不响。令牌原样交给 `Device::send`，由它验 canEngage（空闲或出示的正是持有者的令牌，
    // 且已连接）。返 false = 被别人锁着没发，或没连上发不出（send 已记日志）。
    [[nodiscard]] bool sendParams(const quint8 cmd, const quint16 value,
                                  const std::shared_ptr<const DeviceLock> &lock) const
    {
        const char p[] = {'\xAA', static_cast<char>(cmd), static_cast<char>(value >> 8 & 0xFF),
                          static_cast<char>(value & 0xFF)};
        return send({QByteArray(p, sizeof p)}, lock);
    }

    // 采集卡族口之一（NVI 可变点）：造斗零参（形状 geo 是官邸出生属性）。
    // **族口带下来的累积时间本口忽略**：累积时间是卡上的常设值，由 prepare 在拿到锁之后单独发。
    // ⚠ 别在造斗时发参（用户指出过这是严重错误）：造斗口**不验锁**、谁都能调，发出去的却是卡上的
    // 常设值；若再配一份"发过的值"缓存免得按帧率重发，参数直发口在别处一发，缓存就与卡上实际值
    // 脱钩，此后同值不再重发。
    [[nodiscard]] std::shared_ptr<LidarQCollector> makeAcqCollector(int /*accumSec*/) override
    {
        return std::make_shared<LidarQCollector>(geo_);
    }

// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public Q_SLOTS:
    // 空闲时单独下发累积时间（空令牌：空闲时过，被任务锁着则拒绝）。
    void onSendParams()
    {
        const int sec = accum();
        if (sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(sec), {}))
            log().post(QString("已下发累积时间 %1 秒").arg(sec));
        else
            log().post(QStringLiteral("累积时间未下发：设备正被占用或未连接"));
    }

    // 采集测试的两个按钮：落点在族层（startTest / stopTest），本类只把它们摆上 QML 的台面。
    void onTestStart() { startTest(); }
    void onTestStop() { stopTest(); }

private:
    // ── 本官邸自述：显示名 / 副标题 / 两块分区 ──
    // 显示名带规格：两张同型卡靠它区分（规格是出生属性 geo_）。
    [[nodiscard]] QString displayName() const override
    {
        return QStringLiteral("国耀采集卡 %1×%2").arg(geo_.row).arg(geo_.col);
    }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("网口 · 常发流"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQControl.qml"));
    }

    const LidarQGeometry geo_; // 本卡规格：出生即定，终身不变

    // ── 数据汇（值成员，GUI 线程内构造 → GUI 亲和；worker 的信号经队列连接喂到这里）──
    SurfaceChart surface_;
    Spec3DChart spec3D_;
    Wind2DChart wind2D_;
    WindBarbChart barb_;

    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
};
