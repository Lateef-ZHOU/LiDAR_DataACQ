#pragma once
#include <QComboBox>
#include <QLabel>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QString>

// VTK
#include <vtkColorTransferFunction.h>
#include <vtkLookupTable.h>
#include <vtkSmartPointer.h>

// Windows 网卡枚举（顺序敏感）
// clang-format off  --  顺序敏感：WinSock2.h 必须在 Windows.h 之前
#include <WinSock2.h>
 // ReSharper disable once CppWrongIncludesOrder
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
// clang-format on

// ============================================================
// 下拉框参数对象（全部定义于本文件）
//
//   ListForComboBox<T>
//     ├─ BaudRateListForComboBox
//     ├─ DataBitsListForComboBox
//     ├─ StopBitsListForComboBox
//     ├─ ParityListForComboBox
//     ├─ SerialPortListForComboBox
//     ├─ NetworkInterfaceListForComboBox
//     └─ ColorMapListForComboBox
//
// 构造时内建 QLabel + QComboBox（无 parent），信号一次性连接。
// UI 层通过 label() / combo() 取指针后放入布局。
// 构造函数回调参数在选项变化时调用，替代原 bindTo / onChanged。
// ============================================================

template<typename T> class ListForComboBox {
public:
    using OptionList = QList<QPair<T, QString> >;
    using OptionListPtr = std::shared_ptr<const OptionList>;

    ListForComboBox(const ListForComboBox &) = delete;

    ListForComboBox &operator=(const ListForComboBox &) = delete;

    ListForComboBox(ListForComboBox &&) = delete;

    ListForComboBox &operator=(ListForComboBox &&) = delete;

    explicit ListForComboBox(const QString &text, OptionListPtr options, const T &defaultValue,
                             std::function<void(const T &, const QString &)> callback,
                             std::function<void(const QString &)> messageCallback = {})
        : options_(std::move(options)),
          label_(new QLabel(text)),
          combo_(new QComboBox),
          callback_(std::move(callback)),
          messageCallback_(std::move(messageCallback)) {
        if (const int index = indexOfOption(defaultValue); index != -1) {
            for (const auto &opt: *options_) { combo_->addItem(opt.second); }
            combo_->setCurrentIndex(index == -2 ? 0 : index);
        }
        // connect 由 QObject 派生子类在构造函数里以 PMF 接入（onSelectionChanged →
        // commitSelection），基类只提供槽体逻辑。原因：PMF connect 要求槽所属类是 QObject，
        // 而本模板基类非 QObject——与 ParamForLineEdit 的 commitEdit/onEditCommit 同构。
    }

    virtual ~ListForComboBox() = default;

    [[nodiscard]] T value() const {
        if (!options_ || options_->isEmpty()) { return T{}; }
        if (!combo_) { return T{}; }
        return options_->at(combo_->currentIndex()).first;
    }

    bool setValue(const T &v) {
        const int index = indexOfOption(v);
        if (index == -1) { return false; }
        if (index == -2) { return false; }
        if (!combo_) { return true; }
        QSignalBlocker blocker(combo_);
        combo_->setCurrentIndex(index);
        return true;
    }

    [[nodiscard]] QLabel *label() const { return label_; }
    [[nodiscard]] QComboBox *combo() const { return combo_; }

protected:
    // currentIndexChanged 的槽体。QObject 派生子类用一行转发槽以 PMF 接上：
    //   void onSelectionChanged() { commitSelection(); }
    //   connect(combo(), &QComboBox::currentIndexChanged, this, &Derived::onSelectionChanged);
    // 接收方=派生参数对象自身 → ~QObject 自动断连；零捕获、无手动 disconnect、无悬空可分析。
    // 槽必须声明在派生类：Qt 的 PMF connect 把槽的类当 QObject*，而本模板基类非 QObject。
    void commitSelection() {
        if (callback_) { callback_(value(), combo_->currentText()); }
        if (label_ && messageCallback_) {
            messageCallback_(label_->text() + "：" + combo_->currentText());
        }
    }

private:
    [[nodiscard]] int indexOfOption(const T &v) const {
        if (!options_ || options_->isEmpty()) { return -1; }
        for (int i = 0; i < options_->size(); ++i) { if (options_->at(i).first == v) { return i; } }
        return -2;
    }

    OptionListPtr options_;
    QPointer<QLabel> label_;
    QPointer<QComboBox> combo_;
    std::function<void(const T &, const QString &)> callback_;
    std::function<void(const QString &)> messageCallback_;
};

// ------------------------------------------------------------
// BaudRateListForComboBox —— 波特率
// ------------------------------------------------------------
class BaudRateListForComboBox final : public QObject, public ListForComboBox<QSerialPort::BaudRate> {
    Q_OBJECT public:
    explicit BaudRateListForComboBox(const QString &text,
                                     std::function<void(const QSerialPort::BaudRate &, const QString &)> callback,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const QSerialPort::BaudRate defaultBaud = QSerialPort::Baud9600,
                                     QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), defaultBaud, std::move(callback), std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &BaudRateListForComboBox::onSelectionChanged);
    }

private:
    void onSelectionChanged() { commitSelection(); }

    static OptionListPtr sharedOptions() {
        static const auto kPtr = std::make_shared<const OptionList>(OptionList{
            {QSerialPort::Baud1200, "1200"}, {QSerialPort::Baud2400, "2400"}, {QSerialPort::Baud4800, "4800"},
            {QSerialPort::Baud9600, "9600"}, {QSerialPort::Baud19200, "19200"}, {QSerialPort::Baud38400, "38400"},
            {QSerialPort::Baud57600, "57600"}, {QSerialPort::Baud115200, "115200"},
        });
        return kPtr;
    }
};

// ------------------------------------------------------------
// DataBitsListForComboBox —— 数据位
// ------------------------------------------------------------
class DataBitsListForComboBox final : public QObject, public ListForComboBox<QSerialPort::DataBits> {
    Q_OBJECT public:
    explicit DataBitsListForComboBox(const QString &text,
                                     std::function<void(const QSerialPort::DataBits &, const QString &)> callback,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const QSerialPort::DataBits defaultBits = QSerialPort::Data8,
                                     QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), defaultBits, std::move(callback), std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &DataBitsListForComboBox::onSelectionChanged);
    }

private:
    void onSelectionChanged() { commitSelection(); }

    static OptionListPtr sharedOptions() {
        static const auto kPtr = std::make_shared<const OptionList>(OptionList{
            {QSerialPort::Data5, "5"}, {QSerialPort::Data6, "6"}, {QSerialPort::Data7, "7"}, {QSerialPort::Data8, "8"},
        });
        return kPtr;
    }
};

// ------------------------------------------------------------
// StopBitsListForComboBox —— 停止位
// ------------------------------------------------------------
class StopBitsListForComboBox final : public QObject, public ListForComboBox<QSerialPort::StopBits> {
    Q_OBJECT public:
    explicit StopBitsListForComboBox(const QString &text,
                                     std::function<void(const QSerialPort::StopBits &, const QString &)> callback,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const QSerialPort::StopBits defaultBits = QSerialPort::OneStop,
                                     QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), defaultBits, std::move(callback), std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &StopBitsListForComboBox::onSelectionChanged);
    }

private:
    void onSelectionChanged() { commitSelection(); }

    static OptionListPtr sharedOptions() {
        static const auto kPtr = std::make_shared<const OptionList>(OptionList{
            {QSerialPort::OneStop, "1"}, {QSerialPort::OneAndHalfStop, "1.5"}, {QSerialPort::TwoStop, "2"},
        });
        return kPtr;
    }
};

// ------------------------------------------------------------
// ParityListForComboBox —— 校验位
// ------------------------------------------------------------
class ParityListForComboBox final : public QObject, public ListForComboBox<QSerialPort::Parity> {
    Q_OBJECT public:
    explicit ParityListForComboBox(const QString &text,
                                   std::function<void(const QSerialPort::Parity &, const QString &)> callback,
                                   std::function<void(const QString &)> messageCallback = {},
                                   const QSerialPort::Parity defaultParity = QSerialPort::NoParity,
                                   QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), defaultParity, std::move(callback), std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &ParityListForComboBox::onSelectionChanged);
    }

private:
    void onSelectionChanged() { commitSelection(); }

    static OptionListPtr sharedOptions() {
        static const auto kPtr = std::make_shared<const OptionList>(OptionList{
            {QSerialPort::NoParity, "None"}, {QSerialPort::EvenParity, "Even"}, {QSerialPort::OddParity, "Odd"},
            {QSerialPort::MarkParity, "Mark"}, {QSerialPort::SpaceParity, "Space"},
        });
        return kPtr;
    }
};

// ------------------------------------------------------------
// SerialPortListForComboBox —— 串口选择
// ------------------------------------------------------------
class SerialPortListForComboBox final : public QObject, public ListForComboBox<QString> {
    Q_OBJECT public:
    explicit SerialPortListForComboBox(const QString &text,
                                       std::function<void(const QString &, const QString &)> callback,
                                       std::function<void(const QString &)> messageCallback = {},
                                       const QString &defaultPort = firstAvailable(),
                                       QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), defaultPort, std::move(callback), std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &SerialPortListForComboBox::onSelectionChanged);
    }

private:
    void onSelectionChanged() { commitSelection(); }

    static OptionListPtr sharedOptions() {
        static const OptionListPtr kPtr = buildOptions();
        return kPtr;
    }

    static OptionListPtr buildOptions() {
        auto opts = std::make_shared<OptionList>();
        for (const auto &info: QSerialPortInfo::availablePorts()) {
            opts->append(OptionList::value_type{info.portName(), info.portName()});
        }
        return opts;
    }

    static QString firstAvailable() {
        const auto &opts = *sharedOptions();
        return opts.isEmpty() ? QString{} : opts.first().first;
    }
};

// ------------------------------------------------------------
// NetworkInterfaceInfo
// ------------------------------------------------------------
struct NetworkInterfaceInfo {
    QString friendlyName;
    QString description;
    QString pcapDeviceName;
    QByteArray macAddress;

    bool operator==(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName == ifaceInfo.pcapDeviceName; }
    bool operator!=(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName != ifaceInfo.pcapDeviceName; };
};

// ------------------------------------------------------------
// NetworkInterfaceListForComboBox —— 网络接口选择
// ------------------------------------------------------------
class NetworkInterfaceListForComboBox final : public QObject, public ListForComboBox<NetworkInterfaceInfo> {
    Q_OBJECT
    static OptionListPtr sharedOptions() {
        static const OptionListPtr kPtr = buildOptions();
        return kPtr;
    }

    static OptionListPtr buildOptions() {
        auto opts = std::make_shared<OptionList>();
        ULONG bufferSize = 0;
        if (GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, nullptr, &bufferSize) != ERROR_BUFFER_OVERFLOW) { return opts; }
        for (;;) {
            const std::unique_ptr<BYTE[]> buffer(new BYTE[bufferSize]);
            auto *allAdapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.get());
            const ULONG result = GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, allAdapters, &bufferSize);
            if (result == ERROR_NO_DATA) { return opts; }
            if (result == ERROR_BUFFER_OVERFLOW) { continue; }
            if (result != NO_ERROR) { return opts; }
            for (const auto *adapter = allAdapters; adapter != nullptr; adapter = adapter->Next) {
                if (adapter->IfType != IF_TYPE_ETHERNET_CSMACD) { continue; }
                if (adapter->PhysicalAddressLength != 6) { continue; }
                NetworkInterfaceInfo info;
                info.friendlyName = QString::fromWCharArray(adapter->FriendlyName);
                info.description = QString::fromWCharArray(adapter->Description);
                info.pcapDeviceName = QStringLiteral("\\Device\\NPF_") + QString::fromLatin1(adapter->AdapterName);
                info.macAddress = QByteArray(reinterpret_cast<const char *>(adapter->PhysicalAddress), 6);
                opts->append(OptionList::value_type{info, info.description});
            }
            break;
        }
        return opts;
    }

public:
    explicit NetworkInterfaceListForComboBox(const QString &text,
                                             std::function<void(const NetworkInterfaceInfo &, const QString &)> callback,
                                             std::function<void(const QString &)> messageCallback
                                             = {},
                                             QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), firstAvailable(), std::move(callback), std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &NetworkInterfaceListForComboBox::onSelectionChanged);
    }

private:
    void onSelectionChanged() { commitSelection(); }

    static NetworkInterfaceInfo firstAvailable() {
        const auto &opts = *sharedOptions();
        return opts.isEmpty() ? NetworkInterfaceInfo{} : opts.first().first;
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
class ColorMapListForComboBox final : public QObject, public ListForComboBox<ColorMap> {
    Q_OBJECT
    using LutMap = std::map<ColorMap, vtkSmartPointer<vtkLookupTable> >;

    static OptionListPtr sharedOptions() {
        static const auto kPtr = std::make_shared<const OptionList>(OptionList{
            {ColorMap::Turbo, "Turbo"}, {ColorMap::Viridis, "Viridis"}, {ColorMap::Plasma, "Plasma"},
            {ColorMap::Inferno, "Inferno"}, {ColorMap::Hot, "Hot"}, {ColorMap::Jet, "Jet"}, {ColorMap::Gray, "Gray"},
        });
        return kPtr;
    }

public:
    explicit ColorMapListForComboBox(const QString &text,
                                     std::function<void(const QString &)> messageCallback = {},
                                     const ColorMap defaultColorMap = ColorMap::Turbo,
                                     QObject *parent = nullptr) : QObject(parent), ListForComboBox(
        text, sharedOptions(), defaultColorMap,
        [this](const ColorMap &cmap, const QString &) { emit colorMapChanged(cmap); },
        std::move(messageCallback)) {
        connect(combo(), &QComboBox::currentIndexChanged, this, &ColorMapListForComboBox::onSelectionChanged);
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
    void onSelectionChanged() { commitSelection(); }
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
        for (const auto &[fst, snd]: *sharedOptions()) { luts[fst] = buildLut(fst); }
        return luts;
    }
};
