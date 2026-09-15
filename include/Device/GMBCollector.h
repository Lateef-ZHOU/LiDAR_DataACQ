#pragma once
#include <optional>
#include "Algorithm/SO3.h"             // PanTiltModel（实测 / 命令位形）
#include "Device/DeviceBase/RunBase.h" // Collector 契约基类

// ============================================================
// GMBCollector.h — **云台族的收集器契约**：族里每只斗都答得出"这一刻实测到哪儿了"。
//
// **族切在两处，这是收集器那一侧**（另一侧是 GMBDevice.h 的官邸族）：建造术与族级常识归官邸，
// **产物形制归收集器**。编排层对云台唯一要取的材就是实测作动量——采完一帧之后，那一帧究竟指
// 向世界的哪个方向，答案在云台的斗里，不在采集卡的斗里。从前那份朝向经采集卡的 AcqMeta 传，
// 是错层（也正是 ProfilePhase 一族被摘掉的病根）；如今协程握着两只斗，各取各的。
//
// **为什么单独一个文件而不是并进 GMBDevice.h**：两个 *RunSide.h 要继承本类，而它们是**叶子**
// （对下只依赖 RunBase / SO3 / Qt，这是五十一裁立的分家纪律）。GMBDevice.h 拖着 DeviceBase.h
// 与整条设备栈，并进去就把叶子压塌了。本文件只拉 RunBase + SO3，两边都轻。
//
// **采集卡族没有对称的一份**：那侧的产物（一帧谱）由官邸自己消费，编排层只判成败、不取材，
// 立一个空基类没有意义。两族形制不对称是消费拓扑使然，不是漏写（见 DAQDevice.h 头注）。
// ============================================================
class GMBCollector : public Collector
{
public:
    // 本次尝试的**实测位形**：一台摆到实测角的 `PanTiltModel`。判齐之后由编排层读出，交给族基
    // `worldOf(位形)` 换成世界朝向，喂给风廓线反演。**它是云台系，不是世界角**——换算要安装标定，
    // 而那是设备的属性，斗不知道。
    // **空 = 没有可信的实测**：还没收到过有效上报，或实测出了位形范围（俯仰越过 ±180°）。
    // 从前没收到过就交一对 0，那是占位冒充读数；改成 optional 后这层谎话没了。
    //
    // **交 `PanTiltModel` 而不是按轴序对位的一袋 double**（2026-09-13 用户裁定）：本族只有双轴
    // pan-tilt 云台，"任意轴数"是一个还没遇到的假设——理由全文见 GMBDevice 的类注。
    [[nodiscard]] virtual std::optional<PanTiltModel> measured() const = 0;

    // 本次 run **被命令去的**位形（云台系）。与 measured 成对：一个是要去哪，一个是此刻在哪，
    // 同一个类型。
    // **空 = 本次 run 没有单一目标**——扇扫在两角之间来回、循环一直转圈、方向键连动只给速度，
    // 这三档谈不上"目标位形"。用载荷自己的空态表达，不另设一份 bool（结局即载荷）。
    // 编排层报"云台前往哪"时读它：经 `collectorFor` 造出来的斗恒是定位档，故那一路拿到的必然非空。
    // **collectorFor 的反方向**（收集器 → 命令位形；2026-09-16 由 commanded 改名）：造斗在设备上，读回在斗上。
    [[nodiscard]] virtual std::optional<PanTiltModel> target() const = 0;

    // 造一只同参数的新斗（换斗即重试）。**const，故证明性地只读指示区**，造出来的收集区必然
    // 干净；直接返份额，就地 make_shared 一次成型，中间不经任何拷贝或移动（四扇门全封）。
    // **返族基份额**：机制层 `Device<HandleT, GMBCollector>` 只认到族为止，不必知道型号。
    [[nodiscard]] virtual std::shared_ptr<GMBCollector> makeSelf() const = 0;

protected:
    GMBCollector() = default;
    // 非虚 + protected：与 Collector 同判例——销毁恒经控制块记下的具体删除器，从不经本类指针
    // delete；protected 顺带把裸删门封死。
    ~GMBCollector() = default;

    // 门随 Collector：四扇全封——斗从出生就住堆上，只以份额示人（全文见 RunBase.h::Collector
    // 的封门注）。本层显式再写一遍是为了**说话算数**：特殊成员逐类判，光看基类看不出本层的态。
    GMBCollector(const GMBCollector &) = delete;
    GMBCollector &operator=(const GMBCollector &) = delete;
    GMBCollector(GMBCollector &&) = delete;
    GMBCollector &operator=(GMBCollector &&) = delete;
};

// ── GMBCollectorLike：**云台族的收集器钉扣**，GMBDevice 的模板口用它而非通用 CollectorLike。
//    钉的是一件编译器本来就该查、却一直没查的事：**这只斗得是云台族的斗**。
//    漏钉的后果全在运行期：装错族的斗到不了它该去的地方，风廓线少一束朝向。族基这个标签的
//    意义正在于让这类错当场编不过
//    （同 DAQCollector.h 头注说的"传反当场编不过"），而钉扣是它在模板口那一侧的落实。
//    （2026-09-09 补：从前两个族层都只钉 CollectorLike，今天四只收集器写得对，靠的是写对，
//    不是靠拦住。）
//    **不再合取 CollectorLike**（2026-09-12）：那一条钉的是"makeSelf 返自身型"，而 makeSelf 已
//    升为族基虚口、统一返族基份额，具体收集器遂天然不满足它。两个钉扣的适用面本就不同——
//    CollectorLike 钉的是 `Device` 的模板实参（如今是族基），本钉扣钉的是型号侧那只斗。
template <typename C>
concept GMBCollectorLike = std::derived_from<C, GMBCollector>;
