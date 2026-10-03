#pragma once
#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <optional>
#include <utility>
#include <vector>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "Algorithm/Geometry/GimbalModel.h" // PanTiltModel（计划表里列每束的位形）
#include "Device/Base/DeviceLog.h" // 任务日志（借设备日志那一套：环形几十条 + 任意线程写）
#include "Task/AcqTask.h"          // 任务对象（连同两族族基与 FourAxisPlan::kBeams）
#include "Workbench/TaskShape.h"  // 任务形状（罗盘 BeamCompassItem 也按它分支，经 QML 登记进任务页）

// ============================================================
// TaskPage — 采集任务页的 **C++ 那一半**（是 QObject，不是界面控件）
//
// 摆放全在 `TaskPage.qml`，本类只持**值与零件**：设置的值、日志、可选设备名单、勾选状态、
// 进度记录、任务对象本身。**这是本仓库的定式**——`PcapNetworkCard` 与各图表类同一条路（QObject
// 持有者 + 一份 .qml）：C++ 持值，QML 管怎么摆。
//
// **QML 契约的唯一事实源写在 `TaskPage.qml` 的头注**。
//
// **任务是一台云台 + 多张采集卡**，全部交 AcqTask；设备在点"开始"时才交进去（开始即快照），
// 运行中改右栏不影响本次。
// **本页不显示也不维护设备状态**（用户定）：可选云台 / 采集卡那两列只有名字与勾选。状态由合集栏
// 那排圆点负责，一处显示足够，这里再跟一行"空闲 / 被谁占 / 未连接"就是第二份账。
// 设备状态的事件通路照常经过本页：`DeviceBase::statusChanged` 接到工作台的 refresh，再调本类的
// refreshRunState——**本页靠它得知"跑完了"**（任务不推"结束"，见 refreshRunState）。
// **计划预览与开始时建计划是同一段代码**（RunPlanDetail::layout，用户定）：每束经族基 gimbalOf 换成云台位形
// （算上安装标定与逆运动学），再逐束 collectorFor 试造斗——官邸查行程，拒收即超行程。预览何时重算：本页
// 自己的输入改了，或云台喊 taskSettingChanged（安装标定 / 速度在设备页改了）——事件直达，不靠状态事件碰运气。
// **行进顺序 = 输入顺序，人工排**（用户定）：计划表列出每束换算后的云台角作参考。
// **运行进度**：协程每走到一个节点推一发 `AcqTask::progressed`，本类存下来，界面按这份记录画。
// 任务不推"结束"（理由见 AcqTask::progressed）。
//
// 设备由工作台经 addGimbal / addCard 登记（显示名只在工作台写一处）。
//
// ── 落盘有两个去向，彼此独立（用户定）────────────────────────────────
//   · **本地**   —— 存到本机某个目录（save 开关 + saveDir）；
//   · **预上传** —— 存到一个按远端布局映射的目录，由上传器分批经 SFTP 送走。
// **不另起一页**：产出文件的是任务，决定它去哪儿的也该是任务——分成两页逻辑就对不上了
//（用户原话）。界面见 `SaveSection.qml`。
//
// **预上传那一半本期只有界面**，下面四个动作各往日志写一行实话。这与「不留点了没反应的按钮」
// 不冲突：按钮有反应，只是反应是一句实话。
//
// 下一轮要接的业务，以及已经定下的几条：
//   · 协议 SFTP，**用户名 + 无口令私钥**，不要密码（用户定）；
//   · 实现先借 `sftp.exe`：**自带优先、系统兜底**（Win32-OpenSSH 的免安装包放程序旁边，
//     找不到再用 PATH 上的系统版）——移植到没装 OpenSSH 可选功能的机器上也不瘸；
//   · **间歇建连**而非保活 TCP：每轮全新连接、失败即整轮重来，没有"半死会话"这个中间态；
//     触发用「定时」与「积压」两个，取先到者；
//   · `AcqSaver` 要改成收**两个目录 + 两个开关**，且落盘路径要多一层**设备目录**
//     （Hfnl / LidarQ450 / LidarQ640…），多设备采集才不撞（用户更正）；
//   · 半截文件：**以写的方式打开当锁用**——正在写的文件打不开，上传者顺势跳过（用户定的办法）。
//     **落地时先核实**：Qt 的 QFile 默认允许共享，"打开即独占"在 Windows 上得自己给
//     CreateFile 传 dwShareMode=0，不然这道锁是空的。
//   · **多任务那天要重判**：SSH 凭据是机器级的、任务却会有好几个。届时把这几项上提到装配根、
//     任务只引用即可——值搬家，界面不必动。
//
// **私钥只存路径、绝不进日志。**
// ============================================================
class TaskPage final : public QObject
{
    Q_OBJECT

    // ── 设置（值归本类，框归 TaskPage.qml 自己摆）──
    // 落盘开关：**值留 C++**——它是一项**设置**（配好了再按「开始」），按「页面重建后该不该还在
    // → 该」的判据就住这儿，而且与 saveDir 是同一件事的两个字段，分居两处迟早对不上。
    Q_PROPERTY(bool save READ save WRITE setSave NOTIFY saveChanged)
    // 七个数。值留 C++：它们是**设置**，而且进计划的那五个一改就要重算预览（refreshPlan 现场解
    // 逆运动学、点亮罗盘、填计划表），那一路是 C++ 的活。
    // **NOTIFY 借 planChanged**：写口末尾就调 refreshPlan，而它收尾必发 planChanged
    // ——「值变了」与「计划变了」在这五个上本来就是同一件事，不必另立一份信号。
    // 停稳等待 / 累积不改变"往哪指"，不进 refreshPlan，故各有自己那一发。
    Q_PROPERTY(double elevation READ elevation WRITE setElevation NOTIFY planChanged)
    Q_PROPERTY(double azimuth1 READ azimuth1 WRITE setAzimuth1 NOTIFY planChanged)
    Q_PROPERTY(double azimuth2 READ azimuth2 WRITE setAzimuth2 NOTIFY planChanged)
    Q_PROPERTY(double azimuth3 READ azimuth3 WRITE setAzimuth3 NOTIFY planChanged)
    Q_PROPERTY(double azimuth4 READ azimuth4 WRITE setAzimuth4 NOTIFY planChanged)
    Q_PROPERTY(double elevationMin READ elevationMin CONSTANT)
    Q_PROPERTY(double elevationMax READ elevationMax CONSTANT)
    Q_PROPERTY(double azimuthMin READ azimuthMin CONSTANT)
    Q_PROPERTY(double azimuthMax READ azimuthMax CONSTANT)
    Q_PROPERTY(int settle READ settle WRITE setSettle NOTIFY settleChanged)
    Q_PROPERTY(int settleMin READ settleMin CONSTANT)
    Q_PROPERTY(int settleMax READ settleMax CONSTANT)
    Q_PROPERTY(int accum READ accum WRITE setAccum NOTIFY accumChanged)
    // 累积时间的范围是各卡的事实（族口 accumMin / accumMax），本页取已登记各卡的交集；卡登记时发 devicesChanged。
    Q_PROPERTY(int accumMin READ accumMin NOTIFY devicesChanged)
    Q_PROPERTY(int accumMax READ accumMax NOTIFY devicesChanged)
    Q_PROPERTY(QObject *log READ logObject CONSTANT)
    // 两条路径（落盘目录、私钥文件）：界面只经对话框写它们（路径不手敲），故跨界面的类型是 url
    // ——对话框交出来的就是 url；*Text 是给界面显示的本机写法。C++ 这头持的是 QDir / QFileInfo：
    // 它们是「一个目录」「一个文件」，不是「一串字」（用户定：字符串只保证自己是字符串，不保证是路径）。
    Q_PROPERTY(QUrl saveDir READ saveDirUrl WRITE setSaveDir NOTIFY saveDirChanged)
    Q_PROPERTY(QString saveDirText READ saveDirText NOTIFY saveDirChanged)

    // ── 预上传（SFTP）：本期只有界面 ──
    Q_PROPERTY(bool savePreUpload READ savePreUpload WRITE setSavePreUpload NOTIFY uploadChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY uploadChanged)
    Q_PROPERTY(QString userName READ userName WRITE setUserName NOTIFY uploadChanged)
    Q_PROPERTY(QUrl keyFile READ keyFileUrl WRITE setKeyFile NOTIFY uploadChanged)
    Q_PROPERTY(QString keyFileText READ keyFileText NOTIFY uploadChanged)
    Q_PROPERTY(bool periodic READ periodic NOTIFY uploadChanged) // 定期同步在不在跑

    // ── 可选设备 ──
    // 两族同形（用户定）：云台与采集卡都交 {name, picked} 的表，界面各摆一行按钮——云台互斥
    // （单选），采集卡可多选。不带状态文字，理由见类注。
    Q_PROPERTY(QVariantList gimbals READ gimbals NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList cards READ cards NOTIFY devicesChanged)

    // ── 任务形状与计划预览 ──
    // 档位表：名字由 C++ 交，界面只认下标（下拉族的同一形制）。
    Q_PROPERTY(QStringList shapeOptions READ shapeOptions CONSTANT)
    Q_PROPERTY(int shape READ shapeIndex WRITE setShapeIndex NOTIFY planChanged)
    Q_PROPERTY(int beamCount READ beamCount NOTIFY planChanged)
    Q_PROPERTY(QVariantList azimuths READ azimuthVariants NOTIFY planChanged)
    // 罗盘读的高度角：与 `elevation` 同一个值，这一口是只读的展示面。
    Q_PROPERTY(double planElevation READ planElevation NOTIFY planChanged)
    Q_PROPERTY(QVariantList reachable READ reachable NOTIFY planChanged)
    Q_PROPERTY(QVariantList order READ order NOTIFY planChanged)
    Q_PROPERTY(bool slipRing READ slipRing NOTIFY planChanged)
    Q_PROPERTY(QString planHint READ planHint NOTIFY planChanged)
    Q_PROPERTY(QVariantList planRows READ planRows NOTIFY planChanged)

    // ── 运行 ──
    Q_PROPERTY(bool running READ running NOTIFY runChanged)
    Q_PROPERTY(QString phaseText READ phaseText NOTIFY runChanged)
    Q_PROPERTY(QString beamText READ beamText NOTIFY runChanged)
    Q_PROPERTY(QString deliveredText READ deliveredText NOTIFY runChanged)
    Q_PROPERTY(QString scopeText READ scopeText NOTIFY runChanged)
    Q_PROPERTY(QString sinceText READ sinceText NOTIFY runChanged)
    Q_PROPERTY(int currentBeam READ currentBeam NOTIFY runChanged)

public:
    explicit TaskPage(QObject *parent = nullptr) : QObject(parent)
    {
        connect(&task_, &AcqTask::progressed, this, &TaskPage::onProgressed);
        // "改了就重算"长在各写口里（那是这几个值自己的规矩），构造体不必另行接线——也就不存在
        // "新加一个设置忘了接"这回事。
        refreshPlan();
    }

    // 登记可选设备（工作台调）。显示名问设备自己（DeviceBase::displayName，与合集栏标签同源）。
    void addGimbal(GMBDeviceBase &gmb)
    {
        gimbals_.emplace_back(gmb, gmb.device().displayName());
        if (gimbalIndex_ < 0)
            gimbalIndex_ = 0; // 第一台加进来即选中
        // 安装标定 / 速度在设备页改了，计划预览跟着重算——事件直达，不靠切页或状态事件碰运气。
        connect(&gmb.device(), &DeviceBase::taskSettingChanged, this, &TaskPage::refreshPlan);
        Q_EMIT devicesChanged();
        refreshPlan();
    }

    void addCard(DAQDeviceBase &card)
    {
        cards_.push_back({card, card.device().displayName(), false});
        Q_EMIT devicesChanged();
    }

    [[nodiscard]] bool running() const { return task_.running(); }

    // 现问一遍运行状态。工作台在**任一设备喊 statusChanged**、点开始 / 停止时调。
    // **这条路是本页得知"跑完了"的唯一途径**——任务不推"结束"，收尾必放锁、放锁即一次
    // statusChanged，重扫到这儿时 running() 已为假，进度记录随之清零。
    // **不发 devicesChanged**：那张表里只有名字与勾选，这两样都不随设备状态变，发了只是让界面整列
    // 白重建一次。计划预览也不在这儿重算：它只随本页的输入与云台的 taskSettingChanged 变。
    void refreshRunState()
    {
        if (!task_.running())
        {
            beam_ = -1;
            phase_ = AcqTask::Phase::Idle;
            delivered_ = 0;
        }
        Q_EMIT runChanged();
    }

public Q_SLOTS:
    void start()
    {
        if (gimbalIndex_ < 0 || gimbalIndex_ >= static_cast<int>(gimbals_.size()))
        {
            log_.post(QStringLiteral("没有可选的云台"));
            return;
        }
        GMBDeviceBase &gmb = gimbals_[gimbalIndex_].first;
        AcqTask::Cards picked;
        QStringList scope{gimbals_[gimbalIndex_].second};
        for (const auto &row : cards_)
            if (row.picked)
            {
                picked.push_back(row.card);
                scope << row.name;
            }
        std::optional<QDir> saveRoot; // 空 = 不落盘
        if (save_)
            saveRoot = saveDir_;

        const double el = elevation_;
        runBeams_ = beamCount(); // 束数随"开始"一起快照：右栏的类型运行中还能改，分母不能跟着跑
        switch (shape())
        {
        case TaskShape::Fixed:
            task_.startFixed(gmb, std::move(picked), az_[0], el, settle_, accum_,
                             std::move(saveRoot));
            break;
        case TaskShape::Cycle:
            task_.startCycle(gmb, std::move(picked), azimuthList(), el, settle_, accum_,
                             std::move(saveRoot));
            break;
        case TaskShape::Snake:
            task_.startSnake(gmb, std::move(picked), azimuthList(), el, settle_, accum_,
                             std::move(saveRoot));
            break;
        }
        // 协程是立即启动的：拿锁 / 准备失败会当场结束，此时 running() 已是 false，原因在日志里。
        if (task_.running())
        {
            scopeText_ = scope.join(QStringLiteral(" · "));
            sinceText_ = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        }
        refreshRunState();
        Q_EMIT runStateChanged();
    }

    void stop()
    {
        task_.stop();
        refreshRunState();
        Q_EMIT runStateChanged();
    }

    // ── 预上传的四个动作：**本期一律只记一行实话**（业务层下一轮，见类注）──────────
    void testConnection()
    {
        if (uploadReady())
            log_.post(QStringLiteral("测试连接：%1@%2 —— 上传的业务层还没接，本期只有界面")
                          .arg(userName_, host_));
    }

    void syncNow()
    {
        if (uploadReady())
            log_.post(QStringLiteral("立即同步 —— 上传的业务层还没接，本期只有界面"));
    }

    void startPeriodic()
    {
        if (!uploadReady())
            return;
        periodic_ = true;
        Q_EMIT uploadChanged();
        log_.post(QStringLiteral("启动定期同步 —— 上传的业务层还没接，本期只有界面"));
    }

    void stopPeriodic()
    {
        periodic_ = false;
        Q_EMIT uploadChanged();
        log_.post(QStringLiteral("关闭定期同步"));
    }

    // 选中一台云台。**互斥，故只收下标、不收 bool**：一台云台一个任务，"全不选"不是合法态
    //（没有云台就没有波束计划），再取消勾选也无处可去。
    void pickGimbal(const int index)
    {
        if (index < 0 || index >= static_cast<int>(gimbals_.size()) || index == gimbalIndex_)
            return;
        gimbalIndex_ = index;
        Q_EMIT devicesChanged();
        refreshPlan();
    }

    // 勾 / 取消勾一张采集卡。**勾选状态归本类不归控件**：QML 页可以重建一百次，选了哪几张不该跟着没
    //（与连接参数、落盘目录同一条规矩）。
    void setCardPicked(const int index, const bool picked)
    {
        if (index < 0 || index >= static_cast<int>(cards_.size()) || cards_[index].picked == picked)
            return;
        cards_[index].picked = picked;
        Q_EMIT devicesChanged();
    }

Q_SIGNALS:
    void saveChanged();
    void settleChanged();
    void accumChanged();
    // 点开始 / 停止之后发（工作台据此刷合集栏的状态点）。
    void runStateChanged();
    void devicesChanged();
    void planChanged();
    void runChanged();
    void saveDirChanged();
    void uploadChanged();

private Q_SLOTS:
    // 协程报到（AcqTask::progressed）：**先存再发**。存是必须的——设备一喊话工作台就重扫一遍本页，
    // 那一路得按这份记录重画，否则每次重扫都把进度抹平。在不在跑一律现问 task_.running()
    //（急启动的第一发进度也在它的"在跑"之内，见 AcqTask::launch）。
    void onProgressed(const int beam, const AcqTask::Phase phase, const int delivered)
    {
        beam_ = beam;
        phase_ = phase;
        delivered_ = delivered;
        Q_EMIT runChanged();
    }

    // 角度写口内核：钳进定义域 + 记一条。返"变了没"，由调用者决定要不要重算计划。
    bool setAngle(double &slot, const double v, const double lo, const double hi, const QString &what)
    {
        const double c = std::clamp(v, lo, hi);
        if (qFuzzyCompare(c, slot))
            return false;
        slot = c;
        log_.post(QStringLiteral("%1：%2°").arg(what).arg(c, 0, 'f', 2));
        return true;
    }
    void setAzimuth(const int i, const double v)
    {
        if (setAngle(az_[i], v, azimuthMin(), azimuthMax(), QStringLiteral("世界方位角 %1").arg(i + 1)))
            refreshPlan();
    }

    // 计划预览：逐束换位形 → 逐束试造斗（官邸拒收 = 超行程）；行进顺序 = 输入顺序。
    // 与开始时建计划是同一段代码（RunPlanDetail::layout）。算完把几份成品存下来，属性只是读它们。
    void refreshPlan()
    {
        azimuthValues_.clear();
        reachable_.clear();
        order_.clear();
        planRows_.clear();
        if (gimbalIndex_ < 0 || gimbalIndex_ >= static_cast<int>(gimbals_.size()))
        {
            slipRing_ = false;
            planHint_ = QStringLiteral("没有可选的云台");
            Q_EMIT planChanged();
            return;
        }
        GMBDeviceBase &gmb = gimbals_[gimbalIndex_].first;
        const int n = beamCount();
        const double el = elevation_;

        // 与两版计划同一段代码：世界角 → 位形 → 斗，逐束（RunPlanDetail::layout）。
        const auto beams = RunPlanDetail::layout(QVector<double>(az_.begin(), az_.begin() + n), el, gmb);
        for (int i = 0; i < n; ++i)
        {
            azimuthValues_ << az_[i];
            reachable_ << (beams[i].collector != nullptr);
        }
        const bool valid = RunPlanDetail::complete(beams);
        if (valid) // 行进顺序 = 输入顺序（人工排）
            for (int i = 0; i < n; ++i)
                order_ << i;
        // **滑环是这台云台的特性，问族基**（铭辰有、视强没有）：有滑环可以一直同向转，
        // 行进顺序怎么排都行；没有滑环则要人工把云台水平角排成单调，否则轮末得沿原路退回来。
        slipRing_ = gmb.hasSlipRing();
        planHint_ =
            !valid ? QStringLiteral("有束够不着（×）：计划无效，开始会被拒绝。")
            : slipRing_
                ? QStringLiteral("数字 = 行进顺序（即输入顺序）。本云台有滑环，可一直同向转，轮末跨零续转即可。")
                : QStringLiteral("数字 = 行进顺序（即输入顺序）。本云台无滑环，请参照表中云台水平角人工排成单调。");

        // 计划表：按输入顺序（即行进顺序）列；云台角直接列位形，超行程的照列并标出。
        // **文字在这儿排好**，界面不猜小数位。
        for (int row = 0; row < n; ++row)
        {
            const auto &config = beams[row].config;
            const bool reach = reachable_[row].toBool();
            planRows_ << QVariantMap{
                {QStringLiteral("step"), valid ? QString::number(row + 1) : QStringLiteral("—")},
                {QStringLiteral("worldAz"), degrees(azimuthValues_[row].toDouble())},
                {QStringLiteral("worldEl"), degrees(el)},
                {QStringLiteral("pan"), !config ? QStringLiteral("解不出")
                                        : reach ? degrees(config->pan())
                                                : degrees(config->pan()) + QStringLiteral("（超行程）")},
                {QStringLiteral("tilt"), config ? degrees(config->tilt()) : QStringLiteral("—")}};
        }
        Q_EMIT planChanged();
    }

private:
    // ── 属性的读口 / 写口 ──
    [[nodiscard]] double elevation() const noexcept { return elevation_; }
    [[nodiscard]] double azimuth1() const noexcept { return az_[0]; }
    [[nodiscard]] double azimuth2() const noexcept { return az_[1]; }
    [[nodiscard]] double azimuth3() const noexcept { return az_[2]; }
    [[nodiscard]] double azimuth4() const noexcept { return az_[3]; }
    // 世界系范围：族基那四口。Q_PROPERTY 的 READ 得是本类成员，故留四个一行转发。
    [[nodiscard]] static double elevationMin() { return GMBDeviceBase::elevationMin(); }
    [[nodiscard]] static double elevationMax() { return GMBDeviceBase::elevationMax(); }
    [[nodiscard]] static double azimuthMin() { return GMBDeviceBase::azimuthMin(); }
    [[nodiscard]] static double azimuthMax() { return GMBDeviceBase::azimuthMax(); }
    [[nodiscard]] int settle() const noexcept { return settle_; }
    [[nodiscard]] static int settleMin() { return kSettleMin; }
    [[nodiscard]] static int settleMax() { return kSettleMax; }
    [[nodiscard]] int accum() const noexcept { return accum_; }
    // 累积时间的范围 = 已登记各卡范围的交集（值要下发给每张勾选的卡，谁都不能越界）；没有卡时不设限。
    [[nodiscard]] int accumMin() const
    {
        int lo = std::numeric_limits<int>::min();
        for (const auto &row : cards_)
            lo = std::max(lo, row.card.get().accumMin());
        return lo;
    }
    [[nodiscard]] int accumMax() const
    {
        int hi = std::numeric_limits<int>::max();
        for (const auto &row : cards_)
            hi = std::min(hi, row.card.get().accumMax());
        return hi;
    }

    // 进计划的五个：写完就重算预览（refreshPlan 末尾发 planChanged，界面那五条绑定跟着更新）。
    void setElevation(const double v) { if (setAngle(elevation_, v, elevationMin(), elevationMax(), QStringLiteral("世界高度角"))) refreshPlan(); }
    void setAzimuth1(const double v) { setAzimuth(0, v); }
    void setAzimuth2(const double v) { setAzimuth(1, v); }
    void setAzimuth3(const double v) { setAzimuth(2, v); }
    void setAzimuth4(const double v) { setAzimuth(3, v); }
    // 这两个不改变"往哪指"，不必重算计划。
    void setSettle(const int v)
    {
        const int c = std::clamp(v, settleMin(), settleMax());
        if (c == settle_) return;
        settle_ = c;
        Q_EMIT settleChanged();
        log_.post(QStringLiteral("停稳等待：%1 s").arg(c));
    }
    void setAccum(const int v)
    {
        const int c = std::clamp(v, accumMin(), accumMax());
        if (c == accum_) return;
        accum_ = c;
        Q_EMIT accumChanged();
        log_.post(QStringLiteral("累积时间：%1 s").arg(c));
    }
    [[nodiscard]] bool save() const noexcept { return save_; }
    // 写口记日志：记在这儿才漏不掉。
    void setSave(const bool v)
    {
        if (v == save_) return;
        save_ = v;
        Q_EMIT saveChanged();
        log_.post(QStringLiteral("保存数据到本地：") + (v ? QStringLiteral("已勾选") : QStringLiteral("未勾选")));
    }
    // 日志出借：Q_PROPERTY(QObject*) 而**不是 Q_INVOKABLE 读口**——QML 对"属性读回的 QObject*"
    // 默认 CppOwnership，Q_INVOKABLE 的返回值却归 JS 所有，那会把本类的成员删掉。
    [[nodiscard]] QObject *logObject() { return &log_; }

    [[nodiscard]] QUrl saveDirUrl() const { return QUrl::fromLocalFile(saveDir_.absolutePath()); }
    [[nodiscard]] QString saveDirText() const { return QDir::toNativeSeparators(saveDir_.absolutePath()); }
    void setSaveDir(const QUrl &folder)
    {
        if (!folder.isLocalFile())
        {
            log_.post(QStringLiteral("选中的不是本机目录，保存目录未改"));
            return;
        }
        const QDir dir(folder.toLocalFile());
        if (dir == saveDir_)
            return;
        saveDir_ = dir;
        Q_EMIT saveDirChanged();
    }

    // ── 预上传（SFTP）────────────────────────────────────────────────────────
    [[nodiscard]] bool savePreUpload() const { return savePreUpload_; }
    [[nodiscard]] QString host() const { return host_; }
    [[nodiscard]] QString userName() const { return userName_; }
    // 还没选过私钥时两个读口都交空（空 url / 空串），界面据此显示占位字。
    [[nodiscard]] QUrl keyFileUrl() const
    {
        return keyFile_.filePath().isEmpty() ? QUrl() : QUrl::fromLocalFile(keyFile_.absoluteFilePath());
    }
    [[nodiscard]] QString keyFileText() const
    {
        return keyFile_.filePath().isEmpty() ? QString() : QDir::toNativeSeparators(keyFile_.absoluteFilePath());
    }
    [[nodiscard]] bool periodic() const { return periodic_; }

    void setSavePreUpload(const bool on) { assignUpload(savePreUpload_, on); }
    void setHost(const QString &host) { assignUpload(host_, host); }
    void setUserName(const QString &name) { assignUpload(userName_, name); }
    void setKeyFile(const QUrl &file)
    {
        if (!file.isLocalFile())
        {
            log_.post(QStringLiteral("选中的不是本机文件，私钥未改"));
            return;
        }
        const QFileInfo picked(file.toLocalFile());
        if (picked == keyFile_)
            return;
        keyFile_ = picked;
        Q_EMIT uploadChanged();
    }

    template <typename T>
    void assignUpload(T &slot, const T &value)
    {
        if (slot == value)
            return;
        slot = value;
        Q_EMIT uploadChanged();
    }

    // 凭据齐不齐**在这儿判、在这儿喊**，不去界面上把按钮变灰（UI 不做交互门控）。
    [[nodiscard]] bool uploadReady()
    {
        if (host_.isEmpty() || userName_.isEmpty() || keyFile_.filePath().isEmpty())
        {
            log_.post(QStringLiteral("远程地址 / 用户名 / 私钥 还没填全"));
            return false;
        }
        return true;
    }

    // ── 可选设备：两族同形，各一条 {name, picked} ────────────────────────────
    // 交的是**表而不是下标**：表一变界面的委托整列重建，每个勾选框的 `checked` 直接取自新表
    // ——`checked` 是 Qt 自己也会写的量（点一下就翻），点完之后界面与事实的对齐就由这次重建完成，
    // 界面那头不必命令式回写（回写会把绑定弄断，见 ValueField.qml 头注）。两列同法。
    [[nodiscard]] QVariantList gimbals() const
    {
        QVariantList list;
        for (int i = 0; i < static_cast<int>(gimbals_.size()); ++i)
            list << QVariantMap{{QStringLiteral("name"), gimbals_[i].second},
                                {QStringLiteral("picked"), i == gimbalIndex_}};
        return list;
    }

    [[nodiscard]] QVariantList cards() const
    {
        QVariantList list;
        for (const auto &row : cards_)
            list << QVariantMap{{QStringLiteral("name"), row.name},
                                {QStringLiteral("picked"), row.picked}};
        return list;
    }

    // ── 任务形状 ────────────────────────────────────────────────────────────
    [[nodiscard]] static QStringList shapeOptions() { return taskShapeNames(); }
    [[nodiscard]] TaskShape shape() const { return static_cast<TaskShape>(shapeIndex_); }
    [[nodiscard]] int shapeIndex() const { return shapeIndex_; }
    void setShapeIndex(const int index)
    {
        if (shapeIndex_ == index)
            return;
        shapeIndex_ = index;
        refreshPlan(); // 束数跟着变 ⇒ 预览、计划表、罗盘全重算
    }
    [[nodiscard]] int beamCount() const { return shape() == TaskShape::Fixed ? 1 : FourAxisPlan::kBeams; }

    // 进计划的五个角度参数：高度角在前，四个方位角按序在后（下标 0~3 即第 1~4 束）。
    [[nodiscard]] QVector<double> azimuthList() const { return {az_.begin(), az_.end()}; }

    [[nodiscard]] QVariantList azimuthVariants() const { return azimuthValues_; }
    [[nodiscard]] double planElevation() const { return elevation_; }
    [[nodiscard]] QVariantList reachable() const { return reachable_; }
    [[nodiscard]] QVariantList order() const { return order_; }
    [[nodiscard]] bool slipRing() const { return slipRing_; }
    [[nodiscard]] QString planHint() const { return planHint_; }
    [[nodiscard]] QVariantList planRows() const { return planRows_; }

    // ── 运行状态 ────────────────────────────────────────────────────────────
    [[nodiscard]] QString phaseText() const
    {
        if (!task_.running())
            return QStringLiteral("空闲");
        switch (phase_)
        {
        case AcqTask::Phase::Moving:
            return QStringLiteral("云台前往");
        case AcqTask::Phase::Settling:
            return QStringLiteral("等待停稳");
        case AcqTask::Phase::Acquiring:
            return QStringLiteral("采集中");
        case AcqTask::Phase::Idle:
            break;
        }
        return QStringLiteral("准备中"); // 在跑但还没进内循环：拿锁与逐卡 prepare 那一小段
    }

    // 分母用**开始时快照下来的**束数，不用右栏当下的——类型下拉框运行中照样能改（UI 不做交互门控），
    // 现问就会读到跟本次任务无关的数。单轴只有一束，"第 1/1 束"是废话，那种形状不写。
    //
    // **残余（明码记下）**：罗盘与计划表画的是**当下右栏**的预览，运行中改方位角 / 类型，高亮就
    // 落在一张与在跑的任务不同的图上——"预览即按当下参数真下单"是既定语义（右栏那行提示已写明
    // "运行中改这里不影响本次"）。真要对齐，得让预览在运行期整个冻结，那是另一件事。
    [[nodiscard]] QString beamText() const
    {
        return task_.running() && beam_ >= 0 && runBeams_ > 1
                   ? QStringLiteral("第 %1/%2 束").arg(beam_ + 1).arg(runBeams_)
                   : QString();
    }
    [[nodiscard]] QString deliveredText() const
    {
        return delivered_ > 0 ? QStringLiteral("%1 次").arg(delivered_) : QStringLiteral("—");
    }
    [[nodiscard]] QString scopeText() const { return task_.running() ? scopeText_ : QStringLiteral("—"); }
    [[nodiscard]] QString sinceText() const { return task_.running() ? sinceText_ : QStringLiteral("—"); }
    [[nodiscard]] int currentBeam() const { return task_.running() ? beam_ : -1; }

    [[nodiscard]] static QString degrees(const double v)
    {
        return QString::number(v, 'f', 2) + QStringLiteral("°");
    }

    // 一张可选采集卡：设备、显示名、勾没勾。
    struct CardRow
    {
        std::reference_wrapper<DAQDeviceBase> card;
        QString name;
        bool picked;
    };

    std::vector<std::pair<std::reference_wrapper<GMBDeviceBase>, QString>> gimbals_;
    std::vector<CardRow> cards_;
    int gimbalIndex_ = -1;
    int shapeIndex_ = static_cast<int>(TaskShape::Cycle);
    QDir saveDir_ = QDir::current();

    // 预上传（本期只有界面）。**keyFile_ 只记是哪个文件**：私钥内容不读进来、更不进日志。
    // host_ 是 IPv4 的书写形、userName_ 是 Linux 用户名：合法性由界面的校验器保证（见 SaveSection.qml）。
    bool savePreUpload_ = false;
    QString host_, userName_;
    QFileInfo keyFile_;
    bool periodic_ = false;

    // 计划预览的几份成品（refreshPlan 算，属性只读它们）
    QVariantList azimuthValues_, reachable_, order_, planRows_;
    bool slipRing_ = false;
    QString planHint_;

    // 进度的这份记录 = AcqTask 推来的最近一发（没在跑时是出生态）。在不在跑不另存，现问 task_.running()。
    int beam_ = -1;                               // 当前束的计划下标，−1 = 没在跑
    AcqTask::Phase phase_ = AcqTask::Phase::Idle; // 在做什么
    int delivered_ = 0;                           // 本次开始以来交付了几次
    int runBeams_ = 0;                            // 开始那一刻的束数（"第 n/N 束"的分母，见 beamText）
    QString scopeText_, sinceText_;

    // 任务日志须声明在任务之前（任务的消息回调捕获它；任务协程也往里写）。
    DeviceLog log_;

    // ── 设置（值由本类保管）──
    // 七个数（进计划的五个 + 两个时长）。量程：角度取世界系定义域（族基四口），停稳等待是人定的上限，
    // 累积时间取已登记各卡范围的交集（accumMin / accumMax）。
    static constexpr int kSettleMin = 0, kSettleMax = 600;
    double elevation_ = 60.0;
    std::array<double, 4> az_{0.0, 90.0, 180.0, 270.0}; // 下标 0~3 即第 1~4 束
    int settle_ = 2;
    int accum_ = 10;
    bool save_ = false; // 落盘开关（与 saveDir_ 同属「落盘设置」）

    // 声明最末 → 最先析构：~AcqTask 先把在跑的协程 cancel 到 co_return（此时日志与设备都还活着）。
    // 协程持设备引用，本对象必须先于设备析构（工作台成员序：装配根在前）。
    AcqTask task_{QStringLiteral("采集任务"), log_.poster()};
};
