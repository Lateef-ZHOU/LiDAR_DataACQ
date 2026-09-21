#pragma once
#include <memory>
#include <QGridLayout>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QString>
#include <QToolButton>
#include "AppConfig.h"                            // 串口连接默认值
#include "Device/DeviceBase/CollapsibleSection.h" // 设备页右栏分区
#include "Params/ListForComboBox.h"
#include "Params/ParamLayout.h"
#include "Params/ParamForLineEdit.h"
#include "Params/ParamForSlider.h"
#include <optional>
#include <array>
#include <utility>
#include <vector>
#include <QByteArray>
#include <QtEndian>        // qFromBigEndian（常态灶解应答帧码字段）
#include <QtGlobal>
#include "Algorithm/SO3.h" // PanTiltModel（造斗收的目标位形）
#include "Device/DeviceBase/SerialHandle.h" // 连接机制 SerialHandle
#include "Device/GMBDevice.h"               // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/sqafGMB/SqafConfig.h"  // 型号夹宪法
#include "Device/sqafGMB/SqafRunSide.h" // 运行侧：词汇典 + 运动意图 + 意图 → 指令

// ============================================================
// SqafDevice.h — sqaf 云台型号夹的**官邸**（词汇典 / 运动参数 / 收集器 / 规格住
// SqafRunSide.h）。信封（FF/地址/校验和）归 SerialHandle，中间 4 字节的高层协议整本归本夹。
// 换异构云台 = 平行新增型号夹（编排层不动）；换同构云台 = 只改词汇典里的 pan*/tilt*。
// ============================================================

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 hfnlDAQ）。补四件：
//   ① **造斗只走族口**：makeMoveCollector 照位形造族级收集器（2026-09-16 型号收集器与型号专有造斗口删除，
//      方向键连动只直发）；实时回显归族层常态灶（本官邸只填解析口 decodeStream）；
//   ② 设备页云台指令直发（预置位 / 自检 / 角度回传开关 / 查询）——0xd3/0xc8 等魔法码住本类常量，
//      不外泄 UI；直发验锁统一在 Device::send（canEngage）；
//   ③ **是一台 pan-tilt 云台**：族层写死用 `PanTiltModel` 反解与表达位形（2026-09-13）。演进同 Mczt：
//      kModel 静态持有 → 继承 → 连继承也删（零读者）。本卡的角度输入范围仍取宪法，消费者是 UI 校验器。
// 注：族根**类型别名** SerialDevice 已退役（同 PcapDevice，理由见 HfnlDevice.h；与连接层
// 文件后来改名 SerialHandle.h 是两件事）。
//   ④ **设备页分区**（2026-09-14 用户裁定，由退场的 SqafPage 搬来）：设备连接、设备控制两块现做现交，见类尾。
// ============================================================
class SqafDevice final : public GMBDevice<SerialHandle>
{
    Q_OBJECT
    // ── QML 面（2026-09-21）：本官邸的参数对象交给自己那两份 .qml（见 qml/Sqaf*.qml）──
    // **一律用 Q_PROPERTY，不用 Q_INVOKABLE 读口**：QML 引擎对"属性读回的 QObject*"默认
    // CppOwnership（不会去删），而 Q_INVOKABLE 的返回值默认归 JS 所有——那会把设备成员删掉。
    Q_PROPERTY(QObject *angleChart READ angleChartObj CONSTANT)
    Q_PROPERTY(QObject *serialPort READ serialPortParam CONSTANT)
    Q_PROPERTY(QObject *baudRate READ baudRateParam CONSTANT)
    Q_PROPERTY(QObject *dataBits READ dataBitsParam CONSTANT)
    Q_PROPERTY(QObject *stopBits READ stopBitsParam CONSTANT)
    Q_PROPERTY(QObject *parity READ parityParam CONSTANT)
    Q_PROPERTY(QObject *hSpeed READ hSpeedParam CONSTANT)
    Q_PROPERTY(QObject *vSpeed READ vSpeedParam CONSTANT)
    Q_PROPERTY(QObject *hAngle READ hAngleParam CONSTANT)
    Q_PROPERTY(QObject *vAngle READ vAngleParam CONSTANT)
    Q_PROPERTY(QObject *preset READ presetParam CONSTANT)
    Q_PROPERTY(QObject *mountAzimuth READ mountAzimuthParam CONSTANT)
    Q_PROPERTY(QObject *mountElevation READ mountElevationParam CONSTANT)
    Q_PROPERTY(QObject *mountRoll READ mountRollParam CONSTANT)

public:
    [[nodiscard]] QObject *serialPortParam() { return &serialPort_; }
    [[nodiscard]] QObject *baudRateParam() { return &baudRate_; }
    [[nodiscard]] QObject *dataBitsParam() { return &dataBits_; }
    [[nodiscard]] QObject *stopBitsParam() { return &stopBits_; }
    [[nodiscard]] QObject *parityParam() { return &parity_; }
    [[nodiscard]] QObject *hSpeedParam() { return &hSpeed_; }
    [[nodiscard]] QObject *vSpeedParam() { return &vSpeed_; }
    [[nodiscard]] QObject *hAngleParam() { return &hAngle_; }
    [[nodiscard]] QObject *vAngleParam() { return &vAngle_; }
    [[nodiscard]] QObject *presetParam() { return &preset_; }


public:
    using GMBDevice::GMBDevice;

    // （公开的词汇直发口 sendPresetting / sendSelfCheck / sendAngleRealtime / sendQueryLongitude / sendQueryLatitude
    //  于 2026-09-16 删除：零外部调用者，唯一使用者是本类设备页的槽；而直发要验锁并记日志，槽改走私有 issueCommands。）

private:
    // 云台族可变点之一（NVI）：照目标位形造一只**族级收集器**（2026-09-16：型号不再有收集器类）。本卡的角度定位
    // 不带速度字段，故除位形外无可填——族口 collectorFor 在此正好一一对应。任务接口处把位形拆成意图两数，
    // 过行程检查（SqafVocab::withinTravel，与设备页直发同一道）后，交出启动 / 停机指令、容差、时限。
    [[nodiscard]] std::shared_ptr<GMBCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 解不出位形：空份额往上走，失败路是响的（见族口那侧的注）
        const SqafMoveMeta meta{.pan = target->pan(), .tilt = target->tilt()};
        if (!SqafVocab::withinTravel(meta))
            return nullptr;
        return std::make_shared<GMBCollector>(*target, SqafConfig::angleTol, SqafVocab::startOf(meta),
                                              SqafVocab::stopOf(), SqafConfig::expectedDurationMs);
    }

    // [worker] 族层常态灶的解析口：一帧 Pelco 应答 → 实测位形（回显与喂斗共用，族层按 0.5 s 采样，2026-09-16）。
    // **本卡一帧只报一根轴**（经、纬分两种应答帧），故官邸暂存两轴各自最近一次的值，每来一帧更新其中一根；
    // 两根都收到过才摆位形交出（另一根拿 0 补位就是占位冒充读数）。族层链路遂与一帧同报两轴的型号一字不差。
    // （2026-09-16 前这里攒"当前 / 上一次"四格滑窗、按字节喂型号收集器判静止；判到位改由族级收集器比较相邻两次
    //  采样的位形之后，滑窗与方向键保险一并删除。）
    // 上抛的是**完整 7 字节 Pelco 帧**（SerialHandle::onRX 只做帧头/长度/校验和三判，不剥
    // 信封）：p[3] 取应答帧型、p[4..5] 取大端码值——偏移与解码全走 SqafVocab。
    [[nodiscard]] std::optional<PanTiltModel> decodeStream(const QByteArray &raw) override
    {
        if (raw.size() < PelcoFrame::Size)
            return std::nullopt; // 短于一帧：不认（正常路径上抛恒是整帧，此判为防御）
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::Longitude:
            echoPan_ = SqafVocab::Code2Longitude(code);
            break;
        case SqafVocab::RxFrame::Latitude:
            echoTilt_ = SqafVocab::Code2Latitude(code);
            break;
        default:
            return std::nullopt; // 非经纬度应答：不回显、不喂斗
        }
        if (!echoPan_ || !echoTilt_)
            return std::nullopt; // 两轴还没凑齐一对：不交半对
        return PanTiltModel::at(*echoPan_, *echoTilt_);
    }

    // [仅 worker] 两轴各自最近一次的应答值，各自可空——"没收到过"不得冒充"收到过 0"。
    std::optional<double> echoPan_;
    std::optional<double> echoTilt_;

    // ════════════════════════════════════════════════════════════════════════════
    // 设备页（2026-09-14）：族层 makeSections 要两块分区，本类现做现交——交出即归设备页，本类不管寿命。
    //   · 设备连接 —— 串口参数 + 连接 / 断开；
    //   · 设备控制 —— 方向与角度（九宫格点动 / 前往角度）、云台指令（预置位 / 自检 / 回传 / 查询）；族层在末尾补安装标定。
    // 按钮接本类的槽（receiver = 本设备）；输入值由本类的参数对象保管。
    // **动作一律直发**（2026-09-15 用户裁定）：这里是测试用的控制，不起 run、不拿锁、不等到位——随时能被下一条
    // 命令（包括停止、松开方向键）打断，测试阶段要的正是这个。任务里的自动控制仍走协程与锁。
    // **但验锁**（2026-09-16 用户）：验锁统一在 `Device::send`（canEngage）——设备页传空令牌 = "我不持锁"，设备空闲且
    // 已连接才放行，被任务占着一律拒并记日志（连停止也拒：任务的停止走任务页）。
    // **动作对 QML 公开**（2026-09-21）：本页已迁 QML，那两份 .qml 直接按名调这些槽
// （qml/SqafConnection.qml / qml/SqafControl.qml；按名绑定的耦合关在型号夹内部——
// QML 与官邸同作者、同目录、一起改）。
// ════════════════════════════════════════════════════════════════════════════
public slots:
    void onSerialConnect()
    {
        open(SerialParams{serialPort_.value(), baudRate_.value(), dataBits_.value(), stopBits_.value(),
                          parity_.value()});
    }
    void onSerialDisconnect() { close(); }

    // 云台指令：直发（魔法码归本类常量；先验锁，见 issueCommands）。
    void onSetPreset()
    {
        issueCommands({SqafVocab::buildPresetting(presetCode(), true)}, QString("设置预置位 %1").arg(presetCode()));
    }
    void onRecallPreset()
    {
        issueCommands({SqafVocab::buildPresetting(presetCode(), false)}, QString("取消预置位 %1").arg(presetCode()));
    }
    void onSelfCheckOn() { issueCommands({SqafVocab::buildPresetting(kSelfCheck, true)}, QStringLiteral("开启自检")); }
    void onSelfCheckOff() { issueCommands({SqafVocab::buildPresetting(kSelfCheck, false)}, QStringLiteral("关闭自检")); }
    void onAngleRealtime()
    {
        issueCommands({SqafVocab::buildPresetting(kAngleRealtime, true)}, QStringLiteral("开启角度实时回传"));
    }
    void onAngleQuery()
    {
        issueCommands({SqafVocab::buildPresetting(kAngleRealtime, false)}, QStringLiteral("角度改为手动查询"));
    }
    void onQueryH() { issueCommands({SqafVocab::makeCommand(0x00, 0x51)}, QStringLiteral("查询水平角")); }
    void onQueryV() { issueCommands({SqafVocab::makeCommand(0x00, 0x53)}, QStringLiteral("查询俯仰角")); }

    // 前往角度：组一份定位意图，走与造斗同一道行程检查与成帧（SqafVocab::withinTravel / startOf）。
    void onGoAngle()
    {
        issue(SqafMoveMeta{.pan = hAngle_.value(), .tilt = vAngle_.value()},
              QString("前往角度 (%1°, %2°)").arg(hAngle_.value(), 0, 'f', 2).arg(vAngle_.value(), 0, 'f', 2));
    }
    void onDirLeftUp() { issueMove(SqafVocab::LeftUp, speedH(), speedV()); }
    void onDirUp() { issueMove(SqafVocab::Up, 0, speedV()); }
    void onDirRightUp() { issueMove(SqafVocab::RightUp, speedH(), speedV()); }
    void onDirLeft() { issueMove(SqafVocab::Left, speedH(), 0); }
    void onDirRight() { issueMove(SqafVocab::Right, speedH(), 0); }
    void onDirLeftDown() { issueMove(SqafVocab::LeftDown, speedH(), speedV()); }
    void onDirDown() { issueMove(SqafVocab::Down, 0, speedV()); }
    void onDirRightDown() { issueMove(SqafVocab::RightDown, speedH(), speedV()); }
    void onStop() { issueCommands(SqafVocab::stopOf(), QStringLiteral("停止")); } // 与族级收集器的停机指令同一份

private:
    // ── 本官邸那两份 .qml（2026-09-21：视强是第一台迁过来的）────────────────────────
    // 布局个性化下放到 QML；C++ 这头只交身份，顶层 Repeater + Loader 摆，仍然不认识型号。
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/SqafConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/qml/SqafControl.qml"));
    }

    [[nodiscard]] CollapsibleSection *makeConnectionSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备连接"));
        auto *form = new QFormLayout;
        addParamRow(form, serialPort_);
        addParamRow(form, baudRate_);
        addParamRow(form, dataBits_);
        addParamRow(form, stopBits_);
        addParamRow(form, parity_);
        auto *btnConnect = new QPushButton(QStringLiteral("连接"));
        auto *btnDisconnect = new QPushButton(QStringLiteral("断开"));
        auto *buttons = new QHBoxLayout;
        buttons->addWidget(btnConnect);
        buttons->addWidget(btnDisconnect);
        form->addRow(buttons);
        section->addLayout(form);
        connect(btnConnect, &QPushButton::clicked, this, &SqafDevice::onSerialConnect);
        connect(btnDisconnect, &QPushButton::clicked, this, &SqafDevice::onSerialDisconnect);
        return section;
    }

    [[nodiscard]] CollapsibleSection *makeControlSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备控制"));

        // ── 方向与角度：九宫格 8 向点动（按下发、松开停）+ 中心 ■ 停止 ──
        section->addSubtitle(QStringLiteral("方向与角度"));
        auto *grid = new QGridLayout;
        grid->setSpacing(4);
        const auto addDir = [&](const QString &glyph, const int row, const int col, void (SqafDevice::*onPress)())
        {
            auto *btn = makeGridBtn(glyph);
            grid->addWidget(btn, row, col);
            connect(btn, &QToolButton::pressed, this, onPress);
            connect(btn, &QToolButton::released, this, &SqafDevice::onStop);
        };
        addDir(QStringLiteral("↖"), 0, 0, &SqafDevice::onDirLeftUp);
        addDir(QStringLiteral("↑"), 0, 1, &SqafDevice::onDirUp);
        addDir(QStringLiteral("↗"), 0, 2, &SqafDevice::onDirRightUp);
        addDir(QStringLiteral("←"), 1, 0, &SqafDevice::onDirLeft);
        addDir(QStringLiteral("→"), 1, 2, &SqafDevice::onDirRight);
        addDir(QStringLiteral("↙"), 2, 0, &SqafDevice::onDirLeftDown);
        addDir(QStringLiteral("↓"), 2, 1, &SqafDevice::onDirDown);
        addDir(QStringLiteral("↘"), 2, 2, &SqafDevice::onDirRightDown);
        auto *center = makeGridBtn(QStringLiteral("■"));
        grid->addWidget(center, 1, 1);
        connect(center, &QToolButton::clicked, this, &SqafDevice::onStop);
        section->addLayout(grid);

        auto *form = new QFormLayout;
        addParamRow(form, hSpeed_);
        addParamRow(form, vSpeed_);
        addParamRow(form, hAngle_);
        addParamRow(form, vAngle_);
        section->addLayout(form);
        auto *goAngle = new QPushButton(QStringLiteral("前往角度"));
        auto *stopNow = new QPushButton(QStringLiteral("立即停止"));
        auto *testButtons = new QHBoxLayout;
        testButtons->addWidget(goAngle);
        testButtons->addWidget(stopNow);
        section->addLayout(testButtons);
        connect(goAngle, &QPushButton::clicked, this, &SqafDevice::onGoAngle);
        connect(stopNow, &QPushButton::clicked, this, &SqafDevice::onStop);

        // ── 云台指令 ──
        section->addSubtitle(QStringLiteral("云台指令"));
        auto *presetForm = new QFormLayout;
        addParamRow(presetForm, preset_);
        section->addLayout(presetForm);
        auto *cmdGrid = new QGridLayout;
        const auto addCmd = [&](const QString &text, const int row, const int col, void (SqafDevice::*onClick)())
        {
            auto *btn = new QPushButton(text);
            cmdGrid->addWidget(btn, row, col);
            connect(btn, &QPushButton::clicked, this, onClick);
        };
        addCmd(QStringLiteral("设置预置位"), 0, 0, &SqafDevice::onSetPreset);
        addCmd(QStringLiteral("取消预置位"), 0, 1, &SqafDevice::onRecallPreset);
        addCmd(QStringLiteral("开启自检"), 1, 0, &SqafDevice::onSelfCheckOn);
        addCmd(QStringLiteral("关闭自检"), 1, 1, &SqafDevice::onSelfCheckOff);
        addCmd(QStringLiteral("角度实时回传"), 2, 0, &SqafDevice::onAngleRealtime);
        addCmd(QStringLiteral("角度手动查询"), 2, 1, &SqafDevice::onAngleQuery);
        addCmd(QStringLiteral("查询水平角"), 3, 0, &SqafDevice::onQueryH);
        addCmd(QStringLiteral("查询俯仰角"), 3, 1, &SqafDevice::onQueryV);
        section->addLayout(cmdGrid);
        return section;
    }

    // 九宫格大字方向键。
    [[nodiscard]] static QToolButton *makeGridBtn(const QString &text)
    {
        auto *btn = new QToolButton;
        btn->setText(text);
        btn->setAutoRaise(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        auto f = btn->font();
        f.setPointSize(20);
        f.setBold(true);
        btn->setFont(f);
        btn->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
        btn->setMinimumSize(48, 48);
        return btn;
    }

    // 两轴滑块取值（量程 1..63 = Pelco-D 速度字节上限 0x3F，转 quint8 无截断）。
    [[nodiscard]] quint8 speedH() const { return static_cast<quint8>(hSpeed_.value()); }
    [[nodiscard]] quint8 speedV() const { return static_cast<quint8>(vSpeed_.value()); }

    // 设备页直发的出口（不造斗、不起 run、不拿锁，见上方分区注）：发成了记"已下发"。走模板层 send 不直连 handle——
    // 验锁与连接由 send（canEngage）判，拒发时它自己记日志；本层 TX 政策也管本层发出的一切。空令牌 = 我不持锁。
    void issueCommands(const QList<QByteArray> &commands, const QString &what)
    {
        if (send(commands, {}))
            log().post(QStringLiteral("已下发：") + what);
    }

    // 直发一份意图：组包前查行程，与造斗同一道 SqafVocab::withinTravel（越界不发、记一条）；成帧走
    // SqafVocab::startOf，与造斗交给族级收集器的启动指令同一份；出口仍是 issueCommands（验锁）。
    void issue(const SqafMoveMeta &meta, const QString &what)
    {
        if (!SqafVocab::withinTravel(meta))
        {
            log().post(what + QStringLiteral("：超出本云台行程（水平 0~360°、俯仰 0°~90°、速度 ≤ 63），未下发"));
            return;
        }
        issueCommands(SqafVocab::startOf(meta), what);
    }

    // 设置型扩展命令的功能码（本卡词汇，魔法码归官邸、UI 不背字节）：复用预置位 set / clear 报文。
    static constexpr quint8 kSelfCheck = 0xd3;     // 自检开关
    static constexpr quint8 kAngleRealtime = 0xc8; // 角度实时回传开关（开 = 持续上报，关 = 改为手动查询）
    // 预置位号（输入框范围 1~255 = 数据字节上限，转 quint8 无截断）。
    [[nodiscard]] quint8 presetCode() const { return static_cast<quint8>(preset_.value()); }

    void issueMove(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        issue(SqafMoveMeta{.mode = SqafMoveMeta::Mode::Direc, .dir = dir, .hSpeed = hSpeed, .vSpeed = vSpeed},
              QString("方向运动（水平速度 %1，垂直速度 %2）").arg(hSpeed).arg(vSpeed));
    }

    // ── 分区里的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    SerialPortListForComboBox serialPort_{QStringLiteral("串口"), {}, log().poster()};
    BaudRateListForComboBox baudRate_{QStringLiteral("波特率"), {}, log().poster(), AppConfig::GMBSerial::baudRate};
    DataBitsListForComboBox dataBits_{QStringLiteral("数据位"), {}, log().poster(), AppConfig::GMBSerial::dataBits};
    StopBitsListForComboBox stopBits_{QStringLiteral("停止位"), {}, log().poster(), AppConfig::GMBSerial::stopBits};
    ParityListForComboBox parity_{QStringLiteral("校验位"), {}, log().poster(), AppConfig::GMBSerial::parity};
    IntParamForSlider hSpeed_{QStringLiteral("水平速度"), SqafConfig::speedDefault, SqafConfig::speedMin,
                              SqafConfig::speedMax, log().poster(), SqafConfig::speedStep};
    IntParamForSlider vSpeed_{QStringLiteral("垂直速度"), SqafConfig::speedDefault, SqafConfig::speedMin,
                              SqafConfig::speedMax, log().poster(), SqafConfig::speedStep};
    DoubleParamForLineEdit hAngle_{QStringLiteral("水平角"), SqafConfig::angleDefault, SqafConfig::panMin,
                                   SqafConfig::panMax, log().poster()};
    DoubleParamForLineEdit vAngle_{QStringLiteral("俯仰角"), SqafConfig::angleDefault, SqafConfig::tiltMin,
                                   SqafConfig::tiltMax, log().poster()};
    IntParamForLineEdit preset_{QStringLiteral("预置位"), SqafConfig::presetDefault, SqafConfig::presetMin,
                                SqafConfig::presetMax, log().poster()};
};

