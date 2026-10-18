#pragma once
#include <chrono>
#include <memory>
#include <optional>
#include <utility>
#include <QDateTime>
#include <QDir>
#include <QMetaObject>
#include <QString>
#include <QThread>
#include <QUrl>
#include <QVariantMap>

#include "Algorithm/Geometry/GimbalModel.h"                // WorldModel（本次采集朝向）
#include "Device/DAQ/DAQCollector.h"          // 采集帧与不可变消费上下文
#include "Device/DAQ/DAQWorker.h"             // 族级帧处理契约（兼投递锚点）
#include "Device/DAQ/AcqSaver.h"              // sessionDir（测试采集的会话目录名）
#include "Device/Base/DeviceCoro.h"           // DeviceCoro / LockRequest / HeldLock / RunAwaiter（测试采集协程）
#include "Device/Base/DeviceBase.h" // DeviceBase / Device<H,C>
#include "Device/Base/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike

// 采集卡族接口供任务多选组合；模板实现持具体 Collector、worker 和测试采集设置。
// begin 是唯一的族基到型号验型边界；成功帧由主线程触发 onConsume，独立于协程是否仍等待。
class DAQDeviceBase
{
public:
    // 本族的收集器基（`RunAwaiter<DAQDeviceBase>` 由此取账本的元素型——族基是非模板类，
    // 故这条别名就是等待器"存得下"的全部依据）。
    using CollectorBase = DAQCollector;

    // ── pcap 读取政策：**族级常量** ────────
    // 住族基而不是型号宪法：这两个数由**本族的流量形状**决定——帧是成批爆发的，
    // 一帧上百个包、二三十万字节（各卡的帧常量见各自的 RunSide），且**判齐后整帧才有意义**，丢一个包
    // 整帧作废。与云台族恰好相反的取舍：**可以慢，不能丢**。
    //
    //   · **100 ms 唤醒**：成批交付正合适，本族的时间戳按帧算、不按包算，批量无害。
    //     （实际上多半是 mintocopy 先到——16 KB 在线速下瞬间攒满，这个数很少真用上。）
    //   · **4 MB 缓冲**：十帧以上的余量。**真约束是爆发**：一帧线速打出，硬下限是一帧。
    //
    // 100 ms 是长期实跑过的值，缓冲比当时的 1 MB 更宽——用户据此认为本族无需再验。
    static constexpr std::chrono::milliseconds kPcapReadTimeout{100};
    static constexpr int kPcapKernelBufferBytes = 4 * 1024 * 1024;

    // ── 绘图显示范围里**与型号无关**的几条：族级常量 ────────
    // CNR ±25 dB 是物理范围，不随卡变。风羽图横轴恒是最近 24 小时（设计窗，图里按它定界）；一列 = 一次风廓线反演 =
    // 一轮波束，名义 20 s 一列（用户定的平均值；轮时长随停稳等待 / 累积时间变）——环长由图按 1.1 × 窗 ÷ 列距算
    // （QuickChartItem::kRingOverWindow），比名义快时窗的最左侧露空、慢时环里比窗更老的列看不到。
    static constexpr int kPlt2dCnrMin = -25;
    static constexpr int kPlt2dCnrMax = 25;
    static constexpr double kBarbWindowSec = 24.0 * 3600.0; // 风羽图的设计时间窗（秒）
    static constexpr double kBarbColumnSec = 20.0;          // 风羽图的名义列距（秒）

    // 小规格表交 QML 装配；设备不拥有图表或显示缓存。
    static QVariantMap chartSpecification(int rows, int columns, double spacing,
                                          int windMin, int windMax, double powerMax)
    {
        return {{"rows", rows}, {"columns", columns}, {"gateSpacing", spacing},
                {"windMin", windMin}, {"windMax", windMax}, {"powerMax", powerMax},
                {"cnrMin", kPlt2dCnrMin}, {"cnrMax", kPlt2dCnrMax},
                {"barbWindow", kBarbWindowSec}, {"barbColumn", kBarbColumnSec}};
    }


    // 交出 DeviceBase 面（族模板层一行实现）。**旁挂形制的必需口**，理由见 GMBDeviceBase。
    [[nodiscard]] virtual DeviceBase &device() noexcept = 0;

    // 在启动前交齐采集参数与消费上下文；只造原型，不发送命令。
    [[nodiscard]] virtual std::shared_ptr<const DAQCollector> acquire(int accumSec, DAQContext context) = 0;

    // 准备：**拿到锁之后、进入采集循环之前调一次**，把本次的累积时间落到卡上。
    // 为什么是族口：编排层只认族，而国耀卡的累积时间只能经型号直发口下发——不立这一口，任务里那个值对
    // 国耀卡静默无效。
    // 两张卡都填得出（族级验收条件）：
    //   · 国实卡 —— 无事可做，交 true；累积时间随 acquire 进收集器，目前仅用于看门狗，尚未编码进启动命令；
    //   · 国耀卡 —— 验锁下发参数报文；发不出去（被别人锁着 / 未连接 / 值超出报文范围）交 false。
    // 返 false = 没准备好，调用方放弃本次采集。
    [[nodiscard]] virtual bool prepare(int accumSec, const std::shared_ptr<const DeviceLock> &lock) = 0;

    // 累积时间的合法范围（s）：卡的协议 / 宪法事实，各官邸交。任务页把已登记各卡的范围取交集当输入框上下限——
    // 任务的累积时间要下发给每张勾选的卡，谁都不能越界。
    [[nodiscard]] virtual int accumMin() const noexcept = 0;
    [[nodiscard]] virtual int accumMax() const noexcept = 0;

    // 启动一只本族的斗（等待器在挂起成立后调）。返 false = 设备不收。形制与 GMBDeviceBase
    // 逐条对仗，理由见那边。
    [[nodiscard]] virtual bool begin(const std::shared_ptr<const DAQCollector> &proto,
                                     DoneFn<DAQCollector> done,
                                     const std::shared_ptr<const DeviceLock> &lock) = 0;

    // 停机 / 撤单：与 begin 同一笔账，形制逐条对仗 GMBDeviceBase::stop（见那边）。
    virtual void stop(const std::shared_ptr<const DeviceLock> &lock) = 0;


protected:
    DAQDeviceBase() = default;
    ~DAQDeviceBase() = default; // 非虚 + protected：本类从不拥有对象，理由同 GMBDeviceBase
};

// 同一具体 Collector 类型贯穿启动、运行、重试和处理器。
template <HandleLike HandleT, DAQCollectorLike CollectorT>
class DAQDevice : public Device<HandleT, CollectorT>, public DAQDeviceBase
{
protected:
    using Base = Device<HandleT, CollectorT>;

    explicit DAQDevice(QObject *parent, std::shared_ptr<DAQWorker<CollectorT>> worker, const int accumDefault)
        : Base(parent), sink_(std::move(worker)), accum_(accumDefault)
    {
        static_assert(DeviceLifecycleLayer<DAQDevice>);
        sink_->moveToThread(&worker_);
        worker_.start(); // QThread::run 的默认体就是 exec()，正是我们要的事件循环
    }

protected:
    // 出借给官邸接线用：**递原物，不代客解引用**（铁律）——判空、`.get()`、下行转型全归使用端。
    // 官邸那次下行转型恒真：这只 worker 就是它自己造出来交上来的。
    // 官邸**不必再存一份**：它只在构造体里用一次（接线），存下来就是个之后没人读的成员。
    [[nodiscard]] const std::shared_ptr<DAQWorker<CollectorT>> &worker() const noexcept
    {
        return sink_;
    }

public:

    // 构造失败时末端析构不会执行；此处只兜底退出独立 worker，不触发设备业务回调。
    ~DAQDevice() override { stopWorker(); }

    void PreDestruction() noexcept override
    {
        cancelTest();
        Base::PreDestruction();
    }

protected:
    [[nodiscard]] bool stopForDestruction() noexcept
    {
        if (!Base::stopForDestruction())
            return false;
        stopWorker();
        return true;
    }

private:
    void stopWorker() noexcept
    {
        if (QThread::currentThread() == &worker_)
            qFatal("DAQ worker cannot wait for itself");
        worker_.quit();
        if (!worker_.wait())
            qFatal("DAQ worker did not finish");
    }

    // 采集卡族原样交回字节；解析由具体 Collector 在进料时负责。
    [[nodiscard]] std::optional<QByteArray> onStream(const QByteArray &raw, const RxTime) final { return raw; }

public:
    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final + **公开**，理由同 GMBDevice::collectorFor：族基上它就是公开契约，覆写降级成
    // 私有会按静态类型把拿具体官邸的调用点挡在门外）。
    [[nodiscard]] std::shared_ptr<const DAQCollector> acquire(int accumSec, DAQContext context) final
    {
        return this->makeAcqCollector(accumSec, std::move(context)); // 具体份额隐式上行成族份额
    }

    // 外部族请求只在此验型；拒收发生在装运行槽、发送命令之前。
    [[nodiscard]] bool begin(const std::shared_ptr<const DAQCollector> &proto,
                             DoneFn<DAQCollector> done,
                             const std::shared_ptr<const DeviceLock> &lock) final
    {
        const auto typed = std::dynamic_pointer_cast<const CollectorT>(proto);
        if (!typed)
        {
            Q_EMIT this->logSource().logMessage(QStringLiteral("采集请求的 Collector 型号不匹配，未启动"));
            return false;
        }
        return this->start(typed, [done = std::move(done)](std::shared_ptr<const CollectorT> frame) {
            done(std::move(frame)); // 仅结果交给族级等待器时上转。
        }, lock);
    }

    // 停机：族基的纯虚 stop 在此落地（final），实现就是机制层 Device::stop（同 GMBDevice::stop）。
    void stop(const std::shared_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

protected:
    // 信号由非模板末端类声明；明确以 worker 为接收上下文，始终排队到计算线程。
    template <typename Self>
    void connectConsumer(Self *self)
    {
        QObject::connect(self, &Self::onConsume, sink_.get(), &DAQWorker<CollectorT>::operator(), Qt::QueuedConnection);
    }
    virtual void onConsume(const std::shared_ptr<const CollectorT> &frame) const = 0;

private:
    void onCompleted(const std::shared_ptr<const CollectorT> &frame) final { Q_EMIT onConsume(frame); }

public:
    // ── 设备页：DeviceBase 的分区口在本族落地（final）──────────────────────────────
    // **本族两块**：设备连接、设备控制，都由官邸给 URL。**没有状态展示**（用户定）：
    // 采集卡的状态就是它的图表与日志，连没连上看合集栏的状态点。
    // （云台族那边还有第三块"状态与定位"，是因为两台云台的前往 / 标定一模一样；本族没有这种共性。）
    // 绘图区的 QML 入口归设备，图表对象由该页面创建和持有。
    [[nodiscard]] QList<QUrl> sectionUrls() final { return {connectionQml(), controlQml()}; }

    // ── 设备页的三项设置（族级，见类注）：值住设备不住页面 ─────────────────────────────
    // 配好了再按「开始」，页面重建一百次也不该跟着没；落盘开关与目录是同一件事的两个字段，分居两处迟早对不上。
    // 写口返"变了没"：信号名归官邸（Q_OBJECT 不能模板化，官邸各写一行 set* 转发并发自己那个信号）。
    // 日志记在写口里，记在这儿才漏不掉。校验归界面的校验器，两边都不写判断。
    [[nodiscard]] bool save() const noexcept { return save_; }
    [[nodiscard]] bool assignSave(const bool v)
    {
        if (v == save_)
            return false;
        save_ = v;
        Q_EMIT this->logSource().logMessage(QStringLiteral("保存数据：") + (v ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
        return true;
    }
    // 落盘目录：界面只经「选文件夹」对话框写它（路径不手敲），故跨界面的类型是 url；saveDirText 是给界面显示的
    // 本机写法。C++ 这头持的是 QDir：它是「一个目录」，不是「一串字」（用户定）。
    [[nodiscard]] QUrl saveDirUrl() const { return QUrl::fromLocalFile(saveDir_.absolutePath()); }
    [[nodiscard]] QString saveDirText() const { return QDir::toNativeSeparators(saveDir_.absolutePath()); }
    [[nodiscard]] bool assignSaveDir(const QUrl &folder)
    {
        if (!folder.isLocalFile())
        {
            Q_EMIT this->logSource().logMessage(QStringLiteral("选中的不是本机目录，保存目录未改"));
            return false;
        }
        const QDir dir(folder.toLocalFile());
        if (dir == saveDir_)
            return false;
        saveDir_ = dir;
        return true;
    }
    // 测试采集的累积时间（s）；国耀卡的「下发」按钮也用它。范围是卡的事实（族口 accumMin / accumMax）。
    [[nodiscard]] int accum() const noexcept { return accum_; }
    [[nodiscard]] bool assignAccum(const int v)
    {
        if (v == accum_)
            return false;
        accum_ = v;
        Q_EMIT this->logSource().logMessage(QStringLiteral("累积时间（s）：") + QString::number(v));
        return true;
    }

    // ── 采集测试（设备页的两个按钮）：只占本卡的锁，循环采集直到停止 ─────────────────────
    // 没有云台：朝向传空、同步位恒假，触发不了风廓线反演。同一时刻只跑一个测试；与编排的互斥由设备锁
    // 天然保证，UI 不做门控。
    void startTest()
    {
        if (testCoro_ && !testCoro_->done())
        {
            Q_EMIT this->logSource().logMessage(QStringLiteral("测试正在进行中"));
            return;
        }
        std::optional<QDir> saveRoot; // 空 = 不落盘
        if (save_)
            saveRoot = saveDir_;
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        // 锁请求交给准备模块（promise 的构造函数）：本卡只占自己这一台。
        testCoro_.reset(new DeviceCoro(
            runTest(LockRequest{QStringLiteral("设备控制"), {*this}}, accum_, std::move(saveRoot))));
    }
    // 没在跑就只说一句实话（按钮照常可按）。
    void stopTest()
    {
        if (!(testCoro_ && !testCoro_->done()))
        {
            Q_EMIT this->logSource().logMessage(QStringLiteral("没有在跑的测试"));
            return;
        }
        cancelTest();
        Q_EMIT this->logSource().logMessage(QStringLiteral("测试已停止"));
    }
private:
    // 预析构及停止按钮共用；取消时设备各层仍在，等待器可安全撤单。
    void cancelTest() noexcept { testCoro_.reset(); }

    // 测试采集协程：取令牌 → 族口 prepare → 循环 acquire；完成帧由设备自行提交处理器（会话目录名带 "Test" 后缀，与任务的区分）。
    DeviceCoro runTest(LockRequest, const int accumSec, const std::optional<QDir> saveRoot)
    {
        // 试锁已由**准备模块**（promise 的构造函数）在本行之前做完；这里只取那枚令牌——prepare / begin 要出示它。
        const auto lock = co_await HeldLock{};
        if (!lock)
        {
            Q_EMIT this->logSource().logMessage(QStringLiteral("设备已被占用或未连接"));
            co_return;
        }
        if (!prepare(accumSec, lock)) // 拿到锁之后、进入采集循环之前准备一次（国耀卡在此下发累积时间）
        {
            Q_EMIT this->logSource().logMessage(QStringLiteral("采集卡准备失败（参数未下发 / 设备未连接）"));
            co_return;
        }
        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            Q_EMIT this->logSource().logMessage(QString("开始采集（累积 %1 秒）%2")
                                 .arg(accumSec)
                                 .arg(saveRoot ? QStringLiteral("，落盘到 ") + QDir::toNativeSeparators(saveRoot->absolutePath())
                                               : QStringLiteral("，不落盘")));
            const auto framed = co_await RunAwaiter<DAQDeviceBase>{lock, *this,
                acquire(accumSec, {std::nullopt, saveRoot,
                    AcqSaver::sessionDir(sessionTime, this->objectName() + QStringLiteral("Test")), false})};
            if (framed.empty())
            {
                Q_EMIT this->logSource().logMessage(QStringLiteral("采集失败 / 设备断开 / 已取消"));
                co_return;
            }
        }
    }

    // **型号要填的采集口**（私有虚 = NVI 可变点）：照自家出生属性（国实卡的累积时间、
    // 国耀卡的 geo）造一只斗。返具体收集器型，故必须住在模板层。
    // **非 const**：与族口 acquire 同签名（下单不是只读动作）；现有两张卡的实现其实都不改状态。
    [[nodiscard]] virtual std::shared_ptr<CollectorT> makeAcqCollector(int accumSec, DAQContext context) = 0;

    // [主] 设备页的两个可变点（官邸填，形制同 GMBDevice）：各交自己那份 .qml 的 URL。
    [[nodiscard]] virtual QUrl connectionQml() const = 0;
    [[nodiscard]] virtual QUrl controlQml() const = 0;

    // worker 的长期份额与线程由本层持有；末端预析构先停线程，再清理测试协程。
    // 构造失败的线程兜底在本层析构；队列信号持有只读帧份额，以 worker 为接收上下文。
    const std::shared_ptr<DAQWorker<CollectorT>> sink_;
    QThread worker_;

    // ── 设备页的三项设置（见上）──
    bool save_ = false;              // 落盘开关（与 saveDir_ 同属「落盘设置」）
    QDir saveDir_ = QDir::current(); // 落盘根目录
    int accum_;                      // 测试采集的累积时间（s），出生值由官邸递进来

    // 预析构先撤测试协程；声明最末也使其先于其它族层成员销毁。
    std::unique_ptr<DeviceCoro> testCoro_;
};
