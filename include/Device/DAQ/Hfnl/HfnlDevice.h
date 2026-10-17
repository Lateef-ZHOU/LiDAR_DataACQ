#pragma once
#include <memory>
#include <QString>
#include <QUrl>

#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/Handle/PcapHandle.h"      // 连接机制 PcapHandle
#include "Device/Handle/PcapNetworkCard.h" // 设备连接表单
#include "Device/DAQ/Hfnl/HfnlRunSide.h"        // 运行侧：常量 + 收集器
#include "Device/DAQ/Hfnl/HfnlWorker.h"         // 本卡的 [工作线程] 帧处理逻辑 HfnlWorker
#include "Chart/Surface/SurfaceChart.h"
#include "Chart/Spec3D/Spec3DChart.h"                         // 3D 功率谱
#include "Chart/Wind2DChart.h"                       // 2D 风速 | CNR
#include "Chart/WindBarbChart.h"                     // 风羽图

// ============================================================
// HfnlDevice.h — 国实采集卡型号夹的**官邸**（收集器连同采集参数住 HfnlRunSide.h，帧处理住
// HfnlWorker.h，分家理由见那边文件头注）。
// 本文件独担重依赖：官邸值持有六路数据汇（3D ×2 / 2D ×2 / 风羽 ×2），运行侧那一簇遂不必背这份重量。
// ============================================================

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。**本类做三件事**：
//   ① **拥有六路数据汇，并把本卡的 worker 接上它们**：图表同设备共寿命、断线重连都在；摆放
//      归设备页（经 chartItems 借出）。**线程与 worker 都不归这儿管**——worker 在构造期交给族层
//      `DAQDevice` 持有、跑在它的线程上，本类只在构造体里把 worker 的信号接到自家图表；
//   ② 填族口的可变点 `makeAcqCollector`：照累积时间造一只斗。**累积时间随族口 `acquire(sec)`
//      下单走**——卡累积这么久再吐一张谱；**功能预留**，它本该编进启动命令，目前卡未实现，
//      故眼下只用来算看门狗时限；
//   ③ **设备页**：`chartItems()` 借出六张图、`chartsQml()` 交绘图区那份 QML；族层要的两块分区
//      （设备连接、设备控制）与显示名 / 副标题交各自的 .qml 与两句话。三项设置与采集测试住族层
//      （DAQDevice），本类只摆属性、信号与一行转发槽。
//      **没有参数下发按钮**：本卡的累积时间按设计编进启动命令（buildStart），不走单独下发；
//      本卡的参数下行协议目前未知（见 prepare 旁的注）。
// 编排层持**族基**引用，型号知识不外泄。
// ============================================================
class HfnlDevice final : public DAQDevice<PcapHandle, HfnlCollector>
{
    Q_OBJECT
    // ── QML 面：连接参数 / 采集设置 / 六张图交给自己那三份 .qml ──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership。
    // 三项设置（落盘开关 / 落盘目录 / 累积时间）的值与写口在族层（DAQDevice，assign*），本类只摆属性与信号。
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    // 累积时间：普通属性 + 一对 CONSTANT 边界（族口 accumMin / accumMax），界面用 IntField.qml。
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    Q_PROPERTY(int accumMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumMax READ accumMax CONSTANT)
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    Q_PROPERTY(QObject *homSurface READ homSurfaceChart CONSTANT)
    Q_PROPERTY(QObject *hom3D READ hom3DChart CONSTANT)
    Q_PROPERTY(QObject *cdlSurface READ cdlSurfaceChart CONSTANT)
    Q_PROPERTY(QObject *cdl3D READ cdl3DChart CONSTANT)
    Q_PROPERTY(QObject *hom2D READ hom2DChart CONSTANT)
    Q_PROPERTY(QObject *cdl2D READ cdl2DChart CONSTANT)
    Q_PROPERTY(QObject *homBarb READ homBarbChart CONSTANT)
    Q_PROPERTY(QObject *cdlBarb READ cdlBarbChart CONSTANT)

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 图表天然 GUI 亲和；工作线程经 worker 的信号队列连接
    // 喂图）。量程 / 维度自读宪法 HfnlConfig 装配；跨通用边界照旧走结构体（Spec3DConfig 等由本类
    // 现填，Chart 层对型号零认知、只见数值）。
    explicit HfnlDevice(QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<HfnlWorker>(), HfnlConfig::accumDefault),
          net_(HfnlConfig::hostIPv4, HfnlConfig::hostPort, HfnlConfig::deviceIPv4, HfnlConfig::devicePort,
               HfnlConfig::deviceMAC,
               kPcapReadTimeout, kPcapKernelBufferBytes, log().poster()),
          homSurface_(HfnlConfig::homSpecDbin, HfnlConfig::homSpecFreq, HfnlConfig::plt3dValMax),
          cdlSurface_(HfnlConfig::cdlSpecDbin, HfnlConfig::cdlSpecFreq, HfnlConfig::plt3dValMax),
          hom3D_(Spec3DConfig{0, HfnlConfig::homSpecDbin, 0, HfnlConfig::homSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, log().poster()),
          cdl3D_(Spec3DConfig{0, HfnlConfig::cdlSpecDbin, 0, HfnlConfig::cdlSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, log().poster()),
          hom2D_{{HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist}, HfnlConfig::plt2dWsMin,
                 HfnlConfig::plt2dWsMax, DAQDeviceBase::kPlt2dCnrMin, DAQDeviceBase::kPlt2dCnrMax},
          cdl2D_{{HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist}, HfnlConfig::plt2dWsMin,
                 HfnlConfig::plt2dWsMax, DAQDeviceBase::kPlt2dCnrMin, DAQDeviceBase::kPlt2dCnrMax},
          homBarb_{{HfnlConfig::homSpecDbin, DAQDeviceBase::kBarbWindowSec, DAQDeviceBase::kBarbColumnSec,
                    HfnlConfig::homSpecDbin * HfnlConfig::homDBinDist}},
          cdlBarb_{{HfnlConfig::cdlSpecDbin, DAQDeviceBase::kBarbWindowSec, DAQDeviceBase::kBarbColumnSec,
                    HfnlConfig::cdlSpecDbin * HfnlConfig::cdlDBinDist}}
    {
        setObjectName(QStringLiteral("Hfnl")); // ASCII 标识：落盘会话目录名用
        // 连接按钮 → 本设备（**接线归设备不归界面**：界面重建多少次都不必重接）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &HfnlDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &HfnlDevice::close);

        // **接线**：worker 住工作线程、图表住主线程，故这些连接自动是队列连接。
        // 下行转型恒真——那只 worker 就是上面这一行造出来交给族层的。
        // **接收者一亡即自动断连**，故图表先于 worker 死也不出事（用信号的顺带好处）。
        auto &w = static_cast<HfnlWorker &>(*worker()); // 族层递原物，解引用归本处
        connect(&w, &HfnlWorker::homSpecReady, &homSurface_, &SurfaceChart::updateSpectrum);
        connect(&w, &HfnlWorker::homSpecReady, &hom3D_, &Spec3DChart::updateSpectrum);
        connect(&w, &HfnlWorker::cdlSpecReady, &cdlSurface_, &SurfaceChart::updateSpectrum);
        connect(&w, &HfnlWorker::cdlSpecReady, &cdl3D_, &Spec3DChart::updateSpectrum);
        connect(&w, &HfnlWorker::homWSReady, &hom2D_, &Wind2DChart::updateWS);
        connect(&w, &HfnlWorker::homCNRReady, &hom2D_, &Wind2DChart::updateCNR);
        connect(&w, &HfnlWorker::cdlWSReady, &cdl2D_, &Wind2DChart::updateWS);
        connect(&w, &HfnlWorker::cdlCNRReady, &cdl2D_, &Wind2DChart::updateCNR);
        connect(&w, &HfnlWorker::homProfileReady, &homBarb_, &WindBarbChart::appendColumn);
        connect(&w, &HfnlWorker::cdlProfileReady, &cdlBarb_, &WindBarbChart::appendColumn);

    }

    // **析构体里显式停机**（紧随 cancelTest），买的是**确定性**而不是防悬垂：worker 不持任何图表引用，信号连接在接收者
    // 析构时由 Qt 自动断开（connect / disconnect / emit 走同一把锁），不停也不悬垂；但线程先停，
    // 图表死的时候就一拍发射都不会有，拆机的正确性不必押在 Qt 的连接锁上。
    // （worker 本身的寿命不归本类管——族层以 shared_ptr 持有它，在停线程之后才析构。）
    ~HfnlDevice() override
    {
        cancelTest(); // 测试协程持本设备引用、还会往 worker 投帧：第一句先拆它
        stopWorker();
    }

    // 设备页的图表全借出（归本类值持有，寿命由本类声明序保证；设备页析构时摘还，无双删）。
    [[nodiscard]] QList<QQuickItem *> chartItems() override
    {
        return {homSurface_.item(), cdlSurface_.item(), hom3D_.item(), cdl3D_.item(), hom2D_.item(), cdl2D_.item(), homBarb_.item(), cdlBarb_.item()};
    }
    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/HfnlCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] int accumMin() const noexcept override { return HfnlConfig::accumMin; }
    [[nodiscard]] int accumMax() const noexcept override { return HfnlConfig::accumMax; }
    // 三个写口是族层的（assign*，返"变了没"）；信号名归本类，故各一行转发（Q_OBJECT 不能模板化）。
    void setSave(const bool v) { if (assignSave(v)) Q_EMIT saveChanged(); }
    void setSaveDir(const QUrl &folder) { if (assignSaveDir(folder)) Q_EMIT saveDirChanged(); }
    void setAccum(const int v) { if (assignAccum(v)) Q_EMIT accumChanged(); }
    [[nodiscard]] QObject *homSurfaceChart() { return &homSurface_; }
    [[nodiscard]] QObject *hom3DChart() { return &hom3D_; }
    [[nodiscard]] QObject *cdlSurfaceChart() { return &cdlSurface_; }
    [[nodiscard]] QObject *cdl3DChart() { return &cdl3D_; }
    [[nodiscard]] QObject *hom2DChart() { return &hom2D_; }
    [[nodiscard]] QObject *cdl2DChart() { return &cdl2D_; }
    [[nodiscard]] QObject *homBarbChart() { return &homBarb_; }
    [[nodiscard]] QObject *cdlBarbChart() { return &cdlBarb_; }

Q_SIGNALS:
    void saveChanged();
    void saveDirChanged();
    void accumChanged();

public:
    // 族口 prepare：本卡无事可做——累积时间随 acquire 进斗（按设计编进启动命令，卡尚未实现）。
    [[nodiscard]] bool prepare(int /*accumSec*/, const std::shared_ptr<const DeviceLock> & /*lock*/) override
    {
        return true;
    }

    // **本卡没有参数下发口**：参数下行协议目前未知，真码逆向出来之前不开这口，也不留半截接线
    // （`0xAA + 命令字 + 大端 quint16` 那套是**国耀卡的**报文格式，别抄过来）。
    // **别把两件事混为一谈**：累积时间（accumSec）该走的是**启动命令**而不是参数下发——它是
    // "启动这次采集"的参数，本该编进 buildStart，只是目前卡未实现（见 HfnlRunSide 的 accumSec_ 注）。

private:
    // 采集卡族口之一（NVI 可变点）：照累积时间造一只斗。累积时间由调用方给定。
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeAcqCollector(int accumSec) override
    {
        return std::make_shared<HfnlCollector>(accumSec);
    }

// **动作对 QML 公开**：那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public Q_SLOTS:
    // 采集测试的两个按钮：落点在族层（startTest / stopTest），本类只把它们摆上 QML 的台面。
    void onTestStart() { startTest(); }
    void onTestStop() { stopTest(); }

private:
    // ── 本官邸自述：显示名 / 副标题 / 两块分区 ──
    [[nodiscard]] QString displayName() const override { return QStringLiteral("国实采集卡"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("网口 · HOM / CDL"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/HfnlConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/HfnlControl.qml"));
    }

    // ── 数据汇（值成员，GUI 线程内构造 → GUI 亲和；worker 的信号经队列连接喂到这里）──
    SurfaceChart homSurface_, cdlSurface_;
    Spec3DChart hom3D_;
    Spec3DChart cdl3D_;
    Wind2DChart hom2D_;
    Wind2DChart cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;

    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
};
