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
//      本台的行程取宪法（SqafConfig::pan* / tilt*），交给族层当输入框上下限、并用于行程检查；
//   ④ **设备页**：显示名 / 副标题，以及设备连接、设备控制两块分区各交一份 .qml，见类尾。
// ============================================================
class SqafDevice final : public GMBDevice<SerialHandle, SqafCollector>
{
    Q_OBJECT
    // ── QML 面：交给自己那两份 .qml（见 Sqaf*.qml）──
    // **一律用 Q_PROPERTY，不用 Q_INVOKABLE 读口**：QML 引擎对"属性读回的 QObject*"默认
    // CppOwnership（不会去删），而 Q_INVOKABLE 的返回值默认归 JS 所有——那会把设备成员删掉。
    Q_PROPERTY(QVariantMap angleConfiguration READ angleConfiguration CONSTANT)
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
    // 族级那几个量：读口在 GMBDevice，Q_PROPERTY 只能落在这儿——Q_OBJECT 不能模板化。一律
    // CONSTANT：它们要么出生后不变（行程、定义域），要么只被界面自己改（标定角：界面提交 →
    // setMounting）——界面读一次当初值 / 当 validator 的上下限、此后自持，故无需通知。
    Q_PROPERTY(double mountAzimuth READ mountAzimuth CONSTANT)
    Q_PROPERTY(double mountElevation READ mountElevation CONSTANT)
    Q_PROPERTY(double mountRoll READ mountRoll CONSTANT)
    Q_PROPERTY(double panMin READ panMin CONSTANT)
    Q_PROPERTY(double panMax READ panMax CONSTANT)
    Q_PROPERTY(double tiltMin READ tiltMin CONSTANT)
    Q_PROPERTY(double tiltMax READ tiltMax CONSTANT)
    Q_PROPERTY(bool slipRing READ hasSlipRing CONSTANT)

public:
    ~SqafDevice() override { PreDestruction(); }

    // 行程交给族层（云台系目标角的输入框上下限用它）。
    explicit SqafDevice(QObject *parent = nullptr)
        : GMBDevice(SqafConfig::panMin, SqafConfig::panMax, SqafConfig::tiltMin, SqafConfig::tiltMax, SqafConfig::angleChartWindow,
                    SqafConfig::uplinkInterval, parent)
    {
        setObjectName(QStringLiteral("Sqaf")); // ASCII 标识：落盘会话目录名用
    }

    // 族口：**本台没有滑环**——越过零点会绞线，轮末只能沿原路退回（任务页的轮末那一笔据此画）。
    [[nodiscard]] bool hasSlipRing() const noexcept final { return false; }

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
    void anglesReady(double time, double pan, double tilt, double azimuth, double elevation) override;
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
    // 设备页：族层 sectionUrls 要两块分区，本类各交一份 .qml 的 URL。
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
    Q_INVOKABLE QVariantMap worldAngles(double azimuth, double elevation) const
    {
        return GMBDevice::worldAngles(azimuth, elevation);
    }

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

    // 云台指令：直发（词归 SqafVocab；先验锁，见 issueCommands）。
    void onSetPreset()
    {
        issueCommands({SqafVocab::buildSetPreset(presetCode())}, QString("设置预置位 %1").arg(presetCode()));
    }
    void onCallPreset()
    {
        issueCommands({SqafVocab::buildCallPreset(presetCode())}, QString("调用预置位 %1").arg(presetCode()));
    }
    void onSelfCheckOn() { issueCommands({SqafVocab::buildSelfCheckOn()}, QStringLiteral("开启自检")); }
    void onSelfCheckOff() { issueCommands({SqafVocab::buildSelfCheckOff()}, QStringLiteral("关闭自检")); }
    void onAngleRealtime() { issueCommands({SqafVocab::buildAngleRealtimeOn()}, QStringLiteral("开启角度实时回传")); }
    void onAngleQuery() { issueCommands({SqafVocab::buildAngleQueryMode()}, QStringLiteral("角度改为手动查询")); }
    void onQueryH() { issueCommands({SqafVocab::buildQueryPan()}, QStringLiteral("查询水平角")); }
    void onQueryV() { issueCommands({SqafVocab::buildQueryTilt()}, QStringLiteral("查询俯仰角")); }

    // 族级动作的转发槽（Q_OBJECT 不能模板化，实现在 GMBDevice，这里只把它们摆上 QML 的台面）。
    // 值全从界面当实参递进来（**不反摸**）。标定三个角一次进来，因为标定是一件事、三个角是它的
    // 三个分量（用户定）。
    void onGoGimbal(const double pan, const double tilt) { goGimbal(pan, tilt); }
    void onGoWorld(const double azimuth, const double elevation) { goWorld(azimuth, elevation); }
    bool setMounting(const double azimuth, const double elevation, const double roll)
    {
        return GMBDeviceBase::setMounting(WorldModel(azimuth, elevation, roll), {});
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

private:
    // ── 本官邸自述：显示名 / 副标题 / 两块分区 ────────────────────────
    // 布局个性化下放到 QML；C++ 这头只交身份，顶层 Repeater + Loader 摆，仍然不认识型号。
    [[nodiscard]] QString displayName() const override { return QStringLiteral("视强云台"); }
    [[nodiscard]] QString subtitle() const override { return QStringLiteral("串口 · Pelco-D"); }
    [[nodiscard]] QUrl connectionQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SqafConnection.qml"));
    }
    [[nodiscard]] QUrl controlQml() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/Lidar/SqafControl.qml"));
    }

    // ── 族级动作的"怎么发"（NVI 可变点）────────────────────────────────────────────
    // 本台的角度定位没有速度字段（Pelco-D 扩展命令只带角度），故 meta 只填两轴角度。
    void issueGoTo(const PanTiltModel &target, const QString &what) override
    {
        issue(SqafMoveMeta{.pan = target.pan(), .tilt = target.tilt()}, what);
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
            Q_EMIT logSource().logMessage(QStringLiteral("已下发：") + what);
    }

    // 直发一份意图：组包前查行程，与造斗同一道 SqafVocab::withinTravel（越界不发、记一条）；成帧走
    // SqafVocab::startOf，与造斗交给族级收集器的启动指令同一份；出口仍是 issueCommands（验锁）。
    void issue(const SqafMoveMeta &meta, const QString &what)
    {
        if (!SqafVocab::withinTravel(meta))
        {
            Q_EMIT logSource().logMessage(what + QStringLiteral("：超出本云台行程（水平 %1~%2°、俯仰 %3~%4°、速度 ≤ %5），未下发")
                                .arg(SqafConfig::panMin).arg(SqafConfig::panMax).arg(SqafConfig::tiltMin)
                                .arg(SqafConfig::tiltMax).arg(SqafConfig::speedMax));
            return;
        }
        issueCommands(SqafVocab::startOf(meta), what);
    }

    // 预置位号（输入框范围 1~255 = 数据字节上限，转 quint8 无截断）。
    [[nodiscard]] quint8 presetCode() const { return static_cast<quint8>(preset_); }

    void issueMove(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        issue(SqafMoveMeta{.mode = SqafMoveMeta::Mode::Direc, .dir = dir, .hSpeed = hSpeed, .vSpeed = vSpeed},
              QString("方向运动（水平速度 %1，俯仰速度 %2）").arg(hSpeed).arg(vSpeed));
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
