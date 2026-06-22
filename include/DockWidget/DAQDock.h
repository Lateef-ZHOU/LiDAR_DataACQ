#pragma once
#include <QDockWidget>
#include <QPointer>
#include <QPushButton>
#include <functional>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/ParamForCheckBox.h"
#include "Params/ParamForLineEdit.h"
#include "RUNManager/RUNManager.h" // 上层依赖下层（允许）：经 runManager_.daq().handle() 接线
#include "Widgets/AppStatusBar.h"

// ============================================================
// DAQDock — 数采（DAQ）配置面板（QDockWidget 子类，自包含）
//
// 原 AppParamUIStore::DAQModule 的成员（网络 / 采集参数 / 采集测试 三 sub-struct）直接
// 并入本 Dock。Dock 自己 build 三个 tab，并把按钮用 **PMF 接到自己的具名槽**
// （receiver = this，QDockWidget 是 QObject → ~QObject 自动断连，天然不悬空）。
// 跨层调用走 runManager_.daq().handle()——后端设备对 UI 仍零认知。
// ============================================================
class DAQDock : public QDockWidget {
    Q_OBJECT
    // status_ / runManager_ / showMsg_ 须声明在分组成员之前（成员初始化按声明序）。
    AppStatusBar &status_;
    RUNManager &runManager_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit DAQDock(AppStatusBar &status, RUNManager &runManager, QWidget *parent = nullptr);

    // ── 网络 ──────────────────────────────────────────────────
    struct Network {
        explicit Network(const std::function<void(const QString &)> &m)
            : networkInterface("网卡", {}, m),
              hostIPv4("本机 IPv4", m, AppConfig::DAQNetwork::hostIPv4),
              hostPort("本机端口", AppConfig::DAQNetwork::hostPort, AppConfig::DAQNetwork::hostPortMin,
                       AppConfig::DAQNetwork::hostPortMax, m),
              deviceMAC("设备 MAC", m, AppConfig::DAQNetwork::deviceMAC),
              deviceIPv4("设备 IPv4", m, AppConfig::DAQNetwork::deviceIPv4),
              devicePort("设备端口", AppConfig::DAQNetwork::devicePort, AppConfig::DAQNetwork::devicePortMin,
                         AppConfig::DAQNetwork::devicePortMax, m) {}
        NetworkInterfaceListForComboBox networkInterface;
        IPv4ParamForLineEdit hostIPv4;
        IntParamForLineEdit hostPort;
        MACParamForLineEdit deviceMAC;
        IPv4ParamForLineEdit deviceIPv4;
        IntParamForLineEdit devicePort;
        QPointer<QPushButton> btnConnect = new QPushButton("连接设备");
        QPointer<QPushButton> btnDisconnect = new QPushButton("断开连接");
    } network{showMsg_};

    // ── 采集参数 ──────────────────────────────────────────────
    struct Params {
        explicit Params(const std::function<void(const QString &)> &m)
            : gain("增益", AppConfig::DAQAcqer::gain, AppConfig::DAQAcqer::gainMin, AppConfig::DAQAcqer::gainMax, m),
              maxValue("最大值", AppConfig::DAQAcqer::maxValue, AppConfig::DAQAcqer::maxValueMin,
                       AppConfig::DAQAcqer::maxValueMax, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        IntParamForLineEdit gain;
        IntParamForLineEdit maxValue;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnSend = new QPushButton("发送参数");
    } params{showMsg_};

    // ── 采集测试 ──────────────────────────────────────────────
    struct Test {
        explicit Test(const std::function<void(const QString &)> &m)
            : save("保存数据", false, m),
              duration("累积时长（s）", AppConfig::DAQAcqer::duration, AppConfig::DAQAcqer::durationMin,
                       AppConfig::DAQAcqer::durationMax, m) {}
        BoolForCheckBox save;
        IntParamForLineEdit duration;
        QPointer<QPushButton> btnStart = new QPushButton("开始采集");
        QPointer<QPushButton> btnStop = new QPushButton("停止采集");
    } test{showMsg_};

private slots:
    // 按钮 → 设备（PMF 具名槽，receiver=this）
    void onConnect();
    void onDisconnect();
    void onSendParams();

private:
    [[nodiscard]] QWidget *buildNetworkTab();
    [[nodiscard]] QWidget *buildParamsTab();
    [[nodiscard]] QWidget *buildTestTab();
};
