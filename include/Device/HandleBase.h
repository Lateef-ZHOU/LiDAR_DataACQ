#pragma once
#include <optional>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include "Device/SessionBase.h" // SessionBase / Session<ParamT, HandleT> / DataCallback / FramePtr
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
//   · Drop：拒发（组不出合法帧——未连接/表无对端/词长非法；喊话随判断走，裁决体内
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
// HandleBase<SessionT> — 底层协议处理层（QObject 四口：start/stop/send/onData）
//
//   SessionBase ← Session<ParamT, HandleT>（连接生命周期主体，SessionBase.h） ← 具体 Session
//     ← HandleBase<SessionT>（本文件，值持有 Session） ← 具体句柄（族协议政策宿主）
//       ← Device<H,M>（高层协议处理，DeviceBase.h） ← 官邸
//
// ── Handle 无冗余状态（三十七续"尽可能无状态"+ 三十九续修正案）────
// 参数唯一事实源在 Session（params_ 与连接同生同灭）：
//   · start/stop = 联合启动/联合断开，**入口都是 session**（本层四口 = 纯转发皮，皮的
//     存在意义 = 层级住址与形制——session 不出借 [三十七续"其他模块用不着"]，皮是外界
//     触达连接的唯一通道）；
//   · isStarted 以 Session 为准（= session.isOpen()——激活即连接，合一）；
//   · 政策取材 = **自持 params_**（连接参数整包住具体 Handle [仅主]——连接期活参数，
//     组包/应答/学习全材料；Session 另持同型原件作机器解释 [开卡/过滤]——一份数值两种
//     解释、各自持有互不相扰 [四十二续扁平合一]）。params() 转发口已处决（修正案二：
//     "加接口的前提是充分论证必要性——反倒给其他模块偷懒"[用户]）；
//   · **RX 裁决器（四十一续，反转三十七续"sink 子类注入"）**：sink 闭包回归基类自持——
//     绑本层私有 dispatch（动作派发），子类只实现纯虚 onSink（裁决）。"把裁决函数写到
//     基类里，让子类裁决，基类根据裁决结果做相应的动作"[用户]——上抛/回发/丢弃/断连
//     四种动作全在本层标准化（回发与断连投递主线程：send 调用面统一在主，worker 不自
//     join），协议知识（甄别/成帧/取材/组帧）全在子类裁决体内。onSink 纯虚复活的理由
//     即基类动作的存在——三十七续"不用额外加一层虚派发"的前提（基类无动作）已消亡；
//   · 连接联动**纯虚派发**（onConnectionChanged——Pcap 在此建/清 ARP 活参数，Serial/
//     Pcap 以 signals: 转发给 UI [session 不出借后装饰接线的通路]，Sleep 空体）。
//
// ── 域纪律 ────
// 构造公开（本类抽象性由 onSink/onSend/onConnectionChanged 纯虚担保——继承构造/值成员
// 构造的访问性连坐见 SessionBase 注）；sink 注入死后子类构造零职责——**using 继承构造
// 复活**。protected 只剩 statusBar_（doSend 随 TX 裁决器降私有——消费者只剩本层两动作；
// params() 转发口处决 [修正案二]）。onData_ 私有（上抛动作收归本层，子类零触达）。
// 四口之 send **非虚化 = 基类裁决动作**（TX 政策可变点 = 私有纯虚 onSend——"协议层要
// 处理，不能原样发出"的兑现从重写 send 改为裁决 Encode 产物）。
//
// ── 析构纪律 ────
// 具体 Handle 析构必须 `stop()`（内含 session.stop() 的对象完整期 join——dispatch 调的
// 是纯虚 onSink，join 前对象必须完整否则 purecall；join 后残余 queued 信号随 QObject
// 析构自清）。
// ============================================================
template <typename SessionT>
class HandleBase : public QObject
{
public:
    // 联合连接参数（Session 的 ParamType 即三层共用的唯一参数形态——异型族在联合类型内
    // 分半边，同型族联合即原型）。
    using ParamType = typename SessionT::ParamType;
    Q_DISABLE_COPY(HandleBase)

    static_assert(std::is_base_of_v<SessionBase, SessionT> || sizeof(SessionT) == 0,
                  "SessionT 必须派生自 SessionBase（连接生命周期契约）");

    // 构造公开（域纪律见头注释）：onData = 上层（Device）传入的上抛出口；sink = **本层
    // 自持**的裁决派发闭包（四十一续——闭包捕 this 只存不调，调用在 Session 的 run 期，
    // 对象早已完整、虚表就位）。构造体接线联动（PMF + receiver = this，~this 自动断连）。
    HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData)),
          session_(statusBar, [this](const QByteArray &raw)
                   { dispatch(raw); })
    {
        connect(&session_, &SessionT::connectionChanged, this, &HandleBase::onConnectionChanged);
    }

    // [主] 联合启动/联合断开（入口都是 session——四口转发皮 = 外界触达连接的唯一通道
    // [session 不出借]）。重复 start 换参 = Session 拆旧连新；返回值 = Session 门卫收参与否。
    bool start(const ParamType &params) { return session_.start(params); }
    void stop() { session_.stop(); }

    // [任意线程] 激活真值以 Session 为准（激活 ⇔ 连接，Handle 无状态）。消费者 =
    // Device::start 的层级不变量判据。
    [[nodiscard]] bool isStarted() const { return session_.isOpen(); }

    // [主] TX 口（四口之 send——基类主持裁决动作 [修正案二 TX 裁决器]，政策裁决归子类
    // onSend）：Encode = 信封成品经 doSend 下行（返回实发结果）；Drop = 拒发，返回 ok 位
    // （false 报败 / true 申告性吞帧）。ok 位先决——false 一票否决。
    // （QList 逐帧皮已上移 Device 层 [三十九续]——连发语义只在顶层立口，本层单帧即全部。）
    bool send(const QByteArray &payload) const
    {
        const TxRuling r = onSend(payload);
        switch (r.act)
        {
        case TxRuling::Drop:
            return r.ok;
        case TxRuling::Encode:
            return r.ok && doSend(r.payload);
        }
        return false;
    }

protected:
    // protected const 数据：政策消息的展示出口（裁决体喊话——喊话随判断走）。
    const AppStatusBar &statusBar_;

private:
    // [worker] 动作派发（四口之 onData 的基类半边——裁决归子类、动作归本层）：每进料
    // 恰一裁决（"目前可以认只有单包需要发送"[用户]——裁决循环已撤，Serial 余帧留缓冲
    // 随下次进料消化）。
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
                                      { doSend(payload); });
            break;
        case RXRuling::Drop:
            break;
        }
        if (r.exit)
            QMetaObject::invokeMethod(this, [this]
                                      { stop(); });
    }

    // [worker，裁决纯虚] RX 裁决口（四十一续复活——子类只裁决不动作）：甄别/成帧/取材/
    // 组帧等协议知识全在裁决体内，产物与定性经 RXRuling 交回基类。取材纪律：连接参数住
    // 具体 Handle 自持 params_ [仅主]——经 invokeMethod **阻塞等待主线程查询返回**
    // （"params_ 是主线程的"[用户]）。已知环等窗口 = 断开动作与被查帧同瞬（stop 的
    // wait 不泵事件 × worker 阻塞等主线程；低频——真机观察点）。
    [[nodiscard]] virtual RXRuling onSink(const QByteArray &raw) = 0;

    // [主，TX 裁决纯虚] 发送裁决口（修正案二——对称 RX onSink）：取材（自持 params_
    // 直读——send 调用面全 [主]，属地零投递）、组包/上信封，产物与定性经 TxRuling 交回
    // 基类——Pcap 查活表组 UDP 全信封、Serial 上 Pelco-D 信封、Sleep 直通（无线协议的
    // "处理"即申告 Encode 原样）。
    [[nodiscard]] virtual TxRuling onSend(const QByteArray &payload) const = 0;

    // [双栖] TX 原语：直转会话（判断归 Session::send 自己——"不要帮 Session 做判断"，
    // 未连接的喊话与拒发都在彼处）。消费者只剩本层两动作（send 的 Encode 支 / dispatch
    // 的 Reject 支）——随 TX 裁决器降私有，子类零触达。
    bool doSend(const QByteArray &payload) const { return session_.send(payload); }

    // [主，联动纯虚] 连接态变更派发：具体 Handle 各按其需实现——Pcap 建/清 ARP 活参数
    // 并以 signals: 转发给 UI，Serial 转发给 UI，Sleep 空体。参数 = Session 现用联合参数
    // （信号所携）。
    virtual void onConnectionChanged(bool connected, const ParamType &params) = 0;

    // [worker 内调，ctor 定] 上抛出口（Device 传入）：Decode 动作的唯一消费点——上抛
    // 动作收归本层，子类零触达（四十一续随裁决器降私有）。
    const DataCallback onData_;

    // 值持有 Session——连接生命周期与参数唯一事实源整体在其内；不出借（外界经本层四口
    // 触达），本层析构前由具体 Handle 显式 stop()（见析构纪律）。
    SessionT session_;
};
