#pragma once
#include <algorithm>
#include <memory>
#include <QString>
#include "AppConfig.h"                            // 串口连接默认值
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
    // ⚙五个下拉已摊平（2026-09-29）：**只交字符串表与下标**，枚举（BaudRate / sp_parity …）
    // 从不跨到 QML 那边去——名字表由词汇层 optionTexts() 现算，界面选的是它的下标，一份账。
    // 值留 C++：这是**连接设置**（配好了再按「连接」），按「页面重建后该不该还在 → 该」的判据。
    Q_PROPERTY(QStringList serialPortOptions READ serialPortOptions CONSTANT)
    Q_PROPERTY(QStringList serialPortTips READ serialPortTips CONSTANT)
    Q_PROPERTY(int serialPortIndex READ serialPortIndex WRITE setSerialPortIndex NOTIFY serialPortIndexChanged)
    Q_PROPERTY(QStringList baudRateOptions READ baudRateOptions CONSTANT)
    Q_PROPERTY(int baudRateIndex READ baudRateIndex WRITE setBaudRateIndex NOTIFY baudRateIndexChanged)
    Q_PROPERTY(QStringList dataBitsOptions READ dataBitsOptions CONSTANT)
    Q_PROPERTY(int dataBitsIndex READ dataBitsIndex WRITE setDataBitsIndex NOTIFY dataBitsIndexChanged)
    Q_PROPERTY(QStringList stopBitsOptions READ stopBitsOptions CONSTANT)
    Q_PROPERTY(int stopBitsIndex READ stopBitsIndex WRITE setStopBitsIndex NOTIFY stopBitsIndexChanged)
    Q_PROPERTY(QStringList parityOptions READ parityOptions CONSTANT)
    Q_PROPERTY(int parityIndex READ parityIndex WRITE setParityIndex NOTIFY parityIndexChanged)
    // ⚙两个速度滑块已摊平（2026-09-29，本卡最后两个参数对象）。值留 C++：这是**设置**
    // （拖好了再按方向键），而 speedH()/speedV() 在组包那一刻读，那时没有界面事件。
    // Pelco-D 的速度就是一个字节，步长恒 1，故不交 step——界面按整数拖。
    Q_PROPERTY(int hSpeed READ hSpeed WRITE setHSpeed NOTIFY hSpeedChanged)
    Q_PROPERTY(int vSpeed READ vSpeed WRITE setVSpeed NOTIFY vSpeedChanged)
    Q_PROPERTY(int speedMin READ speedMin CONSTANT)
    Q_PROPERTY(int speedMax READ speedMax CONSTANT)
    // ⚙已摊平（2026-09-29）：普通属性 + 一对 CONSTANT 边界，界面用 qml/IntField.qml。
    // 校验归 IntValidator，两边都不写判断；日志归写口（QML 不必认识"日志"这回事）。
    Q_PROPERTY(int preset READ preset WRITE setPreset NOTIFY presetChanged)
    Q_PROPERTY(int presetMin READ presetMin CONSTANT)
    Q_PROPERTY(int presetMax READ presetMax CONSTANT)
    // ⚙族级那几个已摊平（2026-09-29）：读口在 GMBDevice，Q_PROPERTY 只能落在这儿
    // ——Q_OBJECT 不能模板化。**没有 NOTIFY 也没有 CONSTANT**：这些量只被界面自己改，
    // QML 只在 Component.onCompleted 读一次初值、此后自持，不建绑定，故无需通知。
    Q_PROPERTY(double mountAzimuth READ mountAzimuth CONSTANT)
    Q_PROPERTY(double mountElevation READ mountElevation CONSTANT)
    Q_PROPERTY(double mountRoll READ mountRoll CONSTANT)
    Q_PROPERTY(double panMin READ panMin CONSTANT)
    Q_PROPERTY(double panMax READ panMax CONSTANT)
    Q_PROPERTY(double tiltMin READ tiltMin CONSTANT)
    Q_PROPERTY(double tiltMax READ tiltMax CONSTANT)
    Q_PROPERTY(double azimuthMin READ azimuthMin CONSTANT)
    Q_PROPERTY(double azimuthMax READ azimuthMax CONSTANT)
    Q_PROPERTY(double elevationMin READ elevationMin CONSTANT)
    Q_PROPERTY(double elevationMax READ elevationMax CONSTANT)

public:
    // 行程交给族层（云台系目标角的输入框上下限用它）。
    explicit SqafDevice(QObject *parent = nullptr)
        : GMBDevice(SqafConfig::panMin, SqafConfig::panMax, SqafConfig::tiltMin, SqafConfig::tiltMax, SqafConfig::angleChartPoints, parent)
    {
    }

    // 族口：**本台没有滑环**——越过零点会绞线，轮末只能沿原路退回（任务页的轮末那一笔据此画）。
    [[nodiscard]] bool hasSlipRing() const noexcept final { return false; }

    // ── 五个下拉：选项表（静态、只造一次）+ 当前下标 ─────────────────────────────
    // 串口表沿用原来的"首用枚举一次、静态缓存"：插拔要重开程序才看得见，与摊平前一字不差。
    [[nodiscard]] static const QList<SerialPortInfo> &serialPorts()
    {
        static const QList<SerialPortInfo> kList = availablePorts();
        return kList;
    }
    [[nodiscard]] static QStringList serialPortOptions()
    {
        QStringList l;
        for (const auto &p : serialPorts())
            l << p.portName;
        return l;
    }
    [[nodiscard]] static QStringList serialPortTips()
    {
        QStringList l;
        for (const auto &p : serialPorts())
            l << p.description;
        return l;
    }
    [[nodiscard]] static QStringList baudRateOptions() { return optionTexts(availableBaudRates()); }
    [[nodiscard]] static QStringList dataBitsOptions() { return optionTexts(availableDataBits()); }
    [[nodiscard]] static QStringList stopBitsOptions() { return optionTexts(availableStopBits()); }
    [[nodiscard]] static QStringList parityOptions() { return optionTexts(availableParities()); }

    [[nodiscard]] int serialPortIndex() const noexcept { return serialPortIndex_; }
    [[nodiscard]] int baudRateIndex() const noexcept { return baudRateIndex_; }
    [[nodiscard]] int dataBitsIndex() const noexcept { return dataBitsIndex_; }
    [[nodiscard]] int stopBitsIndex() const noexcept { return stopBitsIndex_; }
    [[nodiscard]] int parityIndex() const noexcept { return parityIndex_; }

    void setSerialPortIndex(const int i) { if (pick(serialPortIndex_, i, serialPortOptions(), QStringLiteral("串口"))) Q_EMIT serialPortIndexChanged(); }
    void setBaudRateIndex(const int i)   { if (pick(baudRateIndex_,   i, baudRateOptions(),   QStringLiteral("波特率"))) Q_EMIT baudRateIndexChanged(); }
    void setDataBitsIndex(const int i)   { if (pick(dataBitsIndex_,   i, dataBitsOptions(),   QStringLiteral("数据位"))) Q_EMIT dataBitsIndexChanged(); }
    void setStopBitsIndex(const int i)   { if (pick(stopBitsIndex_,   i, stopBitsOptions(),   QStringLiteral("停止位"))) Q_EMIT stopBitsIndexChanged(); }
    void setParityIndex(const int i)     { if (pick(parityIndex_,     i, parityOptions(),     QStringLiteral("校验位"))) Q_EMIT parityIndexChanged(); }
    [[nodiscard]] int hSpeed() const noexcept { return hSpeed_; }
    [[nodiscard]] int vSpeed() const noexcept { return vSpeed_; }
    [[nodiscard]] static int speedMin() { return SqafConfig::speedMin; }
    [[nodiscard]] static int speedMax() { return SqafConfig::speedMax; }
    void setHSpeed(const int v) { if (setSpeed(hSpeed_, v, QStringLiteral("水平速度"))) Q_EMIT hSpeedChanged(); }
    void setVSpeed(const int v) { if (setSpeed(vSpeed_, v, QStringLiteral("垂直速度"))) Q_EMIT vSpeedChanged(); }
    [[nodiscard]] int preset() const noexcept { return preset_; }
    [[nodiscard]] static int presetMin() noexcept { return SqafConfig::presetMin; }
    [[nodiscard]] static int presetMax() noexcept { return SqafConfig::presetMax; }
    void setPreset(const int v)
    {
        if (v == preset_)
            return;
        preset_ = v;
        log().post(QStringLiteral("预置位：") + QString::number(v));
        Q_EMIT presetChanged();
    }

Q_SIGNALS:
    void hSpeedChanged();
    void vSpeedChanged();
    void serialPortIndexChanged();
    void baudRateIndexChanged();
    void dataBitsIndexChanged();
    void stopBitsIndexChanged();
    void parityIndexChanged();
    // 本类原本没有 signals 段——摊平后的属性要 NOTIFY，这是第一个。
    void presetChanged();

public:


public:

    // （公开的词汇直发口 sendPresetting / sendSelfCheck / sendAngleRealtime / sendQueryLongitude / sendQueryLatitude
    //  于 2026-09-16 删除：零外部调用者，唯一使用者是本类设备页的槽；而直发要验锁并记日志，槽改走私有 issueCommands。）

private:
    // 下拉族共用的写口内核（对仗 PcapNetworkCard::assign）：越界不理、同值不理，改了记一条。
    // **收的是已成文的名字表**——日志里那个名字与下拉第 i 项必然一致，因为就是同一个表的同一个下标。
    // 返回"变了没"，由调用者发它自己那个信号（信号名各不相同，模板不过去）。
    // 档位 → 它在表中的位置。indexOf 返 qsizetype，下标对外一律 int（QML 只认 int）。
    // 找不到只可能是词汇层自相矛盾（默认值不在自己给的表里），取第一项——表里第一项照样是合法档。
    template <typename T>
    [[nodiscard]] static int indexIn(const QList<T> &options, const T &v)
    {
        const qsizetype i = options.indexOf(v);
        return i < 0 ? 0 : static_cast<int>(i);
    }

    // 速度写口内核：钳进协议量程（Pelco-D 速度字节 1~0x3F），再记一条。
    bool setSpeed(int &slot, const int v, const QString &what)
    {
        const int clamped = std::clamp(v, speedMin(), speedMax());
        if (clamped == slot)
            return false;
        slot = clamped;
        log().post(what + QStringLiteral("：") + QString::number(clamped));
        return true;
    }

    bool pick(int &slot, const int i, const QStringList &options, const QString &what)
    {
        if (i < 0 || i >= options.size() || i == slot)
            return false;
        slot = i;
        log().post(what + QStringLiteral("：") + options.at(i));
        return true;
    }

    // 云台族可变点之一（NVI）：照目标位形造一只**族级收集器**（2026-09-16：型号不再有收集器类）。本卡的角度定位
    // 不带速度字段，故除位形外无可填——族口 collectorFor 在此正好一一对应。任务接口处把位形拆成意图两数，
    // 过行程检查（SqafVocab::withinTravel，与设备页直发同一道）后，交出启动 / 停机指令、容差、驻留时长、时限。
    [[nodiscard]] std::shared_ptr<GMBCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 解不出位形：空份额往上走，失败路是响的（见族口那侧的注）
        const SqafMoveMeta meta{.pan = target->pan(), .tilt = target->tilt()};
        if (!SqafVocab::withinTravel(meta))
            return nullptr;
        return std::make_shared<GMBCollector>(*target, SqafConfig::angleTol, SqafConfig::settleHold,
                                              SqafVocab::startOf(meta), SqafVocab::stopOf(),
                                              SqafConfig::expectedDurationMs);
    }

    // [worker] 族层常态灶的解析口：一帧 Pelco 应答 → 实测位形（回显与喂斗共用，**每一口都交**，2026-09-25）。
    // **本卡一帧只报一根轴**（经、纬分两种应答帧），故官邸暂存两轴各自最近一次的值，每来一帧更新其中一根；
    // 两根都收到过才摆位形交出（另一根拿 0 补位就是占位冒充读数）。族层链路遂与一帧同报两轴的型号一字不差。
    // （2026-09-16 前这里攒"当前 / 上一次"四格滑窗、按字节喂型号收集器判静止；判到位上收族级之后，
    //  滑窗与方向键保险一并删除。）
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
    // 设备页（2026-09-14 立、2026-09-21 整页 QML）：族层 sectionUrls 要两块分区，本类各交一份 .qml 的 URL。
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
public Q_SLOTS:
    void onSerialConnect()
    {
        // 下标 → 强类型：换算只在这儿做一次，QML 那头从头到尾只见字符串与下标。
        // 一台机器上一个串口都没有时 serialPorts() 是空表，交一只默认构造的 info（端口名为空，
        // 开不起来并记日志）——与摊平前的 value() 同一档处理。
        open(SerialParams{serialPorts().isEmpty() ? SerialPortInfo{} : serialPorts().at(serialPortIndex_),
                          availableBaudRates().at(baudRateIndex_), availableDataBits().at(dataBitsIndex_),
                          availableStopBits().at(stopBitsIndex_), availableParities().at(parityIndex_)});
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
    // 族级那三个动作的转发槽（Q_OBJECT 不能模板化，实现在 GMBDevice，这里只把它们摆上 QML 的台面）。
    // 三个转发槽：值全从界面当实参递进来（**不反摸**）。标定三个角一次进来，
    // 因为标定是一件事、三个角是它的三个分量（用户 2026-09-29）。
    void onGoGimbal(const double pan, const double tilt) { goGimbal(pan, tilt); }
    void onGoWorld(const double azimuth, const double elevation) { goWorld(azimuth, elevation); }
    void onApplyMounting(const double azimuth, const double elevation, const double roll)
    {
        applyMounting(azimuth, elevation, roll);
    }
    void onStopMotion() { stopMotion(); }
    void onDirLeftUp() { issueMove(SqafVocab::LeftUp, speedH(), speedV()); }
    void onDirUp() { issueMove(SqafVocab::Up, 0, speedV()); }
    void onDirRightUp() { issueMove(SqafVocab::RightUp, speedH(), speedV()); }
    void onDirLeft() { issueMove(SqafVocab::Left, speedH(), 0); }
    void onDirRight() { issueMove(SqafVocab::Right, speedH(), 0); }
    void onDirLeftDown() { issueMove(SqafVocab::LeftDown, speedH(), speedV()); }
    void onDirDown() { issueMove(SqafVocab::Down, 0, speedV()); }
    void onDirRightDown() { issueMove(SqafVocab::RightDown, speedH(), speedV()); }
    void onStop() { issueStop(); } // 九宫格松手即停；与族级收集器的停机指令同一份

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

    // ── 族级动作的"怎么发"（NVI 可变点）────────────────────────────────────────────
    // 本卡的角度定位没有速度字段（Pelco-D 扩展命令只带角度），故 meta 只填两轴角度。
    void issueGoTo(const std::optional<PanTiltModel> &target, const QString &what) override
    {
        if (!target)
        {
            log().post(what + QStringLiteral("：解不出云台位形，未下发"));
            return;
        }
        issue(SqafMoveMeta{.pan = target->pan(), .tilt = target->tilt()}, what);
    }
    void issueStop() override { issueCommands(SqafVocab::stopOf(), QStringLiteral("停止")); }

    // 两轴滑块取值（量程 1..63 = Pelco-D 速度字节上限 0x3F，转 quint8 无截断）。
    [[nodiscard]] quint8 speedH() const { return static_cast<quint8>(hSpeed_); }
    [[nodiscard]] quint8 speedV() const { return static_cast<quint8>(vSpeed_); }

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
    [[nodiscard]] quint8 presetCode() const { return static_cast<quint8>(preset_); }

    void issueMove(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        issue(SqafMoveMeta{.mode = SqafMoveMeta::Mode::Direc, .dir = dir, .hSpeed = hSpeed, .vSpeed = vSpeed},
              QString("方向运动（水平速度 %1，垂直速度 %2）").arg(hSpeed).arg(vSpeed));
    }

    // ── 分区里的参数（值由本类保管；控件做进分区后归设备页，参数对象里是 QPointer，控件先亡自动变空）──
    // 五个下拉的当前下标。初值 = 宪法里那个档在表中的位置（表与默认值同出词汇层，
    // indexOf 找不到只可能是词汇层自相矛盾，那时取 0 并不掩盖什么——表里第一项照样是合法档）。
    int serialPortIndex_ = 0; // 表可能为空；空表时这个 0 不会被用来取值（见 onSerialConnect）
    int baudRateIndex_ = indexIn(availableBaudRates(), AppConfig::GMBSerial::baudRate);
    int dataBitsIndex_ = indexIn(availableDataBits(), AppConfig::GMBSerial::dataBits);
    int stopBitsIndex_ = indexIn(availableStopBits(), AppConfig::GMBSerial::stopBits);
    int parityIndex_ = indexIn(availableParities(), AppConfig::GMBSerial::parity);
    // 两个速度（Pelco-D 速度字节）。出生即全速——原先那两只滑块的默认值就是协议上限。
    int hSpeed_ = SqafConfig::speedDefault;
    int vSpeed_ = SqafConfig::speedDefault;
int preset_ = SqafConfig::presetDefault; // ⚙已摊平
};

