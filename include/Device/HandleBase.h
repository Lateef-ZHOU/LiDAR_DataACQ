#pragma once
#include <optional>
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
// ── Handle 无状态化（2026-07-14 三十七续，用户裁"Handle 尽可能保持自己无状态"）────
// params_ 激活位处决——**参数唯一事实源在 Session**（params_ 与连接同生同灭），Handle 的
// 副本是第二份账：
//   · start/stop = 联合启动/联合断开，**入口都是 session**（本层四口 = 纯转发皮，皮的
//     存在意义 = 层级住址与形制——session 不出借 [三十七续"其他模块用不着"]，皮是外界
//     触达连接的唯一通道）；
//   · isStarted 以 Session 为准（= session.isOpen()——激活即连接，合一）；
//   · 政策取材**找 Session 要**（protected params() 转发 Session 读口：连接期快照、断连
//     期空——原 promote 口与 atomic 成员一并消亡）；
//   · sink 闭包**由子类构造期注入**（"这个形式逃不掉就让子类提供，不用额外加一层虚派发"
//     ——onSink 纯虚随之消亡：闭包直接绑子类私有非虚函数，激活门死 [激活 ⇔ 连接，loop
//     在跑数据才会来，门的语义已消解]）；
//   · 连接联动**纯虚派发**（onConnectionChanged——用户裁"不要急着实现，虚派发即可"：
//     Pcap 子类将来在此构建初始 ARP 表 [案 1 复活钩子]，Serial/Pcap 现以 signals: 转发
//     给 UI [session 不出借后装饰接线的新通路]，Sleep 空体）。
//
// ── 域纪律 ────
// 构造公开（本类抽象性由 send/onConnectionChanged 纯虚担保——继承构造/值成员构造的
// 访问性连坐见 SessionBase 注）。protected = doSend（下行原语：直转 session.send，判断
// 归 Session 自己——"不要帮 Session 做判断"）+ params()（取材转发口）+ const 数据。
// 公开纯虚 send 是 TX 政策可变点（**必须重写**——"协议层要处理，不能原样发出"，直通
// 默认死）+ QList 逐帧皮（override 者 using 收编）。
//
// ── 析构纪律 ────
// 具体 Handle 析构必须 `stop()`（内含 session.stop() 的对象完整期 join——sink 闭包绑的
// 是子类私有函数，join 前对象必须完整；join 后残余 queued 信号随 QObject 析构自清）。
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

    // 构造公开（域纪律见头注释）：onData = 上层（Device）传入的上抛出口；sink = **子类
    // 注入**的收字节闭包（绑子类私有处理函数——闭包捕子类 this 只存不调，调用在 Session
    // 的 run 期，对象早已完整）。构造体接线联动（PMF + receiver = this，~this 自动断连）。
    HandleBase(const AppStatusBar &statusBar, DataCallback onData, DataCallback sink)
        : statusBar_(statusBar), onData_(std::move(onData)), session_(statusBar, std::move(sink))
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

    // [主] TX 政策口（公开纯虚——**必须重写**："协议层要处理，不能原样发出"）：派生类
    // 接受发送指令，取材（params() 找 Session 要）、组包/上信封后经 doSend 发出——Pcap
    // 查地址簿组 UDP 全信封，Serial 上 Pelco-D 信封，Sleep 直通（无线协议的"处理"即申告
    // 直通）。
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

protected:
    // [双栖] TX 原语：直转会话（判断归 Session::send 自己——"不要帮 Session 做判断"，
    // 未连接的喊话与拒发都在彼处）。派生类 send 政策的唯一下行出口——"已封好帧"的合法
    // 来源即政策层自身。
    bool doSend(const QByteArray &payload) const { return session_.send(payload); }

    // [双栖] 政策取材口（send 组包 / onSink 应答）：找 Session 要——连接期快照、断连期
    // 空（判空归调用者）。Handle 自己不存参数（无状态）。
    [[nodiscard]] std::optional<ParamType> params() const { return session_.params(); }

    // ── protected const 数据（派生类政策的合法出口与上抛出口）──
    const AppStatusBar &statusBar_; // 政策消息的展示出口
    const DataCallback onData_;     // [worker 内调，ctor 定] 上抛出口（Device 传入）：子类 sink 分析毕经此交流水线

private:
    // [主，联动纯虚] 连接态变更派发（"虚派发即可，不要急着实现"——用户裁）：具体 Handle
    // 各按其需实现——Pcap/Serial 以 signals: 转发给 UI（session 不出借后装饰接线的新通路）
    // 兼未来 ARP 表构建钩子（案 1），Sleep 空体。参数 = Session 现用联合参数（信号所携）。
    virtual void onConnectionChanged(bool connected, const ParamType &params) = 0;

    // 值持有 Session——连接生命周期与参数唯一事实源整体在其内；不出借（外界经本层四口
    // 触达），本层析构前由具体 Handle 显式 stop()（见析构纪律）。
    SessionT session_;
};
