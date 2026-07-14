#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

// ============================================================
// Ruling.h — 响应器裁决词汇（Device / Handle 两站点共用；2026-07-14 用户裁"统一 Device 与
// Handle 的裁决模式"——Collector 与 Processer 职责同构：**响应器**，对到来数据裁决去向，
// 拒绝主动发指令——主动知识（启动/停机命令、看门狗）整体上交协程层 RunAwaiter）
//
// 形态定案：**四字段无枚举**——Access / ByPass / Reject / Drop 四分类是字段组合的自然特例
// （单字段不立表：枚举是组合的冗余标签，留注释当词汇即可）：
//   · Access = up 携改造后数据；ByPass = up 携原数据（机制同一，区别只在内容新旧）；
//   · Reject / Drop = up 空（RX 面两者已无别——ok 通道经用户裁"RX 无消费者"删除；
//     TX 面靠 ok 区分：Reject=false 拒发、Drop=true 假装成功）。
//   · up 用列表天然吸收 1 进 0..N 出（Serial 一 chunk 解多帧），无逐项动作标记——旧 Verdict
//     "打包意图 → 站点拆包分发"的死因（动作词汇表）不复辟：字段即语义，站点零 switch。
//
// TX / RX 分型（用户裁）：RX 无 ok（sink 返回链无消费者——无消费者不提前开口）；TX 无
// exit / up（TX 裁决在主线程，主线程无法向 worker 投递——上抛与退出都是 worker 侧动作）。
//
// 裁决器与宿主的分工：器只出裁决（纯对象：数据进、裁决出，零回调零权限——原出口注入
// 机制整体退役），动作全由宿主站点执行：
//   · up   → 宿主上抛（HandleBase::run sink 站点 → onData_；Device 站点=语义层终点，无
//            更上层出口——up 恒空约定，接线留待有消费者）；
//   · down → 宿主下发。**两站点的 down 差一层**：Handle 器出品已是完整线上帧（组包/信封
//            是它的本职）→ rawSend 原语直发；Device 器（Collector）出品是词汇 payload →
//            handle_.send 走 TX 裁决组包上线。
//   · exit → 宿主退出（Device = 本次采集完成收割 finishRun；Handle = 断开连接 breakLoop）。
// ============================================================

// RX 裁决（sink 方向）：[worker] 站点消费。
class RxRuling
{
public:
    QList<QByteArray> up;   // 上抛数据（0..N；空 = Reject/Drop——吸收或丢弃）
    QList<QByteArray> down; // 应答数据（0..N；响应式下发，非主动指令——如 ARP 被问作答）
    bool exit = false;      // 裁决退出（Device=采集完成 / Handle=断开连接）
};

// TX 裁决（send 方向）：[主] 站点消费。
class TxRuling
{
public:
    QList<QByteArray> down; // 组包/信封后的下发数据（0..N；空 + ok = Drop 假装成功）
    bool ok = false;        // 放行位（false = Reject 拒发；默认拒发 fail-safe）
    QString message;        // 拒发理由（非空时宿主上状态栏；机制层不消费内容）
};
