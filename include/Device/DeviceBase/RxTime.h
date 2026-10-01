#pragma once
#include <chrono>

// ============================================================
// RxTime.h — **到料时刻**这一个词，单独成叶子头。
// 住这里而不是 HandleBase.h：它同时是 Handle 层（onRX 交出）与 Collector 层（onFeed 收下）
// 的词汇，而两层**互为兄弟、互不依赖**——HandleBase 拖着 QObject/QThread/QSemaphore/DeviceLog，
// RunBase 刻意只拉 concepts/QByteArray（DAQCollector 的项目 include 只有 RunBase 一行）。
// 让任一方去 include 另一方，都是为一个类型别名背一整层的重量。
//
// **本文件只装这个别名，不装任何转换**（2026-10-01 用户点破）：从前这里还有一个
// `toQDateTime`，于是四个压根不碰 QDateTime 的头（HandleBase / RunBase / DAQCollector /
// GMBCollector——最后那个的注释里写的正是"偏不用 QDateTime"）都跟着白背一份 `<QDateTime>`，
// 而真正要它的两处本来就各自 include 了。转换已下沉到 DAQCollector.h——**那是它仅有的两个
// 调用者的最小公共祖先**，也正是这条链从"链路时刻"跨进"Qt 的时间世界"的那一步。
// ============================================================
// RxTime — **到料时刻**：这一口字节在链路上被观测到的时间。
// **必须是墙钟**（system_clock），不能用 steady_clock：pcap 交的 `pkthdr->ts` 是内核在收包
// 中断里盖的 `timeval`，本就是墙钟；两族的戳要能放在同一条时间轴上比较、要能变成 QDateTime
// 落盘，混进单调钟就全废了。代价是墙钟会被 NTP 拨动——但旧代码本来就在用
// QDateTime::currentMSecsSinceEpoch()，不是新增风险。
//
// **为什么要有这个量**（2026-09-28）：从前时间是在 `onStream` 里现盖的，那是**链路末端**，
// 中间隔着内核缓冲、定时唤醒(to_ms)、线程调度——一批 11 个包会被盖上几乎相同的时刻。
// 判据：**每一份观测的时刻 = 事件时刻 + 某个正延迟，既然都只会偏晚，那就取链路上最靠前
// 的那一份**。网口的最靠前 = 网卡驱动盖的章；串口的最靠前 = 帧首字节那块料的到料时刻。
using RxTime = std::chrono::system_clock::time_point;
