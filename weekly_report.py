from pptx import Presentation
from pptx.util import Inches, Pt, Emu
from pptx.dml.color import RGBColor
from pptx.enum.shapes import MSO_SHAPE
from pptx.enum.text import PP_ALIGN, MSO_ANCHOR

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
             title, size=26, bold=True, color=RGBColor(0xFF,0xFF,0xFF), font=HEAD_FONT)
    add_text(slide, Inches(0.7), Inches(0.72), Inches(11), Inches(0.32),
             subtitle, size=12, color=RGBColor(0xCB,0xDC,0xFC))
    add_text(slide, Inches(11.8), Inches(0.42), Inches(1.2), Inches(0.4),
             f"{page_idx} / {page_total}", size=12,
             color=RGBColor(0xCB,0xDC,0xFC), align=PP_ALIGN.RIGHT)
    add_rect(slide, Inches(0.5), Inches(7.15), Inches(12.33), Emu(6350), LINE)
    add_text(slide, Inches(0.5), Inches(7.2), Inches(8), Inches(0.3),
             "LiDAR_DataACQ · 架构重构周报", size=10, color=MUTED)
    add_text(slide, Inches(10.8), Inches(7.2), Inches(2), Inches(0.3),
             "2026-05-26", size=10, color=MUTED, align=PP_ALIGN.RIGHT)


def section_card(slide, x, y, w, h, accent, title):
    add_rect(slide, x, y, w, h, CARD, line=LINE)
    add_rect(slide, x, y, Inches(0.08), h, accent)
    add_text(slide, x + Inches(0.3), y + Inches(0.13), w - Inches(0.4), Inches(0.42),
             title, size=17, bold=True, color=accent, font=HEAD_FONT)


# ====================================================================
# Slide 1 — 本周改了什么（事实）
# ====================================================================
s1 = prs.slides.add_slide(blank)
s1.background.fill.solid(); s1.background.fill.fore_color.rgb = BG
page_header(s1, "本周改动一览",
            "Device / Handle / Plan 模板化重构，11 commits，49 files，+2629 / −2353",
            1, 3)

# Stats strip
sy = Inches(1.4)
stats = [
    ("−1085",  "净 LOC 减少",       GREEN),
    ("−2",     "设备类（PTZ/DAQ）", DEEP),
    ("+3",     "模板基类",           TEAL),
    ("11",     "本周 commits",       NIGHT),
]
for i, (n, lbl, col) in enumerate(stats):
    x = Inches(0.5 + i * 3.13)
    add_rect(s1, x, sy, Inches(2.95), Inches(0.95), CARD, line=LINE)
    add_text(s1, x, sy + Inches(0.05), Inches(2.95), Inches(0.55),
             n, size=28, bold=True, color=col, align=PP_ALIGN.CENTER,
             font=HEAD_FONT)
    add_text(s1, x, sy + Inches(0.6), Inches(2.95), Inches(0.32),
             lbl, size=11, color=MUTED, align=PP_ALIGN.CENTER)

# Three core moves
CY = Inches(2.5)
CH = Inches(4.5)
col_w = Inches(4.05)
gap   = Inches(0.13)

# ── Move 1: 删除整层 ──
x1 = Inches(0.5)
section_card(s1, x1, CY, col_w, CH, RED, "① 删除整层")
add_text(s1, x1 + Inches(0.3), CY + Inches(0.65), col_w - Inches(0.4), Inches(3.7),
         [[("PTZDevice.h/.cpp", {"size":12,"bold":True,"color":INK,"font":MONO_FONT})],
          [("DAQDevice.h/.cpp", {"size":12,"bold":True,"color":INK,"font":MONO_FONT})],
          [("DAQStaticToolkit.cpp", {"size":12,"bold":True,"color":INK,"font":MONO_FONT})],
          [("约 ", {"size":11.5,"color":MUTED}),
           ("750 行 ", {"size":11.5,"bold":True,"color":RED}),
           ("删除", {"size":11.5,"color":MUTED})],
          [(" ", {"size":6})],
          [("替换为：", {"size":11.5,"color":INK})],
          [("SerialDevice / PcapDevice", {"size":11.5,"bold":True,"color":DEEP,"font":MONO_FONT})],
          [("各 ", {"size":11.5,"color":MUTED}),
           ("≈ 5 行", {"size":11.5,"bold":True,"color":GREEN}),
           ("（typedef + 1 个 override）", {"size":11.5,"color":MUTED})],
          [(" ", {"size":6})],
          [("BuildUDPPacket / BuildARP / ", {"size":11,"color":INK})],
          [("校验和等从 toolkit 移入 ", {"size":11,"color":INK})],
          [("PcapSession", {"size":11,"bold":True,"color":DEEP,"font":MONO_FONT}),
           (" 作为私有静态", {"size":11,"color":INK})]],
         size=11)

# ── Move 2: 新增 HandleBase 层 ──
x2 = x1 + col_w + gap
section_card(s1, x2, CY, col_w, CH, DEEP, "② 新增 Handle 层")
add_text(s1, x2 + Inches(0.3), CY + Inches(0.65), col_w - Inches(0.4), Inches(3.7),
         [[("HandleBase<SessionT, ParamT>", {"size":11.5,"bold":True,"color":DEEP,"font":MONO_FONT})],
          [(" QThread 模板，负责：", {"size":11,"color":INK})],
          [(" · connect / reconnect 循环", {"size":11,"color":INK})],
          [(" · doLoop / doBreakLoop 抽象", {"size":11,"color":INK})],
          [(" · 跨线程 send（serial 走 BQC）", {"size":11,"color":INK})],
          [(" ", {"size":6})],
          [("SerialSession", {"size":11.5,"bold":True,"color":DEEP,"font":MONO_FONT}),
           (" : QSerialPort", {"size":11,"color":INK,"font":MONO_FONT})],
          [(" IS-A QSerialPort → readyRead 在", {"size":11,"color":INK})],
          [(" worker 线程同线程派发，零跨线程", {"size":11,"color":INK})],
          [(" 7 字节帧解析下沉至 Session", {"size":11,"color":INK})],
          [(" ", {"size":6})],
          [("PcapSession", {"size":11.5,"bold":True,"color":DEEP,"font":MONO_FONT}),
           (" 持原始 pcap_t*", {"size":11,"color":INK,"font":MONO_FONT})],
          [(" pcap_loop 阻塞模型由 QThread 抹平", {"size":11,"color":INK})],
          [(" pcap_breakloop 替代旧 normalExit_", {"size":11,"color":INK})]],
         size=11)

# ── Move 3: Token/Plan 模板化 ──
x3 = x2 + col_w + gap
section_card(s1, x3, CY, col_w, CH, TEAL, "③ Plan / Token 模板化")
add_text(s1, x3 + Inches(0.3), CY + Inches(0.65), col_w - Inches(0.4), Inches(3.7),
         [[("DeviceBase<HandleT, PlanT>", {"size":11.5,"bold":True,"color":TEAL,"font":MONO_FONT})],
          [(" 直接持有具体 ", {"size":11,"color":INK}),
           ("HandleT", {"size":11,"color":INK,"font":MONO_FONT}),
           ("，去掉", {"size":11,"color":INK})],
          [(" 12 处转发样板", {"size":11,"color":INK})],
          [(" ", {"size":6})],
          [("PlanBase<TokenT>", {"size":11.5,"bold":True,"color":TEAL,"font":MONO_FONT})],
          [(" using ResultType = TokenT::ResultType;", {"size":10,"color":MUTED,"font":MONO_FONT})],
          [(" emit token_->resultReady(result)", {"size":10,"color":MUTED,"font":MONO_FONT})],
          [(" ", {"size":6})],
          [("Plan 析构 → ", {"size":11,"color":INK}),
           ("emitResult", {"size":11,"bold":True,"color":TEAL,"font":MONO_FONT})],
          [(" cachedPlan_.reset() 自动触发", {"size":11,"color":INK})],
          [(" 上游收 token->resultReady 信号", {"size":11,"color":INK})],
          [(" ", {"size":6})],
          [("DAQResult ", {"size":11.5,"bold":True,"color":INK,"font":MONO_FONT}),
           ("→ move-only", {"size":11,"color":INK})],
          [(" unique_ptr<QByteArray> rawFrame", {"size":10,"color":MUTED,"font":MONO_FONT})],
          [(" 信号承载 shared_ptr<DAQResult>", {"size":11,"color":INK})]],
         size=11)

# Bottom strip: connected系统级影响
BY = Inches(7.0 - 0.1)


# ====================================================================
# Slide 2 — 我的评价（亲读代码）
# ====================================================================
s2 = prs.slides.add_slide(blank)
s2.background.fill.solid(); s2.background.fill.fore_color.rgb = BG
page_header(s2, "评价 — 划算的简化 vs 遗留的代价",
            "亲读 DeviceBase / HandleBase / RunPlan 后给出", 2, 3)

# ── 左：真正划算的简化 ──
LX, LY = Inches(0.5), Inches(1.45)
LW, LH = Inches(6.15), Inches(5.0)
section_card(s2, LX, LY, LW, LH, GREEN, "✓ 真正划算的简化")
pts_good = [
    ("LOC 净减 1085 行 / 设备类 250→5",
     "PTZDevice + DAQDevice 各约 250 行的转发壳被彻底消解；"
     "新 SerialDevice / PcapDevice 仅余 typedef 加 1 个 onDataReceived 覆盖。"
     "这是真重构，不是粉刷"),
    ("Session 作为线程事件锚点",
     "SerialSession IS-A QSerialPort，把 7 字节帧解析以 DirectConnection "
     "就地放在 worker 线程发生，整条接收路径零跨线程派发。"
     "这是本周最干净的一笔"),
    ("pcap 退出语义靠返回码",
     "pcap_breakloop + 返回值判 −2 替代旧 normalExit_ 标志位，"
     "stopRequested_ 只管重连——状态机维度少一根轴"),
    ("composition over inheritance",
     "DeviceBase 不再要求派生类持有 handle，而是模板基类直接持有具体 HandleT。"
     "派生类只剩业务钩子（onDataReceived），过去 12 处转发样板蒸发"),
]
py = LY + Inches(0.65)
for title, desc in pts_good:
    add_text(s2, LX + Inches(0.3), py, LW - Inches(0.6), Inches(0.32),
             title, size=12.5, bold=True, color=GREEN, font=HEAD_FONT)
    add_text(s2, LX + Inches(0.3), py + Inches(0.32), LW - Inches(0.6), Inches(0.75),
             desc, size=11, color=INK)
    py += Inches(1.05)

# ── 右：水分 + 风险（口径软化：未审查完，给未来自己提醒）──
RX = Inches(6.85)
section_card(s2, RX, LY, LW, LH, TEAL, "△ 待回头确认的设计取舍")
pts_bad = [
    ("TokenBase<ResultT> 目前是半成品",
     "TokenBase 自身没有 resultReady 信号——emit 能编过完全靠 TokenT 实际是 "
     "PTZPlanToken / DAQPlanToken。「类型化 Token 链」当前只有 ResultType typedef "
     "真正贯通，是否值得保留这层模板还得看后续 RUNManager 怎么消费"),
    ("Plan 析构 = 发信号 的时机语义",
     "cachedPlan_.reset() 既可能在主线程（stopRun / release）又可能在 worker 线程"
     "（feedPlan 完成时）触发。QObject 信号发射线程影响 Auto 连接行为——"
     "RUNManager 收 token 信号时要明确预期"),
    ("线程同步还是空白",
     "session_、cachedPlan_ 都是 worker 写、主线程读，无 mutex 无 atomic。"
     "目前能跑靠时序运气；上 mutex 还是 hop 回主线程，下周写 RUNManager 时定调"),
]
py = LY + Inches(0.65)
for title, desc in pts_bad:
    add_text(s2, RX + Inches(0.3), py, LW - Inches(0.6), Inches(0.32),
             title, size=12.5, bold=True, color=TEAL, font=HEAD_FONT)
    add_text(s2, RX + Inches(0.3), py + Inches(0.32), LW - Inches(0.6), Inches(1.05),
             desc, size=11, color=INK)
    py += Inches(1.4)

# ── 下：takeaway 横条 ──
BX, BY = Inches(0.5), Inches(6.55)
BW, BH = Inches(12.33), Inches(0.5)
add_rect(s2, BX, BY, BW, BH, NIGHT)
add_text(s2, BX + Inches(0.3), BY + Inches(0.07), BW - Inches(0.6), Inches(0.4),
         [[("结题口径  ", {"size":12,"bold":True,"color":ACCENT}),
           ("RunPlan 仍在审查、RUNManager 待重写——本页评价基于本周快照，", {"size":11,"color":RGBColor(0xFF,0xFF,0xFF)}),
           ("下周收尾后再复评", {"size":11,"bold":True,"color":RGBColor(0xFF,0xFF,0xFF)})]],
         size=11)


# ====================================================================
# Slide 3 — 下周计划：RUNManager
# ====================================================================
s3 = prs.slides.add_slide(blank)
s3.background.fill.solid(); s3.background.fill.fore_color.rgb = BG
page_header(s3, "下周计划：RUNManager 收编与重写",
            "本周重构把成本转移到了 RUNManager —— 它现在是整链路的瓶颈", 3, 3)

# 当前状态 banner
sy = Inches(1.4)
add_rect(s3, Inches(0.5), sy, Inches(12.33), Inches(0.55),
         RGBColor(0xFE, 0xF3, 0xC7))
add_rect(s3, Inches(0.5), sy, Inches(0.08), Inches(0.55), ACCENT)
add_text(s3, Inches(0.7), sy + Inches(0.1), Inches(12), Inches(0.4),
         [[("当前状态  ", {"size":11.5,"bold":True,"color":NIGHT}),
           ("RUNManager.cpp 中 ", {"size":11,"color":INK}),
           ("onPTZArrived / onAxisDataReady ", {"size":11,"color":DEEP,"font":MONO_FONT}),
           ("全部注释；", {"size":11,"color":INK}),
           ("startFixedAxis 等返回 false；currentToken_ 类型悬空", {"size":11,"bold":True,"color":RED})]],
         size=11)

# 三大职责
TY = Inches(2.15)
TH = Inches(3.25)
col_w = Inches(4.05)

# 职责 1: 兼容 Token
x1 = Inches(0.5)
section_card(s3, x1, TY, col_w, TH, DEEP, "❶ 兼容新 Token 体系")
add_text(s3, x1 + Inches(0.3), TY + Inches(0.65), col_w - Inches(0.4), TH - Inches(0.75),
         [[("问题：", {"size":11,"bold":True,"color":INK})],
          [("PTZPlanToken 与 DAQPlanToken 已模板化为异质类型，", {"size":10.5,"color":INK})],
          [("旧 std::shared_ptr<TokenBase> currentToken_ 不再成立", {"size":10.5,"color":INK})],
          [(" ", {"size":6})],
          [("候选方案：", {"size":11,"bold":True,"color":INK})],
          [("· std::variant<PTZ, DAQ>—— 显式状态机", {"size":10.5,"color":INK})],
          [("· 双成员 ptzToken_ / daqToken_—— 各自生命周期", {"size":10.5,"color":INK})],
          [("· 在 TokenBase 上补真正的虚接口—— 走回多态", {"size":10.5,"color":INK})],
          [(" ", {"size":6})],
          [("倾向：", {"size":11,"bold":True,"color":DEEP})],
          [("双成员——RUNManager 的 4 轴扫描确实同时持两边，", {"size":10.5,"color":INK})],
          [("variant 会逼出额外的 visit 样板", {"size":10.5,"color":INK})]],
         size=10.5)

# 职责 2: 收编 TestManager
x2 = x1 + col_w + gap
section_card(s3, x2, TY, col_w, TH, TEAL, "❷ 收编 TestManager")
add_text(s3, x2 + Inches(0.3), TY + Inches(0.65), col_w - Inches(0.4), TH - Inches(0.75),
         [[("旧 TestManager 职责：", {"size":11,"bold":True,"color":INK})],
          [("· fixed-axis（定轴定时采）", {"size":10.5,"color":INK})],
          [("· manual-four-axis（手动 4 角度）", {"size":10.5,"color":INK})],
          [("· offset-four-axis（偏移 4 角度）", {"size":10.5,"color":INK})],
          [(" ", {"size":6})],
          [("迁移到 RUNManager 后：", {"size":11,"bold":True,"color":TEAL})],
          [("· 每种模式 = 一个 plan 序列生成器", {"size":10.5,"color":INK})],
          [("· 状态机：等 PTZ 到达 → 启 DAQ → 等 DAQ 完成", {"size":10.5,"color":INK})],
          [("  → 推下一轴 → 凑齐 4 点 → 算 wind profile", {"size":10.5,"color":INK})],
          [(" ", {"size":6})],
          [("收益：", {"size":11,"bold":True,"color":INK})],
          [("去掉 TestManager 中转层，UI 启动按钮直接", {"size":10.5,"color":INK})],
          [("打 RUNManager 的 startXxx 接口", {"size":10.5,"color":INK})]],
         size=10.5)

# 职责 3: 转发数据
x3 = x2 + col_w + gap
section_card(s3, x3, TY, col_w, TH, NIGHT, "❸ 转发数据 → DataProcessor")
add_text(s3, x3 + Inches(0.3), TY + Inches(0.65), col_w - Inches(0.4), TH - Inches(0.75),
         [[("当前数据流：", {"size":11,"bold":True,"color":INK})],
          [("DAQPlanToken→resultReady", {"size":10,"color":DEEP,"font":MONO_FONT})],
          [("  ↓ shared_ptr<DAQResult>", {"size":10,"color":MUTED,"font":MONO_FONT})],
          [("RUNManager（聚合 4 轴）", {"size":10,"color":DEEP,"font":MONO_FONT})],
          [("  ↓", {"size":10,"color":MUTED,"font":MONO_FONT})],
          [("DataProcessor（FFT / WS / CNR）", {"size":10,"color":DEEP,"font":MONO_FONT})],
          [("  ↓", {"size":10,"color":MUTED,"font":MONO_FONT})],
          [("windProfileReady → DataSaver", {"size":10,"color":DEEP,"font":MONO_FONT})],
          [(" ", {"size":6})],
          [("关键决策：", {"size":11,"bold":True,"color":NIGHT})],
          [("DataProcessor 当前是 QThread 自己拉取，", {"size":10.5,"color":INK})],
          [("要改为 RUNManager 主动喂——", {"size":10.5,"color":INK})],
          [("DataProcessor 退化为纯计算 worker，", {"size":10.5,"color":INK})],
          [("不再耦合 PcapDevice 引用", {"size":10.5,"color":INK})]],
         size=10.5)

# 底部：风险点
RY = Inches(5.55)
RH = Inches(1.45)
add_rect(s3, Inches(0.5), RY, Inches(12.33), RH, NIGHT)
add_text(s3, Inches(0.7), RY + Inches(0.12), Inches(12), Inches(0.4),
         "下周风险点",
         size=14, bold=True, color=ACCENT, font=HEAD_FONT)
risks = [
    ("Plan 析构发信号的时机",
     "RUNManager 持 plan 的生命周期决定了 emit 何时发生；如果 plan 在 startRun 失败路径被早释放，会发出空结果信号"),
    ("4 轴扫描的状态机",
     "需要在 RUNManager 内显式维护「当前轴号 + 已凑齐点数」，旧 TestManager 的隐式状态要补回来"),
    ("DataProcessor 解耦",
     "去掉 const PcapDevice& 引用后，DataProcessor 的 run() 循环改为 condition_variable 等数据——线程模型小变更"),
]
for i, (t, d) in enumerate(risks):
    x = Inches(0.7 + i * 4.15)
    add_text(s3, x, RY + Inches(0.55), Inches(4.0), Inches(0.3),
             f"· {t}", size=11, bold=True, color=RGBColor(0xFF,0xFF,0xFF))
    add_text(s3, x, RY + Inches(0.82), Inches(4.0), Inches(0.6),
             d, size=10, color=RGBColor(0xCB,0xDC,0xFC))

out = "weekly_report.pptx"
prs.save(out)
print(f"saved: {out}")
