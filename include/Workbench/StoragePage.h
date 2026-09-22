#pragma once
#include <QDir>
#include <QObject>
#include <QString>
#include "Device/DeviceBase/DeviceLog.h"

// ============================================================
// StoragePage — 「落盘与上传」那一页的 **C++ 那一半**（2026-09-22 新立，**只有 UI，业务层未接**）
//
// 形制与 TaskPage 同：**C++ 持值，QML 管怎么摆**（`qml/StoragePage.qml`）。
//
// **数据有两个去向，彼此独立**（用户 2026-09-22 定）：
//   · 本地落盘      —— 存到本机某个目录；
//   · 预上传        —— 存到一个**按远端布局映射**的目录，由上传器分批经 SFTP 送走。
// 两个开关各管各的：都关，连路径格式都不必拼。
//
// **本期只做界面**：下面四个动作现在只往日志里写一行"业务层还没接"。
// 这一条与「不留点了没反应的按钮」不冲突——按钮**有反应**，只是反应是一句实话；
// 用户明确要求先把这一页的形摆出来（"业务层之后再说，先把 UI 弄出来"）。
//
// ── 下一轮要接的业务，以及已经定下的几条 ───────────────────────────────
//   · 协议 SFTP，**用户名 + 无口令私钥**，不要密码（用户定）；
//   · 实现先借 `sftp.exe`：**自带优先、系统兜底**（Win32-OpenSSH 的免安装包放程序旁边，
//     找不到再用 PATH 上的系统版）——移植到没装 OpenSSH 可选功能的机器上也不瘸；
//   · **间歇建连**而非保活 TCP：每轮全新连接、失败即整轮重来，没有"半死会话"这个中间态；
//     触发用「定时」与「积压」两个，取先到者；
//   · `AcqSaver` 要改成收**两个目录 + 两个开关**，且落盘路径要多一层**设备目录**
//     （hfnlDAQ / LidarQ450 / LidarQ640…），多设备采集才不撞（用户 2026-09-22 更正）；
//   · 半截文件：**以写的方式打开当锁用**——正在写的文件打不开，上传者顺势跳过（用户定的办法）。
//     （落地时要核实一件事：Qt 的 QFile 默认是允许共享的，"打开即独占"在 Windows 上得自己给
//     CreateFile 传 dwShareMode=0，不然这道锁是空的。）
//
// **私钥只读路径，绝不进日志**：这一条从现在起就守着——下面任何一句 post 都不带私钥内容。
// ============================================================
class StoragePage final : public QObject
{
    Q_OBJECT

    // ── 本地落盘 ──
    Q_PROPERTY(bool saveLocal READ saveLocal WRITE setSaveLocal NOTIFY localChanged)
    Q_PROPERTY(QString localPath READ localPath WRITE setLocalPath NOTIFY localChanged)

    // ── 预上传（SFTP）──
    Q_PROPERTY(bool savePreUpload READ savePreUpload WRITE setSavePreUpload NOTIFY remoteChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY remoteChanged)
    Q_PROPERTY(QString userName READ userName WRITE setUserName NOTIFY remoteChanged)
    Q_PROPERTY(QString keyPath READ keyPath WRITE setKeyPath NOTIFY remoteChanged)
    Q_PROPERTY(bool periodic READ periodic NOTIFY remoteChanged) // 定期同步在不在跑

    Q_PROPERTY(QObject *log READ logObject CONSTANT)

public:
    explicit StoragePage(QObject *parent = nullptr) : QObject(parent) {}

    [[nodiscard]] bool saveLocal() const { return saveLocal_; }
    [[nodiscard]] QString localPath() const { return localPath_; }
    [[nodiscard]] bool savePreUpload() const { return savePreUpload_; }
    [[nodiscard]] QString host() const { return host_; }
    [[nodiscard]] QString userName() const { return userName_; }
    [[nodiscard]] QString keyPath() const { return keyPath_; }
    [[nodiscard]] bool periodic() const { return periodic_; }

    void setSaveLocal(const bool on) { assign(saveLocal_, on, &StoragePage::localChanged); }
    void setLocalPath(const QString &path) { assign(localPath_, path, &StoragePage::localChanged); }
    void setSavePreUpload(const bool on) { assign(savePreUpload_, on, &StoragePage::remoteChanged); }
    void setHost(const QString &host) { assign(host_, host, &StoragePage::remoteChanged); }
    void setUserName(const QString &name) { assign(userName_, name, &StoragePage::remoteChanged); }
    void setKeyPath(const QString &path) { assign(keyPath_, path, &StoragePage::remoteChanged); }

public slots:
    // ── 四个动作：**本期一律只记一行实话**（业务层下一轮）────────────────────────
    void testConnection()
    {
        if (!credentialsReady())
            return;
        log_.post(QStringLiteral("测试连接：%1@%2 —— 业务层还没接，本期只有界面")
                      .arg(userName_, host_));
    }

    void syncNow()
    {
        if (!credentialsReady())
            return;
        log_.post(QStringLiteral("立即同步 —— 业务层还没接，本期只有界面"));
    }

    void startPeriodic()
    {
        if (!credentialsReady())
            return;
        periodic_ = true;
        emit remoteChanged();
        log_.post(QStringLiteral("启动定期同步 —— 业务层还没接，本期只有界面"));
    }

    void stopPeriodic()
    {
        periodic_ = false;
        emit remoteChanged();
        log_.post(QStringLiteral("关闭定期同步"));
    }

signals:
    void localChanged();
    void remoteChanged();

private:
    // 凭据齐不齐**在这儿判、在这儿喊**，不去界面上把按钮变灰（见记忆 feedback_no_ui_gating：
    // 交互控件不做门控，拒绝发生在业务这头并记一条日志）。
    [[nodiscard]] bool credentialsReady()
    {
        if (host_.isEmpty() || userName_.isEmpty() || keyPath_.isEmpty())
        {
            log_.post(QStringLiteral("远程地址 / 用户名 / 私钥 还没填全"));
            return false;
        }
        return true;
    }

    template <typename T, typename SignalT>
    void assign(T &slot, const T &value, SignalT signal)
    {
        if (slot == value)
            return;
        slot = value;
        emit (this->*signal)();
    }

    [[nodiscard]] QObject *logObject() { return &log_; }

    bool saveLocal_ = false;
    QString localPath_ = QDir::currentPath();
    bool savePreUpload_ = false;
    QString host_;
    QString userName_;
    QString keyPath_; // **只存路径**：私钥内容不读进来、更不进日志
    bool periodic_ = false;

    DeviceLog log_;
};
