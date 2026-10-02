#pragma once
#include "Device/DeviceBase/SerialProtocol.h" // 串口档位三枚举 + sp_parity（GMBSerial 的词汇）

// ============================================================
// AppConfig — 应用宪法：应用级的默认值（编译期常量，独立文件）
//
// 本文件只存原始默认值。**不为设备型号内的参数负责**：型号常量全部住各型号夹的宪法
// （HfnlConfig / LidarQConfig / McztConfig / SqafConfig），本文件对型号零依赖。
//
// 现有读者只有两组连接默认：
//   · DAQNetwork —— 国实卡官邸的网口默认值（国耀卡暂借同一份，待接机核实）；
//   · GMBSerial  —— 视强云台官邸的串口默认档位。
// RUNFixedAxis / RUNFourAxis / SiteCalib 三组**目前没有读者**：任务页的默认值是 TaskPage 自己
// 的成员初值，标定页尚未重建。留着的是数值本身与取值理由（如标定激励角）。
//
// 去向（用户预留，暂维持）：连接默认可继续搬进各官邸；届时本文件消亡，"应用级宪法"这一层
// 退位给域内宪法。
// ============================================================

namespace AppConfig {
    // ── DAQ 网络 ─────────────────────────────────────────────────
    namespace DAQNetwork {
        static constexpr auto hostIPv4 = "192.168.0.3";
        static constexpr int hostPort = 8080;
        static constexpr int hostPortMin = 0;
        static constexpr int hostPortMax = 65535;

        static constexpr auto deviceIPv4 = "192.168.0.2";
        static constexpr int devicePort = 8080;
        static constexpr int devicePortMin = 0;
        static constexpr int devicePortMax = 65535;

        static constexpr char deviceMAC[] = "00:11:22:33:44:55";

        // 读取政策（唤醒间隔 / 内核缓冲）不在这儿：那是族级常量，住 DAQDeviceBase::kPcap*
        // （由本族的流量形状决定，不属于"应用级连接默认"）。
    } // namespace DAQNetwork

    // ── GMB 串口（强类型词汇：三枚举 [SerialProtocol.h] + sp_parity）──
    namespace GMBSerial {
        static constexpr BaudRate baudRate = BaudRate::B9600;
        static constexpr DataBits dataBits = DataBits::D8;
        static constexpr StopBits stopBits = StopBits::One; // libserialport 只收 1/2（无 1.5）
        static constexpr sp_parity parity = SP_PARITY_NONE;
    } // namespace GMBSerial

    // ── RUN 定轴采集 ─────────────────────────────────────────────
    namespace RUNFixedAxis {
        static constexpr double hAngle = 0.0;    // 世界系方位角默认值（°）
        static constexpr double vAngle = 0.0;    // 世界系高度角默认值（°）
    } // namespace RUNFixedAxis

    // ── RUN 四轴采集（等距/自定合并；等距约束默认开）────────────
    namespace RUNFourAxis {
        static constexpr double h1 = 0.0; // 世界系方位角1默认值（°）
        static constexpr double h2 = 90.0; // 世界系方位角2默认值（°）
        static constexpr double h3 = 180.0; // 世界系方位角3默认值（°）
        static constexpr double h4 = 270.0; // 世界系方位角4默认值（°）
        static constexpr double vAngle = 0.0; // 世界系高度角默认值（°）
        static constexpr bool equidistant = true; // 等距约束默认开（改一轴其余三轴 +90° 顺延）
    } // namespace RUNFourAxis

    // ── RUN 站点标定（云台零位方位角 + 安装面倾斜）──────────────
    // 四个测量点的水平角指令固定为 0/90/180/270；每点录入手机读到的**全朝向**：方位角(°，真北顺时针)、
    // 高度角(°，抬头为正)、翻滚角(°)。三个都要——SiteCalibration 吃的是相邻两点之间的相对转动，
    // 只有指向的两个角拼不出来。
    namespace SiteCalib {
        static constexpr double azimuth1 = 0.0;
        static constexpr double azimuth2 = 90.0;
        static constexpr double azimuth3 = 180.0;
        static constexpr double azimuth4 = 270.0;
        static constexpr double azimuthMin = 0.0;
        static constexpr double azimuthMax = 360.0;

        static constexpr double elevation = 0.0; // 高度角默认值（°）
        static constexpr double elevationMin = -90.0;
        static constexpr double elevationMax = 90.0;

        // 云台俯仰激励角（°）：标定四点隔点抬俯仰(pan 0/90/180/270、tilt 0/激励/0/激励)，令相邻相对转轴
        // 不共线 → 手机偏差(R_offset)可解。全 0(只掰 pan)退化成只解地基(R_base)。用户可调：条件数随激励增大而改善
        // 但边际递减、且近 90° 撞万向锁，故限 [30,60]；偏大越稳、偏小手机越不易滑。
        static constexpr double gimbalTiltExcite = 40.0; // 默认（°）
        static constexpr double gimbalTiltExciteMin = 30.0;
        static constexpr double gimbalTiltExciteMax = 60.0;

        // 标定结果 / 采集页"现用标定"默认值：云台零位姿态三元组。
        // 零位方位角共用 azimuth 范围 [0,360]，零位高度角共用 elevation 范围 [-90,90]。
        static constexpr double zeroAzimuth = 0.0;   // 零位方位角默认（°）
        static constexpr double zeroElevation = 0.0; // 零位高度角默认（°）
        static constexpr double zeroRoll = 0.0;      // 零位翻滚角默认（°）
        static constexpr double rollMin = -180.0;
        static constexpr double rollMax = 180.0;
    } // namespace SiteCalib

} // namespace AppConfig
