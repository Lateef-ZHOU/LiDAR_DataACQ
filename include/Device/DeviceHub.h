#pragma once
#include <QObject>
#include "Device/DAQDevice.h"                // DAQDeviceBase（族级出借口）
#include "Device/GMBDevice.h"                // GMBDeviceBase（同上）
#include "Device/hfnlDAQ/HfnlDevice.h"       // 国实卡官邸（具体型号：本层是装配根）
#include "Device/sqafGMB/SqafDevice.h"       // sqaf 云台官邸（同上）
#include "Widgets/AppStatusBar.h"

// ============================================================
// DeviceHub — **装配根**：全工程唯一 new 出具体官邸的地方，也是唯一认识"现在挂着哪些型号"
// 的地方。2026-09-06 由 RUNManager 分出来。
//
// **为什么要分出来**：RUNManager 从前值持有 `SqafDevice ptz_` / `HfnlDevice daq_` 并自称装配根，
// 类注里的扩容办法写着"加一台 = 平行加一台成员 + 一对出借口"——那就是型号污染的现行版本：每加
// 一个型号，编排层就要改一次。设备分族之后编排层只认族基，装配根就该独立成一处。
//
// **两级出借，各有各的正当消费者**：
//   · 型号级（sqaf / hfnl）—— 给**型号专属 UI**：连断参数、0xAA 参数下发、预置位等词汇直发口、
//     处理器的六个图表挂载。这些天然是型号知识，Dock 认识型号是正当的。
//   · 族级（gmb / daq）—— 给**编排层**：它只该知道"这是云台还是采集卡"，不该知道是哪个型号，
//     否则加一个型号就要改编排代码。
// 型号知识合法的落脚点从此只剩两处：本类，与型号专属 UI。
//
// **多设备的形状**（尚未做，见 [[multi-device-ui-rework]]）：现在两台一对一写死，将来这里会变
// 成两份名单 + 一份绑定表，出借口随之改成按槽位取。族基那一层不必动——它本来就为此而立。
//
// 值持有 + parent=this：QObject 析构时各自先从父链摘除，无双删。
// ============================================================
class DeviceHub final : public QObject
{
public:
    explicit DeviceHub(const AppStatusBar &statusBar, QObject *parent = nullptr)
        : QObject(parent), sqaf_(statusBar, this), hfnl_(statusBar, this)
    {
    }

    // ── 型号级出借（型号专属 UI 用）────────────────────────────────────────────
    [[nodiscard]] SqafDevice &sqaf() noexcept { return sqaf_; }
    [[nodiscard]] HfnlDevice &hfnl() noexcept { return hfnl_; }

    // ── 族级出借（编排层用：零型号名）────────────────────────────────────────
    // 返族基引用而非具体官邸：编排层拿到它就够得着 moveTo / model / acquire / consume，
    // 以及经 device() 的锁与停机——**再多的型号也不必改编排层一个字**。
    [[nodiscard]] GMBDeviceBase &gmb() noexcept { return sqaf_; }
    [[nodiscard]] DAQDeviceBase &daq() noexcept { return hfnl_; }

private:
    SqafDevice sqaf_;
    HfnlDevice hfnl_;
};
