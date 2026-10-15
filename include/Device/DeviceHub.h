#pragma once
#include <functional>
#include <vector>
#include <QObject>

#include "Device/DAQ/Sim/SimCardDevice.h"    // 虚拟采集卡官邸（数字样机）
#include "Device/GMB/Sim/SimGimbalDevice.h" // 虚拟云台官邸（数字样机）

// ============================================================
// DeviceHub — **装配根**：全工程唯一造出具体官邸的地方，也是唯一认识"现在挂着哪些型号"的地方。
//
// **本分支（sim-only）只挂数字样机的两台虚拟设备**（2026-10-15 用户定：总体方要"就留输入、输出"）；两台**打开即连接**——构造里调两台的 onConnect（主线上不出生即起，
// 由各自页面的连接按钮起）：真设备的型号夹
// 原样留在树里、不在此造；全量版看 master 的本文件（七台：五台真机 + 两台虚拟）。
//
// **为什么独立成一处**：设备分族之后编排层只认族基；具体官邸若由编排层自己值持有，每加一个
// 型号就要改一次编排层——那就是型号污染。
//
// **出借一律族级**：两张名单（云台 / 采集卡），工作台循环登记成设备页与任务候选，一个型号名都不出现。
// 型号知识合法的落脚点只有两处：本类、型号夹（含它自己的 .qml）。加一个型号 = 这里挂上一台。
// 标识（objectName，ASCII，落盘目录名用）与显示名 / 副标题都由各官邸自述，本类只负责造与持有。
//
// 值持有 + parent=this：QObject 析构时各自先从父链摘除，无双删。名单次序即合集栏次序：云台在前、采集卡在后。
// ============================================================
class DeviceHub final : public QObject
{
public:
    explicit DeviceHub(QObject *parent = nullptr)
        : QObject(parent), simGimbal_(this), simCard_(gimbals(), this) // 虚拟卡架在云台上：名单从已造好的那台取（成员次序保证）
    {
        // 精简版打开即起（2026-10-15 用户定：没有「设备连接」分区；主线上不出生即起，由各自页面的连接按钮起）：先起云台的电机，再把卡架上去起采样器。
        simGimbal_.onConnect();
        simCard_.onConnect();
    }

    [[nodiscard]] std::vector<std::reference_wrapper<GMBDeviceBase>> gimbals() { return {simGimbal_}; }
    [[nodiscard]] std::vector<std::reference_wrapper<DAQDeviceBase>> cards() { return {simCard_}; }

private:
    // 数字样机的两台虚拟设备：虚拟云台走电机模型，虚拟采集卡按风场合成谱（见 Algorithm/Sim）。
    SimGimbalDevice simGimbal_; // 虚拟云台
    SimCardDevice simCard_;     // 虚拟采集卡
};
