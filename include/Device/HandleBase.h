#pragma once
#include <atomic>
#include <memory>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QObject>
#include "Device/SessionBase.h" // SessionBase / Session<ParamT, HandleT> / DataCallback / FramePtr
#include "Widgets/AppStatusBar.h"

// ============================================================
// HandleBase<SessionT> — 底层协议处理层（QObject 四口：start/stop/send/onData）
//
//   SessionBase ← Session<ParamT, HandleT>（连接生命周期主体，SessionBase.h） ← 具体 Session
//     ← HandleBase<SessionT>（本文件，值持有 Session） ← 具体句柄（族协议政策宿主）
//       ← Device<H,M>（高层协议处理，DeviceBase.h） ← 官邸
//
// ── 联动内迁（2026-07-14 三十四续，用户裁"充分利用 connectionChanged 的信号：Session
// 连接信号发出时自己就可以连接，Session 断开时自己也断开"）────
// 原"三层同步由顶层 UI 手动实现"（连接按钮两级 start + Dock 槽随动启停）收编为本层内政：
// 构造期自连 session_ 的携参 connectionChanged（PMF + receiver = this——QObject 继承的
// 兑现），连上 → 以信号所携参数激活、断开 → 去激活。断线自停 / 重连自启从"UI 的联动
// 选择"升为结构事实；UI 只调 handle().start(params) / stop() 各一次，装饰照旧自听信号
// （装饰数据取材信号参数——携参正名后 UI 快照亦除役）。
//
// ── 联合参数（用户裁"Session 前面加一个联合参数类型……参数的来回传递虽然麻烦但确实
// 没问题，Handle 的参数让 Session 看见，则算是这种设计的小代价"）────
// ParamType 恒 = SessionT::ParamType（异型双参模板轴随之消亡）：Pcap 为 PcapParams
// {session 机器半边 + handle 应用半边}（Session 只消费 .session、本层政策只取材 .handle
// ——互见不互扰）；Serial/Sleep 同型族联合即原型，零新增。start(params) 把联合包递给
// session_.start；**"Session 启动成功后传回联合参数"由携参信号兑现**（三十五续：
// connectionChanged(bool, const ParamType&) ——参数的唯一事实源 [Session 现用 params_]
// 随信号走，原自留快照 pending_ 是第二份账，处决）。
//
// ── 参数即激活态 ────
// params_ = atomic<shared_ptr<const ParamType>>：联动槽上架/下架、isStarted = 非空判——
// 与 Device 的"meta 即状态"完全同构。收益：
//   · sink 门免费——Session 上抛闭包 promote 失败即未激活丢弃，成功则局部强引用保活
//     整包处理期，联动槽与在飞 onSink 零竞态；
//   · onSink 签名带参（onSink(raw, params)——政策取材直接形参，与 Device::onSink(raw,
//     meta) 同构）；
//   · send 政策 promote 取材，未激活自然拒发。
//
// ── 域纪律 ────
// 构造公开（本类抽象性由 onSink/send 纯虚担保——继承构造函数的可访问性取决于基类中的
// 访问级 [P0136]，Device 值持有 handle_ 须能类外构造，protected 会连坐封死）。protected =
// onSink（RX 政策纯虚）+ rawSend（下行原语）+ params()（政策取材口）+ const 数据。公开
// 纯虚 send 是 TX 政策可变点 + QList 逐帧皮（派生类 using 收编）。session() 出借（UI 装饰
// 接线 + 派生类原语直呼）。本层无信号无槽宏（Q_OBJECT 模板给不了），QObject 继承供寿命
// 语义与 connect receiver 资格——联动槽即普通成员函数经 PMF 相连。
//
// ── 析构纪律 ────
// 具体 Handle 析构必须 `stop()`（内含 session().stop() 的对象完整期 join——若留给
// session_ 成员析构自停，~HandleBase 之后虚表已退化，worker 在飞的 sink 闭包虚调
// onSink = UB；join 后残余的 queued 信号事件随 QObject 析构自清）。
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

    // 构造公开（域纪律见头注释；本类抽象，直接实例化被纯虚拦下）：onData = 上层（Device）
    // 传入的上抛出口；Session 值成员就地构造，sink 闭包注入——闭包捕 this 只存不调
    // （调用在 Session 的 run 期，对象早已完整），激活门 = params promote（未激活丢弃，
    // 用户契约；局部强引用保活整包处理期）。**params_ 声明必须先于 session_**（成员按
    // 声明序初始化，闭包语义上依赖 params_ 存在）。构造体接线联动槽（此刻 session_ 已
    // 初始化完毕；PMF + receiver = this，~this 自动断连）。
    HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData)),
          session_(statusBar, [this](const QByteArray &raw)
                   {
                       if (const auto p = params_.load())
                           onSink(raw, *p);
                   })
    {
        connect(&session_, &SessionT::connectionChanged, this, &HandleBase::onConnectionChanged);
    }

    // [主] 联合启动（四口形制口——一行皮的语义申告：发起连接即隐含激活意图，激活本身由
    // 联动槽随携参信号自动完成——session().start 异步起线程，同步激活必撞未连接，信号
    // 驱动是结构正解 [原 UI 两级 start 的时序知识收编于此]）。重复 start 换参 = Session
    // 拆旧连新，联动随重连自适；返回值 = Session 门卫收参与否。
    bool start(const ParamType &params) { return session_.start(params); }

    // [主] 联合断开：先下架激活态（即时可观测）再断连接（join）；联动槽随 false 信号
    // 还会下架一次——幂等。空闲 stop = no-op（交互不门控判例）。
    void stop()
    {
        params_.store(nullptr);
        session_.stop();
    }

    // [任意线程] 激活真值（参数即状态：非空 = 已激活）。消费者 = Device::start 的层级
    // 不变量判据（Handle-Device 联动住断开侧：加锁/启动运行时验证本真值）。
    [[nodiscard]] bool isStarted() const { return params_.load() != nullptr; }

    // [主] TX 政策口（公开纯虚）：派生类接受发送指令，promote params_ 取材、分析后经
    // rawSend 发出原始指令——Pcap 查地址簿组包，Serial 上 Pelco-D 信封，Sleep 直发。
    // 未激活（promote 空）拒发。
    virtual bool send(const QByteArray &payload) const = 0;

    // [主] 命令组逐帧皮：逐帧过 send 政策、短路失败（调用面 = awaiter 启动命令 / Device
    // 停机命令 / 官邸多帧词汇）。派生类 override send(QByteArray) 会遮蔽本重载——各派生
    // 类以 `using HandleBase::send;` 显式收编重载集（忘写 = 调用点编译错自曝，非静默）。
    bool send(const QList<QByteArray> &commands) const
    {
        for (const auto &cmd : commands)
            if (!send(cmd))
                return false;
        return true;
    }

    // 会话出借（层级住址 Device→Handle→Session：UI 装饰接线 connectionChanged 经此；
    // 派生类政策下行也经此直呼原语）。
    [[nodiscard]] SessionT &session() { return session_; }
    [[nodiscard]] const SessionT &session() const { return session_; }

protected:
    // [worker] RX 政策口（protected 纯虚——与 onData_ 对仗，"protected 域内 onData 和
    // onSink"）：Session 收到的字节过激活门后直通此口，派生类体内消化——甄别/成帧后
    // 上抛经 onData_、应答经 rawSend、会话级状态（成帧缓冲/学习表）做自家成员（跨会话
    // 残留由政策自愈兜底：Serial 成帧扫 sync 天然容错）。params = 激活参数快照（联合
    // 形态，异型族取材 .handle 半边——与 Device::onSink(raw, meta) 同构）。
    virtual void onSink(const QByteArray &raw, const ParamType &params) = 0;

    // [双栖] TX 原语：isOpen 判 + 消息 + 会话直发（派生类 send 政策的唯一下行出口——
    // "已封好帧"的合法来源即政策层自身）。判后 worker 拆资源的窗口由 Session::send
    // 内 promote 兜底（句柄过期返 false，成功即保活整个发送期）；worker 路径（onSink
    // 内应答）isOpen 必真——loop 运行中连接必在。
    bool rawSend(const QByteArray &payload) const
    {
        if (!session_.isOpen())
        {
            statusBar_.showMessage("设备未连接，无法发送数据");
            return false;
        }
        return session_.send(payload);
    }

    // [双栖] 激活参数取材口（send 政策 [主] / 派生类杂用）：promote 快照，判空归调用者
    // （空 = 未激活）。onSink 无需此口——参数已是形参。
    [[nodiscard]] std::shared_ptr<const ParamType> params() const { return params_.load(); }

    // ── protected const 数据（派生类政策的合法出口与上抛出口；可变状态全私有）──
    const AppStatusBar &statusBar_; // 政策消息的展示出口
    const DataCallback onData_;     // [worker 内调，ctor 定] 上抛出口（Device 传入）：onSink 分析毕经此交流水线

private:
    // [主，联动槽] 连接态驱动激活态（"Session 连接信号发出时自己就可以连接，断开时自己
    // 也断开"——用户裁）：连上（含 Session 内政重连成功）以信号所携参数上架、断开（含
    // 断线）下架。参数即 Session 现用 params_（发射点担保——唯一事实源随信号走，同源
    // 免证）。
    void onConnectionChanged(const bool connected, const ParamType &params)
    {
        params_.store(connected ? std::make_shared<const ParamType>(params) : nullptr);
    }

    // [主 store（联动槽）/ 双栖 promote] 激活参数兼激活态（"参数即激活态"——与 Device 的
    // "meta 即状态"同构）：联动槽上架/下架；sink 门与 send 取材皆 promote 局部强引用，
    // 联动与在飞调用零竞态（寿命 refcount 自理）。
    std::atomic<std::shared_ptr<const ParamType>> params_;
    // 值持有 Session（声明在 params_ 后：ctor 的 sink 闭包语义依赖 params_）——连接生命
    // 周期整体在其内；本层析构前由具体 Handle 显式 stop()（见析构纪律）。
    SessionT session_;
};
