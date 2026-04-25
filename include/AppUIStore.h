#pragma once
#include <QCheckBox>
#include <QPushButton>
#include <QDockWidget>
#include <QPointer>

class AppUIStore {
public:
    AppUIStore() = default;

    ~AppUIStore() = default;

    AppUIStore(const AppUIStore &) = delete;

    AppUIStore &operator=(const AppUIStore &) = delete;

    AppUIStore(AppUIStore &&) = delete;

    AppUIStore &operator=(AppUIStore &&) = delete;

    // ── 面板容器（AppWindow 持有，分别传给 build 函数）──────────
    QPointer<QWidget> chartTab_ = new QWidget(); // 中央图表（不是 dock）
    QPointer<QDockWidget> daqDock_ = new QDockWidget(); // 左上：DAQ
    QPointer<QDockWidget> ptzDock_ = new QDockWidget(); // 左下：PTZ
    QPointer<QDockWidget> runDock_ = new QDockWidget(); // 右上：采集模式
    QPointer<QDockWidget> plt3DDock_ = new QDockWidget(); // 右中：3D 参数
    QPointer<QDockWidget> plt2DDock_ = new QDockWidget(); // 右下：2D 参数

    // ── DAQ 网络 ──────────────────────────────────────────────
    QPointer<QPushButton> btnDAQConnect_ = new QPushButton("连接设备");
    QPointer<QPushButton> btnDAQDisconnect_ = new QPushButton("断开连接");

    // ── DAQ 采集参数 ──────────────────────────────────────────
    QPointer<QPushButton> btnDAQSendParams_ = new QPushButton("发送参数");

    // ── DAQ 采集测试 ──────────────────────────────────────────
    QPointer<QCheckBox> chkDAQTestSave_ = new QCheckBox("保存数据");
    QPointer<QPushButton> btnDAQTestStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnDAQTestStop_ = new QPushButton("停止采集");

    // ── PTZ 串口 ──────────────────────────────────────────────
    QPointer<QPushButton> btnPTZConnect_ = new QPushButton("连接串口");
    QPointer<QPushButton> btnPTZDisconnect_ = new QPushButton("断开串口");

    // ── PTZ 电机参数 ──────────────────────────────────────────
    QPointer<QPushButton> btnPTZSetPreset_ = new QPushButton("设置预置位");
    QPointer<QPushButton> btnPTZRecallPreset_ = new QPushButton("调用预置位");
    QPointer<QPushButton> btnPTZSelfCheckOn_ = new QPushButton("自检 开");
    QPointer<QPushButton> btnPTZSelfCheckOff_ = new QPushButton("自检 关");
    QPointer<QPushButton> btnPTZAngleRealtime_ = new QPushButton("角度实时上报");
    QPointer<QPushButton> btnPTZAngleQuery_ = new QPushButton("角度单次查询");
    QPointer<QPushButton> btnPTZQueryH_ = new QPushButton("查询水平角");
    QPointer<QPushButton> btnPTZQueryV_ = new QPushButton("查询垂直角");

    // ── PTZ 云台测试（九宫格 + 角度测试）────────────────────
    QPointer<QPushButton> btnPTZLeftUp_;
    QPointer<QPushButton> btnPTZUp_;
    QPointer<QPushButton> btnPTZRightUp_;
    QPointer<QPushButton> btnPTZLeft_;
    QPointer<QPushButton> btnPTZStop_;
    QPointer<QPushButton> btnPTZRight_;
    QPointer<QPushButton> btnPTZLeftDown_;
    QPointer<QPushButton> btnPTZDown_;
    QPointer<QPushButton> btnPTZRightDown_;
    QPointer<QPushButton> btnPTZTestStart_;
    QPointer<QPushButton> btnPTZTestStop_;

    // ── RUN 定轴采集 ──────────────────────────────────────────
    QPointer<QPushButton> btnRUNFixedStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNFixedStop_ = new QPushButton("停止采集");

    // ── RUN 偏移四轴采集 ──────────────────────────────────────
    QPointer<QPushButton> btnRUNOffsetStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNOffsetStop_ = new QPushButton("停止采集");

    // ── RUN 手动四轴采集 ──────────────────────────────────────
    QPointer<QPushButton> btnRUNManualStart_ = new QPushButton("开始采集");
    QPointer<QPushButton> btnRUNManualStop_ = new QPushButton("停止采集");
};
