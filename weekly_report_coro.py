# -*- coding: utf-8 -*-
from pptx import Presentation
from pptx.util import Inches, Pt, Emu
from pptx.dml.color import RGBColor
from pptx.enum.shapes import MSO_SHAPE, MSO_CONNECTOR
from pptx.enum.text import PP_ALIGN, MSO_ANCHOR
from pptx.oxml.ns import qn

# ====== Ocean Gradient palette ======
DEEP   = RGBColor(0x06, 0x5A, 0x82)
TEAL   = RGBColor(0x1C, 0x72, 0x93)
NIGHT  = RGBColor(0x21, 0x29, 0x5C)
INK    = RGBColor(0x0F, 0x17, 0x2A)
MUTED  = RGBColor(0x64, 0x74, 0x8B)
BG     = RGBColor(0xF6, 0xF8, 0xFB)
CARD   = RGBColor(0xFF, 0xFF, 0xFF)
ACCENT = RGBColor(0xE6, 0xB3, 0x1E)
RED    = RGBColor(0xB4, 0x2C, 0x2C)
GREEN  = RGBColor(0x1F, 0x8A, 0x4C)
LINE   = RGBColor(0xCB, 0xD5, 0xE1)

HEAD_FONT = "Microsoft YaHei"
BODY_FONT = "Microsoft YaHei"
MONO_FONT = "Consolas"

prs = Presentation()
prs.slide_width  = Inches(13.333)
prs.slide_height = Inches(7.5)
blank = prs.slide_layouts[6]


def add_rect(slide, x, y, w, h, fill, line=None):
    shp = slide.shapes.add_shape(MSO_SHAPE.RECTANGLE, x, y, w, h)
    shp.fill.solid(); shp.fill.fore_color.rgb = fill
    if line is None:
        shp.line.fill.background()
    else:
        shp.line.color.rgb = line; shp.line.width = Pt(0.75)
    shp.shadow.inherit = False
    return shp


def add_text(slide, x, y, w, h, text, *, size=14, bold=False, color=INK,
             font=BODY_FONT, align=PP_ALIGN.LEFT, anchor=MSO_ANCHOR.TOP,
             margin=Inches(0.05)):
    tb = slide.shapes.add_textbox(x, y, w, h)
    tf = tb.text_frame
    tf.word_wrap = True
    tf.margin_left = tf.margin_right = margin
    tf.margin_top = tf.margin_bottom = Inches(0.02)
    tf.vertical_anchor = anchor
    lines = text if isinstance(text, list) else [text]
    for i, ln in enumerate(lines):
        p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
        p.alignment = align
        runs = ln if isinstance(ln, list) else [ln]
        for r in runs:
            if isinstance(r, tuple):
                t, opts = r
                run = p.add_run(); run.text = t
                run.font.name = opts.get("font", font)
                run.font.size = Pt(opts.get("size", size))
                run.font.bold = opts.get("bold", bold)
                run.font.color.rgb = opts.get("color", color)
            else:
                run = p.add_run(); run.text = r
                run.font.name = font; run.font.size = Pt(size)
                run.font.bold = bold; run.font.color.rgb = color
    return tb


def page_header(slide, title, subtitle, page_idx, page_total):
    add_rect(slide, 0, 0, prs.slide_width, Inches(1.15), NIGHT)
    add_rect(slide, Inches(0.5), Inches(0.28), Inches(0.08), Inches(0.7), ACCENT)
    add_text(slide, Inches(0.7), Inches(0.22), Inches(11), Inches(0.55),
             title, size=26, bold=True, color=RGBColor(0xFF, 0xFF, 0xFF), font=HEAD_FONT)
    add_text(slide, Inches(0.7), Inches(0.72), Inches(11.5), Inches(0.32),
             subtitle, size=12, color=RGBColor(0xCB, 0xDC, 0xFC))
    add_text(slide, Inches(11.8), Inches(0.42), Inches(1.2), Inches(0.4),
             f"{page_idx} / {page_total}", size=12,
             color=RGBColor(0xCB, 0xDC, 0xFC), align=PP_ALIGN.RIGHT)
    add_rect(slide, Inches(0.5), Inches(7.15), Inches(12.33), Emu(6350), LINE)
    add_text(slide, Inches(0.5), Inches(7.2), Inches(8), Inches(0.3),
             "LiDAR_DataACQ · 协程化重构周报", size=10, color=MUTED)
    add_text(slide, Inches(10.8), Inches(7.2), Inches(2), Inches(0.3),
             "2026-06-09", size=10, color=MUTED, align=PP_ALIGN.RIGHT)


def section_card(slide, x, y, w, h, accent, title):
    add_rect(slide, x, y, w, h, CARD, line=LINE)
    add_rect(slide, x, y, Inches(0.08), h, accent)
    add_text(slide, x + Inches(0.3), y + Inches(0.13), w - Inches(0.4), Inches(0.42),
             title, size=17, bold=True, color=accent, font=HEAD_FONT)


# ====================================================================
# Slide 1 — 协程返回链路：Task ⇄ 等待器自动登记
# ====================================================================
s1 = prs.slides.add_slide(blank)
s1.background.fill.solid(); s1.background.fill.fore_color.rgb = BG
page_header(s1, "协程返回链路：Task ⇄ 等待器自动登记",
            "删除 DeviceManager 整层 · DeviceLock 简化为单一令牌 · 结果点对点直达发起方，不经中转",
            1, 3)

CY = Inches(1.45)
CH = Inches(3.95)
LW = Inches(6.15)
LX = Inches(0.5)
RX = Inches(6.85)

# ── 左：等待器自动登记 / 注销 ──
section_card(s1, LX, CY, LW, CH, TEAL, "① 等待器自动登记 / 注销返回路径")
add_text(s1, LX + Inches(0.3), CY + Inches(0.62), LW - Inches(0.55), CH - Inches(0.7),
         [[("TaskAwaiter<DeviceT>", {"size":12.5,"bold":True,"color":TEAL,"font":MONO_FONT}),
           ("  —— 模板按设备类型实例化", {"size":11,"color":MUTED})],
          [(" ", {"size":4})],
          [("· 构造：", {"size":11.5,"bold":True,"color":INK}),
           ("task->registerDestination(this)", {"size":10.5,"color":DEEP,"font":MONO_FONT})],
          [("  把「结果该回哪」当场烤进 Task（闪现锚点）", {"size":11,"color":INK})],
          [("· 析构：", {"size":11.5,"bold":True,"color":INK}),
           ("task->unregisterDestination(this)", {"size":10.5,"color":DEEP,"font":MONO_FONT})],
          [("  作用域结束自动注销，不需手动清理", {"size":11,"color":INK})],
          [(" ", {"size":4})],
          [("RAII 闭环：", {"size":11.5,"bold":True,"color":TEAL})],
          [("协程帧持有 awaiter → 协程退出 → awaiter 析构 →", {"size":11,"color":INK})],
          [("锚点失效。迟到的结果（协程已走）撞上空 cb →", {"size":11,"color":INK})],
          [("deliverTo 静默丢弃，", {"size":11,"color":INK}),
           ("零悬垂、零误投", {"size":11,"bold":True,"color":GREEN})],
          [(" ", {"size":4})],
          [("await_suspend：", {"size":11.5,"bold":True,"color":INK}),
           ("dev.submitTask(task, lock)", {"size":10.5,"color":DEEP,"font":MONO_FONT})],
          [("  提交成功即挂起，失败即落到 resume 拿空", {"size":11,"color":INK})]],
         size=11)

# ── 右：架构迭代收敛 ──
section_card(s1, RX, CY, LW, CH, DEEP, "② 架构收敛：删整层 + 简化锁令牌")
add_text(s1, RX + Inches(0.3), CY + Inches(0.62), LW - Inches(0.55), CH - Inches(0.7),
         [[("删除", {"size":11.5,"bold":True,"color":RED}),
           (" 管两台设备的大 DeviceManager", {"size":11.5,"color":INK})],
          [("  tryLockPTZ / tryLockDAQ / releaseLockPTZ… 一堆", {"size":10.5,"color":MUTED})],
          [("  按设备复制的重复函数", {"size":10.5,"color":MUTED})],
          [(" ", {"size":4})],
          [("锁层下沉", {"size":11.5,"bold":True,"color":DEEP}),
           ("（用继承表达上下级）", {"size":10.5,"color":MUTED})],
          [("  DeviceBase ← DeviceManager<H,T> ← 具体设备", {"size":10.5,"color":DEEP,"font":MONO_FONT})],
          [("  每台设备只剩", {"size":11,"color":INK}),
           (" 一份 ", {"size":11,"bold":True,"color":GREEN}),
           ("tryLock/release/cancel/submit", {"size":10.5,"color":INK,"font":MONO_FONT})],
          [(" ", {"size":4})],
          [("简化 DeviceLock", {"size":11.5,"bold":True,"color":DEEP})],
          [("  DeviceLock<TaskT>（PTZLock/DAQLock 两型）", {"size":10.5,"color":MUTED,"font":MONO_FONT})],
          [("  → 单一 QObject + ", {"size":11,"color":INK}),
           ("deviceLost", {"size":10.5,"color":DEEP,"font":MONO_FONT}),
           (" 信号，纯身份令牌", {"size":11,"color":INK})],
          [(" ", {"size":4})],
          [("结果：", {"size":11.5,"bold":True,"color":INK}),
           ("Task 与等待器成「链接」关系，", {"size":11,"color":INK})],
          [("结果自动回传，", {"size":11,"color":INK}),
           ("不再经任何中转管理层", {"size":11,"bold":True,"color":DEEP})]],
         size=11)

# ── 底部：返回链路流程条 ──
BY = Inches(5.62)
BH = Inches(1.35)
add_rect(s1, Inches(0.5), BY, Inches(12.33), BH, NIGHT)
add_text(s1, Inches(0.7), BY + Inches(0.12), Inches(12), Inches(0.34),
         "返回链路 · 红警超时空采矿车模型（结果点对点闪回发起方）",
         size=13, bold=True, color=ACCENT, font=HEAD_FONT)
add_text(s1, Inches(0.7), BY + Inches(0.55), Inches(12), Inches(0.7),
         [[("设备完成 ", {"size":11.5,"color":RGBColor(0xFF,0xFF,0xFF)}),
           ("finishRun(result)", {"size":11,"color":RGBColor(0xCB,0xDC,0xFC),"font":MONO_FONT}),
           ("  →  ", {"size":12,"bold":True,"color":ACCENT}),
           ("Task.deliverTo(result)", {"size":11,"color":RGBColor(0xCB,0xDC,0xFC),"font":MONO_FONT}),
           ("  →  ", {"size":12,"bold":True,"color":ACCENT}),
           ("cb(user)", {"size":11,"color":RGBColor(0xCB,0xDC,0xFC),"font":MONO_FONT}),
           ("  →  ", {"size":12,"bold":True,"color":ACCENT}),
           ("awaiter.resume()", {"size":11,"color":RGBColor(0xCB,0xDC,0xFC),"font":MONO_FONT}),
           ("  →  ", {"size":12,"bold":True,"color":ACCENT}),
           ("协程恢复拿到结果", {"size":11.5,"bold":True,"color":RGBColor(0xFF,0xFF,0xFF)})]],
         size=11)


# ====================================================================
# Slide 2 — 协程生命周期：开始 / 完成 / 打断
# ====================================================================
s2 = prs.slides.add_slide(blank)
s2.background.fill.solid(); s2.background.fill.fore_color.rgb = BG
page_header(s2, "协程生命周期：开始 / 完成 / 打断",
            "打断不暴露清状态接口 —— 让设备走「采集完成」同一通道交付空结果，协程据结果自判去留",
            2, 3)

CY = Inches(1.45)
CH = Inches(3.95)

# ── 左：三段机制 ──
section_card(s2, LX, CY, LW, CH, GREEN, "三段机制 · 共用同一条「完成」出口")
add_text(s2, LX + Inches(0.3), CY + Inches(0.62), LW - Inches(0.55), CH - Inches(0.7),
         [[("开始 start", {"size":12,"bold":True,"color":GREEN,"font":HEAD_FONT})],
          [("  co_await TaskAwaiter → dev.submitTask →", {"size":10.5,"color":INK})],
          [("  startRun 启状态机，协程挂起等结果", {"size":10.5,"color":INK})],
          [(" ", {"size":5})],
          [("完成 complete", {"size":12,"bold":True,"color":GREEN,"font":HEAD_FONT})],
          [("  worker 收满数据 → ", {"size":10.5,"color":INK}),
           ("finishRun(result)", {"size":10,"color":DEEP,"font":MONO_FONT})],
          [("  → deliverTo → 协程恢复，result 非空", {"size":10.5,"color":INK})],
          [(" ", {"size":5})],
          [("打断 interrupt", {"size":12,"bold":True,"color":RED,"font":HEAD_FONT})],
          [("  手动 stop / 设备断联 → ", {"size":10.5,"color":INK}),
           ("finishRun(nullptr)", {"size":10,"color":RED,"font":MONO_FONT})],
          [("  → deliverTo(null) → 协程恢复，result 为空", {"size":10.5,"color":INK})],
          [(" ", {"size":6})],
          [("三者同一出口（finishRun），", {"size":11,"bold":True,"color":INK})],
          [("唯一区别：", {"size":11,"color":INK}),
           ("result 是否为空", {"size":11,"bold":True,"color":GREEN})]],
         size=10.5)

# ── 右：打断机制（重点） ──
section_card(s2, RX, CY, LW, CH, RED, "打断机制 —— 重点：模拟「采集完成」")
add_text(s2, RX + Inches(0.3), CY + Inches(0.62), LW - Inches(0.55), CH - Inches(0.7),
         [[("不走「暴露清除状态」的老路", {"size":11.5,"bold":True,"color":RED})],
          [("  外部直接 reset 状态机 → 易与 worker 抢状态、出竞态", {"size":10.5,"color":MUTED})],
          [(" ", {"size":5})],
          [("而是让设备「模拟完成一次采集」：", {"size":11.5,"bold":True,"color":INK})],
          [("  finishRun(nullptr) 走与正常完成", {"size":10.5,"color":INK}),
           ("完全相同", {"size":10.5,"bold":True,"color":RED}),
           ("的流程", {"size":10.5,"color":INK})],
          [("  · 停状态机  · 推硬件 Stop 帧  · deliverTo(null)", {"size":10.5,"color":INK})],
          [(" ", {"size":5})],
          [("协程在 await 点拿到 result，", {"size":11.5,"bold":True,"color":INK}),
           ("自行判断意图：", {"size":11.5,"bold":True,"color":INK})],
          [("  result 非空 → 正常，继续下一轮采集", {"size":10.5,"color":GREEN})],
          [("  result 为空 → 被打断，释放锁 + co_return", {"size":10.5,"color":RED})],
          [(" ", {"size":5})],
          [("一条通道，两种语义；", {"size":11,"bold":True,"color":RED}),
           ("协程是唯一的", {"size":11,"color":INK})],
          [("「意图解释者」，无需额外的取消信号轴", {"size":11,"color":INK})]],
         size=10.5)

# ── 底部：打断流程 + 复用提示 ──
BY = Inches(5.62)
BH = Inches(1.35)
add_rect(s2, Inches(0.5), BY, Inches(12.33), BH, NIGHT)
add_text(s2, Inches(0.7), BY + Inches(0.12), Inches(12), Inches(0.34),
         [[("打断流程  ", {"size":12,"bold":True,"color":ACCENT,"font":HEAD_FONT}),
           ("cancel(lock) / 设备断联", {"size":11,"bold":True,"color":RGBColor(0xFF,0xFF,0xFF)}),
           ("  →  ", {"size":12,"bold":True,"color":ACCENT}),
           ("finishRun(nullptr)", {"size":10.5,"color":RGBColor(0xCB,0xDC,0xFC),"font":MONO_FONT}),
           ("  →  deliverTo(null)  →  ", {"size":11,"color":RGBColor(0xCB,0xDC,0xFC)}),
           ("awaiter", {"size":10.5,"color":RGBColor(0xCB,0xDC,0xFC),"font":MONO_FONT}),
           ("  →  ", {"size":12,"bold":True,"color":ACCENT}),
           ("协程: if(!result){release; co_return;}", {"size":10.5,"color":RGBColor(0xFF,0xFF,0xFF),"font":MONO_FONT})]],
         size=11)
add_text(s2, Inches(0.7), BY + Inches(0.78), Inches(12), Inches(0.5),
         [[("同机制零改动复用：", {"size":11,"bold":True,"color":ACCENT}),
           ("SleepDevice（可取消的定时等待）也走这条通道——", {"size":10.5,"color":RGBColor(0xCB,0xDC,0xFC)}),
           ("QTimer 到点=「完成」，cancel=「空结果完成」，TaskAwaiter 不改一行即兼容", {"size":10.5,"color":RGBColor(0xCB,0xDC,0xFC)})]],
         size=10.5)

# ====================================================================
# Slide 3 — 当前模块全景：层次 · 职责 · 耦合
# ====================================================================
I = Inches
WHITE = RGBColor(0xFF, 0xFF, 0xFF)
LIGHT = RGBColor(0xCB, 0xDC, 0xFC)
DEVC = RGBColor(0x2B, 0x6C, 0xB2)   # 设备层蓝
HWC = RGBColor(0x3B, 0x46, 0x63)    # 硬件层岩灰
GOLD = RGBColor(0xB5, 0x86, 0x00)   # 契约金（深，作字色）
PANEL = RGBColor(0xEE, 0xF3, 0xF9)


def add_conn(slide, x1, y1, x2, y2, color=MUTED, width=1.25, arrow=True, dash=None):
    cn = slide.shapes.add_connector(MSO_CONNECTOR.STRAIGHT, I(x1), I(y1), I(x2), I(y2))
    cn.line.color.rgb = color
    cn.line.width = Pt(width)
    ln = cn.line._get_or_add_ln()
    if dash is not None:
        ln.append(ln.makeelement(qn('a:prstDash'), {'val': dash}))
    if arrow:
        ln.append(ln.makeelement(qn('a:tailEnd'), {'type': 'triangle', 'w': 'med', 'len': 'med'}))
    cn.shadow.inherit = False
    return cn


def node(slide, x, y, w, h, *, fill, title, sub="", tcolor=WHITE, scolor=LIGHT,
         accent=None, tsize=12, ssize=8.5, border=False):
    add_rect(slide, I(x), I(y), I(w), I(h), fill, line=(LINE if border else None))
    px = x + 0.14
    if accent:
        add_rect(slide, I(x), I(y), I(0.06), I(h), accent)
        px = x + 0.20
    add_text(slide, I(px), I(y + 0.05), I(w - (px - x) - 0.08), I(0.30),
             title, size=tsize, bold=True, color=tcolor, font=HEAD_FONT)
    if sub:
        add_text(slide, I(px), I(y + 0.05 + tsize / 52.0), I(w - (px - x) - 0.08), I(h - 0.36),
                 sub, size=ssize, color=scolor)


s3 = prs.slides.add_slide(blank)
s3.background.fill.solid(); s3.background.fill.fore_color.rgb = BG
page_header(s3, "当前模块全景：层次 · 职责 · 耦合",
            "谁负责什么 · 谁拥有谁 · 任务与结果如何在层间流动（主线程 / 独立 worker 线程）",
            3, 3)

# ── UI 层 ──
node(s3, 0.60, 1.30, 3.05, 0.60, fill=NIGHT, title="AppWindow",
     sub="UI 主窗口 · 按钮 → 启动协程 · 持有 store_ / runManager_")
node(s3, 6.45, 1.30, 3.05, 0.60, fill=CARD, border=True, accent=TEAL,
     title="绘图 Widgets", tcolor=TEAL, scolor=INK,
     sub="VTK3DBase · QCP2DBase · AppStatusBar（主线程）")

# ── 编排层 ──
node(s3, 0.60, 2.35, 5.55, 0.80, fill=DEEP, title="RUNManager（协程编排核心）",
     sub="拿锁 → 下发任务 → 等结果 → 投帧 · 持久 DeviceLock · connect(deviceLost→stop)")
node(s3, 6.45, 2.35, 3.05, 0.80, fill=TEAL, title="FrameProcessor",
     sub="独立 QThread + 事件循环 · 频谱 / 风廓线计算")

# ── 设备层（锁层 + 状态机，继承链）──
node(s3, 0.60, 3.56, 1.74, 0.92, fill=CARD, border=True, accent=DEVC,
     title="SerialDevice", tcolor=DEVC, scolor=INK,
     sub="云台 PTZ\n锁层 + 状态机", tsize=11, ssize=8.5)
node(s3, 2.46, 3.56, 1.74, 0.92, fill=CARD, border=True, accent=DEVC,
     title="PcapDevice", tcolor=DEVC, scolor=INK,
     sub="采集卡 DAQ\n锁层 + 状态机", tsize=11, ssize=8.5)
node(s3, 4.32, 3.56, 1.83, 0.92, fill=CARD, border=True, accent=ACCENT,
     title="SleepDevice", tcolor=GOLD, scolor=INK,
     sub="可取消定时等待\n无硬件 · 鸭子兼容", tsize=11, ssize=8.5)
node(s3, 6.45, 3.56, 3.05, 0.60, fill=CARD, border=True, accent=TEAL,
     title="FrameSaver", tcolor=TEAL, scolor=INK,
     sub="落盘 · FrameProcessor 子成员（同线程）")

# ── Handle 层 ──
node(s3, 0.60, 4.90, 1.74, 0.62, fill=CARD, border=True, accent=MUTED,
     title="SerialHandle", tcolor=DEEP, scolor=MUTED,
     sub="串口 · worker 线程", tsize=10.5, ssize=8)
node(s3, 2.46, 4.90, 1.74, 0.62, fill=CARD, border=True, accent=MUTED,
     title="PcapHandle", tcolor=DEEP, scolor=MUTED,
     sub="pcap/UDP · worker 线程", tsize=10.5, ssize=8)
node(s3, 6.45, 4.28, 3.05, 0.56, fill=CARD, border=True, accent=TEAL,
     title="LidarToolkit", tcolor=TEAL, scolor=MUTED,
     sub="高斯拟合 / 风速 / CNR（纯函数）", tsize=10.5, ssize=8)

# ── 硬件层 ──
node(s3, 0.60, 5.84, 1.74, 0.58, fill=HWC, title="云台",
     sub="PelcoD / 串口", tsize=11, ssize=8)
node(s3, 2.46, 5.84, 1.74, 0.58, fill=HWC, title="采集卡",
     sub="UDP 帧", tsize=11, ssize=8)

# ── 线程模型小卡（右中空白）──
node(s3, 6.45, 5.00, 3.05, 1.50, fill=PANEL, border=True, accent=NIGHT,
     title="线程模型", tcolor=NIGHT, scolor=INK,
     sub="主线程：AppWindow · RUNManager(协程) · 绘图\n"
         "独立线程：每个 Handle(串口/pcap)、\n"
         "FrameProcessor(+FrameSaver)\n"
         "跨线程一律 invokeMethod / 信号", tsize=11.5, ssize=8.5)

# ── 右栏：贯穿各层的契约 ──
node(s3, 9.78, 1.30, 3.05, 0.95, fill=CARD, border=True, accent=ACCENT,
     title="TaskAwaiter<DeviceT>", tcolor=GOLD, scolor=INK,
     sub="协程 ↔ 设备 的桥\n自动登记 / 注销回传锚点", tsize=11, ssize=8.5)
node(s3, 9.78, 2.40, 3.05, 1.50, fill=CARD, border=True, accent=ACCENT,
     title="Task / Result（契约）", tcolor=GOLD, scolor=INK,
     sub="TaskBase 自带 cb/user（闪现锚点）\n"
         "PTZ / DAQ / SleepTask\n"
         "*Result（含 SleepResult）\n"
         "层间通用语言 · 结果点对点回传", tsize=11, ssize=8.5)
node(s3, 9.78, 4.05, 3.05, 1.45, fill=CARD, border=True, accent=ACCENT,
     title="DeviceLock", tcolor=GOLD, scolor=INK,
     sub="QObject 身份令牌 + deviceLost 信号\n"
         "RUNManager 持久持有\n"
         "设备 weak 引用（占用即非空）", tsize=11, ssize=8.5)

# ── 箭头 ──
add_conn(s3, 2.12, 1.90, 2.12, 2.35, color=NIGHT, width=1.5)             # AppWindow → RUNManager
add_conn(s3, 6.15, 2.75, 6.45, 2.75, color=DEEP, width=1.5)             # RUNManager → FrameProcessor
for cx in (1.47, 3.33, 5.23):                                          # RUNManager ↓ 设备
    add_conn(s3, cx - 0.10, 3.15, cx - 0.10, 3.56, color=DEEP, width=1.4)
for cx in (1.47, 3.33):                                                # 设备 ↑ 回传(虚线)
    add_conn(s3, cx + 0.12, 3.56, cx + 0.12, 3.15, color=GREEN, width=1.2, dash='dash')
add_conn(s3, 1.47, 4.48, 1.47, 4.90, color=DEVC, width=1.3)             # 设备 → Handle
add_conn(s3, 3.33, 4.48, 3.33, 4.90, color=DEVC, width=1.3)
add_conn(s3, 1.47, 5.52, 1.47, 5.84, color=HWC, width=1.3)              # Handle → 硬件
add_conn(s3, 3.33, 5.52, 3.33, 5.84, color=HWC, width=1.3)
add_conn(s3, 7.97, 3.15, 7.97, 3.56, color=TEAL, width=1.3)             # FrameProcessor → FrameSaver
add_conn(s3, 8.60, 4.16, 8.60, 4.28, color=TEAL, width=1.1)            # → LidarToolkit
add_conn(s3, 7.40, 2.35, 7.40, 1.90, color=TEAL, width=1.3)            # FrameProcessor ↑ 绘图

# ── 底部图例条（全宽）──
add_rect(s3, I(0.60), I(6.54), I(12.23), I(0.54), NIGHT)
add_text(s3, I(0.80), I(6.585), I(11.9), I(0.47),
         [[("图例   ", {"size": 9.5, "bold": True, "color": ACCENT}),
           ("实线箭头 = 拥有 / 调用流向", {"size": 9, "color": WHITE}),
           ("      ·      ", {"size": 9, "color": MUTED}),
           ("绿色虚线 = Result 回传（deliverTo → 协程恢复）", {"size": 9, "color": LIGHT}),
           ("      ·      ", {"size": 9, "color": MUTED}),
           ("右栏 = 贯穿各层的契约", {"size": 9, "color": WHITE})],
          [("设备继承链   ", {"size": 9.5, "bold": True, "color": ACCENT}),
           ("具体设备 ▸ DeviceManager<H,T>（锁 / 鉴权）▸ DeviceBase<H,T>（状态机）", {"size": 9, "color": WHITE}),
           ("      ·      SleepDevice 不继承，仅鸭子兼容 TaskAwaiter", {"size": 9, "color": LIGHT})]],
         size=9)


out = "WeeklySummary_2026-06-09.pptx"
prs.save(out)
print(f"saved: {out}")
