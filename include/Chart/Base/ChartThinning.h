#pragma once
#include <algorithm>
#include <cmath>

// ============================================================
// ChartThinning.h —— 抽稀的公用零件：**挑出这一帧要画哪几个**。
//
// 自由函数，不进任何基类——「基类用不到抽稀」因此是编译期事实，不是一句约定：QuickChartItem
// 连这些名字都看不见。基类只调 `drawMarks`；抽不抽、抽几次，是各家 `drawMarks` 体内的直线代码。
//
// 这里的函数**只吃位置、不吃载荷**，吐出的只是「哪些下标活下来」——数据存在哪、怎么存是调用方
// 的事（数据链零搬运）。
//
// **桶长不在这儿算**：「一个格子该多大」是画布的布局问题（要绘图区像素、要图元的最小像素尺寸），
// 归 QuickChartItem::binX / binY；本文件回答的是数据问题「哪几个样本活得下来」。
//
// 两个版本按序列**规整与否**分，不按图的种类分：
//   · 不规整 = 位置逐个存着（风羽图各列的时刻、折线的点）⇒ 只能扫一遍；
//   · 规整   = 位置由 origin + k·unit 推得（风羽图一列里的各门）⇒ 不必扫，按桶反解下标。
// 两者的**口径一字不差**：桶号 = floor(位置 / 桶长)，锚在绝对零点，两端各放宽一个桶。
// ============================================================
namespace ChartThinning
{

// 不规整序列：吐出活下来的**下标**。
//   locAt(i)  第 i 个的位置；**交 NaN = 这一格是断点**（折线在此断开；连着的断点只吐一个）。
//   perBin    1 = 每桶留首个（图元各自独立，如风羽）；2 = 留首末（图元要连成线，如折线）。
//   out       clear() 后填；QList<int> / std::vector<int> 都行（只用 clear / push_back）。
//
// **视口外的点全钳进左右各一个哑桶**：于是「进视口前的最后一个」与「出视口后的第一个」自然被
// 留下，边界不必另写分支。多留的那两三个交给调用方自己判——折线靠裁剪节点裁掉，风羽靠
// 「图元与视口有没有交叠」那道判据筛掉。
template <class LocAt, class Out>
void thinIrregular(const int count, LocAt locAt, const double lo, const double hi, const double binWidth,
                   const int perBin, Out &out)
{
    out.clear();
    if (count <= 0 || !(binWidth > 0.0))
        return;
    // 桶号是绝对的（位置 / 桶长，锚零点）：epoch 秒除以 0.125 能到 1.4e10——用 double 装，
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

// 一次抽稀最多看几个桶。正常情形远到不了（桶长 ≥ 跨度 × 最小像素 / 绘图区像素 ⇒ 视口里的桶数
// ≤ 绘图区像素 / 最小像素）。它挡的是**极深缩放**：桶长小到桶号超出 double 的整数精度时，
// 「下一个桶」加不动，按桶走的循环会空转。
inline constexpr double kMaxBins = 65536.0;

// 规整序列（位置 = origin + k·unit，k = 0…count-1，**unit > 0**）：每桶留首个，吐下标。
// 不必逐个问位置——「桶 j 里的首个元素」由算术反解，代价与视口里的桶数成正比、与 count 无关。
//
// **桶长是位置的单位，不是「几个元素」**：各序列的 unit 可以互不相同（风羽图每列的门高差随那
// 一轮的高度角变），而桶是大家共用的——规整化正是靠「不同序列落进同一套桶」完成的。
// 桶长既然不是 unit 的整数倍，答案就不是一个固定步长，而是和 thinIrregular 一样的一张下标表。
template <class Out>
void thinRegular(const double origin, const double unit, const int count, const double lo, const double hi,
                 const double binWidth, Out &out)
{
    out.clear();
    if (count <= 0 || !(unit > 0.0) || !(binWidth > 0.0) || !std::isfinite(origin) || !std::isfinite(unit))
        return;
    const double binLo = std::floor(lo / binWidth) - 1.0;
    const double binHi = std::floor(hi / binWidth) + 1.0;
    const double bins = binHi - binLo + 1.0;
    if (!(bins >= 1.0) || bins > kMaxBins)
        return; // 桶数不像话（见 kMaxBins）：不画，而不是带着一个加不动的桶号空转
    const auto binOf = [&](const int k) { return std::floor((origin + k * unit) / binWidth); };
    for (int i = 0; i < static_cast<int>(bins); ++i)
    {
        const double bin = binLo + i;
        // 反解：桶左沿右侧（含）的第一个元素
        const double guess = std::ceil((bin * binWidth - origin) / unit);
        if (guess >= count)
            break; // 更高的桶只会更远
        int k = guess > 0.0 ? static_cast<int>(guess) : 0;
        // 反解多过一道除法，恰落在桶沿上的元素可能差一格——**以 binOf 为准**各校一步，
        // 这样「它算哪个桶」全仓只有 floor(位置 / 桶长) 这一个口径。
        while (k > 0 && binOf(k - 1) >= bin)
            --k;
        while (k < count && binOf(k) < bin)
            ++k;
        if (k >= count)
            break;
        if (binOf(k) == bin) // 否则这个桶是空的
            out.push_back(k);
    }
}

} // namespace ChartThinning
