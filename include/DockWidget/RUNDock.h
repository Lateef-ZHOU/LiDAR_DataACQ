#pragma once
#include <QDockWidget>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QWidget>
#include <functional>
#include "Algorithm/SO3.h"        // Wrap360（四轴等距）
#include "Algorithm/SiteCalibration.h" // 站点标定估计（estimateFromSamples）
#include "AppConfig.h" // 应用宪法（RUN 编排/标定默认值直读——同域直读，不走结构体摆渡）
#include "Params/DualParamForLineEdit.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "Device/DeviceBase/DeviceCoro.h" // DeviceCoro / TryLock / RunAwaiter（自持标定指向协程）
#include "Device/hfnlDAQ/HfnlRunSide.h" // 型号夹宪法（采集时长范围直读——UI 直读者）
#include "Device/DeviceHub.h"      // 装配根：型号级 sqaf()（标定指向协程 / 采集时长）
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：三个 startXxxAcq + stopAcq
#include "Widgets/AppStatusBar.h"

// 采集页顶部"站点标定参数"区段（定轴/四轴共用；header-only 故 inline）。
inline void addCalibSection(QFormLayout *form, const DoubleParamForLineEdit &zeroAzimuth,
                            const DoubleParamForLineEdit &zeroElevation, const DoubleParamForLineEdit &zeroRoll,
                            QPushButton *pasteBtn)
{
    auto *sec = new QLabel(QStringLiteral("站点标定参数"));
    auto f = sec->font();
    f.setBold(true);
    sec->setFont(f);
    form->addRow(sec);
    form->addRow(zeroAzimuth.label(), zeroAzimuth.edit());
    form->addRow(zeroElevation.label(), zeroElevation.edit());
    form->addRow(zeroRoll.label(), zeroRoll.edit());
    form->addRow(pasteBtn);
}

// ============================================================
// RUNDock — 采集运行面板（QDockWidget 子类，纯头实现，自包含）：定轴 / 四轴 / 站点标定
// 三页。两类接线全部 PMF 具名槽（receiver=this，~RUNDock 自动断连）：
//   · 跨层：开始/停止采集 → runManager_.startAcq / stopAcq；
//   · 纯 UI 内部联动：四轴等距 +90°、从工具页导入标定、四点计算标定。
// 计算输出只读（setEnabled(false)）是纯控件配置，留在 buildSiteCalibTab。
// ============================================================
class RUNDock : public QDockWidget {
    Q_OBJECT

public:
    // 参数直读宪法（本 Dock 与 AppConfig 同域直读）。世界系方位/高度角输入范围直取 kWorld
    // （世界模型关节）、累积时长直读 HfnlConfig::duration*——均非 AppConfig 参数。
    // TODO(多卡)：采集页时长范围暂取国实卡常量；两卡同连后应随"采集用哪张卡"的选择走（选卡 UI 未建）。

private:
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    DeviceHub &hub_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

    // 世界系角度输入范围的事实源：世界模型（三正交轴虚拟云台）的关节作动范围 az[0,360]/el[-90,90]。
    // 不再借云台轴范围（那是框架混用——零位不为零时会错误挡住可达的世界目标）；"云台够不够得着"
    // 由 RunPlan→toAngles(nullopt)→valid() 结构性把关，输入框只管世界系自身的定义域。
    static inline const WorldModel kWorld{};

public:
    explicit RUNDock(AppStatusBar &status, RUNManager &runManager, DeviceHub &hub,
                     QWidget *parent = nullptr)
        : QDockWidget("采集运行面板", parent), status_(status), runManager_(runManager), hub_(hub),
          fixed(showMsg_), four(showMsg_), siteCalib(showMsg_)
    {
        auto *tab = new QTabWidget(this);
        tab->setUsesScrollButtons(false);
        tab->setElideMode(Qt::ElideNone);
        tab->addTab(buildFixedAxisTab(), "定轴采集");
        tab->addTab(buildFourAxisTab(), "四轴采集");
        tab->addTab(buildSiteCalibTab(), "站点标定");
        setWidget(tab);

        // ── 跨层：开始/停止采集（receiver=this；停止直接 PMF 到管理器槽）──
        connect(fixed.btnStart, &QPushButton::clicked, this, &RUNDock::onFixedStart);
        connect(fixed.btnStop, &QPushButton::clicked, &runManager_, &RUNManager::stopAcq);
        connect(four.btnStart, &QPushButton::clicked, this, &RUNDock::onFourStart);
        connect(four.btnStop, &QPushButton::clicked, &runManager_, &RUNManager::stopAcq);

        // ── 纯 UI 内部联动：导入标定 + 计算标定 ──
        connect(fixed.btnPaste, &QPushButton::clicked, this, &RUNDock::onFixedPaste);
        connect(four.btnPaste, &QPushButton::clicked, this, &RUNDock::onFourPaste);
        connect(siteCalib.btnCompute, &QPushButton::clicked, this, &RUNDock::onCompute);
        connect(siteCalib.btnGoto1, &QPushButton::clicked, this, &RUNDock::onGoto1);
        connect(siteCalib.btnGoto2, &QPushButton::clicked, this, &RUNDock::onGoto2);
        connect(siteCalib.btnGoto3, &QPushButton::clicked, this, &RUNDock::onGoto3);
        connect(siteCalib.btnGoto4, &QPushButton::clicked, this, &RUNDock::onGoto4);

        // ── 四轴等距 +90° 联动 ──
        connect(&four.h1, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH1Edited);
        connect(&four.h2, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH2Edited);
        connect(&four.h3, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH3Edited);
        connect(&four.h4, &DoubleParamForLineEdit::valueEdited, this, &RUNDock::onH4Edited);
        connect(&four.equidistant, &BoolForCheckBox::toggled, this, &RUNDock::onEquidistantToggled);
    }

    // ── 定轴采集（站点标定三元组 + 方位角 + 高度角；默认值/范围直读 AppConfig）────────────
    struct Fixed {
        explicit Fixed(const std::function<void(const QString &)> &m)
            : zeroAzimuth("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, m),
              zeroElevation("零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              zeroRoll("零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              hAngle("方位角", AppConfig::RUNFixedAxis::hAngle, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              vAngle("高度角", AppConfig::RUNFixedAxis::vAngle, kWorld.axis(1).min(), kWorld.axis(1).max(), m),
              duration("累积时长（s）", HfnlConfig::durationDefault, HfnlConfig::durationMin, HfnlConfig::durationMax, m) {}
        DoubleParamForLineEdit zeroAzimuth;
        DoubleParamForLineEdit zeroElevation;
        DoubleParamForLineEdit zeroRoll;
        DoubleParamForLineEdit hAngle;
        DoubleParamForLineEdit vAngle;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
        QPointer<QPushButton> btnPaste = new QPushButton("从工具页导入标定");
    } fixed;

    // ── 四轴采集（等距/自定合并；+90° 等距联动现为 RUNDock 的 PMF 槽；默认值直读 AppConfig）──
    struct Four {
        explicit Four(const std::function<void(const QString &)> &m)
            : zeroAzimuth("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, m),
              zeroElevation("零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              zeroRoll("零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              equidistant("等距约束", AppConfig::RUNFourAxis::equidistant, m),
              snake("蛇形扫描（往复，免轮末跨零绕回）", true, m),
              h1("方位角① （°）", AppConfig::RUNFourAxis::h1, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              h2("方位角② （°）", AppConfig::RUNFourAxis::h2, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              h3("方位角③ （°）", AppConfig::RUNFourAxis::h3, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              h4("方位角④ （°）", AppConfig::RUNFourAxis::h4, kWorld.axis(0).min(), kWorld.axis(0).max(), m),
              vAngle("高度角（°）", AppConfig::RUNFourAxis::vAngle, kWorld.axis(1).min(), kWorld.axis(1).max(), m),
              duration("累积时长（s）", HfnlConfig::durationDefault, HfnlConfig::durationMin, HfnlConfig::durationMax, m) {}
        DoubleParamForLineEdit zeroAzimuth;
        DoubleParamForLineEdit zeroElevation;
        DoubleParamForLineEdit zeroRoll;
        BoolForCheckBox equidistant;
        BoolForCheckBox snake;
        DoubleParamForLineEdit h1;
        DoubleParamForLineEdit h2;
        DoubleParamForLineEdit h3;
        DoubleParamForLineEdit h4;
        DoubleParamForLineEdit vAngle;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
        QPointer<QPushButton> btnPaste = new QPushButton("从工具页导入标定");
    } four;

    // ── 站点标定（四点 + 计算 + 只读输出；默认值/范围直读 AppConfig::SiteCalib）────────────
    struct SiteCalib {
        explicit SiteCalib(const std::function<void(const QString &)> &m)
            : tiltExcite("俯仰激励角（°，30~60）", AppConfig::SiteCalib::gimbalTiltExcite,
                         AppConfig::SiteCalib::gimbalTiltExciteMin, AppConfig::SiteCalib::gimbalTiltExciteMax, m),
              point1("① 云台 pan=0° tilt=0°", "方位角", AppConfig::SiteCalib::azimuth1, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              point2("② 云台 pan=90° tilt=+激励角", "方位角", AppConfig::SiteCalib::azimuth2, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              point3("③ 云台 pan=180° tilt=0°", "方位角", AppConfig::SiteCalib::azimuth3, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              point4("④ 云台 pan=270° tilt=+激励角", "方位角", AppConfig::SiteCalib::azimuth4, AppConfig::SiteCalib::azimuthMin,
                     AppConfig::SiteCalib::azimuthMax, "高度角", AppConfig::SiteCalib::elevation,
                     AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              roll1("翻滚角", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              roll2("翻滚角", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              roll3("翻滚角", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              roll4("翻滚角", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              outZeroAzimuth("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth,
                             AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, m),
              outZeroElevation("零位高度角（°）", AppConfig::SiteCalib::zeroElevation,
                               AppConfig::SiteCalib::elevationMin, AppConfig::SiteCalib::elevationMax, m),
              outZeroRoll("零位翻滚角（°）", AppConfig::SiteCalib::zeroRoll,
                          AppConfig::SiteCalib::rollMin, AppConfig::SiteCalib::rollMax, m),
              outResidual("拟合角残差（°）", 0.0, AppConfig::SiteCalib::azimuthMin, AppConfig::SiteCalib::azimuthMax, m) {}
        DoubleParamForLineEdit tiltExcite; ///< 俯仰激励角（°，[30,60]）：点②④的云台 tilt，用户可调
        DualDoubleParamForLineEdit point1;
        DualDoubleParamForLineEdit point2;
        DualDoubleParamForLineEdit point3;
        DualDoubleParamForLineEdit point4;
        DoubleParamForLineEdit roll1; ///< 各点手机实测翻滚角（°）——手机放歪时此列非 0，标定据此解出 COMPASS
        DoubleParamForLineEdit roll2;
        DoubleParamForLineEdit roll3;
        DoubleParamForLineEdit roll4;
        QPointer<QPushButton> btnGoto1 = new QPushButton("前往"); ///< 驱动云台到点①位姿（pan=0/tilt=0）
        QPointer<QPushButton> btnGoto2 = new QPushButton("前往"); ///< 点②（pan=90/tilt=激励角）
        QPointer<QPushButton> btnGoto3 = new QPushButton("前往"); ///< 点③（pan=180/tilt=0）
        QPointer<QPushButton> btnGoto4 = new QPushButton("前往"); ///< 点④（pan=270/tilt=激励角）
        QPointer<QPushButton> btnCompute = new QPushButton("计算标定");
        DoubleParamForLineEdit outZeroAzimuth;
        DoubleParamForLineEdit outZeroElevation;
        DoubleParamForLineEdit outZeroRoll;
        DoubleParamForLineEdit outResidual;
    } siteCalib;

private slots:
    // 跨层：开始采集（停止直接 PMF 到 &RUNManager::stopAcq，无需槽）。
    void onFixedStart()
    {
        // 定轴 = 单世界目标：零位姿态（世界系 {方位/高度/翻滚}）+ 方位角 + 高度角。
        // **零位的翻滚要当真**：基座歪着架就会让同一组 pan/tilt 指到别处，故三个数都显式给。
        // 校验器已把三个输入框钉在世界系各轴的定义域内，故 `at` 恒有值，直接解引用。
        runManager_.startFixedAcq(*WorldModel::at(fixed.zeroAzimuth.value(),
                                                 fixed.zeroElevation.value(),
                                                 fixed.zeroRoll.value()),
                                  fixed.hAngle.value(), fixed.vAngle.value(), /*save=*/true,
                                  QStringLiteral("FixedAxis"), fixed.duration.value());
    }
    void onFourStart()
    {
        // 四轴 = 4 个世界方位角共用一个高度角。**扫描方式两选一**：
        //   · 蛇形（默认）—— 0,1,2,3,2,1,0,… 往复，省掉轮末跨零绕回近一圈那一跳（本云台无
        //     滑环）。用户反映循环式效率太低，正是被那一跳拖的。
        //   · 循环 —— 0,1,2,3 循环，保留作对照。
        const WorldModel zero = *WorldModel::at(four.zeroAzimuth.value(),
                                                four.zeroElevation.value(),
                                                four.zeroRoll.value());
        const QVector<double> az{four.h1.value(), four.h2.value(), four.h3.value(), four.h4.value()};
        if (four.snake.value())
            runManager_.startSnakeAcq(zero, az, four.vAngle.value(), /*save=*/true,
                                      QStringLiteral("FourAxis"), four.duration.value());
        else
            runManager_.startCycleAcq(zero, az, four.vAngle.value(), /*save=*/true,
                                      QStringLiteral("FourAxis"), four.duration.value());
    }

    // 纯 UI：从工具页导入标定（把 siteCalib 只读输出拷进采集页零位三元组）
    void onFixedPaste()
    {
        fixed.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
        fixed.zeroElevation.setValue(siteCalib.outZeroElevation.value());
        fixed.zeroRoll.setValue(siteCalib.outZeroRoll.value());
        status_.showMessage("已从工具页导入站点标定参数");
    }
    void onFourPaste()
    {
        four.zeroAzimuth.setValue(siteCalib.outZeroAzimuth.value());
        four.zeroElevation.setValue(siteCalib.outZeroElevation.value());
        four.zeroRoll.setValue(siteCalib.outZeroRoll.value());
        status_.showMessage("已从工具页导入站点标定参数");
    }

    // 前往标定点位姿：驱动云台到该点 pan/tilt（点②④的 tilt = 用户设的激励角，与 onCompute 保持一致）。
    void onGoto1() { gotoPose(0.0, 0.0); }
    void onGoto2() { gotoPose(90.0, siteCalib.tiltExcite.value()); }
    void onGoto3() { gotoPose(180.0, 0.0); }
    void onGoto4() { gotoPose(270.0, siteCalib.tiltExcite.value()); }

    // 标定指向是本页工作流的意图，协程**自持**（RUNManager 只留采集编排；DeviceCoro 已出栈为
    // 设备栈调用面）——与云台自测试（GMBDock）/ 采集 RUN 的互斥由设备锁天然保证（占用则失败弹消息）。
    void gotoPose(const double pan, const double tilt)
    {
        if (pointingCoro_ && !pointingCoro_->done())
        {
            status_.showMessage("云台 指向正在进行中");
            return;
        }
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        pointingCoro_.reset(new DeviceCoro(runPointingCoro(*PanTiltModel::at(pan, tilt))));
    }

    // 纯 UI：四点 → EstimateSiteCalib → 写只读输出
    void onCompute()
    {
        // 云台姿态(pan 0/90/180/270，隔点抬 tilt 激励) 经物理模型 kModel(PanTiltModel) 建；手机实测**世界系
        // 全朝向**(方位/高度/翻滚) 经 WorldModel 建。tilt 激励(gimbalTiltExcite)令相邻相对转轴不共线 →
        // 手眼可解出 COMPASS(R_offset)，手机放歪(roll≠0)也被正确标定（全 tilt=0 会退化成只解 R_base）。
        // **一个位姿一个对象**（2026-09-12）：从前是同一台模型被求值于八个作动量，如今八个位姿
        // 就是八次具名构造。云台那四个位形与手机那四个朝向都由校验器钉在各自定义域内，故
        // `at` 恒有值，直接解引用。
        const double T = siteCalib.tiltExcite.value(); // 用户选的俯仰激励角（点②④）
        const auto gmbAt = [](const double pan, const double tilt)
        { return PanTiltModel::at(pan, tilt)->toOrientation(); };
        const auto worldAt = [](const auto &pt, const auto &roll)
        { return WorldModel::at(pt.first(), pt.second(), roll.value())->toOrientation(); };
        const QList<SiteCalibration::Sample> samples = {
            {gmbAt(0.0, 0.0),   worldAt(siteCalib.point1, siteCalib.roll1)},
            {gmbAt(90.0, T),    worldAt(siteCalib.point2, siteCalib.roll2)},
            {gmbAt(180.0, 0.0), worldAt(siteCalib.point3, siteCalib.roll3)},
            {gmbAt(270.0, T),   worldAt(siteCalib.point4, siteCalib.roll4)},
        };
        const auto r = SiteCalibration::estimateFromSamples(samples);
        if (!r.ok) {
            status_.showMessage("站点标定失败：朝向数据自相矛盾或样本不足");
            return;
        }
        // r.base 是基座零位的世界系朝向 → 反解成一台摆好的世界系模型，三个读口直接显示。
        // WorldModel 三轴范围覆盖 intrinsicXYZ 值域，反解恒摆得成，直接解引用。
        const auto base = WorldModel{}.solvedFrom(r.base);
        const auto &b = static_cast<const WorldModel &>(*base);
        siteCalib.outZeroAzimuth.setValue(b.azimuth());
        siteCalib.outZeroElevation.setValue(b.elevation());
        siteCalib.outZeroRoll.setValue(b.roll());
        siteCalib.outResidual.setValue(r.residualDeg);
        status_.showMessage(r.residualDeg > 1.0
                                ? QString("站点标定完成，但残差偏大 (%1°)，请检查各点测量").arg(r.residualDeg, 0, 'f', 2)
                                : "站点标定完成");
    }

    // 纯 UI：四轴等距 +90° 联动（仅勾选时生效；setValue 走 QSignalBlocker 不递归）
    void onH1Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = SO3::Wrap360(four.h1.value());
        four.h2.setValue(SO3::Wrap360(b + 90.0));
        four.h3.setValue(SO3::Wrap360(b + 180.0));
        four.h4.setValue(SO3::Wrap360(b + 270.0));
    }
    void onH2Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = SO3::Wrap360(four.h2.value());
        four.h1.setValue(SO3::Wrap360(b + 270.0));
        four.h3.setValue(SO3::Wrap360(b + 90.0));
        four.h4.setValue(SO3::Wrap360(b + 180.0));
    }
    void onH3Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = SO3::Wrap360(four.h3.value());
        four.h1.setValue(SO3::Wrap360(b + 180.0));
        four.h2.setValue(SO3::Wrap360(b + 270.0));
        four.h4.setValue(SO3::Wrap360(b + 90.0));
    }
    void onH4Edited()
    {
        if (!four.equidistant.value()) { return; }
        const double b = SO3::Wrap360(four.h4.value());
        four.h1.setValue(SO3::Wrap360(b + 90.0));
        four.h2.setValue(SO3::Wrap360(b + 180.0));
        four.h3.setValue(SO3::Wrap360(b + 270.0));
    }
    void onEquidistantToggled(const bool on)
    {
        if (!on) { return; }
        const double b = SO3::Wrap360(four.h1.value());
        four.h2.setValue(SO3::Wrap360(b + 90.0));
        four.h3.setValue(SO3::Wrap360(b + 180.0));
        four.h4.setValue(SO3::Wrap360(b + 270.0));
    }

private:
    // 标定指向协程（仅占 GMB 锁；无独立停止按钮——重复点前往即"停旧启新"，采集/测试占用时失败弹消息）
    DeviceCoro runPointingCoro(PanTiltModel target)
    {
        // 锁段 = 剩余整条协程，放锁 = final_suspend 令牌自杀。本协程体内无直呼口，故不留
        // 令牌局部量，就地判空即可（空令牌 = 没锁上）。
        if ((co_await TryLock{hub_.sqaf()}).expired())
        {
            status_.showMessage("云台 已被占用或 设备 未连接");
            co_return false;
        }

        status_.showMessage(QString("云台 前往标定位 (%1°, %2°)...")
                                .arg(target.pan(), 0, 'f', 2)
                                .arg(target.tilt(), 0, 'f', 2));
        // 超时不出协程：看门狗在 Device 内换斗重发指向命令（重试是设备内政），故无重试环。
        auto &ptz = hub_.sqaf();
        if ((co_await RunAwaiter{ptz, ptz.makeCollector(SqafMoveMeta{.target = target})})
                .empty()) // 空名单 = 没成
        {
            status_.showMessage("云台 指向失败 / 设备断开 / 已取消");
            co_return false;
        }
        status_.showMessage("云台 已到标定位");
        co_return true;
    }

    QWidget *buildFixedAxisTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        addCalibSection(form, fixed.zeroAzimuth, fixed.zeroElevation, fixed.zeroRoll, fixed.btnPaste);
        form->addRow(fixed.hAngle.label(), fixed.hAngle.edit());
        form->addRow(fixed.vAngle.label(), fixed.vAngle.edit());
        form->addRow(fixed.duration.label(), fixed.duration.edit());
        form->addRow(fixed.btnStart);
        form->addRow(fixed.btnStop);
        return item;
    }

    QWidget *buildFourAxisTab()
    {
        auto *item = new QWidget;
        auto *form = new QFormLayout(item);
        addCalibSection(form, four.zeroAzimuth, four.zeroElevation, four.zeroRoll, four.btnPaste);
        form->addRow(four.equidistant.checkBox());
        form->addRow(four.h1.label(), four.h1.edit());
        form->addRow(four.h2.label(), four.h2.edit());
        form->addRow(four.h3.label(), four.h3.edit());
        form->addRow(four.h4.label(), four.h4.edit());
        form->addRow(four.vAngle.label(), four.vAngle.edit());
        form->addRow(four.duration.label(), four.duration.edit());
        form->addRow(four.snake.checkBox());
        form->addRow(four.btnStart);
        form->addRow(four.btnStop);
        return item;
    }

    QWidget *buildSiteCalibTab()
    {
        siteCalib.outZeroAzimuth.edit()->setEnabled(false);
        siteCalib.outZeroElevation.edit()->setEnabled(false);
        siteCalib.outZeroRoll.edit()->setEnabled(false);
        siteCalib.outResidual.edit()->setEnabled(false);

        auto *item = new QWidget;
        auto *form = new QFormLayout(item);

        const auto bold = [](QLabel *l) {
            auto f = l->font();
            f.setBold(true);
            l->setFont(f);
            return l;
        };
        // 每个测量点两行（压窄）：行1 = 位姿标签 + [前往]（驱动云台到该 pan/tilt）；
        // 行2 = [方位角][高度角][翻滚角] 并排——手机在该云台位姿下实测的世界系全朝向。
        const auto addPointRow = [&](const DualDoubleParamForLineEdit &dp, const DoubleParamForLineEdit &roll,
                                     QPushButton *goBtn) {
            form->addRow(dp.label(), goBtn);
            auto *hb = new QHBoxLayout;
            hb->setContentsMargins(0, 0, 0, 0);
            hb->addWidget(dp.firstEdit());
            hb->addWidget(dp.secondEdit());
            hb->addWidget(roll.edit());
            form->addRow(hb);
        };

        form->addRow(bold(new QLabel(QStringLiteral("俯仰激励角（越大越好，但确保测量仪固定）"))));
        form->addRow(siteCalib.tiltExcite.label(), siteCalib.tiltExcite.edit());

        form->addRow(bold(new QLabel(QStringLiteral("测量点（方位角 | 高度角 | 翻滚角）"))));
        addPointRow(siteCalib.point1, siteCalib.roll1, siteCalib.btnGoto1);
        addPointRow(siteCalib.point2, siteCalib.roll2, siteCalib.btnGoto2);
        addPointRow(siteCalib.point3, siteCalib.roll3, siteCalib.btnGoto3);
        addPointRow(siteCalib.point4, siteCalib.roll4, siteCalib.btnGoto4);

        form->addRow(siteCalib.btnCompute);

        form->addRow(bold(new QLabel(QStringLiteral("计算结果（只读，供采集页导入）"))));
        form->addRow(siteCalib.outZeroAzimuth.label(), siteCalib.outZeroAzimuth.edit());
        form->addRow(siteCalib.outZeroElevation.label(), siteCalib.outZeroElevation.edit());
        form->addRow(siteCalib.outZeroRoll.label(), siteCalib.outZeroRoll.edit());
        form->addRow(siteCalib.outResidual.label(), siteCalib.outResidual.edit());
        return item;
    }

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的指向 cancel 到 co_return，设备（RUNManager
    // 成员，声明先于各 Dock）此时仍活着。
    std::unique_ptr<DeviceCoro> pointingCoro_;
};
