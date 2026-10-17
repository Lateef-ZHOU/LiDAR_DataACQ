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

#include "Algorithm/Geometry/GimbalModel.h"                // WorldModel（consume 的朝向那一半）
#include "Device/DAQ/DAQCollector.h"          // 本族收集器标签（consume 的成品那一半）
#include "Device/DAQ/DAQWorker.h"             // 族级帧处理契约（兼投递锚点）
#include "Device/DAQ/AcqSaver.h"              // sessionDir（测试采集的会话目录名）
#include "Device/Base/DeviceCoro.h"           // DeviceCoro / LockRequest / HeldLock / RunAwaiter（测试采集协程）
#include "Device/Base/DeviceBase.h" // DeviceBase / Device<H,C>
#include "Device/Base/RunBase.h"    // DoneFn<C> / DeviceLock / CollectorLike

// ============================================================
// DAQDevice.h — **采集卡族**的两层，形制与 GMBDevice.h 逐条对仗（纯接口族基供擦除、模板族层
// 写一次样板、官邸继承族层）。族为何是**旁挂**而不串在设备链上、这么排付了哪两笔代价，见
// GMBDevice.h 头注，不重复。
//
// **族层自带处理线程**（用户定）：本层持**一条线程 + 一只 worker 的份额**——官邸在构造期把自家
// worker（`make_shared`）交进来，本层把它挂到线程上、`consume` 判齐即投、析构前停线程。"一条线程"
// 是族级的，"一组图表 + 一段型号算法"是型号的，故不立"处理器"那种三合一的类。干活的契约在
// `DAQWorker`，它同时就是投递锚点（理由见那边的类注）。worker 零图表依赖——官邸将工作线程信号接到 GUI 线程出口，QML 创建图表并订阅。
//
// **设备页的设置与测试采集也是族级的**（口径同云台族的 GimbalSection：凡是每张卡都有的，收在族层）：
// 落盘开关 / 落盘目录 / 测试采集的累积时间三项设置，与"开始 / 停止采集"那条测试协程，都住模板族层；
// 官邸只留 Q_PROPERTY 行与一行转发（Q_OBJECT 不能模板化），再加自己特有的动作。
//
// **族口：acquire 下单、prepare 准备、consume 消费**。收集器那一侧的族基（DAQCollector）**没有
// 读口**，与云台族不对称——那不是漏写，是两族的消费拓扑本就不同：
//   · 云台的产物（实测位形）**编排层要读**（经族口 `worldOf` 换成世界朝向），故斗上有读口 `measured()`；
//   · 采集卡的产物（一帧谱）**官邸自己消费**，编排层只判成败、不取材。递到它手里的斗份额它
//     原样递回来（consume 的 self），一个字都不解，自然也就没有族级读口可立。
//
// **acquire 只带累积时间 / 落盘参数走 consume**：下单只说"采一帧、累积多久"（国耀卡忽略它——理由见
// acquire 的注）；卡的形状是官邸出生属性，不经下单。而**落盘是消费侧的事，不是采集侧的事**，
// 落盘根目录 / 会话目录遂是 consume 的形参，不在斗里。
// ============================================================

// ── DAQDeviceBase：采集卡族的**契约**（纯接口，不继承任何东西 = 编排层的擦除口）。
//    它比 GMBDeviceBase 单薄，但仍要立：编排层的任务形状是"一台云台配若干张卡"，那两个
//    槽位的**静态类型**就是两族的族基——族由槽位给出，不必在运行期问"你是哪族"（要是塞进一个
//    异构名单再靠标签或 dynamic_cast 反问，就是把编译期已知的事推到了运行期，还得多写"问错了
//    怎么办"）。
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

    // 下单 = **交出一只斗**（数据，不是行为）。落盘那几样是**消费侧**的事（见 consume），
    // 不进本口；卡的形状是官邸出生属性，也不进。本口只带**累积时间**。
    // 调用面 `co_await RunAwaiter{lock, daq, daq.acquire(sec)}`。
    //
    // **累积时间为什么够格进族口**：两张卡都有这个概念，而且是同一件物理事——卡累积这么久再吐
    // 一张谱（国实卡把它编进 run，国耀卡有 `CmdAccumulationTime = 0x01` 这条直发命令）。
    // **收 int，不收 optional**（用户定）："不给 = 沿用卡上当下的值"那一支没有客户——全部真实
    // 调用点都给值。
    //   · 国实卡 —— per-run 参数，进斗（喂 timeoutMs，并预留给 buildStart）；
    //   · 国耀卡 —— **忽略本值**：累积时间是卡上的常设值，由族口 `prepare` 在拿到锁之后、进入采集
    //     循环之前单独发一次。⚠ 别在造斗时发参：造斗口不验锁。
    //
    // **不设默认实参**：默认实参按**静态类型**解析，而本口既经族基调（编排层）又经官邸调
    // （型号专属 UI）——基类给了默认、覆写方没给，拿官邸调就会"实参太少"。与其两处各写一遍再
    // 指望它们不漂移，不如让调用点一律显式给值（全部真实调用点本就如此）。
    [[nodiscard]] virtual std::shared_ptr<const DAQCollector> acquire(int accumSec) = 0;

    // 准备：**拿到锁之后、进入采集循环之前调一次**，把本次的累积时间落到卡上。
    // 为什么是族口：编排层只认族，而国耀卡的累积时间只能经型号直发口下发——不立这一口，任务里那个值对
    // 国耀卡静默无效。
    // 两张卡都填得出（族级验收条件）：
    //   · 国实卡 —— 无事可做，交 true（累积时间随 acquire 进斗，按设计编进启动命令）；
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

    // 消费一帧：**编排层把本卡的斗与同一束的世界朝向一起交回来**。为什么由编排层交：一帧指向世界的
    // 哪个方向，是**云台的产物**；而协程是全栈唯一同时握着两只斗的地方。云台那一半交的是**世界
    // 朝向**而不是云台斗：协程先经云台族口 `worldOf` 换好——换算要安装标定，而那只有云台知道；
    // 本族不认识云台斗。
    //   · lock —— 本帧令牌，本口验锁后才受理（下单走 start 有闲忙门把关，本口是直呼，
    //     不验就等于给别的模块开了一条绕过锁往 worker 塞数据的路）；
    //   · self —— 本卡这次收齐的斗。**收族标签而不是 Collector**：编排层手里另有一族斗（云台
    //     的），标签让"递错族"当场编不过。族层再下行转型到自家具体型，官邸不必自己判；
    //   · pose —— 同一束的**世界朝向**。**空 = 朝向未知**（单卡测试没有云台，或到位斗上还没有实测位形）：
    //     照常抽谱 / 画图 / 落盘，只是这一束参与不了风廓线反演；
    //   · saveRoot / sessionDir —— 落盘根目录（**空 = 不落盘**）与本组的会话目录名（编排层算好，斗里
    //     不背这两样）；
    //   · sync —— **风廓线同步位**：一位 bool，"攒够一组了，就用环里现有的 N 束反演一次"。
    //     环形数组自覆盖，起组不必清空，于是只有"末束"这一件事要说。
    virtual void consume(const std::shared_ptr<const DeviceLock> &lock,
                         const std::shared_ptr<const DAQCollector> &self,
                         const std::optional<WorldModel> &pose, const std::optional<QDir> &saveRoot,
                         const QString &sessionDir, const bool sync) = 0;

protected:
    DAQDeviceBase() = default;
    ~DAQDeviceBase() = default; // 非虚 + protected：本类从不拥有对象，理由同 GMBDeviceBase
};

// ── DAQDevice<HandleT, CollectorT>：采集卡族的**实现层**（模板 = 族级样板写一次）。
//    与 GMBDevice 同形：QObject 那条基写在前，族接口旁挂在后；`device()` 一行兑现，族口
//    在此 final 收管线，采集的可变点 makeAcqCollector 私有虚下放型号；设备页另有两个分区可变点。
// **机制层只认族收集器**：`Device<HandleT, DAQCollector>`（形制与理由同 GMBDevice，见那边的注）。
// `consume` 里那次到具体斗型的转型是必要的——它的源头是编排层递进来的形参，而 worker 要的就是
// 自家型号的斗；且它真在拦事（多卡时"A 卡的斗递给 B 卡"是真会发生的）。
template <HandleLike HandleT, DAQCollectorLike CollectorT>
class DAQDevice : public Device<HandleT, DAQCollector>, public DAQDeviceBase
{
protected:
    using Base = Device<HandleT, DAQCollector>;

    // **worker 构造期就交进来，由本层持有**（用户定）：它的寿命该受本层管——本层的线程必须在它
    // 之前停下，而"先停线程、再销毁 worker"这个顺序只有本层给得出（`~DAQDevice` 的函数体停线程，
    // 随后成员销毁才轮到 worker）。
    // **官邸能这么传，前提是 worker 零图表依赖**：它发信号、不持图表引用，故在官邸自己的成员还
    // 没出生时就造得出来。接线是官邸构造体里的事（那时图表已经就位）。
    //
    // **是 shared_ptr 而不是 unique_ptr**（用户定）：定这件事的不是"官邸摸不摸得到"——那件事
    // 一个 protected 只读口就够了——而是**投递**。`consume` 的
    // 闭包要拎着 worker 跨线程走一趟，独占持有下它只能拎一根裸指针，于是那一拍的安全变成一条
    // 需要每次重证的推理链（线程已停 ⇒ 无事件在跑；`~QObject` 摘掉待处理事件 ⇒ 路上的作废）。
    // 换成份额，闭包自己保活，安全成了闭包的**形式属性**——与本仓一贯的"寿命安全不逐站点证明"
    // 同一条线。**独占语义本就没丢**：本层是唯一的长期持有者，闭包那几份是过路的。
    // accumDefault = 测试采集累积时间的出生值（型号宪法里的数，两卡不同，故由官邸递进来）。
    explicit DAQDevice(QObject *parent, std::shared_ptr<DAQWorker<CollectorT>> worker, const int accumDefault)
        : Base(parent), sink_(std::move(worker)), accum_(accumDefault)
    {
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

    // 停线程。**必须先于成员销毁**（函数体先于成员析构跑）：`sink_` 是一个 QObject，
    // 不能在它的亲和线程还在跑时被别的线程销毁。官邸那边还会先调一次（见它们的析构注），
    // 两次都幂等。
    ~DAQDevice() override
    {
        cancelTest();  // 测试协程持本设备引用、还会往 worker 投帧：先拆它
        stopWorker();
    }

    // 停下工作线程；可反复调用（线程已停时 quit / wait 都是空动作）。
    //
    // **为什么留这一口而不是把 `worker_` 开成 protected**：它有三个调用者（本层兜底 + 两台官邸
    // 各一次），而更要紧的是——基类的 protected 只放 const 数据与只读原语，一个可变的线程成员
    // 摆在那儿就是把内政交给了派生（NVI 纪律）。本口另外还钉住一条顺序：`quit` 之后**必须**
    // `wait`，否则函数返回了线程还在跑。
    //
    // **官邸的析构体里显式调它**（紧随 cancelTest、先于一切成员销毁），买的是**确定性**而非防悬垂：`~官邸` 的函数体与它自己的成员销毁
    // 都发生在本层析构之前；先停线程，图表死的时候 worker 一拍都不会再发射。不停也不悬垂——worker
    // 不持图表引用，接收者一亡 Qt 自动断连——但那样拆机的正确性就押在了 Qt 的连接锁上。
    // 本层析构里的这一次是**兜底**：保证线程停在 `sink_`（一个 QObject）销毁之前，否则就是在它的
    // 亲和线程还活着时从别的线程销毁它。
    void stopWorker() noexcept
    {
        worker_.quit();
        worker_.wait();
    }

    [[nodiscard]] DeviceBase &device() noexcept final { return *this; }

    // 族口落地（final + **公开**，理由同 GMBDevice::collectorFor：族基上它就是公开契约，覆写降级成
    // 私有会按静态类型把拿具体官邸的调用点挡在门外）。
    [[nodiscard]] std::shared_ptr<const DAQCollector> acquire(int accumSec) final
    {
        return this->makeAcqCollector(accumSec); // 具体份额隐式上行成族份额
    }

    // 启动：份额原物直转机制层的 start（本口不转型、不判空，理由见 GMBDevice::begin）。
    [[nodiscard]] bool begin(const std::shared_ptr<const DAQCollector> &proto,
                             DoneFn<DAQCollector> done,
                             const std::shared_ptr<const DeviceLock> &lock) final
    {
        return this->start(proto, std::move(done), lock);
    }

    // 停机：族基的纯虚 stop 在此落地（final），实现就是机制层 Device::stop（同 GMBDevice::stop）。
    void stop(const std::shared_ptr<const DeviceLock> &lock) final { Base::stop(lock); }

    // 族口 consume 的**共有收尾一次写定**（NVI 的皮）：验锁 + 下行转型到自家斗型，两件都是
    // 族级不变量，官邸不必各写一遍、也不该有权改。转型每次 run 只发生一回，不在热路径上
    // （热路径是 feed，每包一次，那里是虚派发零转型）。
    void consume(const std::shared_ptr<const DeviceLock> &lock,
                 const std::shared_ptr<const DAQCollector> &self,
                 const std::optional<WorldModel> &pose, const std::optional<QDir> &saveRoot,
                 const QString &sessionDir, const bool sync) final
    {
        if (!this->lockMatches(lock))
            return; // 锁不对：不受理（本口是直呼，没有 start 的闲忙门替它把关）
        // **本关只管"哪一张卡"**（"云台还是采集卡"已由形参类型 DAQCollector 在编译期挡下）。
        // 单卡时它恒成功；多卡时"A 卡的斗递给 B 卡"是真会发生的，故留着——代价一个分支/run。
        auto c = std::dynamic_pointer_cast<const CollectorT>(self);
        if (!c)
        {
            this->log().post(QStringLiteral("收到别家的斗，未受理")); // 编排层递错了：本层不猜，但要响
            return;
        }
        // **投帧本身是族级不变量**：判齐即投自家 worker，两张卡一字不差，故无可变点可留。
        // **这一句 lambda 是硬的**：队列投递带参数就必须有一个把参数拎着走的可调用体，
        // 这是 Qt 的机制不是选择；能选的只是写在哪儿。写在这儿，因为本口是地道的 [主] 口，
        // 而 worker 整个住在工作线程上（把投递写成它的成员会把线程标注弄脏）；包成一个单用户
        // 的私有函数则是本仓判过的薄封装。
        //
        // **闭包携的是 worker 的份额**（不是裸指针）：三只斗与字符串同理，全部按值进闭包，
        // 跨线程保活——这一拍活着的证据就在闭包自己身上，不必去外面找。
        // 第一个实参那次 `.get()` 是 Qt 的签名要的（收件人只收 `QObject *`），且就在本行、
        // 本线程、拿本层自己的成员取，与闭包里那份不是一回事。
        QMetaObject::invokeMethod(
            sink_.get(),
            [w = sink_, c = std::move(c), pose, saveRoot, sessionDir, sync]
            { (*w)(c, pose, saveRoot, sessionDir, sync); },
            Qt::QueuedConnection);
    }

    // ── 设备页：DeviceBase 的分区口在本族落地（final）──────────────────────────────
    // **本族两块**：设备连接、设备控制，都由官邸给 URL。**没有状态展示**（用户定）：
    // 采集卡的状态就是它的图表与日志，连没连上看合集栏的状态点。
    // （云台族那边还有第三块"状态与定位"，是因为两台云台的前往 / 标定一模一样；本族没有这种共性。）
    // 绘图区与借出清单归官邸：每张卡几张图、各叫什么名，只有它知道。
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
        this->log().post(QStringLiteral("保存数据：") + (v ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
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
            this->log().post(QStringLiteral("选中的不是本机目录，保存目录未改"));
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
        this->log().post(QStringLiteral("累积时间（s）：") + QString::number(v));
        return true;
    }

    // ── 采集测试（设备页的两个按钮）：只占本卡的锁，循环采集直到停止 ─────────────────────
    // 没有云台：朝向传空、同步位恒假，触发不了风廓线反演。同一时刻只跑一个测试；与编排的互斥由设备锁
    // 天然保证，UI 不做门控。
    void startTest()
    {
        if (testCoro_ && !testCoro_->done())
        {
            this->log().post(QStringLiteral("测试正在进行中"));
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
            this->log().post(QStringLiteral("没有在跑的测试"));
            return;
        }
        cancelTest();
        this->log().post(QStringLiteral("测试已停止"));
    }
    // 停车即拆帧：~DeviceCoro 先摇铃让协程体面收尾（空槽 no-op）。析构路上调它（本层兜底，官邸的析构
    // 把它当第一句调——测试协程持本设备引用、还会往 worker 投帧，先于一切成员死）。
    void cancelTest() noexcept { testCoro_.reset(); }

private:
    // 测试采集协程：取令牌 → 族口 prepare → 循环 acquire → consume（会话目录名带 "Test" 后缀，与任务的区分）。
    DeviceCoro runTest(LockRequest, const int accumSec, const std::optional<QDir> saveRoot)
    {
        // 试锁已由**准备模块**（promise 的构造函数）在本行之前做完；这里只取那枚令牌——prepare / consume 要出示它。
        const auto lock = co_await HeldLock{};
        if (!lock)
        {
            this->log().post(QStringLiteral("设备已被占用或未连接"));
            co_return;
        }
        if (!prepare(accumSec, lock)) // 拿到锁之后、进入采集循环之前准备一次（国耀卡在此下发累积时间）
        {
            this->log().post(QStringLiteral("采集卡准备失败（参数未下发 / 设备未连接）"));
            co_return;
        }
        const QDateTime sessionTime = QDateTime::currentDateTime();
        while (true)
        {
            this->log().post(QString("开始采集（累积 %1 秒）%2")
                                 .arg(accumSec)
                                 .arg(saveRoot ? QStringLiteral("，落盘到 ") + QDir::toNativeSeparators(saveRoot->absolutePath())
                                               : QStringLiteral("，不落盘")));
            const auto framed = co_await RunAwaiter<DAQDeviceBase>{lock, *this, acquire(accumSec)};
            if (framed.empty())
            {
                this->log().post(QStringLiteral("采集失败 / 设备断开 / 已取消"));
                co_return;
            }
            consume(lock, framed[0].collector, std::nullopt, saveRoot,
                    AcqSaver::sessionDir(sessionTime, this->objectName() + QStringLiteral("Test")), /*sync=*/false);
        }
    }

    // **型号要填的采集口**（私有虚 = NVI 可变点）：照自家出生属性（国实卡的累积时间、
    // 国耀卡的 geo）造一只斗。返具体收集器型，故必须住在模板层。
    // **非 const**：与族口 acquire 同签名（下单不是只读动作）；现有两张卡的实现其实都不改状态。
    [[nodiscard]] virtual std::shared_ptr<CollectorT> makeAcqCollector(int accumSec) = 0;

    // [主] 设备页的两个可变点（官邸填，形制同 GMBDevice）：各交自己那份 .qml 的 URL。
    [[nodiscard]] virtual QUrl connectionQml() const = 0;
    [[nodiscard]] virtual QUrl controlQml() const = 0;

    // ── 工作线程与它上面那位 ────────────────────────────────────────────────────
    // `sink_` **本层拥有**（构造期由官邸交进来）：这样"先停线程、再销毁 worker"就是本层
    // 自己的事——`~DAQDevice` 的函数体先 `stopWorker()`，随后成员销毁才轮到它。
    // 份额而非独占的理由见 ctor；`const` 钉住"一台设备一只 worker，终身不换"。
    //
    // **拆机安全由 Qt 兜**：投递的落点就是 worker 自己，`~QObject` 会把投给它的待处理事件一并
    // 摘掉。前提是**先停线程**（`stopWorker`），否则是在亲和线程还活着时从别的线程销毁 QObject。
    //
    // **声明序不要紧**：停机由 `stopWorker()` 显式做、不靠销毁序——那与 `Device::handle_` 的
    // 形制不同，因为这条线程要停在**官邸**析构之前，而销毁序给不出那么早的时机。
    const std::shared_ptr<DAQWorker<CollectorT>> sink_;
    QThread worker_;

    // ── 设备页的三项设置（见上）──
    bool save_ = false;              // 落盘开关（与 saveDir_ 同属「落盘设置」）
    QDir saveDir_ = QDir::current(); // 落盘根目录
    int accum_;                      // 测试采集的累积时间（s），出生值由官邸递进来

    // 声明最末 → 最先析构（析构体里 cancelTest 已先拆过，这里是顺序兜底）。
    std::unique_ptr<DeviceCoro> testCoro_;
};
