#pragma once
#include <QCheckBox>
#include <QDockWidget>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>

class AppUIStore {
public:
    AppUIStore() = default;

    ~AppUIStore() = default;

    AppUIStore(const AppUIStore &) = delete;

    AppUIStore &operator=(const AppUIStore &) = delete;

    AppUIStore(AppUIStore &&) = delete;

    AppUIStore &operator=(AppUIStore &&) = delete;

    static QToolButton *makeBtn(const QString &text, QWidget *parent = nullptr) {
        auto *btn = new QToolButton(parent);
        btn->setContentsMargins(0,0,0,0);
        btn->setText(text);
        btn->setAutoRaise(true);
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        auto f = btn->font();
        f.setPointSize(24);
        f.setBold(true);
        btn->setFont(f);
        btn->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
        btn->setMinimumSize(56, 56);
        btn->setIconSize(QSize(0, 0));
        return btn;
    }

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
    QPointer<QPushButton> btnPTZRecallPreset_ = new QPushButton("取消预置位");
    QPointer<QPushButton> btnPTZSelfCheckOn_ = new QPushButton("开启自检");
    QPointer<QPushButton> btnPTZSelfCheckOff_ = new QPushButton("关闭自检");
    QPointer<QPushButton> btnPTZAngleRealtime_ = new QPushButton("角度实时回传");
    QPointer<QPushButton> btnPTZAngleQuery_ = new QPushButton("角度手动查询");
    QPointer<QPushButton> btnPTZQueryH_ = new QPushButton("查询水平角度");
    QPointer<QPushButton> btnPTZQueryV_ = new QPushButton("查询垂直角度");

    // ── PTZ 云台测试（九宫格 + 角度测试）────────────────────
    QPointer<QToolButton> btnPTZLeftUp_ = makeBtn(QStringLiteral("↖"));
    QPointer<QToolButton> btnPTZUp_ = makeBtn(QStringLiteral("↑"));
    QPointer<QToolButton> btnPTZRightUp_ = makeBtn(QStringLiteral("↗"));
    QPointer<QToolButton> btnPTZLeft_ = makeBtn(QStringLiteral("←"));
    QPointer<QToolButton> btnPTZStop_ = makeBtn(QStringLiteral("■"));
    QPointer<QToolButton> btnPTZRight_ = makeBtn(QStringLiteral("→"));
    QPointer<QToolButton> btnPTZLeftDown_ = makeBtn(QStringLiteral("↙"));
    QPointer<QToolButton> btnPTZDown_ = makeBtn(QStringLiteral("↓"));
    QPointer<QToolButton> btnPTZRightDown_ = makeBtn(QStringLiteral("↘"));
    QPointer<QPushButton> btnPTZTestStart_ = new QPushButton("开始测试");
    QPointer<QPushButton> btnPTZTestStop_ = new QPushButton("立即停止");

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
