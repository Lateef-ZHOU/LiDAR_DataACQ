#pragma once
#include <QSerialPort>
#include <QtGlobal>

// ============================================================
// AppConfig — 全局参数默认值（编译期常量）
//
// 本文件只存储原始默认值，不持有任何参数对象。
// 参数对象（IntParamForLineEdit 等）由 AppParamUIStore 在运行期构建，
// 构造时将此处的常量作为 defaultValue 传入。
//
//       速度单位待硬件确认；带"范围待确认"注释的常量需后续核对。
//
// 分组命名空间：
//   AppConfig::DAQNetwork           DAQ 网络
//   AppConfig::DAQAcqer             DAQ 采集参数
//   AppConfig::PTZMotor             PTZ 电机参数
//   AppConfig::PTZSerial            PTZ 串口
//   AppConfig::PTZTest              PTZ 云台测试
//   AppConfig::RUNFixedAxis         RUN 定轴采集
//   AppConfig::RUNOffsetFourAxis    RUN 偏移四轴采集
//   AppConfig::RUNManualFourAxis    RUN 手动四轴采集
//   AppConfig::PLT3DHOM             PLT 3D HOM 功率谱显示范围
//   AppConfig::PLT3DCDL             PLT 3D CDL 功率谱显示范围
//   AppConfig::PLT2DHOM             PLT 2D HOM 显示范围
//   AppConfig::PLT2DCDL             PLT 2D CDL 显示范围
//
// 数据处理与接收协议常量（编译期固定，不可调节）：
//   DataConfig::DAQDataProcessConfig
//   DataConfig::DAQReceivingConfig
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
    } // namespace DAQNetwork

    // ── DAQ 采集参数 ─────────────────────────────────────────────
    namespace DAQAcqer {
        static constexpr int gain = 35;
        static constexpr int gainMin = 0;
        static constexpr int gainMax = 100; // 范围待确认

        static constexpr int maxValue = 65535;
        static constexpr int maxValueMin = 0;
        static constexpr int maxValueMax = 65535;

        static constexpr int duration = 1; // FFT 累计时间（秒）
        static constexpr int durationMin = 1;
        static constexpr int durationMax = 3600; // 范围待确认
    } // namespace DAQAcqer

    // ── PTZ 电机参数 ─────────────────────────────────────────────
    namespace PTZMotor {
        static constexpr int preset = 1; // 预置位编号
        static constexpr int presetMin = 1;
        static constexpr int presetMax = 255; // 范围待确认

        static constexpr int hAngleMin = 0; // 水平角范围（°），PTZ 电机特性
        static constexpr int hAngleMax = 360;
        static constexpr int vAngleMin = 0; // 垂直角范围（°），PTZ 电机特性
        static constexpr int vAngleMax = 90;

        static constexpr double robustAngle = 0.1; // 最大容许角度偏差（×0.1°）
    } // namespace PTZMotor

    // ── PTZ 串口 ────────────────────────────────────────────────
    namespace PTZSerial {
        static constexpr QSerialPort::BaudRate baudRate = QSerialPort::Baud9600;
        static constexpr QSerialPort::DataBits dataBits = QSerialPort::Data8;
        static constexpr QSerialPort::StopBits stopBits = QSerialPort::OneStop;
        static constexpr QSerialPort::Parity parity = QSerialPort::NoParity;
    } // namespace PTZSerial

    // ── PTZ 云台测试 ─────────────────────────────────────────────
    namespace PTZTest {
        static constexpr int hSpeed = 63; // 水平速度，范围待确认
        static constexpr int hSpeedMin = 1;
        static constexpr int hSpeedMax = 63;
        static constexpr int hSpeedStep = 1;

        static constexpr int vSpeed = 63; // 垂直速度，范围待确认
        static constexpr int vSpeedMin = 1;
        static constexpr int vSpeedMax = 63;
        static constexpr int vSpeedStep = 1;

        static constexpr int hAngle = 0; // 水平角度默认值（°）
        static constexpr int vAngle = 0; // 垂直角度默认值（°）
        // 角度范围共享 PTZMotor::hAngleMin/Max, vAngleMin/Max
    } // namespace PTZTest

    // ── RUN 定轴采集 ─────────────────────────────────────────────
    namespace RUNFixedAxis {
        static constexpr int hAngle = 0;    // 水平角度默认值（°）
        static constexpr int vAngle = 0;    // 垂直角度默认值（°）
        static constexpr int settleSec = 2; // 云台到位后沉降等待（秒），可取消
        // 角度范围共享 PTZMotor::hAngleMin/Max, vAngleMin/Max
        // 时间范围共享 DAQAcqer::durationMin/Max
    } // namespace RUNFixedAxis

    // ── RUN 偏移四轴采集 ─────────────────────────────────────────
    namespace RUNOffsetFourAxis {
        static constexpr int offset = 0; // 角度偏移默认值（°）
        static constexpr int h1 = 0; // 水平轴1默认值（°）
        static constexpr int h2 = 90; // 水平轴2默认值（°）
        static constexpr int h3 = 180; // 水平轴3默认值（°）
        static constexpr int h4 = 270; // 水平轴4默认值（°）
        static constexpr int vAngle = 0; // 垂直角度默认值（°）
        // 角度范围共享 PTZMotor::hAngleMin/Max, vAngleMin/Max
        // 时间范围共享 DAQAcqer::durationMin/Max
    } // namespace RUNOffsetFourAxis

    // ── RUN 手动四轴采集 ─────────────────────────────────────────
    namespace RUNManualFourAxis {
        static constexpr int h1 = 0; // 水平轴1默认值（°）
        static constexpr int h2 = 90; // 水平轴2默认值（°）
        static constexpr int h3 = 180; // 水平轴3默认值（°）
        static constexpr int h4 = 270; // 水平轴4默认值（°）
        static constexpr int vAngle = 0; // 垂直角度默认值（°）
        // 角度范围共享 PTZMotor::hAngleMin/Max, vAngleMin/Max
        // 时间范围共享 DAQAcqer::durationMin/Max
    } // namespace RUNManualFourAxis

    // ── RUN 站点标定（云台零位航向 + 安装面倾斜）──────────────
    // 四个测量点的 pan 指令角固定为 0/90/180/270；每点录入手机水平仪读到的
    // 激光指向航向(°，真北顺时针)与俯仰(°，前高后低为正)。
    namespace SiteCalib {
        static constexpr double pan1 = 0.0;
        static constexpr double pan2 = 90.0;
        static constexpr double pan3 = 180.0;
        static constexpr double pan4 = 270.0;

        static constexpr double heading = 0.0; // 航向默认值（°）
        static constexpr double headingMin = 0.0;
        static constexpr double headingMax = 360.0;

        static constexpr double pitch = 0.0; // 俯仰默认值（°）
        static constexpr double pitchMin = -90.0;
        static constexpr double pitchMax = 90.0;

        // 采集页"现用标定"默认值（α₀/β 共用 heading 范围 [0,360]）
        static constexpr double zeroHeading = 0.0; // α₀ 默认（°）
        static constexpr double tiltAzimuth = 0.0; // β 默认（°）
        static constexpr double tiltMag = 0.0;     // γ 默认（°）
        static constexpr double tiltMagMin = 0.0;
        static constexpr double tiltMagMax = 90.0;
    } // namespace SiteCalib

    // ============================================================
    // DAQDataProcessConfig — 数据处理常量（编译期固定）
    // ============================================================
    namespace DataProcessConfig {
        // 3D 功率谱参数
        static constexpr int homSpecDbin = 80;
        static constexpr int homSpecFreq = 160;
        static constexpr int cdlSpecDbin = 400;
        static constexpr int cdlSpecFreq = 80;
        static constexpr int homSpecElement = homSpecDbin * homSpecFreq;
        static constexpr int cdlSpecElement = cdlSpecDbin * cdlSpecFreq;
        static constexpr int allSpecElement = homSpecElement + cdlSpecElement;
        static constexpr int homSpecElementIndex = 0;
        static constexpr int cdlSpecElementIndex = homSpecElementIndex + homSpecElement;
        // 2D 风速参数
        static constexpr double homFreq2WsSlope = 500. / 1024. * 1.55 / 2.;
        static constexpr double cdlFreq2WsSlope = 500. / 512. * 1.55 / 2.;
        static constexpr double homFreq2WsIntercept = -homSpecFreq * homFreq2WsSlope / 2.;
        static constexpr double cdlFreq2WsIntercept = -cdlSpecFreq * cdlFreq2WsSlope / 2.;
        // 2D 距离门到距离换算常数
        static constexpr double homDBinDist = 150.;
        static constexpr double cdlDBinDist = 60.;
    } // namespace DataProcessConfig

    // ============================================================
    // DAQReceivingConfig — 接收协议常量（编译期固定）
    // ============================================================
    namespace UDPPacketConfig {
        static constexpr int udpPacketByte = 1024;
        static constexpr int ElementByte = sizeof(quint64);
        static constexpr int homSpecByte = ElementByte * DataProcessConfig::homSpecElement;
        static constexpr int cdlSpecByte = ElementByte * DataProcessConfig::cdlSpecElement;
        static constexpr int allSpecByte = homSpecByte + cdlSpecByte;
        static constexpr int homSpecPacket = homSpecByte / udpPacketByte;
        static constexpr int cdlSpecPacket = cdlSpecByte / udpPacketByte;
        static constexpr int allSpecPacket = homSpecPacket + cdlSpecPacket;
    } // namespace UDPPacketConfig

    // ── PLT 3D HOM 功率谱显示范围 ────────────────────────────────
    // HOM 像素值 = I² + Q²（I/Q 各 21 bit），物理最大 ≈ 8.8×10¹²
    // Row = 距离门轴 [0, homSpecDbin=80]，Col = 频率值轴 [0, homSpecFreq=160]
    namespace PLT3DHOM {
        static constexpr int rowMin = 0;
        static constexpr int rowMax = DataProcessConfig::homSpecDbin; // 80

        static constexpr int colMin = 0;
        static constexpr int colMax = DataProcessConfig::homSpecFreq; // 160

        // 物理最大值 2×(2²¹−1)² ≈ 8.8×10¹²，取整数上界 10¹³
        static constexpr qint64 valMin = 0;
        static constexpr qint64 valMax = Q_INT64_C(9999999999999);
    } // namespace PLT3DHOM

    // ── PLT 3D CDL 功率谱显示范围 ────────────────────────────────
    // CDL 像素值为 42-bit 整数，物理最大 ≈ 4.4×10¹²
    // Row = 距离门轴 [0, cdlSpecDbin=400]，Col = 频率值轴 [0, cdlSpecFreq=80]
    namespace PLT3DCDL {
        static constexpr int rowMin = 0;
        static constexpr int rowMax = DataProcessConfig::cdlSpecDbin; // 400

        static constexpr int colMin = 0;
        static constexpr int colMax = DataProcessConfig::cdlSpecFreq; // 80

        // 物理最大值 2⁴²−1 ≈ 4.4×10¹²，取整数上界 10¹³
        static constexpr qint64 valMin = 0;
        static constexpr qint64 valMax = Q_INT64_C(9999999999999);
    } // namespace PLT3DCDL

    // ── PLT 2D HOM 显示范围 ──────────────────────────────────────
    // Dist（米）：上限 = 80门×150 m/门 = 12000 m
    // WS（m/s）：物理范围 ±60 m/s
    // CNR（dB）：物理范围 ±25 dB
    namespace PLT2DHOM {
        static constexpr int distMin = 0;
        static constexpr int distMax = DataProcessConfig::homSpecDbin * DataProcessConfig::homDBinDist; // 80 × 150 m

        static constexpr int wsMin = -60;
        static constexpr int wsMax = 60;

        static constexpr int cnrMin = -25;
        static constexpr int cnrMax = 25;
    } // namespace PLT2DHOM

    // ── PLT 2D CDL 显示范围 ──────────────────────────────────────
    // Dist（米）：上限 = 400门×60 m/门 = 24000 m
    // WS / CNR 同 HOM
    namespace PLT2DCDL {
        static constexpr int distMin = 0;
        static constexpr int distMax = DataProcessConfig::cdlSpecDbin * DataProcessConfig::cdlDBinDist; // 400 × 60 m

        static constexpr int wsMin = -60;
        static constexpr int wsMax = 60;

        static constexpr int cnrMin = -25;
        static constexpr int cnrMax = 25;
    } // namespace PLT2DCDL
} // namespace AppConfig
