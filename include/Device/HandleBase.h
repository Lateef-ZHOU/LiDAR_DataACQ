#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <QByteArray>
#include <QMetaObject>
#include <QObject>
#include <QSemaphore>
#include <QString>
#include <QThread>
#include "Widgets/AppStatusBar.h"

// ============================================================
// DataCallback — 字节出口词汇（lambda 类型擦除）
//
// 三岗（四十六修五）：
//   · **dispatch_**——本层的裁决派发闭包（字节入口本体，run 交给 connLoop）；
//   · **connLoop 的 sink 形参**——基类塞给具体类的字节出口（收到字节即调）；
//   · **onData_**——Device 注入的上抛出口（Decode 动作的唯一消费点）。
// 通路：具体类 connLoop 收到字节调 sink（= dispatch_）→ onRX 裁决 → Decode 产物经
// onData_ → Device 站点 → 官邸 onRX 判齐。
// ============================================================
using DataCallback = std::function<void(const QByteArray &data)>;

// FramePtr — 交付帧词汇（协程成果 / 管线 (FramePtr, AcqMeta) 二元组的帧半边）。
// 判齐成品由官邸 onRX 返回、机制层 hop 时上抬 shared<const>。
using FramePtr = std::shared_ptr<const QByteArray>;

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
//     发送，TX 帧族构造即报文天然满足），对位 netfilter 的 REJECT（丢弃但给回应——
//     ARP 被问作答即此形态；学习毕补发挂起报文亦借此口出线 [四十四修正案："把动作标准
//     化，就是为了避免自己 send"[用户]——派生类零自发送]）；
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
// TXRuling — TX 裁决结果（四十一续修正案二：发送端对称裁决——"仍然是基类主持裁决，
// 派生类决定裁决结果"[用户]；四十六修五 Tx→TX 统一大小写，对齐 RXRuling）
//
// 两值 + ok 位（用户定形）：
//   · Encode（对称 RX 的 Decode）：payload = 组好信封的完整帧——基类经 connSend 下行，
//     send 返回值 = 实发结果；
//   · Drop：拒发（组不出合法帧——如词长非法；喊话随判断走，裁决体内自呈。**未连接
//     不归裁决口判**[四十四续]——判空与喊话在 connSend [谁解引用谁判空]；Pcap 身份不
//     全也已不 Drop——缓存 + 探测走 Encode 支）——send 返回值 = ok 位（false = 报败；
//     true = 申告性吞帧不算错，预留）。
//   默认 {Drop, false} = 拒发报败（安全缺省）。
// ============================================================
struct TXRuling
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
// HandleBase.h — 协议栈**单模板根**（文件名对仗 DeviceBase.h：文件名表达"Handle 族的
// 基类住这儿"，类名是 Handle<>——四十六修四定名 [用户]）
//
//   Handle<ParamT, ConnT>（QThread 直系模板单根：会话机件 [start/stop/run 重连环形/
//     门铃全协议私有/句柄观测] + 型化 [params_/ConnT] + 协议件 [双向裁决器/上抛出口]
//     + 虚信号发射点）
//     ← PcapHandle / SerialHandle / SleepHandle（具体：Q_OBJECT + signals:
//        connectionChanged override [moc 兑现发射体] + 四原语 + 两裁决；联动动作属地化
//        ——需要者自连自家信号 [Pcap 种子槽]，不需要者零接线 [Serial/Sleep]）
//
// ── 派生类实现面 = 两族六口（四十六修五定名，用户裁）────
//   · **句柄控制层（conn 前缀）**：connOpen / connLoop / connBreak / connSend——一族
//     四口全与句柄打交道（产/跑/断/发），前缀即族名。原 sendRaw 的 Raw 后缀随之退休
//     （四十三续改名只为避开与公共 send 的同名遮蔽——conn 前缀后不同名，理由消失）。
//   · **协议决策层（RX/TX）**：onRX / onTX——收发两向的裁决口，与 RXRuling / TXRuling
//     词汇对仗（原 onSink/onSend：Sink/Send 方向感弱、Send 与公共 send 撞词）。
//     （2026-07-17：**RXRuling/TXRuling 现在只剩本层用**——Device 官邸层曾同采，后经用户裁
//      退回：那层的裁决其实只有"齐/未齐"一问，onRX 改返 FramePtr、onTX 整个删。本层不同——
//      ARP 要 Reject、断连要 exit，四值裁决在这里是真需要的。同名不再对称，但本就分属两条链。）
//   分层判据：句柄层是**机制**（与 C 库句柄打交道，不懂协议）、决策层是**政策**（懂
//   协议，不碰句柄）——两族名字分开，一眼可辨某口属于哪一层。
//
// ── 非模板基类之死（四十六修三）────
// 修二曾以"真信号必须住非模板类"为由保留非模板基类——用户驳回："模板信号早就有解决
// 办法：虚派发啊，让子类 signals: ... override"（三十五续范式三次复辟）：模板层纯虚
// 声明发射点、具体类 `signals: ... override` 交 moc 兑现发射体、run 虚派发即发射。
// 非模板基类死后连锁红利：**shared_ptr<void> 抹平与 void↔ConnT 转铸桥全灭**（run/conn_
// 直接带型），机件/型化/协议一类收口——"弱分层存在理由 = 代码量"判据下，会话侧连两层
// 都不配。代价 = 具体类 Q_OBJECT + 一行 override 声明（moc 兑现税，划算 [用户裁]）。
//
// ── 字节通路的终极根治（四十六修四 + 修五，用户裁）────
// "loop 函数加参数，做最后一次收紧——就把 dispatch 作为 lambda 丢给 loop 就行，dispatch
// 本身 private 化"：四十六续的病灶诊断（"dispatch 和 loop 的关系竟然是靠子类联系起来
// 的"）在此收官——**字节出口不再摆在 protected 等 loop 自觉调用，而是基类 run 亲手塞进
// connLoop 手里**（sink 形参）。同门铃降私有一脉：协议靠结构不靠约定。
// **dispatch_ 即闭包本体**（修五："dispatch 自己就写成 lambda，避免被 lambda 包装，变成
// 薄转发"[用户]——原"私有成员函数 + run 里 lambda 裹一层"是两层皮；成员闭包对仗
// DeviceCore::onData_ 判例）。红利：C 回调的 user 指针改装 sink——**静态回调与对象解耦**
// （不再回译 this，只触达它真正需要的那个出口）。
//
// ── 解引用要检查（四十六修四，用户裁）────
// "解引用要检查！！！"——原 loop 实现 `pcap_loop(h.get(), ...)` 靠"run 的 L 门保证过"
// 这种**推理**放行解引用（与 params_ 的挂账同病）。根治 = **形参类型即机制**：connLoop
// 只被 run 调用（连接期内，h 必非空）→ 它就不该收可空类型，run 作为 h 的持有者解引用
// 一次（L 门是它自己的业务判断——"代客解引用禁令"的既有边界），交出 `ConnT&`；具体类
// 拿引用零判空零解引用（引用即非空担保，保活由 run 栈的 h 覆盖整个同步 loop 期）。
// connBreak/connSend 仍收 shared_ptr 并判空——**语义上真能为空**（任意线程、任意时刻可
// 调，未连接即空）。四原语形制不齐恰是语义诚实：能否为空由语义定，不由整齐定。
//
// ── 门铃协议（四十六修正案 + 修二定形，全站私有自包）────
// stop 放票 / run 环头零超时验票（堵建连窗口）/ run 间隙 tryAcquire(1,1000)（可叫醒
// 睡眠）/ stop 尾闾清票（自放自清——放票的只有 stop 自己 [四十五修正案后 connBreak
// 不放票]，wait 返回即线程已死无并发验票，票账离开 stop 恒为零，起跑前无票可清）。
// "放一个 stopGate_ 在 protected 域下，人家就会乖乖用了？"[用户]——协议靠结构不靠约定。
//
// ── 连接生命周期（既有定案照旧）────
//   · **对象生灭 ≠ 连接生灭**——连接资源是可再生内部资源（connOpen 建 / 断线重建）；
//   · **句柄即状态**（三十三续）——资源句柄 shared_ptr，**拆解知识唯一住删除器**
//     （四十五续 + 修正案定形：单资源直入 shared_ptr [pcap_t 注入 &pcap_close]；多件
//     连接级状态与资源**同生共死**则聚合纯数据小类、拆解住注入删除器不住析构
//     [SerialConn{port, break_} 注入 SerialConn::close；修二升格 pcap 形制 C 门面]；
//     自家类型默认删除器即拆解 [SleepConn]），atomic<weak_ptr<ConnT>> 观测，**强引用
//     唯一住 run 栈**（连接寿命 = 栈变量作用域）。promote 保活 [任意线程]：未连接
//     promote 空 = 拒发/no-op（**promote 归用点**——四十六修五 doSend 皮删：一行 promote
//     样板不值一层皮，send/dispatch_ 两个用点各自 `conn_.load().lock()` 现取）；断线
//     下架次序 = 先 store({}) 降观测再 reset 放强引用（在飞 promote 者续命至用毕）。
//     连接真值 = 句柄在架（isOpen = weak 非过期判）；"新连接新句柄对象"使 open 复位点
//     纪律结构性消亡；
//   · 环形定案（展开法论证不变）：周期相位恒序 [L? → W → C?]，停机门铃票务/交叉互补/
//     可叫醒间隙全套照旧（stop = release 票 + 促断，两序必中其一）。
//
// ── 两层连接分离 ────
// 协议栈连接（本文件）/ Device 运行是两个独立状态。断线重连是本层内政（**对上透明**
// ——Device 状态不动，数据断流由设备层看门狗超时兜底取消）。
//
// ── NVI 纪律 ────
// 两族六口全私有虚。connOpen 失败**自清已结构化**（四十五续）：句柄一到手即交删除器
// 接管——失败路径 return 空即自清（返回空前资源必已释放；手拷贝拆解代码禁绝，run 环形
// 不替失败的 connOpen 收拾）。
//
// ── 析构纪律 ────
// 具体类析构必须 `stop()`（对象完整期 join——dispatch_ 闭包裹 this 且调纯虚 onRX，join
// 前对象必须完整否则 purecall；join 后残余 queued 信号随 QObject 析构自清）。
// ============================================================
template <typename ParamT, typename ConnT>
class Handle : public QThread
{
public:
    using ParamType = ParamT;
    using ConnType = ConnT;
    Q_DISABLE_COPY(Handle)

    // 构造公开（本类抽象性由纯虚担保，不靠域拦——**继承构造函数的可访问性取决于基类中
    // 的访问级**，具体类 using 继承本签名 [P0136]）：statusBar = 连接过程消息出口
    // （showMessage 为信号，跨线程安全）；onData = 上层（Device）传入的上抛出口
    // （Decode 动作的唯一消费点）。联动接线不在此（四十六修三属地化——需要联动的具体类
    // 自连自家信号，本层不知具体类型无从取 PMF）。
    Handle(const AppStatusBar &statusBar, DataCallback onData)
        : statusBar_(statusBar), onData_(std::move(onData))
    {
    }

    // [主] 连接/重连启动：参数变了 → 拆掉旧连接（stop——票账自清见其注，起跑前无票可清）
    // 再重启；线程跑动期（含重连间隙）再点 = no-op（门卫：params_ 归 worker 独占读，
    // 主线程不得写——用户稍后再点即可）。返回"参数是否被收下"（门卫拒收 = false——
    // 调用方的诚实反馈）。
    bool start(const ParamType &params)
    {
        if (isOpen() && params_ != params)
            stop();
        if (isRunning())
            return false;
        params_ = params; // 门卫已过：线程未跑，写安全（线程模型见成员注）
        QThread::start();
        return true;
    }

    // [主] 断开：停机票（叫醒重连间隙的可叫醒睡眠）+ 促断（promote 原物转交打断 loop
    // ——判空归原语：空 = 未连接 no-op）+ join + **尾闾清票**（四十六修二：放票的只有
    // 本函数，线程已死无并发验票——自放自清，票账离开本函数恒为零）。幂等。
    void stop()
    {
        stopGate_.release();
        connBreak(conn_.load().lock());
        wait();
        stopGate_.tryAcquire(stopGate_.available());
    }

    // [任意线程] 连接真值 = 句柄在架（run 环形上下架；weak 过期即断——与 Device 的
    // onPreLock 同构"数据在架即状态"；本口即协议层激活真值）。
    [[nodiscard]] bool isOpen() const { return !conn_.load().expired(); }

    // [主] TX 口（四口之 send——基类主持裁决动作 [四十一续修正案二 TX 裁决器]，政策裁决
    // 归派生类 onTX）：Encode = 信封成品经 connSend 下行（返回实发结果——promote 归用
    // 点 [修五 doSend 皮删]）；Drop = 拒发，返回 ok 位（false 报败 / true 申告性吞帧）。
    // ok 位先决——false 一票否决。
    // （QList 逐帧皮已上移 Device 层 [三十九续]——连发语义只在顶层立口，本层单帧即全部。）
    bool send(const QByteArray &payload) const
    {
        const TXRuling r = onTX(payload);
        switch (r.act)
        {
        case TXRuling::Drop:
            return r.ok;
        case TXRuling::Encode:
            return r.ok && connSend(conn_.load().lock(), r.payload);
        }
        return false;
    }

protected:
    // 析构纪律：QThread 析构前必须 join，但基类析构期虚函数已退化——**stop() 由具体类
    // 的析构调**（对象完整期）；此处 wait 只是兜底（已停则瞬回）。
    ~Handle() override { wait(); }

    // [worker 发射语境] 连接态**虚信号**（三十五续范式三次复辟——"模板信号早就有解决
    // 办法：虚派发"[用户]）：本层纯虚声明发射点，具体类 `signals: void
    // connectionChanged(bool) override;` 交 moc 兑现发射体——run 虚派发即发射
    // （AutoConnection 对主线程接收方自动 queued）。重连成功/断开都如实上报；首连失败
    // **不发**（用户裁"不是很有用"——状态栏消息足矣）。bool-only：参数不随信号走
    // （政策取材直读 params_，UI 装饰取自家表单现值）。消费者 = UI 装饰（Dock 直连具体
    // 类 PMF）+ 属地联动（Pcap 自连种子初始化槽；Serial/Sleep 零联动零接线）。
    virtual void connectionChanged(bool connected) = 0;

    // [主写（仅线程未跑时，start 门卫）/ 跑动期任意线程只读] 连接参数——protected 供
    // 具体类政策直读（四十三续合并红利）。**线程安全模型（四十四续注记）**：
    // 写者唯一 = start [主]，且门卫保证**改动期间 worker 线程没有启动**——worker 存续
    // 期间本成员必不被写，worker 读零竞态（裁决取材 [如 ARP 应答身份 hostMAC] 直读零
    // 投递——原 invokeMethod 阻塞查询税与其环等死锁窗口一并消亡）。**怪象自知：主线程
    // 创建的变量，worker 反而是安全侧**——主线程自己读（onTX 组包）有"读到断连期语义
    // 无效值 / 读毕被 start 改写"的理论窗口；现状无害靠推理不靠机制：主线程读毕紧接
    // 发送是同线程紧密操作，start 无从插队改写并抢先起线程换句柄，且未连接时 connSend
    // 判空拒发兜底。**挂账：该安全性未体现在机制上——后续机制性消灭 [用户令 2026-07-15]**。
    // 断连期判 isOpen 而不清成员（判而不清 [用户案 a]：读口无写者纯读安全，run 尾闾清空
    // 反而制造写读竞态）。学习类活值**不写回本成员**（原件不漂移——重连判据用原件；
    // 活值是派生类属地成员，联动时种子初始化）。
    ParamT params_;

    const AppStatusBar &statusBar_; // 连接过程消息出口

private:
    // [worker] 连接的建/毁全在本函数（环形定案——L 门 = 栈上强引用 h，连接寿命即变量
    // 作用域）。首连是序幕折不进环（失败出口无"断开"尾、**不发信号**）；重连成功如实
    // 发 true（对上透明 ≠ 对 UI 隐瞒）。上架先于发射（联动/装饰槽激活时 isOpen 必真）；
    // 下架先于放引用（观测一致，删除器随最后引用走）。发射 = connectionChanged 虚派发
    // （moc 兑现体在具体类）。
    // **connLoop 两实参皆本函数亲手备好**（四十六修四/修五）：`*h` = L 门刚判过的解引用
    // （持有者自己解自己的引用，栈上 h 保活覆盖整个同步 loop 期）；dispatch_ = 字节入口
    // 闭包本体（塞到 connLoop 手里，不靠它自觉去调什么口）。
    void run() final
    {
        auto h = connOpen(params_); // 强引用唯一持有者（拆解知识在删除器里，随 connOpen 而来）
        if (!h)
        {
            statusBar_.showMessage("设备连接失败");
            return;
        }
        conn_.store(h);
        connectionChanged(true); // 虚派发即发射
        statusBar_.showMessage("设备连接成功");

        for (int i = 1;; ++i)
        {
            if (h) // L 门：这轮有无连接可跑（无 = 上轮重建失败，直接再等再连）
            {
                // 零超时验票（上架已先于验票）：与 stop 的"放票 → 促断"交叉互补，悬死
                // 不可能（详见 stopGate_ 注释）。
                if (stopGate_.tryAcquire())
                    break;
                const bool clean = connLoop(*h, dispatch_);
                conn_.store({}); // 先下架（isOpen/send/stop 即刻见断）……
                h.reset();       // ……再放强引用：删除器拆资源（在飞 promote 者续命至用毕）
                if (clean)
                    break;
            }
            statusBar_.showMessage(QString("设备连接断开，1 秒后尝试第 %1 次重连").arg(i));
            if (stopGate_.tryAcquire(1, 1000)) // 可叫醒的重连间隙：被提前叫醒 = 停机票 → 收尾
                break;
            if ((h = connOpen(params_))) // 环尾重建：失败不弃——下轮 L 门跳过，再等再试
            {
                conn_.store(h);
                connectionChanged(true);
            }
        }
        conn_.store({}); // 幂等（clean/断线路径已下架；验票 break 路径句柄仍在，在此收口）
        h.reset();
        statusBar_.showMessage("设备连接断开");
        connectionChanged(false);
    }

    // ══ 句柄控制层（conn 前缀四口，私有纯虚——具体类的机制实现面：与 C 库句柄打交道，
    //    不懂协议）══
    // **句柄形参形制按语义分**[四十六修四]：connLoop 收引用（连接期内必非空——类型即
    // 担保）、connBreak/connSend 收 promote 原物（任意时刻可调，语义上真能为空——判空/
    // 取裸指针全归使用端，本层零代劳，值传份额即保活）。
    //
    // 真连接：产句柄（**拆解知识唯一住删除器** [四十五续]——单资源直入 shared_ptr，
    // 连接级状态与资源同生共死则聚合纯数据小类 [修正案]；新连接新对象，连接级状态随
    // 旧句柄湮灭，无复位纪律）。失败**自清已结构化**：句柄一到手即交删除器接管，失败
    // 路径 return 空即自清。[worker]
    [[nodiscard]] virtual std::shared_ptr<ConnT> connOpen(const ParamT &params) = 0;
    // 阻塞收循环：**两实参皆 run 备好**——conn = 非空连接（引用即担保，保活由 run 栈
    // 覆盖本调用全程）、sink = 字节出口（收到字节即调，不必知道下游是谁；C 回调族把
    // &sink 装进 user 指针即可——静态回调与对象解耦）。返回 true = 促断退出（clean，
    // 不重连）、false = I/O 错（断线，走重连）。[worker]
    [[nodiscard]] virtual bool connLoop(ConnT &conn, DataCallback sink) = 0;
    // 打断 connLoop（判空归此——空 = 未连接 no-op；打给未跑的句柄须安全）。[任意线程]
    virtual void connBreak(std::shared_ptr<ConnT> h) const = 0;
    // 原始发送（判空归此——空 = 未连接，喊话 + 返 false；与 connLoop 的并发安全由具体
    // 协议自证）。四十六修五改名（sendRaw→connSend：Raw 后缀退休——它当初只为避开与
    // 公共 send 的同名遮蔽 [四十三续]，conn 前缀后不同名，理由消失）。[任意线程]
    [[nodiscard]] virtual bool connSend(std::shared_ptr<ConnT> h, const QByteArray &data) const = 0;

    // ══ 协议决策层（RX/TX 两口，私有纯虚——具体类的政策实现面：懂协议，不碰句柄；
    //    裁决归派生类、动作归本层 [四十一续]。原三裁决之联动纯虚随属地化消亡 [修三]）══
    // [worker] RX 裁决口（四十六修五 onSink→onRX——与 RXRuling 对仗，方向感强于 Sink；
    // Device 官邸层后来同采 onRX，两层对称分属两链不冲突）：甄别/成帧/取材/组帧等协议
    // 知识全在裁决体内，产物与定性经 RXRuling
    // 交回。取材直读本对象 params_（运行期零写多读，任意线程读安全）；主线程属地活值
    // （Pcap deviceMAC_）仍只可投递写。
    [[nodiscard]] virtual RXRuling onRX(const QByteArray &raw) = 0;
    // [主] TX 裁决口（对称 onRX；四十六修五 onSend→onTX——与 TXRuling 对仗，且避开与
    // 公共 send 撞词）：取材（params_ / 属地活值直读——send 调用面全 [主]）、组包/上
    // 信封，产物与定性经 TXRuling 交回——Pcap 组 UDP 全信封、Serial 上 Pelco-D 信封、
    // Sleep 直通（无线协议的"处理"即申告 Encode 原样）。
    [[nodiscard]] virtual TXRuling onTX(const QByteArray &payload) const = 0;

    // [worker] 裁决派发**闭包本体**（四十六修五："dispatch 自己就写成 lambda，避免被
    // lambda 包装，变成薄转发"[用户]——原"私有成员函数 + run 里裹一层 lambda"是两层皮；
    // 成员闭包对仗 DeviceCore::onData_ 判例：定义点在类内，体内直达私有成员与纯虚）。
    // run 直接把它交给 connLoop 当 sink——具体类零触达。每进料恰一裁决（"目前可以认
    // 只有单包需要发送"[用户]）：
    //   · Decode：产物同步上抛（视图安全——寿命 = 本递交链，下游落账即深拷）；
    //   · Reject：回发帧投递主线程发送（"让主线程投递 Send 事件——动作标准很多"[用户]：
    //     发送调用面统一在主线程语境；载荷自持纪律 = TX 帧构造即报文，值捕即隐式共享
    //     保活；promote 归用点——修五 doSend 皮删）；
    //   · Drop：无动作；
    //   · exit：动作毕投递主线程 stop()（断连——worker 不能自 join）。
    const DataCallback dispatch_ = [this](const QByteArray &raw)
    {
        const RXRuling r = onRX(raw);
        switch (r.act)
        {
        case RXRuling::Decode:
            onData_(r.payload);
            break;
        case RXRuling::Reject:
            QMetaObject::invokeMethod(this, [this, payload = r.payload]
                                      { connSend(conn_.load().lock(), payload); });
            break;
        case RXRuling::Drop:
            break;
        }
        if (r.exit)
            QMetaObject::invokeMethod(this, [this]
                                      { stop(); });
    };

    // [worker 内调，ctor 定] 上抛出口（Device 传入）：Decode 动作的唯一消费点——上抛
    // 动作收归本层，派生类零触达。
    const DataCallback onData_;

    // [主 release / worker tryAcquire；**私有**] 停机门铃：**全协议四站自包**（stop 放票 /
    // run 环头零超时验票 [堵建连窗口] / run 间隙 tryAcquire(1,1000) [可叫醒睡眠，返回值
    // 即停机判据] / stop 尾闾清票 [自放自清]）——"放一个 stopGate_ 在 protected 域下，
    // 人家就会乖乖用了？"[用户]：协议靠结构不靠约定，producer 与 consumer 全收本类后
    // 降私有。QSemaphore 空放安全（无人等待票即入账不丢失——计数器即防丢失机制）。
    mutable QSemaphore stopGate_;

    // [worker 上下架 / 任意线程 promote] 连接句柄观测口（weak 不延寿——状态即句柄寿命
    // 本身，不设两份账；强引用唯一在 run 栈。带型直达——void 抹平随非模板基类死）。
    std::atomic<std::weak_ptr<ConnT>> conn_;
};
