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
#include "Device/DeviceBase/DeviceCoro.h"         // DeviceCoro / TryLock / RunAwaiter（自持云台测试协程）
#include "Params/ListForComboBox.h"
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
#include "Device/sqafGMB/SqafRunSide.h" // 运行侧：词汇典 + 运动参数 + 收集器

// ============================================================
// SqafDevice.h — sqaf 云台型号夹的**官邸**（词汇典 / 运动参数 / 收集器 / 规格住
// SqafRunSide.h）。信封（FF/地址/校验和）归 SerialHandle，中间 4 字节的高层协议整本归本夹。
// 换异构云台 = 平行新增型号夹（编排层不动）；换同构云台 = 只改词汇典里的 pan*/tilt*。
// ============================================================

// ============================================================
// SqafDevice — sqaf 云台设备子类：子夹最高长官（职责对齐 HfnlDevice 之于 hfnlDAQ）。补四件：
//   ① **斗出口 makeCollector**：创建权归官邸（官邸模式），UI 只说意图（meta）；实时回显不进斗，
//      归族层常态灶（本官邸只填解析口 decodeStream）；
//   ② 词汇直发口 send*（预置位 / 自检 / 角度回传开关 / 查询）——0xd3/0xc8 等魔法码是本卡
//      词汇，不外泄 UI；
//   ③ **是一台 pan-tilt 云台**：族层写死用 `PanTiltModel` 反解与表达位形（2026-09-13）。演进同 Mczt：
//      kModel 静态持有 → 继承 → 连继承也删（零读者）。本卡的角度输入范围仍取宪法，消费者是 UI 校验器。
// 注：族根**类型别名** SerialDevice 已退役（同 PcapDevice，理由见 HfnlDevice.h；与连接层
// 文件后来改名 SerialHandle.h 是两件事）。
//   ④ **设备页分区**（2026-09-14 用户裁定，由退场的 SqafPage 搬来）：设备连接、设备控制两块现做现交，见类尾。
// ============================================================
class SqafDevice final : public GMBDevice<SerialHandle, SqafCollector>
{
    Q_OBJECT

public:
    using GMBDevice::GMBDevice;

    // 斗出口（原 makeSpec）：UI 只给意图（meta），斗里再没有别的东西——状态栏不进斗，实时
    // 回显是族层常态灶的事（本官邸只填解析口 decodeStream）。
    // 调用面拼写：`co_await RunAwaiter{ptz, ptz.makeCollector(SqafMoveMeta{...})}`
    // ——角度定位另有族口 moveTo(target)，方向连动是型号专有，只能走这条。
    [[nodiscard]] std::shared_ptr<SqafCollector> makeCollector(SqafMoveMeta meta) const
    {
        return std::make_shared<SqafCollector>(std::move(meta));
    }

    // ── 词汇直发口（UI 只说意图，返 bool；未连接时发送链 [connSend 原语] 已弹状态栏消息）──
    // 走模板层 send 不直连 handle：本层 TX 政策管本层发出的一切——哪天本官邸覆写 onTX
    // （限流/序号/补字段），这些自发报文本就该一并受管。
    // 预置位 set/recall（code = 预置位号，UI 旋钮给）。
    bool sendPresetting(const quint8 code, const bool setFlag) const
    {
        return send({SqafVocab::buildPresetting(code, setFlag)});
    }
    // 自检开关（0xd3 是这台云台的功能码——魔法码归官邸，UI 不背字节）。
    bool sendSelfCheck(const bool on) const { return sendPresetting(0xd3, on); }
    // 角度实时回传开关（0xc8；开 = 持续上报，关 = 停止）。
    bool sendAngleRealtime(const bool on) const { return sendPresetting(0xc8, on); }
    // 单次角度查询（设备回 0x59/0x5b 应答帧，收集器折滑窗——收发词汇在本夹团圆）。
    bool sendQueryLongitude() const { return send({SqafVocab::makeCommand(0x00, 0x51)}); }
    bool sendQueryLatitude() const { return send({SqafVocab::makeCommand(0x00, 0x53)}); }

private:
    // 云台族可变点之一（NVI）：照目标造一只斗。本卡的角度定位不带速度字段（速度只在方向
    // 连动那一支用），故除目标外无可填——族口 moveTo(target) 在此正好一一对应。
    [[nodiscard]] std::shared_ptr<SqafCollector>
    makeMoveCollector(const std::optional<PanTiltModel> &target) const override
    {
        if (!target)
            return nullptr; // 够不着：空份额往上走，失败路是响的（见族口那侧的注）
        return makeCollector(SqafMoveMeta{.target = *target});
    }

    // [worker] 族层常态灶的解析口：一帧 Pelco 应答 → { 回显用 {h, v}，喂斗的四格滑窗 }。
    // **本卡一帧只报一根轴**（经、纬分两种应答帧），故官邸攒四格——当前 / 上一次各一对。每来一帧
    // 只更新其中一根，**回显交回的仍是完整一对当前值**，族层链路遂与一帧同报两轴的型号一字不差
    // （用户 2026-09-13 定的形制）。
    // **四格就是 `std::optional<double>`，原样按字节交给斗**（同日用户裁定）：每格自带"收到过没有"，
    // 故每帧都喂、不必攒齐——哪格还空由斗自己判。回显角仍要两根当前值都在才交（另一根拿 0 补位
    // 就是占位冒充读数）。
    // **喂斗的字节指向本官邸的 `win_`**（`fromRawData`，不拷）：机制层在同一次同步派发里就喂给斗，
    // 斗深拷取走；下一帧才覆写。**四格即唯一一本账**，不另存快照。
    // **滑窗跨 run 长寿**：新 run 头几格窗可能全是起转前的采样，Direc 模式由斗那边的保险门槛兜着
    // （见 SqafCollector 类注）。
    // 上抛的是**完整 7 字节 Pelco 帧**（SerialHandle::onRX 只做帧头/长度/校验和三判，不剥
    // 信封）：p[3] 取应答帧型、p[4..5] 取大端码值——偏移与解码全走 SqafVocab。
    [[nodiscard]] std::pair<std::vector<double>, QByteArray> decodeStream(const QByteArray &raw) override
    {
        if (raw.size() < PelcoFrame::Size)
            return {}; // 短于一帧：不认（正常路径上抛恒是整帧，此判为防御）
        const auto *p = reinterpret_cast<const quint8 *>(raw.constData());
        const quint16 code = qFromBigEndian<quint16>(p + 4);
        switch (static_cast<SqafVocab::RxFrame>(p[3]))
        {
        case SqafVocab::RxFrame::Longitude:
            win_[SqafCollector::SlotHPrev] = win_[SqafCollector::SlotH]; // 先滑窗再写新值
            win_[SqafCollector::SlotH] = SqafVocab::Code2Longitude(code);
            break;
        case SqafVocab::RxFrame::Latitude:
            win_[SqafCollector::SlotVPrev] = win_[SqafCollector::SlotV];
            win_[SqafCollector::SlotV] = SqafVocab::Code2Latitude(code);
            break;
        default:
            return {}; // 非经纬度应答：不回显、不喂斗
        }
        const QByteArray fed = QByteArray::fromRawData(reinterpret_cast<const char *>(win_.data()),
                                                       sizeof(std::optional<double>) * win_.size());
        const auto &h = win_[SqafCollector::SlotH];
        const auto &v = win_[SqafCollector::SlotV];
        if (!h || !v)
            return {std::vector<double>{}, fed}; // 回显凑不齐一对：不交半对；斗照喂
        return {std::vector<double>{*h, *v}, fed};
    }

    // [仅 worker] 四格滑窗（下标见 SqafCollector::Slot*），各自可空——"没收到过"不得冒充"收到过 0"。
    // 同时是喂斗字节的落脚处：`fromRawData` 视图指向它，故必须是成员。
    std::array<std::optional<double>, 4> win_{};

    // ════════════════════════════════════════════════════════════════════════════
    // 设备页（2026-09-14）：族层 makeSections 要两块分区，本类现做现交——交出即归设备页，本类不管寿命。
    //   · 设备连接 —— 串口参数 + 连接 / 断开；
    //   · 设备控制 —— 方向与角度（九宫格点动 / 前往角度）、云台指令（预置位 / 自检 / 回传 / 查询）；族层在末尾补安装标定。
    // 按钮接本类的槽（receiver = 本设备）；输入值由本类的参数对象保管。测试协程自持一槽（角度 / 方向共用，
    // 同一时刻只能一种）；与编排的互斥由设备锁天然保证，UI 不做门控。
    // ════════════════════════════════════════════════════════════════════════════
private slots:
    void onSerialConnect()
    {
        open(SerialParams{serialPort_.value(), baudRate_.value(), dataBits_.value(), stopBits_.value(),
                          parity_.value()});
    }
    void onSerialDisconnect() { close(); }

    // 云台指令：词汇直发口（魔法码归本类；未连接时发送链自己记日志）。
    void onSetPreset() { sendPresetting(static_cast<quint8>(preset_.value()), true); }
    void onRecallPreset() { sendPresetting(static_cast<quint8>(preset_.value()), false); }
    void onSelfCheckOn() { sendSelfCheck(true); }
    void onSelfCheckOff() { sendSelfCheck(false); }
    void onAngleRealtime() { sendAngleRealtime(true); }
    void onAngleQuery() { sendAngleRealtime(false); }
    void onQueryH() { sendQueryLongitude(); }
    void onQueryV() { sendQueryLatitude(); }

    // 校验器已把两个输入框钉在本云台的作动范围内，故 `at` 恒有值。
    void onGoAngle()
    {
        if (ready())
            test_.reset(new DeviceCoro(runGoAngle(*PanTiltModel::at(hAngle_.value(), vAngle_.value()))));
    }
    void onDirLeftUp() { startDirec(SqafVocab::LeftUp, speedH(), speedV()); }
    void onDirUp() { startDirec(SqafVocab::Up, 0, speedV()); }
    void onDirRightUp() { startDirec(SqafVocab::RightUp, speedH(), speedV()); }
    void onDirLeft() { startDirec(SqafVocab::Left, speedH(), 0); }
    void onDirRight() { startDirec(SqafVocab::Right, speedH(), 0); }
    void onDirLeftDown() { startDirec(SqafVocab::LeftDown, speedH(), speedV()); }
    void onDirDown() { startDirec(SqafVocab::Down, 0, speedV()); }
    void onDirRightDown() { startDirec(SqafVocab::RightDown, speedH(), speedV()); }
    void onTestStop()
    {
        test_.reset(); // 停车即拆帧：~DeviceCoro 经 cancel_ 优雅退出（空槽 no-op）
        log().post(QStringLiteral("测试已停止"));
    }

private:
    [[nodiscard]] CollapsibleSection *makeConnectionSection() override
    {
        auto *section = new CollapsibleSection(QStringLiteral("设备连接"));
        auto *form = new QFormLayout;
        form->addRow(serialPort_.label(), serialPort_.combo());
        form->addRow(baudRate_.label(), baudRate_.combo());
        form->addRow(dataBits_.label(), dataBits_.combo());
        form->addRow(stopBits_.label(), stopBits_.combo());
        form->addRow(parity_.label(), parity_.combo());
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
            connect(btn, &QToolButton::released, this, &SqafDevice::onTestStop);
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
        connect(center, &QToolButton::clicked, this, &SqafDevice::onTestStop);
        section->addLayout(grid);

        auto *form = new QFormLayout;
        form->addRow(hSpeed_.label(), hSpeed_.slider());
        form->addRow(vSpeed_.label(), vSpeed_.slider());
        form->addRow(hAngle_.label(), hAngle_.edit());
        form->addRow(vAngle_.label(), vAngle_.edit());
        section->addLayout(form);
        auto *goAngle = new QPushButton(QStringLiteral("前往角度"));
        auto *stopNow = new QPushButton(QStringLiteral("立即停止"));
        auto *testButtons = new QHBoxLayout;
        testButtons->addWidget(goAngle);
        testButtons->addWidget(stopNow);
        section->addLayout(testButtons);
        connect(goAngle, &QPushButton::clicked, this, &SqafDevice::onGoAngle);
        connect(stopNow, &QPushButton::clicked, this, &SqafDevice::onTestStop);

        // ── 云台指令 ──
        section->addSubtitle(QStringLiteral("云台指令"));
        auto *presetForm = new QFormLayout;
        presetForm->addRow(preset_.label(), preset_.edit());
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

    // 一槽：上一个测试没结束就不开新的（运行期守卫，不是控件门控）。
    [[nodiscard]] bool ready()
    {
        if (test_ && !test_->done())
        {
            log().post(QStringLiteral("测试正在进行中"));
            return false;
        }
        return true;
    }

    void startDirec(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        // 裸 new 刻意：make_unique 走转发必索 move（DeviceCoro 不可动），prvalue 直构保证省略。
        if (ready())
            test_.reset(new DeviceCoro(runDirec(dir, hSpeed, vSpeed)));
    }

    DeviceCoro runGoAngle(const PanTiltModel target)
    {
        if ((co_await TryLock{QStringLiteral("设备控制"), *this}).expired())
        {
            log().post(QStringLiteral("设备已被占用或未连接"));
            co_return false;
        }
        log().post(QString("前往角度 (%1°, %2°)…").arg(target.pan(), 0, 'f', 2).arg(target.tilt(), 0, 'f', 2));
        // 超时不出协程：看门狗在 Device 内换斗重发角度命令，故无重试环。
        if ((co_await RunAwaiter{*this, makeCollector(SqafMoveMeta{.target = target})}).empty())
        {
            log().post(QStringLiteral("测试失败 / 设备断开 / 已取消"));
            co_return false;
        }
        log().post(QStringLiteral("角度测试到位"));
        co_return true;
    }

    // 方向运动靠硬限位自然终止；中途松开按键 → onTestStop → 取消。
    DeviceCoro runDirec(const SqafVocab::Direction dir, const quint8 hSpeed, const quint8 vSpeed)
    {
        if ((co_await TryLock{QStringLiteral("设备控制"), *this}).expired())
        {
            log().post(QStringLiteral("设备已被占用或未连接"));
            co_return false;
        }
        log().post(QString("方向运动：水平速度 %1，垂直速度 %2").arg(hSpeed).arg(vSpeed));
        if ((co_await RunAwaiter{*this, makeCollector(SqafMoveMeta{.mode = SqafMoveMeta::Mode::Direc, .dir = dir,
                                                                    .hSpeed = hSpeed, .vSpeed = vSpeed})})
                .empty())
        {
            log().post(QStringLiteral("测试失败 / 设备断开 / 已取消"));
            co_return false;
        }
        log().post(QStringLiteral("到限位停止"));
        co_return true;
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

    // 声明最末 → 最先析构：~DeviceCoro 先把在跑的测试协程 cancel 到 co_return，此时本类其余成员与各基类都还活着。
    std::unique_ptr<DeviceCoro> test_;
};

