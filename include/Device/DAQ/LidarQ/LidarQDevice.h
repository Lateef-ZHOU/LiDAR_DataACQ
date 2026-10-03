#pragma once
#include <memory>
#include <optional>
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QString>
#include <QUrl>

#include "Device/DAQ/AcqSaver.h"               // sessionDir（会话目录名由调用侧算好交 consume）
#include "Device/DAQ/DAQDevice.h"                  // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/Base/DeviceCoro.h"      // DeviceCoro / LockRequest / HeldLock / RunAwaiter
#include "Device/Handle/PcapHandle.h"      // 连接机制 PcapHandle
#include "Device/Handle/PcapNetworkCard.h" // 设备连接表单
#include "Device/DAQ/LidarQ/LidarQRunSide.h"    // 运行侧：帧头布局 + 规格预设 + 收集器
#include "Device/DAQ/LidarQ/LidarQWorker.h"     // 本卡的 [工作线程] 帧处理逻辑 LidarQWorker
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
//      （设备连接、设备控制）交各自的 .qml。采集测试协程与它的设置住这里。累积时间两处会发：
//      "下发累积时间"按钮（空闲时单独发一次，验锁）；测试协程拿到锁之后、进入采集循环之前再发一次。
// ============================================================
class LidarQDevice final : public DAQDevice<PcapHandle, LidarQCollector>
{
    Q_OBJECT
    // ── QML 面：连接参数 / 采集设置 / 三张图交给自己那三份 .qml ──
    // **设置类的值住 C++**（落盘开关、落盘目录、累积时间）：它们是配好了再按「开始」的设置，按
    // 「页面重建后该不该还在 → 该」的判据就住这儿；落盘开关与 saveDir 是同一件事的两个字段，
    // 分居两处迟早对不上。
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    // 累积时间：普通属性 + 一对 CONSTANT 边界，界面用 IntField.qml。
    // 校验归 IntValidator，两边都不写判断；日志归写口（QML 不必认识"日志"这回事）。
    Q_PROPERTY(int accumSec READ accumSec WRITE setAccumSec NOTIFY accumSecChanged)
    Q_PROPERTY(int accumSecMin READ accumMin CONSTANT)
    Q_PROPERTY(int accumSecMax READ accumMax CONSTANT)
    // 落盘目录：界面只经「选文件夹」对话框写它（路径不手敲），故跨界面的类型是 url——对话框交出来的
    // 就是 url；saveDirText 是给界面显示的本机写法。C++ 这头持的是 QDir：它是「一个目录」，不是
    // 「一串字」（用户定：字符串只保证自己是字符串，不保证是路径）。
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)
    Q_PROPERTY(QObject *spec3D READ spec3DChart CONSTANT)
    Q_PROPERTY(QObject *wind2D READ wind2DChart CONSTANT)
    Q_PROPERTY(QObject *barb READ barbChart CONSTANT)

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 天然 GUI 亲和）。量程 / 维度自 geo 与常量店现算
    // ——**两张卡的量程不同，故不能是编译期常量表**，这正是 LidarQGeometry 走构造期参数的兑现处。
    LidarQDevice(const LidarQGeometry &geo, QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<LidarQWorker>(geo)), geo_(geo),
          net_(LidarQConfig::HostIPv4, LidarQConfig::HostPort, LidarQConfig::DeviceIPv4, LidarQConfig::DevicePort,
               LidarQConfig::DeviceMAC, // 占位值，待接机核实（见常量店）
               kPcapReadTimeout, kPcapKernelBufferBytes, log().poster()),
          spec3D_(Spec3DConfig{0, geo.row, 0, geo.col,
                              LidarQConfig::Plt3dValMin, LidarQConfig::Plt3dValMax}, log().poster()),
          wind2D_{{geo.row, LidarQConfig::DBinDist},
                  -static_cast<int>(geo.wsAbsMax()), static_cast<int>(geo.wsAbsMax()),
                  LidarQConfig::Plt2dCnrMin, LidarQConfig::Plt2dCnrMax},
          barb_{{geo.row, LidarQConfig::BarbMaxColumns}}
    {
        setObjectName(QStringLiteral("LidarQ%1").arg(geo.row)); // ASCII 标识（LidarQ450 / LidarQ640）：落盘会话目录名用
        // 连接按钮 → 本设备（**接线归设备不归界面**：界面重建多少次都不必重接）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &LidarQDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &LidarQDevice::close);

        // 接线（形制与理由全文见 HfnlDevice 的同位注）。
        auto &w = static_cast<LidarQWorker &>(*worker());
        connect(&w, &LidarQWorker::specReady, &spec3D_, &Spec3DChart::updateSpectrum);
        connect(&w, &LidarQWorker::wsReady, &wind2D_, &Wind2DChart::updateWS);
        connect(&w, &LidarQWorker::cnrReady, &wind2D_, &Wind2DChart::updateCNR);
        connect(&w, &LidarQWorker::profileReady, &barb_, &WindBarbChart::appendColumn);

    }

    // **第一句停机**：买的是确定性而不是防悬垂（理由全文见 HfnlDevice 的同位注）。
    ~LidarQDevice() override { stopWorker(); }

    // 设备页的图表：三张全借出（归本类值持有；设备页析构时摘还，无双删）。
    [[nodiscard]] QList<QQuickItem *> chartItems() override
    {
        return {spec3D_.item(), wind2D_.item(), barb_.item()};
    }
    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/LidarQCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] int accumSec() const noexcept { return accumSec_; }
    [[nodiscard]] int accumMin() const noexcept override { return LidarQConfig::AccumSecMin; }
    [[nodiscard]] int accumMax() const noexcept override { return LidarQConfig::AccumSecMax; }
    void setAccumSec(const int v)
    {
        if (v == accumSec_)
            return;
        accumSec_ = v;
        log().post(QStringLiteral("累积时间（s）：") + QString::number(v));
        Q_EMIT accumSecChanged();
    }
    [[nodiscard]] bool save() const noexcept { return save_; }
    // 写口记日志：记在这儿才漏不掉。
    void setSave(const bool v)
    {
        if (v == save_) return;
        save_ = v;
        Q_EMIT saveChanged();
        log().post(QStringLiteral("保存数据：") + (v ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
    }
    [[nodiscard]] QObject *spec3DChart() { return &spec3D_; }
    [[nodiscard]] QObject *wind2DChart() { return &wind2D_; }
    [[nodiscard]] QObject *barbChart() { return &barb_; }

    // 落盘根目录：归官邸（页面可以重建一百次，选好的目录不该跟着没）。
    [[nodiscard]] QUrl saveDirUrl() const { return QUrl::fromLocalFile(saveDir_.absolutePath()); }
    [[nodiscard]] QString saveDirText() const { return QDir::toNativeSeparators(saveDir_.absolutePath()); }
    void setSaveDir(const QUrl &folder)
    {
        if (!folder.isLocalFile())
        {
            log().post(QStringLiteral("选中的不是本机目录，保存目录未改"));
            return;
        }
        const QDir dir(folder.toLocalFile());
        if (dir == saveDir_)
            return;
        saveDir_ = dir;
        Q_EMIT saveDirChanged();
    }

Q_SIGNALS:
    void saveChanged();
    void accumSecChanged();
    void saveDirChanged();

public:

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

    // 族口 prepare：拿到锁之后发一次累积时间（本卡忽略 acquire 带下来的值）。报文只装得下 quint16，越界不发、交 false。
    [[nodiscard]] bool prepare(const int accumSec, const std::shared_ptr<const DeviceLock> &lock) override
    {
        if (accumSec < LidarQConfig::AccumSecMin || accumSec > LidarQConfig::AccumSecMax)
            return false;
        return sendParams(LidarQConfig::CmdAccumulationTime, static_cast<quint16>(accumSec), lock);
    }

private:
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
        const int sec = accumSec_;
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
        std::optional<QDir> saveRoot; // 空 = 不落盘
        if (save_)
            saveRoot = saveDir_;
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        // 锁请求交给准备模块（promise 的构造函数）：本卡只占自己这一台。
        testCoro_.reset(new DeviceCoro(
            runTestCoro(LockRequest{QStringLiteral("设备控制"), {*this}}, accumSec_, std::move(saveRoot))));
    }
    void onTestStop()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 先摇铃让协程体面收尾（空槽 no-op）
        log().post(QStringLiteral("测试已停止"));
    }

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

    // 采集测试协程（只占本卡的锁）：循环采集直到停止。测试没有云台：朝向传空、同步位恒假，触发不了风廓线反演。
    DeviceCoro runTestCoro(LockRequest, const int accumSec, const std::optional<QDir> saveRoot)
    {
        // 试锁已由**准备模块**（promise 的构造函数）在本行之前做完；这里只取那枚令牌——
        // sendParams 与 consume 都要出示令牌，故留住
        const auto lock = co_await HeldLock{};
        if (!lock)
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
                           .arg(saveRoot ? QStringLiteral("，落盘到 ") + QDir::toNativeSeparators(saveRoot->absolutePath())
                                         : QStringLiteral("，不落盘")));
            const auto framed = co_await RunAwaiter{lock, *this, acquire(accumSec)};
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
    Spec3DChart spec3D_;
    Wind2DChart wind2D_;
    WindBarbChart barb_;

    // ── 设备控制的设置（值由本类保管，界面读写属性）──
    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
    int accumSec_ = LidarQConfig::AccumSecDefault; // 累积时间（s）：测试采集与"下发累积时间"按钮共用
    bool save_ = false; // 落盘开关（与 saveDir_ 同属「落盘设置」）
    QDir saveDir_ = QDir::current(); // 落盘根目录（归本设备，不归页面）

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return，此时本类其余成员与各基类都还活着。
    std::unique_ptr<DeviceCoro> testCoro_;
};
