#pragma once
#include <algorithm>
#include <cmath>

// ============================================================
// ChartThinning.h —— 抽稀的公用零件。**自由函数，不进任何基类。**
//
// 2026-09-27 从 WindBarbItem 里分出来。分出来的理由不是复用省行数，是**把"基类用不到它"
// 从一句约定变成编译期事实**：`QuickChartItem` 连这些名字都看不见。
//   · 基类**从不调抽稀**——它只调 `drawMarks`；抽几次、抽不抽，是各家 `drawMarks` 体内
//     写死的直线代码，不是派发出来的。（多态只有 `drawMarks` 一个入口，且不随抽稀次数增加。）
//   · 数据源住子类，这些函数**只吃位置、不吃载荷**，吐出的也只是"哪些下标活下来"。
//     风羽图那 W×H 的扁平环形缓冲因此一个字不用动（仓库规矩：数据链零搬运）。
//
// **档位带的参数化**（用户 2026-09-27 定的读法）：调用方声明「一个图元可接受的像素范围」，
// 幂次是推出来的 —— 想要 [50, 200) px 就传 `(50, 2)`，因为 2 = log2(200/50)。
// 结构上因此钉死「桶长是 2 的幂」，而那正是要的：
//   · **2 的幂 ⇒ 桶嵌套**：跨一档，每桶精确裂成两桶 / 两桶精确并成一桶 ⇒ 缩放丝滑；
//   · **×q 与 ÷q 在二进制浮点里精确**（只改指数位）⇒ 分桶算不出误差，整数坐标域不必要。
// ============================================================
namespace ChartThinning
{

// 「≥ need 的最小 2^(bandExp·k)」，k 可以是负数。
//
// **不设下限 1**（2026-09-27 改）：从前钉在 1 是因为唯一的调用方是风羽图，它的原生单位是
// 「秒」与「门」，1 以下没意义。如今折线也来用，它的原生单位同样是秒、但数据是 100 Hz，
// 桶长 0.125 s 才合理，钉在 1 s 会一路粗到 12 px。
// **纵向那种"单位本身不可分"的（门）由调用方自己 `max(1, …)`** —— 那是调用方的量纲知识，
// 不是本函数的。（风羽横向顺带受益：从前视口缩到 43 s 以内桶长就卡在 1 s 不再变细，
//  两列相隔 0.5 s 会永远只显示一根；现在档位继续往下走。）
[[nodiscard]] inline double stepAtLeast(const double need, const int bandExp)
{
    if (!std::isfinite(need) || !(need > 0.0) || bandExp < 1)
        return 1.0;
    return std::exp2(bandExp * std::ceil(std::log2(need) / bandExp));
}

// **α：桶长** —— 「视口里有这么多个原生单位、绘图区这条边有这么宽，那一个桶该占几个单位」。
// **换算在这里面做**：两样都得进来。只给像素答不出"多少秒"；只给像素而以像素交出桶宽，
// 那只是把同一次换算推给调用方，还顺手废掉「桶锚绝对零点」（桶宽成了像素量 ⇒ 桶随绘图区走
// ⇒ 平移时图元乱跳，2026-09-23 那条老 bug）。
//
// `unitsInView / plotPx × cellMinPx` = 「每像素几个单位」×「一格至少几像素」= 「一格至少几个单位」。
//
// **两轴、三处共用这一个式子**：原生单位横向是秒、纵向是门，一字不差。
[[nodiscard]] inline double unitsPerBin(const double unitsInView, const double plotPx, const double cellMinPx,
                                        const int bandExp)
{
    return (unitsInView > 0.0 && plotPx > 0.0) ? stepAtLeast(unitsInView * cellMinPx / plotPx, bandExp) : 1.0;
}


// ── β 的头一步：**挑出这一帧要画哪几个** ────────────────────────────────────────────
// 两个版本，按序列**规整与否**分，而不是按图的种类分：
//   · 不规整 = 位置逐个存着（风羽的列时刻、折线的点）⇒ 只能扫一遍；
//   · 规整   = 位置由 origin + k·unit 推得（风羽的门）⇒ **不必扫，算两个下标就完了**。
// 两者都**只吃位置、不吃载荷**，吐出的也只是下标 —— 数据存在哪、怎么存，调用方的事。

// 不规整序列：吐出活下来的**下标**。
//   locAt(i)  第 i 个的位置；**交 NaN = 这一格是断点**（折线在此断开；连着的断点只吐一个）。
//   perBin    1 = 每桶留首个（图元各自独立，如风羽）；2 = 留首末（图元要连成线，如折线）。
//   out       clear() 后填；QList<int> / std::vector<int> 都行（只用 clear/push_back）。
//
// **视口外的点全钳进左右各一个哑桶**：于是"进视口前的最后一个"与"出视口后的第一个"自然被
// 留下，边界不必另写分支。多留的那两三个交给调用方自己判——折线靠裁剪节点裁掉，风羽靠
// 「图元与视口有没有交叠」那道判据筛掉。
template <class LocAt, class Out>
void thinIrregular(const int count, LocAt locAt, const double lo, const double hi, const double binWidth,
                   const int perBin, Out &out)
{
    out.clear();
    if (count <= 0 || !(binWidth > 0.0))
        return;
    // **桶号是绝对的**（位置 / 桶长，锚零点）：epoch 秒除以 0.125 能到 1.4e10 —— 用 double 装，
    // 2^53 以内整数精确，而 int32 装不下。
    const double binLo = std::floor(lo / binWidth) - 1.0;
    const double binHi = std::floor(hi / binWidth) + 1.0;

    double bin = 0.0;
    bool inBin = false;
    bool lastWasBreak = true; // 开头的断点不必吐
    int firstI = -1, lastI = -1;
    const auto flush = [&] {
        if (firstI < 0)
            return;
        out.push_back(firstI);
        if (perBin > 1 && lastI != firstI) // 桶里只有一个时首末重合
            out.push_back(lastI);
        firstI = lastI = -1;
        lastWasBreak = false;
    };
    for (int i = 0; i < count; ++i)
    {
        const double x = locAt(i);
        if (std::isnan(x))
        {
            flush();
            if (!lastWasBreak) // 连着的断点只吐一个：整段够不着时逐个吐等于没抽
            {
                out.push_back(i);
                lastWasBreak = true;
            }
            inBin = false;
            continue;
        }
        const double b = std::clamp(std::floor(x / binWidth), binLo, binHi);
        if (!inBin || b != bin)
        {
            flush();
            bin = b;
            inBin = true;
        }
        if (firstI < 0)
            firstI = i;
        lastI = i;
    }
    flush();
}

// 规整序列（位置 = origin + k·unit，k = 0…count-1）：**答案是三个数，不是一个列表**。
// 那正是"规整"买到的东西——不必逐个问位置，也就不必扫描；硬套一个公共返回类型等于先把
// 优化丢掉再谈优化。用法：`for (int k = r.first; k <= r.last; k += r.stride)`。
// 两端各放宽一个桶，口径同 thinIrregular 的哑桶。
struct Range
{
    int first = 1; // first > last ⇒ 空
    int last = 0;
    int stride = 1;
};
[[nodiscard]] inline Range thinRegular(const double origin, const double unit, const int count, const double lo,
                                       const double hi, const int unitsPerBin)
{
    if (count <= 0 || unitsPerBin <= 0 || !(unit != 0.0) || !std::isfinite(unit))
        return {};
    // unit 可能为负（轴反向），两端取过再比大小。
    const double a = (lo - origin) / unit;
    const double b = (hi - origin) / unit;
    const int v0 = std::max(0, static_cast<int>(std::ceil(std::min(a, b))));
    const int v1 = std::min(count - 1, static_cast<int>(std::floor(std::max(a, b))));
    if (v0 > v1)
        return {}; // 视口整个落在数据之外
    return {std::max(0, (v0 / unitsPerBin - 1) * unitsPerBin), std::min(count - 1, v1 + unitsPerBin), unitsPerBin};
}

} // namespace ChartThinning
