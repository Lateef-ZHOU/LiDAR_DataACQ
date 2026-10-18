#pragma once
#include <functional>
#include <vector>
#include <QObject>

#include "Device/DAQ/Hfnl/HfnlDevice.h"     // 国实卡官邸（具体型号：本层是装配根）
#include "Device/DAQ/LidarQ/LidarQDevice.h" // 国耀卡官邸（同上）
#include "Device/DAQ/Sim/SimCardDevice.h"    // 虚拟采集卡官邸（数字样机）
#include "Device/GMB/Mczt/McztDevice.h"     // 铭辰云台官邸（同上）
#include "Device/GMB/Sqaf/SqafDevice.h"     // 视强云台官邸（同上）
#include "Device/GMB/Sim/SimGimbalDevice.h" // 虚拟云台官邸（数字样机）

// ============================================================
// DeviceHub — **装配根**：全工程唯一造出具体官邸的地方，也是唯一认识"现在挂着哪些型号"的地方。
//
// **为什么独立成一处**：设备分族之后编排层只认族基；具体官邸若由编排层自己值持有，每加一个
// 型号就要改一次编排层——那就是型号污染。
//
// **出借一律族级**：两张名单（云台 / 采集卡），工作台循环登记成设备页与任务候选，一个型号名都不出现。
// 型号知识合法的落脚点只有两处：本类、型号夹（含它自己的 .qml）。加一个型号 = 这里挂上一台。
// 标识（objectName，ASCII，落盘目录名用）与显示名 / 副标题都由各官邸自述，本类只负责造与持有。
//
// 七台写死挂载（五台真机 + 两台虚拟）。值持有 + parent=this：QObject 析构时各自先从父链摘除，无双删。
// 名单次序即合集栏次序：云台在前、采集卡在后，各族真机在前、虚拟在后。
// ============================================================
class DeviceHub final : public QObject
{
public:
    explicit DeviceHub(QObject *parent = nullptr)
        : QObject(parent), sqaf_(this), mczt_(this), hfnl_(this),
          lidarq450_(LidarQGeometry::Geo450x200, this), lidarq640_(LidarQGeometry::Geo640x128, this),
          simGimbal_(this), simCard_(gimbals(), this) // 虚拟卡可架在任一台云台上：名单从已造好的三台取（成员次序保证）
    {
    }

    ~DeviceHub() override
    {
        // 成员仍是完整设备：先停会查询云台的采集卡，再停云台。
        // 末端设备析构首句重复调用同一入口，已经关停时不再执行清理。
        simCard_.PreDestruction();
        lidarq640_.PreDestruction();
        lidarq450_.PreDestruction();
        hfnl_.PreDestruction();
        simGimbal_.PreDestruction();
        mczt_.PreDestruction();
        sqaf_.PreDestruction();
    }

    [[nodiscard]] std::vector<std::reference_wrapper<GMBDeviceBase>> gimbals() { return {sqaf_, mczt_, simGimbal_}; }
    [[nodiscard]] std::vector<std::reference_wrapper<DAQDeviceBase>> cards() { return {hfnl_, lidarq450_, lidarq640_, simCard_}; }

private:
    SqafDevice sqaf_;        // 视强云台
    McztDevice mczt_;        // 铭辰云台
    HfnlDevice hfnl_;        // 国实采集卡
    // 国耀卡两种规格按两台设备挂（用户定）：规格是构造期属性，图表尺寸随之定死。
    LidarQDevice lidarq450_; // 国耀采集卡 450×200
    LidarQDevice lidarq640_; // 国耀采集卡 640×128
    // 数字样机的两台虚拟设备：虚拟云台走电机模型，虚拟采集卡按风场合成谱（见 Algorithm/Sim）。
    SimGimbalDevice simGimbal_; // 虚拟云台
    SimCardDevice simCard_;     // 虚拟采集卡
};
