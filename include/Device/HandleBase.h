#pragma once
#include <atomic>
#include <memory>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QObject>
#include "Device/SessionBase.h" // SessionBase / Session<ParamT> / DataCallback / FramePtr
#include "Widgets/AppStatusBar.h"

// ============================================================
// HandleBase<SessionT, ParamT> — 底层协议处理层（QObject 四口：start/stop/send/onData）
//
//   SessionBase ← Session<ParamT>（连接生命周期主体，SessionBase.h） ← 具体 Session
//     ← HandleBase<SessionT>（本文件，值持有 Session） ← 具体句柄（族协议政策宿主）
//       ← Device<H,M>（高层协议处理，DeviceBase.h） ← 官邸
//
// ── 回归 QObject（2026-07-14 用户裁"Handle 回归 QObject，也有 start/stop/send/onData
// 四样"）────
// QThread 泵（run 环形/重连/停机门铃/session 观测 promote）整体下放 Session 层——本层
// 退为纯协议处理：RX = protected 纯虚 onSink（Session 上抛直通，甄别/成帧后经 onData_
// 交 Device）、TX = 公开纯虚 send（组包/信封后经 rawSend 下发）。三层连接分离（Session
// 连接 / Handle 激活 / Device 运行——上级 start 判下级就绪，同步由顶层 UI 手动实现：
// 连接按钮 → session().start()，收到 connectionChanged(true) → handle().start()；
// session().start() 异步起线程，紧跟着调本层 start 必撞 isOpen=false——信号驱动是正解）。
// Session 断线重连对本层**透明**（重连是 Session 内政，激活态不动）。
//
// ── 参数即激活态 ────
// params_ = atomic<shared_ptr<const ParamType>>：start = 参数上架（非空即激活）、stop =
// 下架、isStarted = 非空判——与 Device 的"meta 即状态"完全同构（用户"Device 跟 Handle
// 保持一致"的机制级兑现）。收益：
//   · sink 门免费——Session 上抛闭包 promote 失败即未激活丢弃（用户契约），成功则局部
//     强引用保活整包处理期，start/stop 与在飞 onSink 零竞态（原"params_ 仅线程未跑时写"
//     的门卫纪律随写入原子化消亡）；
//   · onSink 签名带参（onSink(raw, params)——政策取材直接形参，与 Device::onSink(raw,
//     meta) 同构）；
//   · send 政策 promote 取材，未激活自然拒发。
//
// ── 域纪律 ────
// protected = ctor + onSink（RX 政策纯虚，"protected 域内 onData 和 onSink"）+ rawSend
// （下行原语：isOpen 判 + 消息 + session_.send）+ params()（政策取材口，返 shared 判空
// 归调用者）+ const 数据 statusBar_ / onData_。公开纯虚 send 是 TX 政策可变点 + QList
// 逐帧皮（派生类 using 收编）。session() 出借（UI 连接触达 + 派生类原语直呼不设皮）。
// 虚信号 hack 全线消亡（connectionChanged 真信号住 Session；装饰槽随之迁 UI/Dock——
// 装饰数据 = UI 自持表单参数，"槽自足"契约延续）；本层无信号无槽，Q_OBJECT 不再需要
// （模板类本也给不了），QObject 继承保留寿命/亲子语义与 connect receiver 资格。
//
// ── 析构纪律 ────
// 具体 Handle 析构必须 `session().stop()`（对象完整期 join——若留给 session_ 成员析构
// 自停，~HandleBase 之后虚表已退化，worker 在飞的 sink 闭包虚调 onSink = UB）。
// ============================================================
template <typename SessionT, typename ParamT = typename SessionT::ParamType>
class HandleBase : public QObject
{
public:
    // 原始参数类型（应用语义）；SessionT::ParamType 是会话机器参数——同型族走默认参
    // （Serial/Sleep 两参同型，UI 双 start 同参直投；Pcap 异型：机器参数由
    // PcapHandle::buildSessionParams 静态衍生，UI 摆渡）。
    using ParamType = ParamT;
    Q_DISABLE_COPY(HandleBase)

    static_assert(std::is_base_of_v<SessionBase, SessionT> || sizeof(SessionT) == 0,
                  "SessionT 必须派生自 SessionBase（连接生命周期契约）");

    // [主] 协议层激活：前提 Session 已连（上级连接要求下级连接——层级不变量；时序由 UI
    // 经 connectionChanged(true) 信号保证）。参数上架即激活——重复 start 换参幂等安全
    // （新参原子顶替，在飞 onSink 由旧参局部强引用保活）。
    bool start(const ParamType &params)
    {
        if (!session_.isOpen())
        {
            statusBar_.showMessage("会话未连接，无法启动协议层");
            return false;
        }
        params_.store(std::make_shared<const ParamType>(params));
        return true;
    }

    // [主] 协议层去激活（幂等；空闲 stop = no-op——交互不门控判例）。Session 连接不动
    // ——三层分离，降级由 UI 决定。
    void stop() { params_.store(nullptr); }

    // [任意线程] 激活真值（参数即状态：非空 = 已激活）。消费者 = Device::start 的层级
    // 不变量判据（对位本层 start 判 session_.isOpen）。
    [[nodiscard]] bool isStarted() const { return params_.load() != nullptr; }

    // [主] TX 政策口（公开纯虚）：派生类接受发送指令，promote params_ 取材、分析后经
    // rawSend 发出原始指令——Pcap 查参组包（静态寻址案 2），Serial 上 Pelco-D 信封，
    // Sleep 直发。未激活（promote 空）拒发。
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

    // 会话出借（层级住址 Device→Handle→Session：UI 连接触达 session().start/stop、
    // 连 connectionChanged 信号；派生类政策下行也经此直呼原语）。
    [[nodiscard]] SessionT &session() { return session_; }
    [[nodiscard]] const SessionT &session() const { return session_; }

protected:
    // 构造（只服务派生类——本类抽象，中间层构造 protected 家规）：onData = 上层（Device）
    // 传入的上抛出口；Session 值成员就地构造，sink 闭包注入——闭包捕 this 只存不调
    // （调用在 Session 的 run 期，对象早已完整），激活门 = params promote（未激活丢弃，
    // 用户契约；局部强引用保活整包处理期）。**params_ 声明必须先于 session_**（成员按
    // 声明序初始化，闭包语义上依赖 params_ 存在）。
    HandleBase(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData)),
          session_(statusBar, [this](const QByteArray &raw)
                   {
                       if (const auto p = params_.load())
                           onSink(raw, *p);
                   })
    {
    }

    // [worker] RX 政策口（protected 纯虚——与 onData_ 对仗，"protected 域内 onData 和
    // onSink"）：Session 收到的字节过激活门后直通此口，派生类体内消化——甄别/成帧后
    // 上抛经 onData_、应答经 rawSend、会话级状态（成帧缓冲/案 1 学习表）做自家成员
    // （跨会话残留由政策自愈兜底：Serial 成帧扫 sync 天然容错）。params = 激活参数快照
    // （政策取材直接形参——与 Device::onSink(raw, meta) 同构）。
    virtual void onSink(const QByteArray &raw, const ParamType &params) = 0;

    // [双栖] TX 原语：isOpen 判 + 消息 + 会话直发（派生类 send 政策的唯一下行出口——
    // "已封好帧"的合法来源即政策层自身）。判后 worker 拆资源的窗口由 Session::send
    // 内锁兜底（资源空返 false）；worker 路径（onSink 内应答）isOpen 必真——loop
    // 运行中连接必在。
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
    // [主 store / 双栖 promote] 激活参数兼激活态（"参数即激活态"——与 Device 的"meta 即
    // 状态"同构）：start 上架、stop 下架；sink 门与 send 取材皆 promote 局部强引用，
    // start/stop 与在飞调用零竞态（寿命 refcount 自理）。
    std::atomic<std::shared_ptr<const ParamType>> params_;
    // 值持有 Session（声明在 params_ 后：ctor 的 sink 闭包语义依赖 params_）——连接生命
    // 周期整体在其内；本层析构前由具体 Handle 显式 session().stop()（见析构纪律）。
    SessionT session_;
};
