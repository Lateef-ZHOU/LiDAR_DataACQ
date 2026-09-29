#pragma once
#include <optional>
#include <QDateTime>
#include <QDir>
#include <QPointer>
#include "AppConfig.h"                             // 网络连接默认值
#include "Device/Acq/AcqSaver.h"                   // sessionDir（会话目录名由调用侧算好交 consume）
#include "Device/DeviceBase/DeviceCoro.h"          // DeviceCoro / LockRequest / HeldLock / RunAwaiter
#include "Device/DeviceBase/PcapNetworkCard.h"     // 设备连接表单
#include "Params/ParamForLineEdit.h"
#include <memory>
#include <QString>
#include "Device/DeviceBase/PcapHandle.h" // 连接机制 PcapHandle
#include "Device/DAQDevice.h"             // 采集卡族两层（族基 DAQDeviceBase + 族层 DAQDevice）
#include "Device/hfnlDAQ/HfnlRunSide.h" // 运行侧：常量 + 收集器 + 规格
#include <functional>
#include "Device/hfnlDAQ/HfnlWorker.h" // 本卡的 [工作线程] 帧处理逻辑 HfnlWorker
#include "Wind2DChart.h"   // 2D 风速 | CNR
#include "VTK3DBase.h"     // 3D 功率谱
#include "WindBarbChart.h" // 风羽图

// ============================================================
// HfnlDevice.h — 国实采集卡型号夹的**官邸**（收集器连同采集参数住 HfnlRunSide.h，帧处理住
// HfnlWorker.h，分家理由见那边文件头注）。
// 本文件独担重依赖：官邸值持有六路数据汇（3D ×2 / 2D ×2 / 风羽 ×2），运行侧那一簇遂不必背这份重量。
// ============================================================

// ============================================================
// HfnlDevice — 国实采集卡设备子类：子夹最高长官。**本类做三件事**（前两件是一路上迁剩下的，
// 第三件 2026-09-14 从设备页搬来）：
//   ① **拥有六路数据汇，并把本卡的 worker 接上它们**（2026-09-12 由退场的 HfnlProcessor 拆出）：
//      图表同设备共寿命、断线重连都在；挂载归设备页（经本类出借 widget）。**线程与 worker 都不归
//      这儿管**——worker 在构造期交给族层 `DAQDevice` 持有、跑在它的线程上，本类只在构造体里把
//      worker 的信号接到自家图表；
//   ② 填族口唯一的可变点 `makeAcqCollector`：照累积时间造一只斗。**累积时间随族口
//      `acquire(sec)` 下单走**（2026-09-11 起官邸不再存它）——卡累积这么久再吐一张谱；
//      **功能预留**，它本该编进启动命令，目前卡未实现，故眼下只用来算看门狗时限。
//      （本卡的**参数下行**口已于 2026-09-06 整对删除，那是另一件事，理由见其原址的删除注。）
//   ③ **设备页**（2026-09-14 立、2026-09-21 整页 QML）：`chartItems()` 借出六张图、`chartsQml()` 交绘图区那份 QML；族层要的两块分区
//      （设备连接、设备控制）现做现交，交出即归设备页。采集测试协程与它的参数随之住这里，按钮接本类的槽。
//      **没有参数下发按钮**：本卡的累积时长按设计编进启动命令（buildStart），不走单独下发；卡目前还没实现
//      这项功能（见 HfnlCollector 注），届时改启动命令即可，界面不变。
// 注：族根别名 PcapDevice 已退役——模板层按**型号收集器**参数化后，族基的收集器型是族级的，
// 值持有即切片，故 run 不可能经族基启动。编排层改持**族基**引用，型号知识不外泄。
// ============================================================
class HfnlDevice final : public DAQDevice<PcapHandle, HfnlCollector>
{
    Q_OBJECT
    // ── QML 面（2026-09-21）：连接参数 / 采集参数 / 六张图交给自己那三份 .qml ──
    // 一律 Q_PROPERTY 不用 Q_INVOKABLE 读口：QML 对"属性读回的 QObject*"默认 CppOwnership。
    // ⚙已摊平（2026-09-29）：勾选族的参数对象删除。**值留 C++**——它是一项**设置**
    // （配好了再按「开始」），按「页面重建后该不该还在 → 该」的判据就住这儿，
    // 而且与 saveDir 是同一件事的两个字段，分居两处迟早对不上。
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    Q_PROPERTY(QObject *net READ netCard CONSTANT)
    // ⚙已摊平（2026-09-29）：普通属性 + 一对 CONSTANT 边界，界面用 qml/IntField.qml。
    // 校验归 IntValidator，两边都不写判断；日志归写口（QML 不必认识"日志"这回事）。
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY durationChanged)
    Q_PROPERTY(int durationMin READ durationMin CONSTANT)
    Q_PROPERTY(int durationMax READ durationMax CONSTANT)
    Q_PROPERTY(QString saveDir READ saveDir WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QObject *hom3D READ hom3DChart CONSTANT)
    Q_PROPERTY(QObject *cdl3D READ cdl3DChart CONSTANT)
    Q_PROPERTY(QObject *hom2D READ hom2DChart CONSTANT)
    Q_PROPERTY(QObject *cdl2D READ cdl2DChart CONSTANT)
    Q_PROPERTY(QObject *homBarb READ homBarbChart CONSTANT)
    Q_PROPERTY(QObject *cdlBarb READ cdlBarbChart CONSTANT)

public:
    // 图表与设备同生（**GUI 线程构造** ⇒ 图表天然 GUI 亲和；工作线程经 worker 的信号队列连接
    // 喂图）。量程 / 维度自读宪法 HfnlConfig 装配；跨通用边界照旧走结构体（VTK3DConfig 等由本类
    // 现填，ChartWidget 层对型号零认知、只见数值）。
    explicit HfnlDevice(QObject *parent = nullptr)
        : DAQDevice(parent, std::make_shared<HfnlWorker>()),
          net_(IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::hostIPv4), AppConfig::DAQNetwork::hostPort,
               IPv4ParamForLineEdit::parse(AppConfig::DAQNetwork::deviceIPv4), AppConfig::DAQNetwork::devicePort,
               MACParamForLineEdit::parse(AppConfig::DAQNetwork::deviceMAC),
               AppConfig::DAQNetwork::readTimeout, AppConfig::DAQNetwork::kernelBufferBytes, log().poster()),
          hom3D_(VTK3DConfig{0, HfnlConfig::homSpecDbin, 0, HfnlConfig::homSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, log().poster()),
          cdl3D_(VTK3DConfig{0, HfnlConfig::cdlSpecDbin, 0, HfnlConfig::cdlSpecFreq,
                             HfnlConfig::plt3dValMin, HfnlConfig::plt3dValMax}, log().poster()),
          hom2D_{{HfnlConfig::homSpecDbin, HfnlConfig::homDBinDist}, HfnlConfig::plt2dWsMin,
                 HfnlConfig::plt2dWsMax, HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax},
          cdl2D_{{HfnlConfig::cdlSpecDbin, HfnlConfig::cdlDBinDist}, HfnlConfig::plt2dWsMin,
                 HfnlConfig::plt2dWsMax, HfnlConfig::plt2dCnrMin, HfnlConfig::plt2dCnrMax},
          homBarb_{{HfnlConfig::homSpecDbin, HfnlConfig::barbMaxColumns}},
          cdlBarb_{{HfnlConfig::cdlSpecDbin, HfnlConfig::barbMaxColumns}}
    {
        // 连接按钮 → 本设备（**接线归设备不归界面**：两张皮都得有，放构造体才不漏）。
        connect(&net_, &PcapNetworkCard::connectRequested, this, &HfnlDevice::open);
        connect(&net_, &PcapNetworkCard::disconnectRequested, this, &HfnlDevice::close);

        // **接线**：worker 住工作线程、图表住主线程，故这些连接自动是队列连接。
        // 下行转型恒真——那只 worker 就是上面这一行造出来交给族层的。
        // **接收者一亡即自动断连**，故图表先于 worker 死也不出事（那正是改信号的顺带好处）。
        auto &w = static_cast<HfnlWorker &>(*worker()); // 族层递原物，解引用归本处
        connect(&w, &HfnlWorker::homSpecReady, &hom3D_, &VTK3DBase::updateSpectrum);
        connect(&w, &HfnlWorker::cdlSpecReady, &cdl3D_, &VTK3DBase::updateSpectrum);
        connect(&w, &HfnlWorker::homWSReady, &hom2D_, &Wind2DChart::updateWS);
        connect(&w, &HfnlWorker::homCNRReady, &hom2D_, &Wind2DChart::updateCNR);
        connect(&w, &HfnlWorker::cdlWSReady, &cdl2D_, &Wind2DChart::updateWS);
        connect(&w, &HfnlWorker::cdlCNRReady, &cdl2D_, &Wind2DChart::updateCNR);
        connect(&w, &HfnlWorker::homProfileReady, &homBarb_, &WindBarbChart::appendColumn);
        connect(&w, &HfnlWorker::cdlProfileReady, &cdlBarb_, &WindBarbChart::appendColumn);

    }

    // **第一句停机**。注意它买的东西已经变了（2026-09-12 worker 改发信号之后）：
    // 不再是"防悬垂"——worker 已经不持任何图表引用，而信号连接在接收者析构时由 Qt 自动
    // 断开（connect / disconnect / emit 都走同一把锁）。它买的是**确定性**：线程先停，图表死的
    // 时候就一拍发射都不会有，于是不必把拆机的正确性厕在 Qt 的连接锁上。
    // （worker 本身的寿命不归本类管——族层以 shared_ptr 持有它，在停线程之后才析构。）
    ~HfnlDevice() override { stopWorker(); }

    // 设备页的图表：六张全借出（归本类值持有，寿命由本类声明序保证；设备页析构时摘还，无双删）。
    [[nodiscard]] QList<QQuickItem *> chartItems() override
    {
        return {hom3D_.item(), cdl3D_.item(), hom2D_.item(), cdl2D_.item(), homBarb_.item(), cdlBarb_.item()};
    }
    [[nodiscard]] QUrl chartsQml() override { return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/HfnlCharts.qml")); }

    // ── QML 的读口 ──
    [[nodiscard]] QObject *netCard() { return &net_; }
    [[nodiscard]] int duration() const noexcept { return duration_; }
    [[nodiscard]] static int durationMin() noexcept { return HfnlConfig::durationMin; }
    [[nodiscard]] static int durationMax() noexcept { return HfnlConfig::durationMax; }
    void setDuration(const int v)
    {
        if (v == duration_)
            return;
        duration_ = v;
        log().post(QStringLiteral("累积时长（s）：") + QString::number(v));
        emit durationChanged();
    }
    [[nodiscard]] bool save() const noexcept { return save_; }
    // 写口记日志（同其余摊平口）：记在这儿才漏不掉。
    void setSave(const bool v)
    {
        if (v == save_) return;
        save_ = v;
        emit saveChanged();
        log().post(QStringLiteral("保存数据：") + (v ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
    }
    [[nodiscard]] QObject *hom3DChart() { return &hom3D_; }
    [[nodiscard]] QObject *cdl3DChart() { return &cdl3D_; }
    [[nodiscard]] QObject *hom2DChart() { return &hom2D_; }
    [[nodiscard]] QObject *cdl2DChart() { return &cdl2D_; }
    [[nodiscard]] QObject *homBarbChart() { return &homBarb_; }
    [[nodiscard]] QObject *cdlBarbChart() { return &cdlBarb_; }

    // 落盘根目录：从前是 DirectoryPicker 那个控件自己存着，如今存在官邸身上（同连接参数的理由：
    // 页面可以重建一百次，选好的目录不该跟着没）。
    [[nodiscard]] QString saveDir() const { return saveDir_; }
    void setSaveDir(const QString &dir)
    {
        if (saveDir_ == dir)
            return;
        saveDir_ = dir;
        emit saveDirChanged();
    }

signals:
    void saveChanged();
    void durationChanged();
    void saveDirChanged();

public:

    // （**`setDurationSec` 与 `durationSec_` 于 2026-09-11 一并退役**：累积时间是 per-run 参数，
    //  从前却存在 per-device 的官邸上，三处 UI 都得"先设后启"——没有任何东西强制那个顺序，谁漏
    //  设一次就静默沿用上一轮的值。如今它随族口 `acquire(sec)` 下单走，一步到位，顺序无从错。
    //  这是五十四裁"参数归斗、产物归斗、别存在设备上"那条线在本字段上的收尾。）

    // 族口 prepare：本卡无事可做——累积时长随 acquire 进斗（按设计编进启动命令，卡尚未实现）。
    [[nodiscard]] bool prepare(int /*accumSec*/, const std::shared_ptr<const DeviceLock> & /*lock*/) override
    {
        return true;
    }

    // **[2026-09-06] 参数下发口 sendParams / buildParams 整对删除**：那套 `0xAA + 命令字 +
    // 大端 quint16` 是**国耀卡的**报文格式，误抄进本卡是错误的遗留（用户裁定）。
    // **本卡的参数下行协议目前未知**：真码逆向出来之前不重开这口，也不留半截接线（增益 / 最大
    // 值 / 累积时长的 UI 参数页随之删除）。
    // **注意别把两件事混为一谈**：曝光时长（durationSec）该走的是**启动命令**而不是参数下发
    // ——它是"启动这次采集"的参数，本该编进 buildStart，只是目前卡未实现（见 HfnlRunSide 的
    // durationSec_ 注）。删掉的是那条假的参数通路，不是曝光这个功能。

private:
    // 采集卡族口之一（NVI 可变点）：照累积时间造一只斗。累积时间由调用方给定（2026-09-13 起族口收
    // int，"没人指定就用宪法默认值"那一支随 optional 一并删除——全部真实调用点本就给值）。
    // （原先还有一个公开的 `makeCollector(int)`，与本口只差一层转发且**零外部调用者**，
    //  2026-09-11 折叠进来——同国耀卡那处的判例。将来写多卡 UI 时若真有型号专属路径要直呼，
    //  再加回来即可，眼下不留半截接线。）
    [[nodiscard]] std::shared_ptr<HfnlCollector> makeAcqCollector(int accumSec) override
    {
        return std::make_shared<HfnlCollector>(accumSec);
    }

// **动作对 QML 公开**（2026-09-21）：本页已迁 QML，那两份 .qml 直接按名调这些槽
// （按名绑定的耦合关在型号夹内部——QML 与官邸同作者、同目录、一起改）。
public slots:
    // 采集测试的两个按钮。同一时刻只跑一个测试；与编排的互斥由设备锁天然保证，UI 不做门控。
    void onTestStart()
    {
        if (testCoro_ && !testCoro_->done())
        {
            log().post(QStringLiteral("测试正在进行中"));
            return;
        }
        std::optional<QString> saveRoot; // 空 = 不落盘
        if (save_)
            saveRoot = saveDir_;
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        // 锁请求交给准备模块（promise 的构造函数）：本卡只占自己这一台。
        testCoro_.reset(new DeviceCoro(
            runTestCoro(LockRequest{QStringLiteral("设备控制"), {*this}}, duration_, std::move(saveRoot))));
    }
    void onTestStop()
    {
        testCoro_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        log().post(QStringLiteral("测试已停止"));
    }

private:
    // ── 本官邸那三份 .qml（2026-09-21 迁 QML）──────────────────────────────────────
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/HfnlConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/HfnlControl.qml"));
    }


    // 采集测试协程（只占本卡的锁）：循环采集直到停止。测试没有云台：朝向传空、同步位恒假，触发不了风廓线反演。
    DeviceCoro runTestCoro(LockRequest, const int durationSec, const std::optional<QString> saveRoot)
    {
        // 试锁已由**准备模块**（promise 的构造函数）在本行之前做完；这里只取那枚令牌——
        // consume 要出示令牌，故留住
        const auto lock = co_await HeldLock{};
        if (!lock)
        {
            log().post(QStringLiteral("设备已被占用或未连接"));
            co_return false;
        }
        if (!prepare(durationSec, lock)) // 族口：本卡无事可做，照调——测试与编排走同一条路
        {
            log().post(QStringLiteral("采集卡准备失败"));
            co_return false;
        }
        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            log().post(QString("开始采集（%1 秒）%2")
                           .arg(durationSec)
                           .arg(saveRoot ? QStringLiteral("，落盘到 ") + QDir::toNativeSeparators(*saveRoot)
                                         : QStringLiteral("，不落盘")));
            const auto framed = co_await RunAwaiter{lock, *this, acquire(durationSec)};
            if (framed.empty())
            {
                log().post(QStringLiteral("采集失败 / 设备断开 / 已取消"));
                co_return false;
            }
            consume(lock, framed[0].collector, std::nullopt, saveRoot,
                    AcqSaver::sessionDir(sessionTime, objectName() + QStringLiteral("Test")), /*sync=*/false);
        }
    }

    // ── 六路数据汇（值成员，GUI 线程内构造 → GUI 亲和；worker 的信号经队列连接喂到这里）──
    VTK3DBase hom3D_;
    VTK3DBase cdl3D_;
    Wind2DChart hom2D_;
    Wind2DChart cdl2D_;
    WindBarbChart homBarb_;
    WindBarbChart cdlBarb_;

    // ── 设备控制的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    int duration_ = HfnlConfig::durationDefault; // ⚙已摊平
    // 连接参数：**归设备不归页面**（设备页可以重建，选好的网卡与 IP 不该跟着没）。接线在构造体。
    PcapNetworkCard net_;
    bool save_ = false; // 落盘开关（与 saveDir_ 同属「落盘设置」）
    QString saveDir_ = QDir::currentPath(); // 落盘根目录（归本设备，不归页面——见 setSaveDir 旁注）

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return，此时本类其余成员与各基类都还活着。
    std::unique_ptr<DeviceCoro> testCoro_;
};
