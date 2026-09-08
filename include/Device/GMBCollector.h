#pragma once
#include "Algorithm/SO3.h"             // Actuation（作动量）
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
    // 本次尝试的**实测作动量**（[0]=水平角 [1]=俯仰角）。判齐之后由编排层取，
    // 经站点标定换算成世界朝向，喂给风廓线反演。
    // 交付上行的是 `shared_ptr<const Collector>`，使用端 `dynamic_pointer_cast<const GMBCollector>`
    // 一次即得——**转型降到族级**，加多少个云台型号都不必再改编排层。
    [[nodiscard]] virtual Actuation measured() const = 0;

protected:
    GMBCollector() = default;
    // 非虚 + protected：与 Collector 同判例——销毁恒经控制块记下的具体删除器，从不经本类指针
    // delete；protected 顺带把裸删门封死。
    ~GMBCollector() = default;
};
