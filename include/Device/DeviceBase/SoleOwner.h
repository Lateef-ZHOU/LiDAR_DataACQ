#pragma once
#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>

// ============================================================
// SoleOwner<T> — **独持强份额，只交弱观测**：把"常态下恰一个持有者"从约定升成类型。
//
// **它限制共享，不禁止共享。** 强份额不得拷贝、不得赋值、不得搬家（四门全封），对外只交
// `weak_ptr`；观测方要用时 `lock()` promote 一份**临时**共持，用完即还。于是"多人同时强持"
// 这件事只在一次调用的栈上存在，不会静悄悄地长期存在。
//
// **为什么值得立一个类型**：这条不变量是**承重**的——若哪天有人顺手写下 `auto keep = p_;`，
// 被观测物就会活过它的宿主，迟到的观测者 promote 成功、对着一个没人再读的对象干活（等待器
// 侧的"孤儿账本"正是这个形状，2026-09-09 刚删掉）。从前拦住它的只有 `const` 成员（焊死改
// 指向）加一句注释；`const` 拦不住拷贝，注释谁都能绕过。
//
// **它拦不住的那一半（别高估）**：`weak()` 交出去之后，谁把 `lock()` 的结果攒着不放，类型管
// 不了。今天诸观测点 promote 出来的份额都活不过自己那一段函数体，靠的仍是约定。本类把两条
// 承重约定里的**一条**变成机制，不是全部。
//
// **不给 `get()`**：那等于开一道让裸指针跑出去的门。`operator->` / `operator*` 已足够，且都
// 不产生新的份额。
//
// **适用判据（2026-09-11 全栈盘查所得）**：四处弱观测里只有两处是本类的形状——
//   · ✅ `AwaiterBase::cell_`、`RunAwaiter::orders_`：强份额是 const 成员、从不外流；
//   · ❌ `DeviceCoro::promise_type::lock_`：要 `reset()`（放锁 = 令牌自杀），且 `~DeviceCoro`
//        **故意拷一份强份额出来**持过整调（否则促发路会在自己体内把自己析构）。那不是独持，
//        是**有协议的共持**；
//   · ❌ `Handle::conn_`：强持方是 `run()` 里的栈局部量（寿命即作用域，本就是结构性的），且
//        `connLoop` / `onRX` 按值收强份额是代客解引用禁令定的形制。
// 套用前先问这两句：强份额是不是只住一处？那一处要不要 reset 或往外发强拷贝？
// ============================================================
template <typename T>
class SoleOwner
{
public:
    // 就地造被观测物（实参一路转发给 T 的构造函数）。
    // **requires 子句是防劫持**：变参构造对 `SoleOwner &`（非 const 左值）本是精确匹配，会
    // 抢在已 delete 的拷贝构造之前被选中，报出一段与"拷贝被禁"毫不相干的错。排掉本类型之后，
    // `SoleOwner<T> b(a);` 老老实实落在拷贝构造上，编译器直说"引用了已删除的函数"。
    template <typename... Args>
        requires(sizeof...(Args) != 1
                 || !(std::same_as<std::remove_cvref_t<Args>, SoleOwner> && ...))
    explicit SoleOwner(Args &&...args) : p_(std::make_shared<T>(std::forward<Args>(args)...))
    {
    }

    // 四门全封：强份额既不外流也不搬家。**这是本类存在的全部理由**，不是顺手加的纪律。
    SoleOwner(const SoleOwner &) = delete;
    SoleOwner &operator=(const SoleOwner &) = delete;
    SoleOwner(SoleOwner &&) = delete;
    SoleOwner &operator=(SoleOwner &&) = delete;

    // 直取被观测物。**不产生新份额**，故不破坏独持；本身 const 是因为"换不换指向"与"改不改
    // 指向物"是两件事——前者已由四门封死，后者归宿主自己决定。
    [[nodiscard]] T &operator*() const noexcept { return *p_; }
    [[nodiscard]] T *operator->() const noexcept { return p_.get(); }

    // 交出弱观测：这是**唯一**的对外通路。拿到的一方只能 promote 出临时共持。
    [[nodiscard]] std::weak_ptr<T> weak() const noexcept { return p_; }

private:
    // 强份额只此一份，且出不去——`const` 焊死改指向，四门封死外流，两者缺一不可。
    const std::shared_ptr<T> p_;
};
