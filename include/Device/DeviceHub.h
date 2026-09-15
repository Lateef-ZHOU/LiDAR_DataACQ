#pragma once
#include <QObject>
#include "Device/DAQDevice.h"                // DAQDeviceBase（族级出借口）
#include "Device/GMBDevice.h"                // GMBDeviceBase（同上）
#include "Device/hfnlDAQ/HfnlDevice.h"       // 国实卡官邸（具体型号：本层是装配根）
#include "Device/lidarqDAQ/LidarQDevice.h"   // 国耀卡官邸（同上）
#include "Device/mcztGMB/McztDevice.h"       // 铭辰云台官邸（同上）
#include "Device/sqafGMB/SqafDevice.h"       // 视强云台官邸（同上）

// ============================================================
// DeviceHub — **装配根**：全工程唯一 new 出具体官邸的地方，也是唯一认识"现在挂着哪些型号"
// 的地方。2026-09-06 由 RUNManager 分出来。
//
// **为什么要分出来**：RUNManager 从前值持有 `SqafDevice ptz_` / `HfnlDevice daq_` 并自称装配根，
// 类注里的扩容办法写着"加一台 = 平行加一台成员 + 一对出借口"——那就是型号污染的现行版本：每加
// 一个型号，编排层就要改一次。设备分族之后编排层只认族基，装配根就该独立成一处。
//
// **两级出借，各有各的正当消费者**：
//   · 型号级（sqaf / hfnl）—— 给**型号专属 UI**：连断参数、预置位等词汇直发口、官邸的六个图表
//     挂载。这些天然是型号知识，Dock 认识型号是正当的。
//   · 族级（gmb / daq）—— 给**编排层**：它只该知道"这是云台还是采集卡"，不该知道是哪个型号，
//     否则加一个型号就要改编排代码。
// 型号知识合法的落脚点从此只剩两处：本类，与型号专属 UI。
//
// **多设备的形状**（尚未做，见 [[multi-device-ui-rework]]）：现在四台写死挂载、编排层仍只绑视强云台 + 国实卡一对，将来这里会变
// 成两份名单 + 一份绑定表，出借口随之改成按槽位取。族基那一层不必动——它本来就为此而立。
//
// 值持有 + parent=this：QObject 析构时各自先从父链摘除，无双删。
// ============================================================
class DeviceHub final : public QObject
{
public:
    explicit DeviceHub(QObject *parent = nullptr)
        : QObject(parent), sqaf_(this), mczt_(this), hfnl_(this),
          lidarq450_(LidarQGeometry::Geo450x200, this), lidarq640_(LidarQGeometry::Geo640x128, this)
    {
        // 设备标识（ASCII，2026-09-14）：落盘会话目录名带上它，同一任务两台同型号卡不撞名。
        // 界面显示名（视强云台 / 国耀采集卡 450×200 …）另在窗口里，不混用——显示名带空格与 ×，不宜进路径。
        sqaf_.setObjectName(QStringLiteral("Sqaf"));
        mczt_.setObjectName(QStringLiteral("Mczt"));
        hfnl_.setObjectName(QStringLiteral("Hfnl"));
        lidarq450_.setObjectName(QStringLiteral("LidarQ450"));
        lidarq640_.setObjectName(QStringLiteral("LidarQ640"));
    }

    // ── 型号级出借（型号专属 UI 用）────────────────────────────────────────────
    [[nodiscard]] SqafDevice &sqaf() noexcept { return sqaf_; }
    [[nodiscard]] McztDevice &mczt() noexcept { return mczt_; }
    [[nodiscard]] HfnlDevice &hfnl() noexcept { return hfnl_; }
    // 国耀卡两种规格暂按两台设备挂（2026-09-14 用户定）：规格是构造期属性，图表尺寸随之定死。
    [[nodiscard]] LidarQDevice &lidarq450() noexcept { return lidarq450_; }
    [[nodiscard]] LidarQDevice &lidarq640() noexcept { return lidarq640_; }

    // ── 族级出借（编排层用：零型号名）────────────────────────────────────────
    // 返族基引用而非具体官邸：编排层拿到它就够得着 collectorFor / worldOf / acquire / consume，
    // 以及经 device() 的锁与停机——**再多的型号也不必改编排层一个字**。
    [[nodiscard]] GMBDeviceBase &gmb() noexcept { return sqaf_; }
    [[nodiscard]] DAQDeviceBase &daq() noexcept { return hfnl_; }

private:
    SqafDevice sqaf_;     // 视强云台
    McztDevice mczt_;     // 铭辰云台
    HfnlDevice hfnl_;     // 国实采集卡
    LidarQDevice lidarq450_; // 国耀采集卡 450×200
    LidarQDevice lidarq640_; // 国耀采集卡 640×128
};
