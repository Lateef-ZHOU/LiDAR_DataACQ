#pragma once
#include <algorithm>
#include <memory>
#include <optional>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QtEndian> // qFromBigEndian（常态灶解应答帧码字段）
#include <QtGlobal>

#include "Algorithm/Geometry/GimbalModel.h"                  // PanTiltModel（造斗收的目标位形）
#include "Device/Handle/SerialHandle.h" // 连接机制 SerialHandle
#include "Device/GMB/GMBDevice.h"               // 云台族两层（族基 GMBDeviceBase + 族层 GMBDevice）
#include "Device/GMB/Sqaf/SqafConfig.h"      // 型号夹宪法
#include "Device/GMB/Sqaf/SqafRunSide.h"     // 运行侧：词汇典 + 运动意图 + 意图 → 指令

// ============================================================
// SqafDevice.h — sqaf 云台型号夹的**官邸**（词汇典 / 运动意图 / 意图 → 指令住 SqafRunSide.h）。
// 信封（FF / 地址 / 校验和）归 SerialHandle，中间 4 字节的高层协议整本归本夹。
// 换异构云台 = 平行新增型号夹（编排层不动）；换同构云台 = 只改本夹宪法里的 pan* / tilt*。
// ============================================================

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 Hfnl）。四件事：
//   ① **造斗只走族口**：makeMoveCollector 照位形造族级收集器（方向键连动只直发、不造斗）；
//      实时回显归族层常态灶（本官邸只填解析口 decodeStream）；
//   ② 设备页云台指令直发（预置位 / 自检 / 角度回传开关 / 查询）——字节事实全在 SqafVocab 的词里，
//      本类只说意图；直发验锁统一在 Device::send（canEngage）；
//   ③ **是一台 pan-tilt 云台**：族层写死用 `PanTiltModel` 反解与表达位形；本类不继承、不持有模型。
//      本台行程取 SqafConfig::pan* / tilt*，预览与发令共用型号判据，输入框随模板接收范围；
//   ④ **设备页**：交显示名 / 副标题，以及连接、定位、控制分区的 QML 地址与创建参数。
// ============================================================
class SqafDevice final : public GMBDevice<SerialHandle, SqafCollector>
{
    Q_OBJECT
    // ── QML 面：交给自己那两份 .qml（见 Sqaf*.qml）──
    // QObject 借用通过属性交出，避免调用返回的对象被 QML 接管；行程查询只返回 bool。
    // 五个下拉**只交字符串表与下标**，枚举（BaudRate / sp_parity …）从不跨到 QML 那边去——名字表由
    // 词汇层 optionTexts() 现算，界面选的是它的下标，一份账。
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
    // 两个速度：值留 C++——这是**设置**（拖好了再按方向键，页面重建后还该在），方向键槽组包时读它。
    // Pelco-D 的速度就是一个字节，步长恒 1，故不交 step——界面按整数拖。
    Q_PROPERTY(int hSpeed READ hSpeed WRITE setHSpeed NOTIFY hSpeedChanged)
    Q_PROPERTY(int vSpeed READ vSpeed WRITE setVSpeed NOTIFY vSpeedChanged)
    Q_PROPERTY(int speedMin READ speedMin CONSTANT)
    Q_PROPERTY(int speedMax READ speedMax CONSTANT)
    // 预置位号：普通属性 + 一对 CONSTANT 边界，界面用 IntField.qml。
    // 校验归 IntValidator，两边都不写判断；日志归写口（QML 不必认识"日志"这回事）。
    Q_PROPERTY(int preset READ preset WRITE setPreset NOTIFY presetChanged)
    Q_PROPERTY(int presetMin READ presetMin CONSTANT)
    Q_PROPERTY(int presetMax READ presetMax CONSTANT)
    // 标定整值从族层读取；固定行程随 QML 模板按值交入，不另存设备属性。
    Q_PROPERTY(WorldModel mounting READ mounting NOTIFY mountingChanged)
    Q_PROPERTY(AngleChartItem *angleHistory READ angleHistory WRITE setAngleHistory)
    Q_PROPERTY(bool slipRing READ hasSlipRing CONSTANT)

public:
    [[nodiscard]] QmlTemplate chartTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/GimbalCharts.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))},
                 {"configuration", QVariantMap{
                     {"windowSeconds", std::chrono::duration<double>(SqafConfig::angleChartWindow).count()},
                     {"historySeconds", std::chrono::duration<double>(SqafConfig::angleHistoryWindow).count()},
                     {"intervalSeconds", std::chrono::duration<double>(SqafConfig::uplinkInterval).count()}}}}};
    }

    ~SqafDevice() override { PreDestruction(); }

    explicit SqafDevice(QObject *parent = nullptr) : GMBDevice(parent)
    {
        setObjectName(QStringLiteral("Sqaf")); // ASCII 标识：落盘会话目录名用
    }

    // 族口：**本台没有滑环**——越过零点会绞线，轮末只能沿原路退回（任务页的轮末那一笔据此画）。
    [[nodiscard]] bool hasSlipRing() const noexcept final { return false; }

    // 预览只查询型号判据，不造 Collector、不发令、不记录操作日志。
    Q_INVOKABLE bool withinTravel(const double pan, const double tilt) const
    {
        return SqafVocab::withinTravel(SqafMoveMeta{.pan = pan, .tilt = tilt});
    }

    // ── 五个下拉：选项表（静态、只造一次）+ 当前下标 ─────────────────────────────
    // 串口表首用时枚举一次、静态缓存：插拔要重开程序才看得见。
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
    void setVSpeed(const int v) { if (setSpeed(vSpeed_, v, QStringLiteral("俯仰速度"))) Q_EMIT vSpeedChanged(); }
    [[nodiscard]] int preset() const noexcept { return preset_; }
    [[nodiscard]] static int presetMin() noexcept { return SqafConfig::presetMin; }
    [[nodiscard]] static int presetMax() noexcept { return SqafConfig::presetMax; }
    void setPreset(const int v)
    {
        if (v == preset_)
            return;
        preset_ = v;
        Q_EMIT logSource().logMessage(QStringLiteral("预置位：") + QString::number(v));
        Q_EMIT presetChanged();
    }

Q_SIGNALS:
    void mountingChanged(const WorldModel &mounting) override;
    void anglesReady(RxTime at, double pan, double tilt, double azimuth, double elevation) override;
    void hSpeedChanged();
    void vSpeedChanged();
    void serialPortIndexChanged();
    void baudRateIndexChanged();
    void dataBitsIndexChanged();
    void stopBitsIndexChanged();
    void parityIndexChanged();
    void presetChanged();

private:
    void PreDestruction() noexcept final
    {
        static_assert(FinalDevice<SqafDevice, decltype(&SqafDevice::PreDestruction)>);
        stopForDestruction();
        GMBDevice::PreDestruction();
    }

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
        Q_EMIT logSource().logMessage(what + QStringLiteral("：") + QString::number(clamped));
        return true;
    }

    // 下拉族共用的写口内核（对仗 PcapNetworkCard::assign）：越界不理、同值不理，改了记一条。
    // **收的是已成文的名字表**——日志里那个名字与下拉第 i 项必然一致，因为就是同一个表的同一个下标。
    // 返回"变了没"，由调用者发它自己那个信号（信号名各不相同，模板不过去）。
    bool pick(int &slot, const int i, const QStringList &options, const QString &what)
    {
        if (i < 0 || i >= options.size() || i == slot)
            return false;
        slot = i;
        Q_EMIT logSource().logMessage(what + QStringLiteral("：") + options.at(i));
        return true;
    }

    // 云台族可变点之一（NVI）：照目标位形造一只**族级收集器**。本台的角度定位不带速度字段，故除位形
    // 外无可填——族口 collectorFor 在此正好一一对应。位形拆成意图两数，过行程检查
    // （SqafVocab::withinTravel，与设备页直发同一道）后，交出启动 / 停机指令、容差、时限；驻留时长是调用方交的。
    [[nodiscard]] std::shared_ptr<SqafCollector>
    makeMoveCollector(const PanTiltModel &target, const std::chrono::milliseconds hold) const override
    {
        const SqafMoveMeta meta{.pan = target.pan(), .tilt = target.tilt()};
        if (!SqafVocab::withinTravel(meta))
            return nullptr;
        return std::make_shared<SqafCollector>(target, SqafConfig::angleTol, hold,
                                              SqafVocab::startOf(meta), SqafVocab::stopOf(),
                                              SqafConfig::expectedDurationMs);
    }

    // [worker] 族层常态灶的解析口：一帧 Pelco 应答 → 实测位形（回显与喂斗共用，**每一口都交**）。
    // **本台一帧只报一根轴**（经、纬分两种应答帧），故官邸暂存两轴各自最近一次的值，每来一帧更新其中
    // 一根；两根都收到过才摆位形交出（另一根拿 0 补位就是占位冒充读数）。族层链路遂与一帧同报两轴的
    // 型号一字不差。
    // 上抛的是**完整 7 字节 Pelco 帧**（SerialHandle::onRX 只做帧头 / 长度 / 校验和三判，不剥
    // 信封）：p[3] 取应答帧型、p[4..5] 取大端码值——解码走 SqafVocab。
    [[nodiscard]] std::optional<PanTiltModel> decodeStream(const QByteArray &raw) override
    {
        if (raw.size() < PelcoFrame::Size)
            return std::nullopt; // 短于一帧：不认（正常路径上抛恒是整帧，此判为防御）
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::PanAngle:
            echoPan_ = SqafVocab::Code2PanAngle(code);
            break;
        case SqafVocab::RxFrame::TiltAngle:
            echoTilt_ = SqafVocab::Code2TiltAngle(code);
            break;
        default:
            return std::nullopt; // 非角度应答：不回显、不喂斗
        }
        if (!echoPan_ || !echoTilt_)
            return std::nullopt; // 两轴还没凑齐一对：不交半对
        return PanTiltModel(*echoPan_, *echoTilt_);
    }

    // [仅 worker] 两轴各自最近一次的应答值，各自可空——"没收到过"不得冒充"收到过 0"。
    std::optional<double> echoPan_;
    std::optional<double> echoTilt_;

    // ════════════════════════════════════════════════════════════════════════════
    // 设备页：族层规定分区，本官邸交组件地址和完整创建参数。
    //   · 设备连接 —— 串口参数 + 连接 / 断开；
    //   · 设备控制 —— 两个速度、九宫格点动、云台指令（预置位 / 自检 / 回传 / 查询）。
    //     （前往云台角 / 前往世界角 / 停止 / 安装标定是族级的，在族层那块"状态与定位"分区里。）
    // 按钮接本类的槽（receiver = 本设备）；设置类的值由本类保管。
    // **动作一律直发**（用户定）：这里是测试用的控制，不起 run、不拿锁、不等到位——随时能被下一条
    // 命令（包括停止、松开方向键）打断，测试阶段要的正是这个。任务里的自动控制走协程与锁。
    // **但验锁**：验锁统一在 `Device::send`（canEngage）——设备页传空令牌 = "我不持锁"，设备空闲且
    // 已连接才放行，被任务占着一律拒并记日志（连停止也拒：任务的停止走任务页）。
    // **动作对 QML 公开**：那几份 .qml 直接按名调这些槽（SqafConnection.qml / SqafControl.qml
    // 与族层的 GimbalSection.qml；按名绑定的耦合关在型号夹内部——QML 与官邸同作者、一起改）。
    // ════════════════════════════════════════════════════════════════════════════
public:
    using GMBDevice::setMounting;
public Q_SLOTS:
    void onSerialConnect()
    {
        // 下标 → 强类型：换算只在这儿做一次，QML 那头从头到尾只见字符串与下标。
        // 一台机器上一个串口都没有时 serialPorts() 是空表，交一只默认构造的 info（端口名为空，
        // 开不起来并记日志）。
        open(SerialParams{serialPorts().isEmpty() ? SerialPortInfo{} : serialPorts().at(serialPortIndex_),
                          availableBaudRates().at(baudRateIndex_), availableDataBits().at(dataBitsIndex_),
                          availableStopBits().at(stopBitsIndex_), availableParities().at(parityIndex_)});
    }
    void onSerialDisconnect() { close(); }

    // 云台指令直发：Device::send 验锁，成功文案由 QML 记录。
    bool onSetPreset()
    {
        return send({SqafVocab::buildSetPreset(presetCode())}, {});
    }
    bool onCallPreset()
    {
        return send({SqafVocab::buildCallPreset(presetCode())}, {});
    }
    bool onSelfCheckOn() { return send({SqafVocab::buildSelfCheckOn()}, {}); }
    bool onSelfCheckOff() { return send({SqafVocab::buildSelfCheckOff()}, {}); }
    bool onAngleRealtime() { return send({SqafVocab::buildAngleRealtimeOn()}, {}); }
    bool onAngleQuery() { return send({SqafVocab::buildAngleQueryMode()}, {}); }
    bool onQueryH() { return send({SqafVocab::buildQueryPan()}, {}); }
    bool onQueryV() { return send({SqafVocab::buildQueryTilt()}, {}); }

    // Qt 入口接收页面参数；成功只返回结果，文案由 QML 生成。标定三个角一次提交。
    bool issueGoTo(const double pan, const double tilt) { return issueGoTo(PanTiltModel(pan, tilt)); }
    bool setMounting(const double azimuth, const double elevation, const double roll)
    {
        return GMBDeviceBase::setMounting(WorldModel(azimuth, elevation, roll), {});
    }
    bool issueStop() override { return send(SqafVocab::stopOf(), {}); }
    bool onDirLeftUp() { return issueMove(SqafVocab::LeftUp, speedH(), speedV()); }
    bool onDirUp() { return issueMove(SqafVocab::Up, 0, speedV()); }
    bool onDirRightUp() { return issueMove(SqafVocab::RightUp, speedH(), speedV()); }
    bool onDirLeft() { return issueMove(SqafVocab::Left, speedH(), 0); }
    bool onDirRight() { return issueMove(SqafVocab::Right, speedH(), 0); }
    bool onDirLeftDown() { return issueMove(SqafVocab::LeftDown, speedH(), speedV()); }
    bool onDirDown() { return issueMove(SqafVocab::Down, 0, speedV()); }
    bool onDirRightDown() { return issueMove(SqafVocab::RightDown, speedH(), speedV()); }

private:
    // ── 本官邸自述：显示名 / 副标题 / 业务分区 ────────────────────────
    // 布局由 QML 负责；本官邸交地址和创建参数，顶层 Repeater + Loader 原样装配。
    [[nodiscard]] QString displayName() const override { return QStringLiteral("视强云台"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("串口 · Pelco-D"); }
    [[nodiscard]] QmlTemplate connectionTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SqafConnection.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))}}};
    }
    [[nodiscard]] QmlTemplate controlTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SqafControl.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))}}};
    }
    [[nodiscard]] QmlTemplate positioningTemplate() override
    {
        return {QUrl(QStringLiteral("qrc:/qt/qml/Lidar/GimbalSection.qml")),
                {{"device", QVariant::fromValue(static_cast<QObject *>(this))},
                 {"panMin", SqafConfig::panMin}, {"panMax", SqafConfig::panMax},
                 {"tiltMin", SqafConfig::tiltMin}, {"tiltMax", SqafConfig::tiltMax}}};
    }

    // 本台的角度定位没有速度字段（Pelco-D 扩展命令只带角度），故 meta 只填两轴角度。
    bool issueGoTo(const PanTiltModel &target) override
    {
        return issue(SqafMoveMeta{.pan = target.pan(), .tilt = target.tilt()});
    }

    // 两轴滑块取值（量程 1..63 = Pelco-D 速度字节上限 0x3F，转 quint8 无截断）。
    [[nodiscard]] quint8 speedH() const { return static_cast<quint8>(hSpeed_); }
    [[nodiscard]] quint8 speedV() const { return static_cast<quint8>(vSpeed_); }

    // 直发一份意图：组包前查行程，与造斗同一道 SqafVocab::withinTravel（越界不发、记一条）；成帧走
    // SqafVocab::startOf，与 Collector 共用；Device::send 验锁并直接返回发送结果。
    bool issue(const SqafMoveMeta &meta)
    {
        if (!SqafVocab::withinTravel(meta))
        {
            Q_EMIT logSource().logMessage(QStringLiteral("云台运动参数超出本云台行程（水平 %1~%2°、俯仰 %3~%4°、速度 ≤ %5），未下发")
                                .arg(SqafConfig::panMin).arg(SqafConfig::panMax).arg(SqafConfig::tiltMin)
                                .arg(SqafConfig::tiltMax).arg(SqafConfig::speedMax));
            return false;
        }
        return send(SqafVocab::startOf(meta), {});
    }

    // 预置位号（输入框范围 1~255 = 数据字节上限，转 quint8 无截断）。
    [[nodiscard]] quint8 presetCode() const { return static_cast<quint8>(preset_); }

    bool issueMove(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        return issue(SqafMoveMeta{.mode = SqafMoveMeta::Mode::Direc, .dir = dir, .hSpeed = hSpeed, .vSpeed = vSpeed});
    }

    // ── 分区里的设置（值由本类保管，界面读写属性）──
    // 五个下拉的当前下标。初值 = 宪法里那个档在表中的位置（表与默认值同出词汇层，
    // indexOf 找不到只可能是词汇层自相矛盾，那时取 0 并不掩盖什么——表里第一项照样是合法档）。
    int serialPortIndex_ = 0; // 表可能为空；空表时这个 0 不会被用来取值（见 onSerialConnect）
    int baudRateIndex_ = indexIn(availableBaudRates(), SqafConfig::baudRate);
    int dataBitsIndex_ = indexIn(availableDataBits(), SqafConfig::dataBits);
    int stopBitsIndex_ = indexIn(availableStopBits(), SqafConfig::stopBits);
    int parityIndex_ = indexIn(availableParities(), SqafConfig::parity);
    // 两个速度（Pelco-D 速度字节）。出生即全速——默认值就是协议上限。
    int hSpeed_ = SqafConfig::speedDefault;
    int vSpeed_ = SqafConfig::speedDefault;
    int preset_ = SqafConfig::presetDefault; // 预置位号
};
