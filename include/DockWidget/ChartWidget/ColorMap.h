#pragma once
#include <map>
#include <QList>
#include <QString>
#include <QStringList>
#include <vtkColorTransferFunction.h>
#include <vtkLookupTable.h>
#include <vtkSmartPointer.h>

// ============================================================
// ColorMap.h —— 颜色图词汇：有哪几张表、各叫什么、各自的 VTK LUT 长什么样。
//
// 2026-09-29 从 Params/ListForComboBox.h 搬来（下拉族随参数对象一起处决）。**原样搬运**，
// 一个 RGB 点都没动。落成独立叶子头而不是塞进 VTK3DBase.h：这是**颜色表自己的知识**，
// 不认画布也不认参数；而那 150 行 RGB 点夹在图表类中间只会把图表那份读不下去。
//
// 界面拿的是 names()（一张 QStringList），**枚举从不跨到 QML 那边去**——同串口档位的口径。
// ============================================================
namespace ColorMaps
{

enum class ColorMap
{
    Turbo,
    Viridis,
    Plasma,
    Inferno,
    Hot,
    Jet,
    Gray,
};

// 全集 = 声明序。下拉的第 i 项就是 all().at(i)，名字表同序，一份账。
[[nodiscard]] inline const QList<ColorMap> &all()
{
    static const QList<ColorMap> kList{ColorMap::Turbo,   ColorMap::Viridis, ColorMap::Plasma, ColorMap::Inferno,
                                       ColorMap::Hot,     ColorMap::Jet,     ColorMap::Gray};
    return kList;
}

[[nodiscard]] inline QString toString(const ColorMap v)
{
    switch (v)
    {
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

[[nodiscard]] inline const QStringList &names()
{
    static const QStringList kNames = [] {
        QStringList l;
        for (const ColorMap v : all())
            l << toString(v);
        return l;
    }();
    return kNames;
}

// LUT 预构建缓存：一张表只造一次（首用即造，之后按枚举取）。
inline vtkSmartPointer<vtkLookupTable> buildLut(const ColorMap colorMap)
{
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

[[nodiscard]] inline const vtkLookupTable *lut(const ColorMap colorMap)
{
    static const std::map<ColorMap, vtkSmartPointer<vtkLookupTable>> kLuts = [] {
        std::map<ColorMap, vtkSmartPointer<vtkLookupTable>> luts;
        for (const ColorMap v : all())
            luts[v] = buildLut(v);
        return luts;
    }();
    return kLuts.at(colorMap).Get();
}

} // namespace ColorMaps

using ColorMaps::ColorMap; // 图表层直接写 ColorMap（原先就在全局，搬家不改调用面）
