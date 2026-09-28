#pragma once
#include <chrono>
#include "Device/DeviceBase/SerialProtocol.h" // BaudRate/DataBits/StopBits 三枚举 + sp_parity（GMBSerial 默认值的串口词汇——二十三裁枚举化）
#include <QtGlobal>

// ============================================================
// AppConfig — 应用宪法：全局参数默认值（编译期常量，独立文件）
//
// 本文件只存储原始默认值，不持有任何参数对象。读者 = 各 Dock **直读**（2026-07-06 修正案：
// 原"读取权收紧到 AppWindow、经 Dock::Config 契约填发"解散——Dock 是本应用的面板，与本
// 宪法同域；形参结构体只立在真正的通用边界上，Params 控件层照旧经构造实参收数值）。
//
// 本文件**不再为设备型号内的参数负责**：型号常量全部住各型号夹宪法（HfnlConfig / SqafConfig，
// 均已独立成文件——原 StdSleepConfig 随 Sleep 伪设备整族退役 [二十四裁]），夹内居民与 UI
// 型号页直读——本文件对型号零依赖。
//
// 【未来去向（用户 2026-07-06 预留，暂维持，等 UI 革新）】剩余两类的归宿已有方向：
//   · RUN 编排/标定默认（RUNFixedAxis / RUNFourAxis / SiteCalib）→ 可搬进 AcqTask（编排域）；
//   · 连接默认（DAQNetwork / GMBSerial）→ 可继续搬进各 Device（连接 Dock 目前跨型号公用，
//     能维持多久未定）。届时本文件消亡，"应用级宪法"这一层退位给域内宪法。
//
//       速度单位待硬件确认；带"范围待确认"注释的常量需后续核对。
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

        // ── 读取政策（2026-09-28）：采集卡这一族**可以慢，不能丢**────────────────
        // 与云台相反的取舍。一帧 = 128~200 个包 × 1208~1288 字节 ≈ 200 KB，而帧是
        // **判齐后整帧才有意义**的——丢一个包，那一帧整个作废。
        //   · 100 ms 唤醒：成批交付正合适，本族的时间戳按帧算、不按包算，批量无害。
        //   · 4 MB ≈ 20 帧：给足余量。**实机帧率尚未测**（TODO[接机]），测出来后按
        //     "至少扛得住 1 秒"回算这个数。
        static constexpr auto readTimeout = std::chrono::milliseconds{100};
        static constexpr int kernelBufferBytes = 4 * 1024 * 1024;
    } // namespace DAQNetwork

    // DAQAcqer（采集参数默认/范围）已解散——高层协议常量随卡走，并入常量店 HfnlConfig（gain*/maxValue*/duration*）。
    // GMBMotor / GMBTest（预置位/速度/云台角默认与范围）已解散——先并词典、后随官邸模式归常量店 SqafConfig；
    // 云台轴作动范围的唯一事实源是 SqafConfig::pan*/tilt*（SqafDevice::kModel 构造亦取此）。

    // ── GMB 串口（强类型词汇：三枚举 [SerialProtocol.h] + sp_parity——二十三裁裸 int 升格）──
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
        // settleSec（等待云台停稳）：2026-09-14 起为任务开始时的参数（AcqTask::start* 的 settleSec，任务页右栏给）。
        // 角度范围 = 世界模型关节（原 RUNDock::kWorld 直取；编排 UI 已删、暂无读者，任务页重建时再接）；时间范围 = HfnlConfig::duration*（直读常量店）。
    } // namespace RUNFixedAxis

    // ── RUN 四轴采集（等距/自定合并；等距约束默认开）────────────
    namespace RUNFourAxis {
        static constexpr double h1 = 0.0; // 世界系方位角1默认值（°）
        static constexpr double h2 = 90.0; // 世界系方位角2默认值（°）
        static constexpr double h3 = 180.0; // 世界系方位角3默认值（°）
        static constexpr double h4 = 270.0; // 世界系方位角4默认值（°）
        static constexpr double vAngle = 0.0; // 世界系高度角默认值（°）
        static constexpr bool equidistant = true; // 等距约束默认开（改一轴其余三轴 +90° 顺延）
        // 角度范围 = 世界模型关节（原 RUNDock::kWorld 直取；编排 UI 已删、暂无读者，任务页重建时再接）；时间范围 = HfnlConfig::duration*（直读常量店）。
    } // namespace RUNFourAxis

    // ── RUN 站点标定（云台零位方位角 + 安装面倾斜）──────────────
    // 四个测量点的水平角指令固定为 0/90/180/270；每点录入手机水平仪读到的
    // 激光指向方位角(°，真北顺时针)与高度角(°，抬头为正)。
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
        // 不共线 → COMPASS(手机偏差)可解。全 0(只掰 pan)退化成只解 Base。用户可调：条件数随激励增大而改善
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

    // 绘图显示范围（原 PLT3D*/PLT2D* + plt3d 装配函数）已随卡迁常量店 HfnlConfig（plt3d*/plt2d*）——
    // 谱维度/门距是型号事实，推导出的显示范围自然也随型号走；VTK3DConfig 结构随消费方向
    // 迁 VTK3DBase.h（图表基类自己的词汇），Chart3D 枚举随 plt3d 一并消亡。
} // namespace AppConfig
