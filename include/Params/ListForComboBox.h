#pragma once
#include <QComboBox>
#include <QLabel>
#include <QList>
#include <QWidget>
#include <QObject>
#include <QPointer>
#include <QString>
#include <libserialport.h> // 串口词汇（sp_parity，Parity 组合框的值类型）

// 设备枚举从轻量协议词汇文件取（UI→下层，方向正确）：Info 结构 + 枚举函数是设备域知识，但拆成
// 独立文件而非随 Handle/Device 主文件——UI 层不该为了一个数据结构被迫拖进 Device 重依赖。
// （二十一裁：两文件改名 XxxInfo.h → XxxProtocol.h、namespace 删除——枚举函数落全局。）
#include "Device/DeviceBase/SerialProtocol.h" // SerialPortInfo / availablePorts
#include "Device/DeviceBase/PcapProtocol.h"     // NetworkInterfaceInfo / availableInterfaces

// VTK
#include <vtkColorTransferFunction.h>
#include <vtkLookupTable.h>
#include <vtkSmartPointer.h>

// ============================================================
// 下拉框参数对象（全部定义于本文件）
//
// 层次结构（Base + 模板基类 + 具体类，connect 收敛到 Base）：
//
//   ListForComboBoxBase : QObject      ← combo_/label_/messageCallback_/connect/纯虚槽
//     └─ ListForComboBox<T>            ← options_(含T)/callback_(含T)/value()/commitSelection()
//          ├─ BaudRateListForComboBox
//          ├─ ...
//          └─ ColorMapListForComboBox
//
// 构造时内建 QLabel + QComboBox（无 parent），信号一次性连接。
// currentIndexChanged 连接落在非模板 QObject 基类，具体类不再写转发槽。
// ============================================================

// ============================================================
// ListForComboBoxBase — 非模板 QObject 基类：持 UI 控件 + connect + 虚槽
// ============================================================
class ListForComboBoxBase : public QObject
{
    Q_OBJECT
    // ── QML 皮（契约见 qml/common/ParamRow.qml 头注）：选择型，options + index ──
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString label READ labelText CONSTANT)
    Q_PROPERTY(QStringList options READ options NOTIFY skinChanged)
    Q_PROPERTY(int index READ index NOTIFY skinChanged)
    Q_PROPERTY(QString tip READ tip NOTIFY skinChanged)
public:
    explicit ListForComboBoxBase(const QString &text,
                                 std::function<void(const QString &)> messageCallback,
                                 QObject *parent = nullptr)
        : QObject(parent),
          labelText_(text),
          label_(new QLabel(text)),
          combo_(new QComboBox),
          messageCallback_(std::move(messageCallback)) {
        connect(combo_, &QComboBox::currentIndexChanged, this, &ListForComboBoxBase::onComboIndexChanged);
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QComboBox *combo() const { return combo_; }
    // 控件出借口的统一形状（2026-09-20）：摆放归 Params/ParamLayout.h 的工厂，调用点因此从全仓 47 处
    // 收敛到一处。**2026-09-22 工厂已随迁 QML 删除**（摆放归 qml/ParamRow.qml），这一族口遂全仓无人调用；
    // **控件本身还不能删**——下拉 / 勾选 / 滑块三族的值就存在控件里，那是改造不是清理。
    [[nodiscard]] QList<QWidget *> editors() const { return {combo_}; }

    // ── QML 皮的读口 ──
    // **当前选中项仍存在 QComboBox 里**（这一族参数的值就是"第几项"，真源没搬家）：
    // 两张皮读同一份，不会各记一本账。控件出借口死掉的那天，index_ 搬进本类即可。
    [[nodiscard]] QString kind() const { return QStringLiteral("choice"); }
    [[nodiscard]] QString labelText() const { return labelText_; }
    [[nodiscard]] QStringList options() const
    {
        QStringList list;
        if (combo_)
            for (int i = 0; i < combo_->count(); ++i)
                list << combo_->itemText(i);
        return list;
    }
    [[nodiscard]] int index() const { return combo_ ? combo_->currentIndex() : -1; }
    [[nodiscard]] QString tip() const { return combo_ ? combo_->toolTip() : QString(); }
    // QML 选了第 i 项：走的还是控件那条路（setCurrentIndex → currentIndexChanged → 同一个提交流程）。
    Q_INVOKABLE void select(const int i)
    {
        if (combo_ && i >= 0 && i < combo_->count())
            combo_->setCurrentIndex(i);
    }

signals:
    void skinChanged();

protected:
    virtual void onSelectionChanged() = 0;

    QString labelText_;
    QPointer<QLabel> label_;
    QPointer<QComboBox> combo_;
    std::function<void(const QString &)> messageCallback_;

private:
    // 控件那头选中项变了：先走原来的提交流程，再告诉 QML 皮（次序要紧——QML 读到的必须是落定后的状态）。
    void onComboIndexChanged()
    {
        onSelectionChanged();
        emit skinChanged();
    }
};

// ============================================================
// ListForComboBox<T> — 模板基类：选项存储 + 提交逻辑 + T 相关算法
// ============================================================
template<typename T> class ListForComboBox : public ListForComboBoxBase {
public:
    using OptionList = QList<T>;
    // （原指针别名 "OptionListPtr" 与其 shared_ptr<const OptionList> 共享形**双双处决**
    //   [三十七裁指针别名清零 + ·补共享表裸值化——"OptionList 的 static 共享表也一并裸值化"
    //   [用户]]：QList 同是 COW——static 表改裸值 kList、sharedOptions 返 const&（借用形，
    //   静态寿命恒活），实例 options_ 值自持 COW 份额、成员 const 接任原指向物 const。）

    ListForComboBox(const ListForComboBox &) = delete;

    ListForComboBox &operator=(const ListForComboBox &) = delete;

    ListForComboBox(ListForComboBox &&) = delete;

    ListForComboBox &operator=(ListForComboBox &&) = delete;

    explicit ListForComboBox(const QString &text, OptionList options, const T &defaultValue,
                             std::function<void(const T &, const QString &)> callback,
                             std::function<void(const QString &)> messageCallback = {},
                             QObject *parent = nullptr)
        : ListForComboBoxBase(text, std::move(messageCallback), parent),
          options_(std::move(options)),
          callback_(std::move(callback))
    {
        // 不在构造器里调 T2String/T2Tip——此时 vtable 还是基类的，纯虚调用。
        // 子类构造体调用 populateCombo(defaultValue) 来填充下拉框。
    }

    virtual ~ListForComboBox() = default;

    [[nodiscard]] T value() const {
        if (options_.isEmpty()) { return T{}; } // 值必在——判空死（·补裸值化），空表即无选项
        if (!combo_) { return T{}; }
        return options_.at(combo_->currentIndex());
    }

    bool setValue(const T &v) {
        const int index = indexOfOption(v);
        if (index == -1) { return false; }
        if (index == -2) { return false; }
        if (!combo_) { return true; }
        QSignalBlocker blocker(combo_);
        combo_->setCurrentIndex(index);
        refreshTip();       // blocker 压住了信号槽——闭合框 tip 手动跟上
        emit skinChanged(); // 同理，QML 皮也得手动跟上
        return true;
    }

protected:
    void commitSelection() {
        refreshTip(); // 用户改选：闭合框 tip 跟随当前项（先刷后报，与回调次序无关）
        if (callback_) { callback_(value(), combo_->currentText()); }
        if (messageCallback_) {
            messageCallback_(labelText_ + "：" + combo_->currentText());
        }
    }

    [[nodiscard]] virtual QString T2String(const T &v) const = 0;
    [[nodiscard]] virtual QString T2Tip(const T &v) const { return {}; }

    void populateCombo(const T &defaultValue) {
        const int index = indexOfOption(defaultValue);
        if (index == -1) return;
        for (const auto &opt: options_) {
            combo_->addItem(T2String(opt));
            const QString tip = T2Tip(opt);
            if (!tip.isEmpty()) { combo_->setItemData(combo_->count() - 1, tip, Qt::ToolTipRole); }
        }
        combo_->setCurrentIndex(index == -2 ? 0 : index);
        refreshTip();       // 初值：setCurrentIndex 未必发信号（addItem 已自动选中 0 位即 no-op），手动兜
        emit skinChanged(); // 同理
    }

private:
    void onSelectionChanged() override { commitSelection(); }

    // 闭合框本体 tooltip = 当前选中项的 tip（2026-07-19 用户令"改基类的行为即可"：条目级
    // Qt::ToolTipRole 只在**展开的下拉列表**上生效，框体闭合时 Qt 不自动借用——遂在三个选中
    // 变化点统一刷新：populateCombo 初值 / setValue 程序改 [blocker 压住信号，必须手动] /
    // commitSelection 用户改。T2Tip 空默认的框（裸 int 族）刷进空串 = 无 tooltip，天然无害
    // ——基类一改，pcap/serial 两框同得，具体类零改动）。
    void refreshTip() { if (combo_) combo_->setToolTip(T2Tip(value())); }

    [[nodiscard]] int indexOfOption(const T &v) const {
        if (options_.isEmpty()) { return -1; }
        for (int i = 0; i < options_.size(); ++i) { if (options_.at(i) == v) { return i; } }
        return -2;
    }

    const OptionList options_; // 只读选项表——COW 份额值自持（·补裸值化；成员 const 接任原指向物 const，赋值门本已显式删）
    std::function<void(const T &, const QString &)> callback_;
};

// ------------------------------------------------------------
// BaudRateListForComboBox —— 波特率（强类型 BaudRate [SerialProtocol.h]；选项列表从 protocol
// 拿——对仗 availablePorts。二十三裁枚举化：裸 int 与本地写死列表退场）
// ------------------------------------------------------------
class BaudRateListForComboBox final : public ListForComboBox<BaudRate> {
    Q_OBJECT public:
    explicit BaudRateListForComboBox(const QString &text,
                                     std::function<void(const BaudRate &, const QString &)> callback,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const BaudRate defaultBaud = BaudRate::B9600,
                                     QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), defaultBaud, std::move(callback), std::move(messageCallback), parent) {
        populateCombo(defaultBaud);
    }

private:
    static const OptionList &sharedOptions() {
        static const OptionList kList = availableBaudRates(); // 裸值 static（·补：共享 = 各实例 COW 份额，同一数据块）
        return kList;
    }
    [[nodiscard]] QString T2String(const BaudRate &v) const override { return QString::number(qToUnderlying(v)); }
};

// ------------------------------------------------------------
// DataBitsListForComboBox —— 数据位（强类型 DataBits [SerialProtocol.h]；列表从 protocol 拿）
// ------------------------------------------------------------
class DataBitsListForComboBox final : public ListForComboBox<DataBits> {
    Q_OBJECT public:
    explicit DataBitsListForComboBox(const QString &text,
                                     std::function<void(const DataBits &, const QString &)> callback,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const DataBits defaultBits = DataBits::D8,
                                     QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), defaultBits, std::move(callback), std::move(messageCallback), parent) {
        populateCombo(defaultBits);
    }

private:
    static const OptionList &sharedOptions() {
        static const OptionList kList = availableDataBits();
        return kList;
    }
    [[nodiscard]] QString T2String(const DataBits &v) const override { return QString::number(qToUnderlying(v)); }
};

// ------------------------------------------------------------
// StopBitsListForComboBox —— 停止位（强类型 StopBits [SerialProtocol.h]；列表从 protocol 拿。
// libserialport 只收 1/2——1.5 档不存在于枚举，选项即全集）
// ------------------------------------------------------------
class StopBitsListForComboBox final : public ListForComboBox<StopBits> {
    Q_OBJECT public:
    explicit StopBitsListForComboBox(const QString &text,
                                     std::function<void(const StopBits &, const QString &)> callback,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const StopBits defaultBits = StopBits::One,
                                     QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), defaultBits, std::move(callback), std::move(messageCallback), parent) {
        populateCombo(defaultBits);
    }

private:
    static const OptionList &sharedOptions() {
        static const OptionList kList = availableStopBits();
        return kList;
    }
    [[nodiscard]] QString T2String(const StopBits &v) const override { return QString::number(qToUnderlying(v)); }
};

// ------------------------------------------------------------
// ParityListForComboBox —— 校验位（libserialport sp_parity）
// ------------------------------------------------------------
class ParityListForComboBox final : public ListForComboBox<sp_parity> {
    Q_OBJECT public:
    explicit ParityListForComboBox(const QString &text,
                                   std::function<void(const sp_parity &, const QString &)> callback,
                                   std::function<void(const QString &)> messageCallback = {},
                                   const sp_parity defaultParity = SP_PARITY_NONE,
                                   QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), defaultParity, std::move(callback), std::move(messageCallback), parent) {
        populateCombo(defaultParity);
    }

private:
    static const OptionList &sharedOptions() {
        static const OptionList kList = availableParities();
        return kList;
    }
    [[nodiscard]] QString T2String(const sp_parity &v) const override {
        switch (v) {
            case SP_PARITY_NONE: return QStringLiteral("None");
            case SP_PARITY_EVEN: return QStringLiteral("Even");
            case SP_PARITY_ODD: return QStringLiteral("Odd");
            case SP_PARITY_MARK: return QStringLiteral("Mark");
            case SP_PARITY_SPACE: return QStringLiteral("Space");
            default: return {};
        }
    }
};

// ------------------------------------------------------------
// SerialPortListForComboBox —— 串口选择（选项来自 availablePorts [SerialProtocol.h]）
// ------------------------------------------------------------
class SerialPortListForComboBox final : public ListForComboBox<SerialPortInfo> {
    Q_OBJECT
    static const OptionList &sharedOptions() {
        static const OptionList kList = availablePorts(); // 首用枚举一次、静态缓存——语义不变
        return kList;
    }

public:
    explicit SerialPortListForComboBox(const QString &text,
                                       std::function<void(const SerialPortInfo &, const QString &)> callback,
                                       std::function<void(const QString &)> messageCallback = {},
                                       QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), firstAvailable(), std::move(callback), std::move(messageCallback), parent) {
        populateCombo(firstAvailable());
    }

private:
    [[nodiscard]] QString T2String(const SerialPortInfo &v) const override { return v.portName; }
    [[nodiscard]] QString T2Tip(const SerialPortInfo &v) const override { return v.description; }

    static SerialPortInfo firstAvailable() {
        const auto &opts = sharedOptions(); // 借用 static 原件（·补：*解引用死）
        return opts.isEmpty() ? SerialPortInfo{} : opts.first();
    }
};

// ------------------------------------------------------------
// NetworkInterfaceListForComboBox —— 网络接口选择（选项来自 availableInterfaces [PcapProtocol.h]）
// ------------------------------------------------------------
class NetworkInterfaceListForComboBox final : public ListForComboBox<NetworkInterfaceInfo> {
    Q_OBJECT
    static const OptionList &sharedOptions() {
        static const OptionList kList = availableInterfaces();
        return kList;
    }

public:
    explicit NetworkInterfaceListForComboBox(const QString &text,
                                             std::function<void(const NetworkInterfaceInfo &, const QString &)> callback,
                                             std::function<void(const QString &)> messageCallback
                                             = {},
                                             QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), firstAvailable(), std::move(callback), std::move(messageCallback), parent) {
        populateCombo(firstAvailable());
    }

private:
    [[nodiscard]] QString T2String(const NetworkInterfaceInfo &v) const override { return v.friendlyName; }
    [[nodiscard]] QString T2Tip(const NetworkInterfaceInfo &v) const override { return v.description; }

    static NetworkInterfaceInfo firstAvailable() {
        const auto &opts = sharedOptions();
        return opts.isEmpty() ? NetworkInterfaceInfo{} : opts.first();
    }
};

// ------------------------------------------------------------
// ColorMap 枚举
// ------------------------------------------------------------
enum class ColorMap {
    Turbo,
    Viridis,
    Plasma,
    Inferno,
    Hot,
    Jet,
    Gray
};

// ------------------------------------------------------------
// ColorMapListForComboBox —— 颜色图选择（VTK LUT 预构建缓存）
// ------------------------------------------------------------
class ColorMapListForComboBox final : public ListForComboBox<ColorMap> {
    Q_OBJECT
    using LutMap = std::map<ColorMap, vtkSmartPointer<vtkLookupTable> >;

    static const OptionList &sharedOptions() {
        static const OptionList kList{
            ColorMap::Turbo, ColorMap::Viridis, ColorMap::Plasma,
            ColorMap::Inferno, ColorMap::Hot, ColorMap::Jet, ColorMap::Gray,
        };
        return kList;
    }

public:
    explicit ColorMapListForComboBox(const QString &text,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const ColorMap defaultColorMap = ColorMap::Turbo,
                                     QObject *parent = nullptr) : ListForComboBox(
        text, sharedOptions(), defaultColorMap,
        [this](const ColorMap &cmap, const QString &) { emit colorMapChanged(cmap); },
        std::move(messageCallback), parent) {
        populateCombo(defaultColorMap);
    }

private:
    [[nodiscard]] QString T2String(const ColorMap &v) const override {
        switch (v) {
            case ColorMap::Turbo: return QStringLiteral("Turbo");
            case ColorMap::Viridis: return QStringLiteral("Viridis");
            case ColorMap::Plasma: return QStringLiteral("Plasma");
            case ColorMap::Inferno: return QStringLiteral("Inferno");
            case ColorMap::Hot: return QStringLiteral("Hot");
            case ColorMap::Jet: return QStringLiteral("Jet");
            case ColorMap::Gray: return QStringLiteral("Gray");
            default: return {};
        }
    }

signals:
    void colorMapChanged(const ColorMap &cmap);

public:
    static const vtkLookupTable *getLut(const ColorMap colorMap) {
        static const LutMap kLuts = buildAllLuts();
        return kLuts.at(colorMap).Get();
    }

    [[nodiscard]] const vtkLookupTable *getLut() const { return getLut(value()); }

private:
    static vtkSmartPointer<vtkLookupTable> buildLut(const ColorMap colorMap) {
        const auto ctf = vtkSmartPointer<vtkColorTransferFunction>::New();
        ctf->SetColorSpaceToRGB();
        switch (colorMap) {
            case ColorMap::Turbo: ctf->AddRGBPoint(0.00, 0.18995, 0.07176, 0.23217);
                ctf->AddRGBPoint(0.07, 0.22320, 0.29024, 0.75415);
                ctf->AddRGBPoint(0.15, 0.13572, 0.49543, 0.84891);
                ctf->AddRGBPoint(0.25, 0.09140, 0.67480, 0.72691);
                ctf->AddRGBPoint(0.35, 0.21960, 0.80780, 0.45550);
                ctf->AddRGBPoint(0.45, 0.45250, 0.88590, 0.23170);
                ctf->AddRGBPoint(0.55, 0.69460, 0.91230, 0.11390);
                ctf->AddRGBPoint(0.65, 0.90350, 0.83490, 0.04910);
                ctf->AddRGBPoint(0.75, 0.98630, 0.65280, 0.03970);
                ctf->AddRGBPoint(0.85, 0.95640, 0.42010, 0.04140);
                ctf->AddRGBPoint(0.93, 0.83580, 0.18590, 0.04250);
                ctf->AddRGBPoint(1.00, 0.64362, 0.00575, 0.14936);
                break;
            case ColorMap::Viridis: ctf->AddRGBPoint(0.000, 0.267, 0.005, 0.329);
                ctf->AddRGBPoint(0.125, 0.283, 0.141, 0.458);
                ctf->AddRGBPoint(0.250, 0.229, 0.298, 0.539);
                ctf->AddRGBPoint(0.375, 0.163, 0.471, 0.558);
                ctf->AddRGBPoint(0.500, 0.128, 0.566, 0.551);
                ctf->AddRGBPoint(0.625, 0.157, 0.655, 0.497);
                ctf->AddRGBPoint(0.750, 0.369, 0.789, 0.383);
                ctf->AddRGBPoint(0.875, 0.678, 0.864, 0.190);
                ctf->AddRGBPoint(1.000, 0.993, 0.906, 0.144);
                break;
            case ColorMap::Plasma: ctf->AddRGBPoint(0.000, 0.050, 0.030, 0.528);
                ctf->AddRGBPoint(0.125, 0.296, 0.008, 0.624);
                ctf->AddRGBPoint(0.250, 0.494, 0.012, 0.657);
                ctf->AddRGBPoint(0.375, 0.665, 0.064, 0.604);
                ctf->AddRGBPoint(0.500, 0.797, 0.157, 0.476);
                ctf->AddRGBPoint(0.625, 0.899, 0.274, 0.338);
                ctf->AddRGBPoint(0.750, 0.968, 0.421, 0.200);
                ctf->AddRGBPoint(0.875, 0.995, 0.602, 0.100);
                ctf->AddRGBPoint(1.000, 0.940, 0.975, 0.131);
                break;
            case ColorMap::Inferno: ctf->AddRGBPoint(0.000, 0.001, 0.000, 0.014);
                ctf->AddRGBPoint(0.125, 0.087, 0.023, 0.225);
                ctf->AddRGBPoint(0.250, 0.258, 0.026, 0.407);
                ctf->AddRGBPoint(0.375, 0.420, 0.072, 0.424);
                ctf->AddRGBPoint(0.500, 0.578, 0.149, 0.371);
                ctf->AddRGBPoint(0.625, 0.730, 0.248, 0.277);
                ctf->AddRGBPoint(0.750, 0.865, 0.396, 0.160);
                ctf->AddRGBPoint(0.875, 0.963, 0.594, 0.047);
                ctf->AddRGBPoint(1.000, 0.988, 0.998, 0.645);
                break;
            case ColorMap::Hot: ctf->AddRGBPoint(0.000, 0.000, 0.000, 0.000);
                ctf->AddRGBPoint(0.333, 1.000, 0.000, 0.000);
                ctf->AddRGBPoint(0.667, 1.000, 1.000, 0.000);
                ctf->AddRGBPoint(1.000, 1.000, 1.000, 1.000);
                break;
            case ColorMap::Jet: ctf->AddRGBPoint(0.000, 0.000, 0.000, 0.500);
                ctf->AddRGBPoint(0.125, 0.000, 0.000, 1.000);
                ctf->AddRGBPoint(0.375, 0.000, 1.000, 1.000);
                ctf->AddRGBPoint(0.625, 1.000, 1.000, 0.000);
                ctf->AddRGBPoint(0.875, 1.000, 0.000, 0.000);
                ctf->AddRGBPoint(1.000, 0.500, 0.000, 0.000);
                break;
            case ColorMap::Gray: ctf->AddRGBPoint(0.000, 0.000, 0.000, 0.000);
                ctf->AddRGBPoint(1.000, 1.000, 1.000, 1.000);
                break;
        }
        constexpr int kN = 256;
        auto lut = vtkSmartPointer<vtkLookupTable>::New();
        lut->SetNumberOfTableValues(kN);
        lut->Build();
        for (int j = 0; j < kN; ++j) {
            const double *rgb = ctf->GetColor(static_cast<double>(j) / (kN - 1));
            lut->SetTableValue(j, rgb[0], rgb[1], rgb[2], 1.0);
        }
        return lut;
    }

    static LutMap buildAllLuts() {
        LutMap luts;
        for (const auto &cmap: sharedOptions()) { luts[cmap] = buildLut(cmap); }
        return luts;
    }
};
