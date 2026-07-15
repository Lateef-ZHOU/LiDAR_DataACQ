#pragma once
#include <QByteArray>
#include <QMetaObject>
#include <QObject>
#include "Device/SessionBase.h" // SessionBase / Session<ParamT, ConnT> / DataCallback / FramePtr
#include "Widgets/AppStatusBar.h"

// ============================================================
// RXRuling — RX 裁决结果（四十一续裁决器复活：**没有新增类层次**——裁决函数写在基类、
// 子类只裁决，基类按裁决结果做标准动作，"算是加强了 NVI 思想"[用户]）
//
// 三值 + Exit 标志位（用户定形；原 Access→Accept→**Decode**——"Accept 有着解析的含义"：
// 接受一帧的实质是解码出上抛产物，名字随实质走）。**每裁决恰一产物、每进料恰一裁决**
// （"目前可以认只有单包需要发送"[用户]——Serial 成帧余帧留缓冲，随下次进料消化）：
//   · Decode：本帧已解码——payload = 解析产物，基类经 onData_ 同步上抛（视图安全：寿命
//     = 本递交链）；
//   · Reject：不上抛、回发响应——payload = 回发帧（**必须自持内存**：动作是投递主线程
//     send，TX 帧族构造即报文天然满足），对位 netfilter 的 REJECT（丢弃但给回应——ARP
//     被问作答即此形态）；
//   · Drop：静默丢弃（不认识的种类 / 纯副作用支 [如 ARP 学习] / 半帧未齐 / 垫底）。
//   · exit（正交附带）：本帧裁定断开连接——基类动作毕投递主线程 stop()
//     （worker 不能自 join）。预留形制：三族现无产出点。
// ============================================================
struct RXRuling
{
    enum Act
    {
        Decode, // 解码上抛（payload = 产物帧）
        Reject, // 回发响应（payload = 回发帧，自持纪律）
        Drop    // 静默丢弃
    };

    Act act = Drop;
    bool exit = false;
    QByteArray payload;
};

// ============================================================
// TxRuling — TX 裁决结果（四十一续修正案二：发送端对称裁决——"仍然是基类主持裁决，
// 派生类决定裁决结果"[用户]）
//
// 两值 + ok 位（用户定形）：
//   · Encode（对称 RX 的 Decode）：payload = 组好信封的完整帧——基类经 doSend 下行，
//     send 返回值 = 实发结果；
//   · Drop：拒发（组不出合法帧——未连接/身份不全/词长非法；喊话随判断走，裁决体内
//     自呈）——send 返回值 = ok 位（false = 报败；true = 申告性吞帧不算错，预留）。
//   默认 {Drop, false} = 拒发报败（安全缺省）。
// ============================================================
struct TxRuling
{
    enum Act
    {
        Encode, // 编码下行（payload = 信封成品帧）
        Drop    // 拒发
    };

    Act act = Drop;
    bool ok = false;
    QByteArray payload;
};

// ============================================================
// HandleBase<ParamT, ConnT> — 协议扩展层（四十三续 Session/Handle 合并：**继承 Session
// 做功能扩展**——垂直分工小分层的第二例，对齐 DeviceCore/Device）
//
//   SessionBase（QThread：门铃 + 真信号 + 促断纯虚，SessionBase.h）
//     ← Session<ParamT, ConnT>（连接件：生命周期/重连环形/句柄/params_）
//       ← HandleBase<ParamT, ConnT>（本文件，协议件：双向裁决器 + 联动派发 + 上抛出口）
//         ← PcapHandle / SerialHandle / SleepHandle（具体：四原语 + 三裁决全实现）
//
// ── 合并清算（"HandleBase 已经没有状态了，状态全在派生类里，且和 Session 同步"[用户]）──
//   · 四口皮死（start/stop/isStarted 转发全灭——外界直达 Session 面，isStarted ⇔ isOpen
//     本就一个真值）；session_ 值成员死（自己就是 Session）；params() 双口死（政策取材
//     = 直读本对象 params_ [protected，运行期零写多读、任意线程安全——ARPRequest 应答
//     的阻塞查询税与环等死锁窗口一并消亡]）；
//   · **携参虚信号 hack 二次退役**：联动接线改自连 SessionBase 真信号（bool-only——
//     参数不随信号走，派生类联动动作直读 params_ 种子初始化属地活值）；
//   · 双向裁决器照旧（四十一续）：RX = 私有 dispatch 动作派发 + 纯虚 onSink 裁决；TX =
//     公开非虚 send 裁决动作 + 私有纯虚 onSend 裁决。字节入口 = 具体类 loop 直调
//     dispatch（protected 层内直达——sink 闭包死）。
//
// ── 域纪律 ────
// 本层无成员状态（onData_ 是 ctor 定死的出口不是状态）；抽象性由 onSink/onSend/
// onConnectionChanged 纯虚（+ Session 四原语纯虚）担保。protected = dispatch（字节入口，
// 具体类 loop 调）；私有 = 裁决纯虚 + 联动纯虚 + onData_。
//
// ── 析构纪律 ────
// 具体类析构必须 `stop()`（对象完整期 join——dispatch 调纯虚 onSink，join 前对象必须
// 完整否则 purecall；join 后残余 queued 信号随 QObject 析构自清）。
// ============================================================
template <typename ParamT, typename ConnT>
class HandleBase : public Session<ParamT, ConnT>
{
public:
    using ParamType = ParamT;
    Q_DISABLE_COPY(HandleBase)

    // 构造公开（访问性连坐见 SessionBase 注）：onData = 上层（Device）传入的上抛出口
    // （Decode 动作的唯一消费点）。构造体自连联动（PMF + receiver = this，~this 自动断
    // 连；AutoConnection——worker 发射对主线程接收方自动 queued，联动动作恒落 [主]）。
    HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : Session<ParamT, ConnT>(statusBar), onData_(std::move(onData))
    {
        QObject::connect(this, &SessionBase::connectionChanged, this, &HandleBase::onConnectionChanged);
    }

    // [主] TX 口（四口之 send——基类主持裁决动作 [四十一续修正案二 TX 裁决器]，政策裁决
    // 归派生类 onSend）：Encode = 信封成品经 doSend 下行（返回实发结果）；Drop = 拒发，
    // 返回 ok 位（false 报败 / true 申告性吞帧）。ok 位先决——false 一票否决。
    // （QList 逐帧皮已上移 Device 层 [三十九续]——连发语义只在顶层立口，本层单帧即全部。）
    bool send(const QByteArray &payload) const
    {
        const TxRuling r = onSend(payload);
        switch (r.act)
        {
        case TxRuling::Drop:
            return r.ok;
        case TxRuling::Encode:
            return r.ok && this->doSend(r.payload);
        }
        return false;
    }

protected:
    // [worker] 字节入口 + 动作派发（四口之 onData 的基类半边——裁决归派生类、动作归
    // 本层；具体类 loop 收到字节直调本口 [protected 层内直达——sink 闭包死于四十三续
    // 合并]）。每进料恰一裁决（"目前可以认只有单包需要发送"[用户]）。
    //   · Decode：产物同步上抛（视图安全——寿命 = 本递交链，下游落账即深拷）；
    //   · Reject：回发帧投递主线程 doSend（"让主线程投递 Send 事件——动作标准很多"
    //     [用户]：send 调用面统一在主线程语境；载荷自持纪律 = TX 帧构造即报文，值捕即
    //     隐式共享保活）；
    //   · Drop：无动作；
    //   · exit：动作毕投递主线程 stop()（断连——worker 不能自 join）。
    void dispatch(const QByteArray &raw)
    {
        const RXRuling r = onSink(raw);
        switch (r.act)
        {
        case RXRuling::Decode:
            onData_(r.payload);
            break;
        case RXRuling::Reject:
            QMetaObject::invokeMethod(this, [this, payload = r.payload]
                                      { this->doSend(payload); });
            break;
        case RXRuling::Drop:
            break;
        }
        if (r.exit)
            QMetaObject::invokeMethod(this, [this]
                                      { this->stop(); });
    }

private:
    // [worker，裁决纯虚] RX 裁决口（四十一续复活——派生类只裁决不动作）：甄别/成帧/
    // 取材/组帧等协议知识全在裁决体内，产物与定性经 RXRuling 交回基类。取材直读本对象
    // params_（运行期零写多读，任意线程安全 [四十三续合并红利——阻塞查询税消亡]）；
    // 主线程属地活值（Pcap deviceMAC_）仍只可投递写。
    [[nodiscard]] virtual RXRuling onSink(const QByteArray &raw) = 0;

    // [主，TX 裁决纯虚] 发送裁决口（对称 RX onSink）：取材（params_ / 属地活值直读——
    // send 调用面全 [主]）、组包/上信封，产物与定性经 TxRuling 交回基类——Pcap 组 UDP
    // 全信封、Serial 上 Pelco-D 信封、Sleep 直通（无线协议的"处理"即申告 Encode 原样）。
    [[nodiscard]] virtual TxRuling onSend(const QByteArray &payload) const = 0;

    // [主，联动纯虚] 连接态变更派发（自连 SessionBase 真信号——bool-only [四十三续携参
    // 死]）：派生类各按其需实现——Pcap 以 params_ 种子初始化学习活值（true）/清（false），
    // Serial/Sleep 空体。UI 装饰不经此（Dock 直连 connectionChanged 信号，装饰数据取
    // 自家表单现值）。
    virtual void onConnectionChanged(bool connected) = 0;

    // [worker 内调，ctor 定] 上抛出口（Device 传入）：Decode 动作的唯一消费点——上抛
    // 动作收归本层，派生类零触达。
    const DataCallback onData_;
};
