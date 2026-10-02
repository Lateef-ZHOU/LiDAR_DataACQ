#pragma once
#include <QObject>
#include "Device/DAQDevice.h"                // DAQDeviceBase（族级出借口）
#include "Device/GMBDevice.h"                // GMBDeviceBase（同上）
#include "Device/hfnlDAQ/HfnlDevice.h"       // 国实卡官邸（具体型号：本层是装配根）
#include "Device/lidarqDAQ/LidarQDevice.h"   // 国耀卡官邸（同上）
#include "Device/mcztGMB/McztDevice.h"       // 铭辰云台官邸（同上）
#include "Device/sqafGMB/SqafDevice.h"       // 视强云台官邸（同上）

// ============================================================
// DeviceHub — **装配根**：全工程唯一造出具体官邸的地方，也是唯一认识"现在挂着哪些型号"的地方。
//
// **为什么独立成一处**：设备分族之后编排层只认族基；具体官邸若由编排层自己值持有，每加一个
// 型号就要改一次编排层——那就是型号污染。
//
// **消费者只有工作台**（Workbench）：它把每台设备登记成一页设备页，同时以族基引用（云台 /
// 采集卡）交给任务页当候选名单——型号名到工作台的那几行登记为止，任务与编排层只见族基。
// 型号知识合法的落脚点只有三处：本类、工作台的登记、型号自己的设备页分区（.qml）。
//
// 五台写死挂载。值持有 + parent=this：QObject 析构时各自先从父链摘除，无双删。
// ============================================================
class DeviceHub final : public QObject
{
public:
    explicit DeviceHub(QObject *parent = nullptr)
        : QObject(parent), sqaf_(this), mczt_(this), hfnl_(this),
          lidarq450_(LidarQGeometry::Geo450x200, this), lidarq640_(LidarQGeometry::Geo640x128, this)
    {
        // 设备标识（ASCII）：落盘会话目录名带上它，同一任务两台同型号卡不撞名。
        // 界面显示名（视强云台 / 国耀采集卡 450×200 …）另在工作台里，不混用——显示名带空格与 ×，不宜进路径。
        sqaf_.setObjectName(QStringLiteral("Sqaf"));
        mczt_.setObjectName(QStringLiteral("Mczt"));
        hfnl_.setObjectName(QStringLiteral("Hfnl"));
        lidarq450_.setObjectName(QStringLiteral("LidarQ450"));
        lidarq640_.setObjectName(QStringLiteral("LidarQ640"));
    }

    // ── 型号级出借（工作台登记设备页与任务候选用）────────────────────────────────
    [[nodiscard]] SqafDevice &sqaf() noexcept { return sqaf_; }
    [[nodiscard]] McztDevice &mczt() noexcept { return mczt_; }
    [[nodiscard]] HfnlDevice &hfnl() noexcept { return hfnl_; }
    // 国耀卡两种规格按两台设备挂（用户定）：规格是构造期属性，图表尺寸随之定死。
    [[nodiscard]] LidarQDevice &lidarq450() noexcept { return lidarq450_; }
    [[nodiscard]] LidarQDevice &lidarq640() noexcept { return lidarq640_; }

    // ── 族级出借（零型号名）────────────────────────────────────────
    // 返族基引用而非具体官邸，固定指向视强云台 / 国实卡。**目前没有调用者**：任务页的候选名单
    // 由工作台从型号级出借口登记而来。
    [[nodiscard]] GMBDeviceBase &gmb() noexcept { return sqaf_; }
    [[nodiscard]] DAQDeviceBase &daq() noexcept { return hfnl_; }

private:
    SqafDevice sqaf_;     // 视强云台
    McztDevice mczt_;     // 铭辰云台
    HfnlDevice hfnl_;     // 国实采集卡
    LidarQDevice lidarq450_; // 国耀采集卡 450×200
    LidarQDevice lidarq640_; // 国耀采集卡 640×128
};
