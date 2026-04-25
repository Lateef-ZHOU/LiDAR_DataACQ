#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include <pcap.h>
#ifdef __cplusplus
}
#endif
#include <atomic>
#include <memory>
#include <QThread>
#include <QTimer>
#include "AppConfig.h"
#include "AppParamStore.h"
#include "DAQStaticToolkit.h"

// ============================================================
// DAQNPCapture — NPcap 抓包 / 发包线程
//
// V7 变化：
//   · 非单例，构造时接收 AppParamStore& 引用
//   · 移除对 DAQAggregation / StatusBarManager / PTZAggregation 单例的依赖
//   · PTZ 角度通过 updateAngles() 由外部推入，不再全局拉取
//   · startReceive(bool isLoop, int durationSec, ...) 接收本次发送的累积时间，
//     用于精确设置应答超时定时器（(durationSec + 2) × 1000 ms）
//   · OneFFTReceived 信号的角度参数由 quint16 改为 double（真实值，单位°）
// ============================================================
class DAQNPCapture : public QThread {
    Q_OBJECT

public:
    explicit DAQNPCapture(AppParamStore &params, QObject *parent = nullptr);

    ~DAQNPCapture();

    // ── PTZ 角度缓存（由 PTZManager 推入）────────────────────────
    void updateAngles(double longitude, double latitude);

    // ── 连接管理 ─────────────────────────────────────────────────
    bool isConnected() const;

    bool connectToDevice();

    void disconnectFromDevice();

    // ── 参数下发（直接传值，调用方从 AppParamStore 读取）────────
    bool sendParamsGain(int gain);

    bool sendParamsMaxValue(int maxValue);

    bool sendParamsDuration(int durationSec);

    bool sendARPReply(const QByteArray &dstMAC, const QHostAddress &dstIP);

    // ── 接收控制 ─────────────────────────────────────────────────
    // durationSec：本次采集期望的单帧时长（秒），用于计算超时定时器
    bool startReceive(bool isLoop, int durationSec, const QString &sessionDir = {});

    void stopReceive();

signals:
    void runAutoExit();

    void oneFFTReceived(std::shared_ptr<const QByteArray> frame,
                        QString sessionDir,
                        QString fileStem,
                        QString timeStem,
                        double longitude,
                        double latitude);

    void receiveFinished();

    void receiveNeedRestart();

protected:
    void run() override;

private:
    void stop(); // 等待 pcap_loop 退出
    bool openIface();

    bool setFilter();

    void closeIface();

    void resetFilter();

    void sendStartReceive();

    bool restartReceive();

    QByteArray buildParamsPacket(quint8 paramsType, quint16 paramsValue);

    static void pcapCallback(u_char *user,
                             const struct pcap_pkthdr *pkthdr,
                             const u_char *packet);

    void udpReceiver(const u_char *packet, int length);

    // ── 成员 ──────────────────────────────────────────────────────
    AppParamStore &params_;

    pcap_t *pcapHandle_ = nullptr;
    bool filterSet_ = false;
    QString cachedIfacePcapName_; // 上次打开时的网卡 pcap 名，用于检测切换
    QHostAddress cachedHostIP_; // 上次安装过滤器时的本机 IP
    int cachedHostPort_ = 0; // 上次安装过滤器时的本机端口

    double longitude_ = 0.0; // 由 PTZManager 推入的最新水平角（°）
    double latitude_ = 0.0; // 由 PTZManager 推入的最新垂直角（°）

    enum class ReceiveFlag { None, OneShot, Always };

    std::atomic<ReceiveFlag> receiveFlag_{ReceiveFlag::None};

    quint16 packetOfBuffer_ = 0;
    quint8 fftBuffer_[AppConfig::UDPPacketConfig::allSpecByte] = {};
    quint16 fftID_ = 0;
    QString sessionDir_;

    QTimer receiveTimer_; // 单次触发；超时后重启接收（Loop 模式）
};
