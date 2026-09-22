#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QList>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>
#include <QtMath>
#include "Algorithm/SO3.h"                        // WorldModel（输入角的定义域 + 预览下单）
#include "Device/Acq/DirectoryPicker.h"           // 落盘根目录
#include "Device/DeviceBase/CollapsibleSection.h" // 右栏分区
#include "Device/DeviceBase/DeviceLog.h"          // 任务日志（借设备日志那一套：环形几十条 + 任意线程写）
#include "Params/ParamForCheckBox.h"
#include "Params/ParamLayout.h"
#include "Params/ParamForLineEdit.h"
#include "RUNManager/AcqTask.h"                   // 任务对象（连同两族族基与 FourAxisPlan::kBeams）
#include "Workbench/SideRail.h"

// 任务形状（与右栏"类型"下拉框的下标一一对应）。
enum class TaskShape
{
    Fixed, // 单轴
    Cycle, // 循环四轴
    Snake, // 蛇形四轴
};

// ============================================================
// BeamCompass — 波束罗盘（任务页主区）：方位 = 角度（正北朝上、顺时针），高度 = 半径（天顶在圆心）。
//
// 画两样东西：
//   · **计划预览** —— 各束位置、行进顺序（数字）、够不着的束（红 ×）、路径
//     （循环四轴按有无滑环画轮末续转 / 轮末回程，蛇形标"往复"）；
//   · **运行进度**（2026-09-21 起）—— 当前正在走的那一束画成实心 + 光晕。
//     从前不画，是因为任务不推进度、只能靠点击时现问，那样的显示必然过时；如今协程逐节点推
//     `AcqTask::progressed`，这个显示才立得住（"会过时"是当初不画的**唯一**理由，理由没了就画）。
// 两样都由任务页算好喂进来，本类不认识设备，也不认识任务。
// ============================================================
class BeamCompass final : public QWidget
{
public:
    explicit BeamCompass(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(300, 300);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    // azimuths / reachable 按输入顺序；order = 行进顺序（order[k] = 第 k 站是第几束），空 = 计划无效（有够不着的）。
    // slipRing = 这台云台有没有滑环（族基 GMBDeviceBase::hasSlipRing）——只影响**轮末怎么回去**那一笔。
    void setPlan(QVector<double> azimuths, const double elevation, QVector<bool> reachable, QList<qsizetype> order,
                 const TaskShape shape, const bool slipRing)
    {
        azimuths_ = std::move(azimuths);
        elevation_ = elevation;
        reachable_ = std::move(reachable);
        order_ = std::move(order);
        shape_ = shape;
        slipRing_ = slipRing;
        update();
    }

    // 运行进度：现在走到第几束了（计划下标；−1 = 没在跑）。与 setPlan 分开传是因为两者节拍完全
    // 不同——计划改一次管一整轮任务，当前束每一束都要动。
    void setCurrent(const int beam)
    {
        if (current_ == beam)
            return;
        current_ = beam;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette &pal = palette();
        const QColor grid = pal.color(QPalette::Midlight);
        const QColor rim = pal.color(QPalette::Mid);
        const QColor dim = pal.color(QPalette::PlaceholderText);
        const QColor ink = pal.color(QPalette::WindowText);
        const QColor base = pal.color(QPalette::Base);
        const QColor taskColor(154, 91, 19); // 任务色（与草图一致）
        const QColor bad(191, 58, 58);

        const double R = std::min(width(), height()) / 2.0 - 36.0;
        if (R < 40.0)
            return;
        const QPointF c(width() / 2.0, height() / 2.0);
        const auto rOf = [R](const double el) { return R * (90.0 - std::clamp(el, 0.0, 90.0)) / 90.0; };
        const auto at = [c](const double az, const double r)
        {
            const double th = qDegreesToRadians(az);
            return QPointF(c.x() + r * std::sin(th), c.y() - r * std::cos(th));
        };
        const auto textAt = [&p](const QPointF &q, const double halfWidth, const QString &text)
        { p.drawText(QRectF(q.x() - halfWidth, q.y() - 9, 2 * halfWidth, 18), Qt::AlignCenter, text); };

        QFont smallFont = font();
        smallFont.setPointSizeF(smallFont.pointSizeF() * 0.9);
        QFont bold = font();
        bold.setBold(true);
        p.setFont(smallFont);

        // 高度环（外圈 = 地平 0°，圆心 = 天顶）
        p.setBrush(Qt::NoBrush);
        for (const double el : {0.0, 30.0, 60.0})
        {
            p.setPen(QPen(el == 0.0 ? rim : grid, 1));
            p.drawEllipse(c, rOf(el), rOf(el));
        }
        p.setPen(dim);
        for (const double el : {30.0, 60.0})
            textAt(at(0.0, rOf(el)) + QPointF(18, 10), 16, QString::number(el, 'f', 0) + QStringLiteral("°"));

        // 方位辐条与刻度
        for (int az = 0; az < 360; az += 30)
        {
            p.setPen(QPen(grid, 1));
            p.drawLine(c, at(az, R));
            const QString text = az == 0     ? QStringLiteral("N")
                                 : az == 90  ? QStringLiteral("E")
                                 : az == 180 ? QStringLiteral("S")
                                 : az == 270 ? QStringLiteral("W")
                                             : QString::number(az);
            p.setPen(az % 90 == 0 ? ink : dim);
            textAt(at(az, R + 18), 18, text);
        }
        if (azimuths_.isEmpty())
            return;

        const bool ordered = !order_.isEmpty();
        const QColor col = ordered ? taskColor : bad;
        const double rp = rOf(elevation_);
        const qsizetype n = azimuths_.size();
        // 顺时针从 fromAz 扫 span 度（Qt 的弧：0° 在三点钟、逆时针为正，单位 1/16°）。
        const auto arc = [&](const double r, const double fromAz, const double span)
        { p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), qRound((90.0 - fromAz) * 16), qRound(-span * 16)); };
        const auto cw = [](const double a, const double b) { return std::fmod(b - a + 360.0, 360.0); };

        // 路径：按行进顺序顺时针连（行进顺序 = 输入顺序，人工排）
        if (ordered && n > 1)
        {
            p.setPen(QPen(col, 2));
            for (qsizetype k = 0; k + 1 < n; ++k)
                arc(rp, azimuths_[order_[k]], cw(azimuths_[order_[k]], azimuths_[order_[k + 1]]));
            const double first = azimuths_[order_.front()];
            const double last = azimuths_[order_.back()];
            const double span = cw(first, last);
            const double mid = first + span / 2.0;
            if (shape_ == TaskShape::Cycle)
            {
                // 轮末怎么回到首束，**取决于这台云台有没有滑环**（2026-09-21 用户：铭辰有、视强没有）：
                //   · 有滑环 —— 继续同向转过去，跨零即可，路径把圆合上，画成实线的一段续转；
                //   · 没有滑环 —— 跨不过 360°，只能沿原路退回，画在外侧一圈虚线。
                if (slipRing_)
                {
                    p.setPen(QPen(col, 2));
                    arc(rp, last, cw(last, first));
                    p.setPen(dim);
                    textAt(at(last + cw(last, first) / 2.0, rp + 20), 40, QStringLiteral("轮末续转"));
                }
                else
                {
                    p.setPen(QPen(col, 1.5, Qt::DashLine));
                    arc(rp + 14, first, span);
                    p.setPen(dim);
                    textAt(at(mid, rp + 30), 40, QStringLiteral("轮末回程"));
                }
            }
            else if (shape_ == TaskShape::Snake)
            {
                p.setPen(dim);
                textAt(at(mid, rp + 20), 30, QStringLiteral("往复"));
            }
        }

        // 束：数字 = 行进顺序；排不了时数字退回输入顺序、整体标红；够不着的那束画 ×
        for (qsizetype i = 0; i < n; ++i)
        {
            const bool reach = i < reachable_.size() && reachable_[i];
            const bool now = (i == current_); // 正在走的那一束
            const QColor bc = reach ? col : bad;
            const QPointF q = at(azimuths_[i], rp);
            if (now) // 光晕 + 实心：**不另起一支颜色**，免得与"够不着"的红抢语义
            {
                p.setPen(QPen(bc, 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(q, 17, 17);
            }
            p.setPen(QPen(bc, 2));
            p.setBrush(now ? QBrush(bc) : QBrush(base));
            p.drawEllipse(q, 12, 12);
            p.setFont(bold);
            p.setPen(now ? base : bc); // 实心底上反白
            const QString label = !reach    ? QStringLiteral("×")
                                  : ordered ? QString::number(order_.indexOf(i) + 1)
                                            : QString::number(i + 1);
            textAt(q, 12, label);
            p.setFont(smallFont);
            p.setPen(dim);
            textAt(at(azimuths_[i], std::max(0.0, rp - 30)), 30, QString::number(azimuths_[i], 'f', 1) + QStringLiteral("°"));
        }
    }

private:
    QVector<double> azimuths_;
    double elevation_ = 0.0;
    QVector<bool> reachable_;
    QList<qsizetype> order_;
    int current_ = -1; // 当前束的计划下标（−1 = 没在跑）
    TaskShape shape_ = TaskShape::Cycle;
    bool slipRing_ = false; // 这台云台有没有滑环（只影响轮末那一笔怎么画）
};

// ============================================================
// TaskPage — 采集任务页（2026-09-14，第一版固定一个任务）
//
// 骨架与设备页相同：[ 主区 | 右栏：可折叠分区 + 日志（整栏滚动）]
// 主区：波束罗盘（计划预览）+ 计划表（行进顺序 / 世界角 / 换算后的云台角）+ 运行（状态 / 拿锁范围 / 开始于）。
// 右栏：任务设置（类型 / 云台 / 采集卡多选及其占用状态）、波束计划、落盘、运行控制（开始 / 停止）。
//
// **任务是一台云台 + 多张采集卡**，全部交 AcqTask；设备在点"开始"时才交进去（开始即快照），运行中改右栏不影响本次。
// **设备状态全由事件驱动**（2026-09-21 用户定案）：每台设备的 `DeviceBase::statusChanged`（连上 /
// 加锁 / 放锁 / 断开四个触发点）接到窗口的 refreshStates，那一口再调本页的同名口——本页遂**现问**
// 每台设备的 status()，不自己维护一份状态、也不再收窗口汇总的"可用采集卡名单"。
// 计划预览跟着一起重算（安装标定可能刚在设备页改过）。
// **可选云台的状态写在下拉框的条目里**（2026-09-21 用户）：一拉开就把每台的空闲 / 被谁占 / 未连接
// 一次看全，不必先点中一条再去下面找小字——那行小字换选时没人重写、显示的是上一台的状态，这个 bug
// 随之结构性消失（"选中哪台"与"它什么状态"从此是同一控件的同一条文字）。
// **运行进度**（2026-09-21 用户）：协程每走到一个节点推一发 `AcqTask::progressed`，本页存下来再落笔
// ——状态行写"第几束 · 在做什么"、罗盘把当前束画成实心、计划表点亮那一行、"已采集"报次数。
// 任务仍不推"结束"（理由见 AcqTask::progressed）：收尾必放锁，放锁的 statusChanged 会绕回本页，
// 那时 running() 已为假，进度自会归零。
// **计划预览与开始时建计划走同一条路**（2026-09-15 用户）：每束经族基 gimbalOf 换成云台位形（算上安装标定与逆运动学），
// 再逐束 collectorFor 试造斗——官邸查行程，拒收即超行程。预览说够得着，开始时就够得着（标定没改的前提下）。
// **行进顺序 = 输入顺序，人工排**（2026-09-16 用户删 sortTargets）：计划表列出每束换算后的云台角作参考。
// 设备由窗口经 addGimbal / addCard 登记（显示名只在窗口写一处）。
// ============================================================
class TaskPage final : public QWidget
{
    Q_OBJECT

public:
    explicit TaskPage(QWidget *parent = nullptr) : QWidget(parent)
    {
        // ── 右栏：任务设置 ──
        auto *setup = new CollapsibleSection(QStringLiteral("任务设置"));
        type_->addItems({QStringLiteral("单轴"), QStringLiteral("循环四轴"), QStringLiteral("蛇形四轴")});
        type_->setCurrentIndex(static_cast<int>(TaskShape::Cycle));
        auto *setupForm = new QFormLayout;
        setupForm->addRow(QStringLiteral("类型"), type_);
        setupForm->addRow(QStringLiteral("云台"), gimbal_);
        setup->addLayout(setupForm);
        setup->addSubtitle(QStringLiteral("采集卡（可多选）"));
        setup->addLayout(cardList_);

        // ── 右栏：波束计划 ──
        auto *plan = new CollapsibleSection(QStringLiteral("波束计划"));
        addParamRow(planForm_, elevation_);
        for (auto *az : azimuths())
            addParamRow(planForm_, *az);
        addParamRow(planForm_, settle_);
        addParamRow(planForm_, accum_);
        plan->addLayout(planForm_);
        plan->addWidget(note(QStringLiteral("点开始时生成斗集合，参数就定了；运行中改这里不影响本次，重新开始后生效。")));

        // ── 右栏：落盘 ──
        auto *save = new CollapsibleSection(QStringLiteral("落盘"));
        save->addWidget(save_.checkBox());
        saveDir_ = new DirectoryPicker(QDir::currentPath());
        save->addWidget(saveDir_);
        save->addWidget(note(QStringLiteral("会话目录带各卡的设备标识，同一任务两台同型号卡不撞名。")));

        // ── 右栏：运行控制 ──
        auto *run = new CollapsibleSection(QStringLiteral("运行控制"));
        auto *start = new QPushButton(QStringLiteral("开始"));
        auto *stop = new QPushButton(QStringLiteral("停止"));
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(start);
        buttons->addWidget(stop);
        run->addLayout(buttons);
        run->addWidget(note(QStringLiteral("停止即立即停止：取消当前等待并放锁。运行状态在点开始 / 停止与切换标签页时刷新。")));

        // ── 主区：罗盘 | 计划表 + 运行 ──
        planTable_->setHorizontalHeaderLabels({QStringLiteral("行进"), QStringLiteral("世界方位"), QStringLiteral("世界高度"),
                                               QStringLiteral("云台水平"), QStringLiteral("云台俯仰")});
        planTable_->verticalHeader()->setVisible(false);
        planTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        planTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        planTable_->setSelectionMode(QAbstractItemView::NoSelection);
        planTable_->setFocusPolicy(Qt::NoFocus);
        planHint_->setWordWrap(true);
        planHint_->setForegroundRole(QPalette::PlaceholderText);

        auto *compassColumn = new QVBoxLayout;
        compassColumn->addWidget(heading(QStringLiteral("波束罗盘")));
        compassColumn->addWidget(compass_, 1);
        compassColumn->addWidget(planHint_);

        auto *runForm = new QFormLayout;
        runForm->addRow(QStringLiteral("状态"), runState_);
        runForm->addRow(QStringLiteral("已采集"), runDone_);
        runForm->addRow(QStringLiteral("拿锁范围"), runScope_);
        runForm->addRow(QStringLiteral("开始于"), runSince_);
        runScope_->setWordWrap(true);
        runScope_->setText(QStringLiteral("—"));
        runSince_->setText(QStringLiteral("—"));

        auto *sideColumn = new QVBoxLayout;
        sideColumn->addWidget(heading(QStringLiteral("计划表")));
        sideColumn->addWidget(planTable_, 1);
        sideColumn->addWidget(heading(QStringLiteral("运行")));
        sideColumn->addLayout(runForm);

        auto *center = new QWidget;
        auto *ch = new QHBoxLayout(center);
        ch->setContentsMargins(12, 12, 12, 12);
        ch->setSpacing(16);
        ch->addLayout(compassColumn, 3);
        ch->addLayout(sideColumn, 2);

        // ── 右栏：四块分区 + 日志（与设备页共用搭法，见 SideRail.h）──
        auto *right = makeSideRail({setup, plan, save, run}, log_);

        auto *separator = new QFrame;
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);

        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(0);
        h->addWidget(center, 1);
        h->addWidget(separator);
        h->addWidget(right);

        // PMF：receiver = this → 本页析构自动断连。
        connect(type_, &QComboBox::currentIndexChanged, this, &TaskPage::onTypeChanged);
        connect(gimbal_, &QComboBox::currentIndexChanged, this, &TaskPage::refreshPlan);
        connect(&elevation_, &DoubleParamForLineEdit::valueEdited, this, &TaskPage::refreshPlan);
        for (auto *az : azimuths())
            connect(az, &DoubleParamForLineEdit::valueEdited, this, &TaskPage::refreshPlan);
        connect(start, &QPushButton::clicked, this, &TaskPage::onStart);
        connect(stop, &QPushButton::clicked, this, &TaskPage::onStop);
        connect(&task_, &AcqTask::progressed, this, &TaskPage::onProgressed);

        onTypeChanged();
        refreshRunState();
    }

    // 登记可选设备（窗口调；显示名与合集栏标签同源）。
    void addGimbal(GMBDeviceBase &gmb, const QString &name)
    {
        gimbals_.emplace_back(gmb, name);
        gimbal_->addItem(name); // 第一台加进来时下拉框选中它，顺带触发一次预览
        refreshGimbals();       // 条目文字里带状态，新条目也得先写上
    }

    void addCard(DAQDeviceBase &card, const QString &name)
    {
        auto *pick = new QCheckBox(name);
        auto *state = new QLabel;
        state->setForegroundRole(QPalette::PlaceholderText);
        auto *row = new QHBoxLayout;
        row->addWidget(pick, 1);
        row->addWidget(state);
        cardList_->addLayout(row);
        cards_.push_back({card, name, pick, state});
    }

    [[nodiscard]] bool running() const { return task_.running(); }

    // 现问一遍：设备状态、计划预览、运行状态。窗口在**任一设备喊 statusChanged**、切标签页、
    // 点开始 / 停止时调（2026-09-21：从前连接态靠窗口推名单、占用态只在点击时现问，两条路
    // 各漏一半，云台那一栏遂长期停在"未连接"）。只作显示——裁判仍是开始时拿锁。
    void refreshStates()
    {
        refreshCards();
        refreshGimbals();
        refreshPlan();
        refreshRunState();
    }

signals:
    // 点开始 / 停止之后发（窗口据此刷合集栏的状态点）。
    void runStateChanged();

private slots:
    void onTypeChanged()
    {
        const bool four = shape() != TaskShape::Fixed;
        // 这里仍直接拿控件，是因为它要的不是「摆放」而是「行为」（藏行 + 改提示词），工厂不管这一层。
        // 迁 QML 时这两句各自变成一个绑定（visible / text），不会跟着工厂一起删。
        const auto az = azimuths();
        for (std::size_t i = 1; i < az.size(); ++i)
            planForm_->setRowVisible(az[i]->edit(), four);
        az[0]->label()->setText(four ? QStringLiteral("方位角 1（°）") : QStringLiteral("方位角（°）"));
        refreshPlan();
    }

    // 预览：逐束换位形 → 逐束试造斗（官邸拒收 = 超行程）；行进顺序 = 输入顺序。与开始时建计划走同一条路。
    void refreshPlan()
    {
        planTable_->setRowCount(0);
        const int gi = gimbal_->currentIndex();
        if (gi < 0 || gi >= static_cast<int>(gimbals_.size()))
        {
            compass_->setPlan({}, 0.0, {}, {}, shape(), false);
            planHint_->setText(QStringLiteral("没有可选的云台"));
            return;
        }
        GMBDeviceBase &gmb = gimbals_[gi].first;
        const int n = beamCount();
        const double el = elevation_.value();
        const auto az = azimuths();

        QVector<double> azimuthValues;
        QList<std::optional<PanTiltModel>> configs; // 每束的云台位形（空 = 解不出）
        QVector<bool> reachable;                     // 官邸收不收（试造即弃）
        for (int i = 0; i < n; ++i)
        {
            azimuthValues.push_back(az[i]->value());
            const auto world = WorldModel::at(azimuthValues.back(), el);
            configs.push_back(world ? gmb.gimbalOf(*world) : std::optional<PanTiltModel>{});
            reachable.push_back(gmb.collectorFor(configs.back()) != nullptr);
        }
        const bool valid = !reachable.contains(false);
        QList<qsizetype> order; // 行进顺序 = 输入顺序（人工排）
        if (valid)
            for (qsizetype i = 0; i < n; ++i)
                order.push_back(i);
        // **滑环是这台云台的特性，问族基**（2026-09-21 用户：铭辰有、视强没有）：有滑环可以一直同向转，
        // 行进顺序怎么排都行；没有滑环则要人工把云台水平角排成单调，否则轮末得沿原路退回来。
        const bool slipRing = gmb.hasSlipRing();
        compass_->setPlan(azimuthValues, el, reachable, order, shape(), slipRing);
        planHint_->setText(!valid ? QStringLiteral("有束够不着（×）：计划无效，开始会被拒绝。")
                           : slipRing
                               ? QStringLiteral("数字 = 行进顺序（即输入顺序）。本云台有滑环，可一直同向转，轮末跨零续转即可。")
                               : QStringLiteral("数字 = 行进顺序（即输入顺序）。本云台无滑环，请参照表中云台水平角人工排成单调。"));

        // 计划表：按输入顺序（即行进顺序）列；云台角直接列位形，超行程的照列并标出
        planTable_->setRowCount(n);
        for (int row = 0; row < n; ++row)
        {
            const qsizetype i = row;
            const auto &config = configs[i];
            setCell(row, 0, valid ? QString::number(row + 1) : QStringLiteral("—"));
            setCell(row, 1, degrees(azimuthValues[i]));
            setCell(row, 2, degrees(el));
            if (!config)
                setCell(row, 3, QStringLiteral("解不出"));
            else
                setCell(row, 3, reachable[i] ? degrees(config->pan()) : degrees(config->pan()) + QStringLiteral("（超行程）"));
            setCell(row, 4, config ? degrees(config->tilt()) : QStringLiteral("—"));
        }
        highlightPlanRow(); // 表刚重建，当前束那一行的底色得再点一次
    }

    void onStart()
    {
        const int gi = gimbal_->currentIndex();
        if (gi < 0 || gi >= static_cast<int>(gimbals_.size()))
        {
            log_.post(QStringLiteral("没有可选的云台"));
            return;
        }
        GMBDeviceBase &gmb = gimbals_[gi].first;
        AcqTask::Cards cards;
        QStringList scope{gimbals_[gi].second};
        for (const auto &row : cards_)
            if (row.pick->isChecked())
            {
                cards.push_back(row.card);
                scope << row.name;
            }
        std::optional<QString> saveRoot; // 空 = 不落盘
        if (save_.value())
            saveRoot = saveDir_->path();

        const auto az = azimuths();
        const double el = elevation_.value();
        runBeams_ = beamCount(); // 束数随"开始"一起快照：右栏的类型运行中还能改，分母不能跟着跑
        switch (shape())
        {
        case TaskShape::Fixed:
            task_.startFixed(gmb, std::move(cards), az[0]->value(), el, settle_.value(), accum_.value(), std::move(saveRoot));
            break;
        case TaskShape::Cycle:
            task_.startCycle(gmb, std::move(cards), azimuthList(), el, settle_.value(), accum_.value(), std::move(saveRoot));
            break;
        case TaskShape::Snake:
            task_.startSnake(gmb, std::move(cards), azimuthList(), el, settle_.value(), accum_.value(), std::move(saveRoot));
            break;
        }
        // 协程是立即启动的：拿锁 / 准备失败会当场结束，此时 running() 已是 false，原因在日志里。
        if (task_.running())
        {
            runScope_->setText(scope.join(QStringLiteral(" · ")));
            runSince_->setText(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        }
        refreshStates();
        emit runStateChanged();
    }

    void onStop()
    {
        task_.stop();
        refreshStates();
        emit runStateChanged();
    }

    // 协程报到（AcqTask::progressed）：**先存再画**。存是必须的——设备一喊话窗口就重扫一遍本页，
    // 那一路得按这份记录重画，否则每次重扫都把进度抹平。
    void onProgressed(const int beam, const AcqTask::Phase phase, const int delivered)
    {
        beam_ = beam;
        phase_ = phase;
        delivered_ = delivered;
        paintRun(true); // 有进度可推 ⟺ 它在跑；此刻不能现问 running()，理由见 paintRun
    }

private:
    [[nodiscard]] TaskShape shape() const { return static_cast<TaskShape>(type_->currentIndex()); }
    [[nodiscard]] int beamCount() const { return shape() == TaskShape::Fixed ? 1 : FourAxisPlan::kBeams; }

    [[nodiscard]] std::array<DoubleParamForLineEdit *, 4> azimuths() { return {&az0_, &az1_, &az2_, &az3_}; }
    [[nodiscard]] QVector<double> azimuthList()
    {
        QVector<double> list;
        for (auto *az : azimuths())
            list.push_back(az->value());
        return list;
    }

    // 现问一遍在不在跑（点开始 / 停止、切页、设备喊话都走这条）。没在跑就把进度记录清零——
    // **任务不推"结束"那一发**：收尾必放锁，而放锁是事件，窗口重扫到这儿时 running() 已为假
    // （详见 AcqTask::progressed 上方那段）。
    void refreshRunState()
    {
        if (!task_.running())
        {
            beam_ = -1;
            phase_ = AcqTask::Phase::Idle;
            delivered_ = 0;
        }
        paintRun(task_.running());
    }

    // 运行那一小块的**唯一落笔处**：状态行、已采集、罗盘当前束、计划表当前行。
    // running 由调用方传而不在体内现问，是因为**协程体推的第一发进度发生在 `startXxx` 内部**
    // ——协程是 eager 的，body 在 `coro_.reset(...)` 接手之前就跑到了第一个 step()，
    // 那一拍 `task_.running()` 读到的还是上一个（空的）协程槽。有进度可推本身就是"在跑"的证据。
    void paintRun(const bool running)
    {
        runState_->setText(running ? QStringLiteral("<span style='color:#9A5B13'>●</span> 运行中 · %1%2")
                                         .arg(beamText(), phaseText(phase_))
                                   : QStringLiteral("<span style='color:#8A969C'>●</span> 空闲"));
        runDone_->setText(delivered_ > 0 ? QStringLiteral("%1 次").arg(delivered_) : QStringLiteral("—"));
        compass_->setCurrent(beam_);
        highlightPlanRow();
    }

    // 分母用**开始时快照下来的**束数，不用右栏当下的——类型下拉框运行中照样能改（UI 不做交互门控），
    // 现问就会读到跟本次任务无关的数。单轴只有一束，"第 1/1 束"是废话，那种形状不写。
    //
    // **残余（明码记下）**：罗盘与计划表画的仍是**当下右栏**的预览，运行中改方位角 / 类型，
    // 高亮就落在一张与在跑的任务不同的图上。这不是本次引入的——"预览即按当下参数真下单"是既有语义
    // （右栏那行提示已写明"运行中改这里不影响本次"）。真要对齐，得让预览在运行期整个冻结，那是另一件事。
    [[nodiscard]] QString beamText() const
    {
        return beam_ >= 0 && runBeams_ > 1 ? QStringLiteral("第 %1/%2 束 · ").arg(beam_ + 1).arg(runBeams_)
                                           : QString();
    }

    [[nodiscard]] static QString phaseText(const AcqTask::Phase phase)
    {
        switch (phase)
        {
        case AcqTask::Phase::Moving:
            return QStringLiteral("云台前往");
        case AcqTask::Phase::Settling:
            return QStringLiteral("沉降等待");
        case AcqTask::Phase::Acquiring:
            return QStringLiteral("采集中");
        case AcqTask::Phase::Idle:
            break;
        }
        return QStringLiteral("准备中"); // 在跑但还没进内循环：拿锁与逐卡 prepare 那一小段
    }

    // 把当前束那一行的底色点出来（只改底色、不动内容）。计划表一重建就得再调一次。
    void highlightPlanRow()
    {
        const QBrush on(QColor(154, 91, 19, 40)); // 任务色的淡底，与罗盘同一支色
        for (int row = 0; row < planTable_->rowCount(); ++row)
            for (int col = 0; col < planTable_->columnCount(); ++col)
                if (auto *item = planTable_->item(row, col))
                    item->setBackground(row == beam_ ? on : QBrush());
    }

    void setCell(const int row, const int column, const QString &text)
    {
        auto *item = new QTableWidgetItem(text);
        item->setTextAlignment(Qt::AlignCenter);
        planTable_->setItem(row, column, item);
    }

    [[nodiscard]] static QString degrees(const double v) { return QString::number(v, 'f', 2) + QStringLiteral("°"); }

    // 刷可选采集卡的状态：**直接问设备那一行字**（事实源只有 DeviceBase::status 一处）。
    void refreshCards()
    {
        for (const auto &row : cards_)
            row.state->setText(row.card.get().device().status());
    }

    // 刷可选云台：**状态就写在条目文字里**（2026-09-21 用户）——下拉框一拉开，哪台空闲、哪台被谁
    // 占着、哪台没连接一次看全，不必先点中一条再去别处找。事实源同样只有 DeviceBase::status 一处。
    // `setItemText` 不动 currentIndex、也不发选择信号，故这一口随便刷，不会把用户的选择搅了。
    void refreshGimbals()
    {
        for (int i = 0; i < static_cast<int>(gimbals_.size()); ++i)
            gimbal_->setItemText(i, QStringLiteral("%1 — %2").arg(gimbals_[i].second,
                                                                  gimbals_[i].first.get().device().status()));
    }

    [[nodiscard]] static QLabel *heading(const QString &text)
    {
        auto *label = new QLabel(text);
        QFont bold = label->font();
        bold.setBold(true);
        label->setFont(bold);
        return label;
    }

    [[nodiscard]] static QLabel *note(const QString &text)
    {
        auto *label = new QLabel(text);
        label->setWordWrap(true);
        label->setForegroundRole(QPalette::PlaceholderText);
        return label;
    }

    // 世界系角度输入范围的事实源：世界模型（三正交轴虚拟云台）的关节作动范围。
    static inline const WorldModel kWorld{};

    // 一张可选采集卡：设备、显示名、勾选框、占用状态。
    struct CardRow
    {
        std::reference_wrapper<DAQDeviceBase> card;
        QString name;
        QCheckBox *pick;
        QLabel *state;
    };

    // ── 控件（布局接管所有权）──
    QComboBox *type_ = new QComboBox;
    QComboBox *gimbal_ = new QComboBox; // 条目文字 = 显示名 + 状态（见 refreshGimbals）
    QVBoxLayout *cardList_ = new QVBoxLayout;
    QFormLayout *planForm_ = new QFormLayout;
    DirectoryPicker *saveDir_ = nullptr;
    BeamCompass *compass_ = new BeamCompass;
    QTableWidget *planTable_ = new QTableWidget(0, 5);
    QLabel *planHint_ = new QLabel;
    QLabel *runState_ = new QLabel;
    QLabel *runDone_ = new QLabel;
    QLabel *runScope_ = new QLabel;
    QLabel *runSince_ = new QLabel;

    // 进度的这份记录 = AcqTask 推来的最近一发（没在跑时是出生态）。存着是为了让"设备喊话 → 窗口
    // 重扫本页"那条路也能按原样重画，而不是把进度抹平。
    int beam_ = -1;                               // 当前束的计划下标，−1 = 没在跑
    AcqTask::Phase phase_ = AcqTask::Phase::Idle; // 在做什么
    int delivered_ = 0;                           // 本次开始以来交付了几次
    int runBeams_ = 0;                            // 开始那一刻的束数（"第 n/N 束"的分母，见 beamText）

    std::vector<std::pair<std::reference_wrapper<GMBDeviceBase>, QString>> gimbals_;
    std::vector<CardRow> cards_;

    // 任务日志须声明在参数与任务之前（它们的消息回调捕获它；任务协程也往里写）。
    DeviceLog log_;

    // ── 参数（值由本页保管）──
    DoubleParamForLineEdit elevation_{QStringLiteral("高度角（°）"), 60.0, kWorld.axis(1).min(), kWorld.axis(1).max(),
                                      log_.poster()};
    DoubleParamForLineEdit az0_{QStringLiteral("方位角 1（°）"), 0.0, kWorld.axis(0).min(), kWorld.axis(0).max(), log_.poster()};
    DoubleParamForLineEdit az1_{QStringLiteral("方位角 2（°）"), 90.0, kWorld.axis(0).min(), kWorld.axis(0).max(), log_.poster()};
    DoubleParamForLineEdit az2_{QStringLiteral("方位角 3（°）"), 180.0, kWorld.axis(0).min(), kWorld.axis(0).max(), log_.poster()};
    DoubleParamForLineEdit az3_{QStringLiteral("方位角 4（°）"), 270.0, kWorld.axis(0).min(), kWorld.axis(0).max(), log_.poster()};
    IntParamForLineEdit settle_{QStringLiteral("沉降（s）"), 2, 0, 600, log_.poster()};
    IntParamForLineEdit accum_{QStringLiteral("累积时间（s，各卡）"), 10, 1, 3600, log_.poster()};
    BoolForCheckBox save_{QStringLiteral("保存数据"), false, log_.poster()};

    // 声明最末 → 最先析构：~AcqTask 先把在跑的协程 cancel 到 co_return（此时日志与设备都还活着）。
    // 协程持设备引用，本页必须先于设备析构（窗口成员序：装配根在前）。
    AcqTask task_{QStringLiteral("采集任务"), log_.poster()};
};
