#pragma once
#include <chrono>
#include <QMetaType>
#include <QtQml/qqmlregistration.h>

// ============================================================
// RxTime.h — Handle、Collector 与显示层共用的**到料时刻**及 Qt/QML 类型登记。
// 类型别名与登记放在同一处，不依赖设备或绘图器的实现。
//
// 不提供单位转换；图表内部转横轴秒数，AcqSaver 内部转本机日历时间。
// ============================================================
// RxTime — **到料时刻**：这一口字节在链路上被观测到的时间。
// **必须是墙钟**（system_clock），不能用 steady_clock：pcap 交的 `pkthdr->ts` 是内核在收包
// 中断里盖的 `timeval`，本就是墙钟；两族的戳要能放在同一条时间轴上比较、要能变成 QDateTime
// 落盘，混进单调钟就全废了。代价是墙钟会被 NTP 拨动——所以实际等待不用它（驻留用单调钟，累积由 QTimer 驱动）。
// 历史采样的固定窗口及片段覆盖则按数据时间比较；乱序或起点缺失的历史不参与合成。
//
// **为什么时刻要从链路最前端带过来，而不在 `onStream` 里现盖**：那里是**链路末端**，中间隔着
// 内核缓冲、定时唤醒(to_ms)、线程调度——一批 11 个包会被盖上几乎相同的时刻。
// 判据：**每一份观测的时刻 = 事件时刻 + 某个正延迟，既然都只会偏晚，那就取链路上最靠前
// 的那一份**。网口的最靠前 = 网卡驱动盖的章；串口的最靠前 = 帧首字节那块料的到料时刻。
using RxTime = std::chrono::system_clock::time_point;

Q_DECLARE_METATYPE(RxTime)

// QML 只持有和转交原始时刻，不暴露单位换算；RxTime 本身仍是标准库值类型。
struct RxTimeQml
{
    Q_GADGET
    QML_FOREIGN(RxTime)
    QML_ANONYMOUS
};
