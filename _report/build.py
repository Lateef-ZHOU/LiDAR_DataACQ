# -*- coding: utf-8 -*-
import math
from pptx import Presentation
from pptx.util import Inches, Pt
from pptx.dml.color import RGBColor
from pptx.enum.text import PP_ALIGN, MSO_ANCHOR
from pptx.enum.shapes import MSO_SHAPE, MSO_CONNECTOR
from pptx.oxml.ns import qn

def C(h): return RGBColor.from_string(h)
NAVY=C("0F1B33"); NAVY2=C("16264A"); INK=C("1B2436"); SLATE=C("5C6B8A")
TEAL=C("12B3A4"); TEALD=C("0C8377"); CORAL=C("EE5A63"); CORALD=C("C73B44"); AMBER=C("E08A0B")
LIGHT=C("F4F6FB"); WHITE=C("FFFFFF"); ICE=C("DCEAF8"); LINEC=C("CBD8E6")
MUTE=C("8A98AD"); NAVYCARD=C("1C2C4E")
HEAD="微软雅黑"; BODY="微软雅黑"; MONO="Consolas"

prs=Presentation(); prs.slide_width=Inches(13.333); prs.slide_height=Inches(7.5)
BLANK=prs.slide_layouts[6]

def slide(bg=LIGHT):
    s=prs.slides.add_slide(BLANK)
    r=s.shapes.add_shape(MSO_SHAPE.RECTANGLE,0,0,prs.slide_width,prs.slide_height)
    r.fill.solid(); r.fill.fore_color.rgb=bg; r.line.fill.background(); r.shadow.inherit=False
    return s

def _setfont(run,name):
    run.font.name=name; rPr=run._r.get_or_add_rPr()
    for tag in ('a:latin','a:ea','a:cs'):
        e=rPr.find(qn(tag))
        if e is None: e=rPr.makeelement(qn(tag),{}); rPr.append(e)
        e.set('typeface',name)

def box(s,x,y,w,h,fill=None,line=None,lw=1.0,rounded=False,rad=0.09):
    shp=s.shapes.add_shape(MSO_SHAPE.ROUNDED_RECTANGLE if rounded else MSO_SHAPE.RECTANGLE,
                           Inches(x),Inches(y),Inches(w),Inches(h))
    if rounded:
        try: shp.adjustments[0]=rad
        except Exception: pass
    if fill is None: shp.fill.background()
    else: shp.fill.solid(); shp.fill.fore_color.rgb=fill
    if line is None: shp.line.fill.background()
    else: shp.line.color.rgb=line; shp.line.width=Pt(lw)
    shp.shadow.inherit=False
    return shp

def text(s,x,y,w,h,paras,align=PP_ALIGN.LEFT,anchor=MSO_ANCHOR.TOP,wrap=True):
    tb=s.shapes.add_textbox(Inches(x),Inches(y),Inches(w),Inches(h))
    tf=tb.text_frame; tf.word_wrap=wrap; tf.vertical_anchor=anchor
    tf.margin_left=0;tf.margin_right=0;tf.margin_top=0;tf.margin_bottom=0
    first=True
    for para in paras:
        runs=para["runs"]; a=para.get("align",align); sb=para.get("sb",0); sa=para.get("sa",0); lh=para.get("lh",None)
        p=tf.paragraphs[0] if first else tf.add_paragraph(); first=False
        p.alignment=a; p.space_before=Pt(sb); p.space_after=Pt(sa)
        if lh is not None: p.line_spacing=lh
        for (t,sz,col,bold,font) in runs:
            r=p.add_run(); r.text=t; r.font.size=Pt(sz); r.font.color.rgb=col; r.font.bold=bold; _setfont(r,font)
    return tb

def R(t,sz,col,b=False,f=BODY): return (t,sz,col,b,f)
def P(runs,**k): d={"runs":runs}; d.update(k); return d

def arrow(s,x1,y1,x2,y2,color=TEAL,w=2.5,dash=None,head=True):
    cxn=s.shapes.add_connector(MSO_CONNECTOR.STRAIGHT,Inches(x1),Inches(y1),Inches(x2),Inches(y2))
    cxn.line.color.rgb=color; cxn.line.width=Pt(w); cxn.shadow.inherit=False
    ln=cxn.line._get_or_add_ln()
    if dash: ln.append(ln.makeelement(qn('a:prstDash'),{'val':dash}))
    if head: ln.append(ln.makeelement(qn('a:tailEnd'),{'type':'triangle','w':'med','len':'med'}))
    return cxn

def kicker(s,tag,title,light=True):
    box(s,0.6,0.52,0.16,0.42,fill=TEAL)
    text(s,0.85,0.5,11.8,0.4,[P([R(tag,12,TEALD if light else TEAL,True)])])
    text(s,0.83,0.86,12.0,0.66,[P([R(title,27,INK if light else WHITE,True,HEAD)])])

# ============================================================
# PAGE 1 — coroutine normal flow
# ============================================================
s=slide(LIGHT)
kicker(s,"本周工作汇报 · 协程打断机制 ①","采集协程：一次运行的编排")
text(s,0.85,1.5,12.2,0.4,[P([R("协程 ",13,SLATE,True),R("co_await",13,TEALD,True,MONO),
    R(" 设备任务即经",13,SLATE),R("等待器",13,INK,True),R("挂起，设备完成即恢复；",13,SLATE),
    R("锁",13,INK,True),R(" 由 Locker 在两端 RAII 加 / 解。",13,SLATE)])])

lane_y=2.55; bh=0.84; main=TEAL
mids=[2.95,5.35,7.75]
arrow(s,2.55,lane_y+bh/2,2.92,lane_y+bh/2,color=main,w=3)
arrow(s,4.78,lane_y+bh/2,5.32,lane_y+bh/2,color=main,w=3)
arrow(s,7.18,lane_y+bh/2,7.72,lane_y+bh/2,color=main,w=3)
arrow(s,9.58,lane_y+bh/2,10.92,lane_y+bh/2,color=main,w=3)
stages=[("加锁",0.85,1.55,TEALD),("等待器",2.95,1.75,main),("等待器",5.35,1.75,main),
        ("等待器",7.75,1.75,main),("解锁",10.95,1.45,TEALD)]
for name,x,w,col in stages:
    box(s,x,lane_y,w,bh,fill=col,rounded=True,rad=0.12)
    text(s,x,lane_y,w,bh,[P([R(name,15,WHITE,True,HEAD)])],align=PP_ALIGN.CENTER,anchor=MSO_ANCHOR.MIDDLE)
text(s,0.7,lane_y+bh+0.06,1.85,0.35,[P([R("现场 new per-run 锁",9.5,SLATE)],align=PP_ALIGN.CENTER)],align=PP_ALIGN.CENTER)
text(s,10.78,lane_y+bh+0.06,2.2,0.35,[P([R("任何出口自动释放",9.5,SLATE)],align=PP_ALIGN.CENTER)],align=PP_ALIGN.CENTER)

dev_y=4.6; dh=0.92
devs=[(2.95,1.75,"云台到位","PTZAngleTask"),(5.35,1.75,"沉降等待","SleepTask"),(7.75,1.75,"数据采集","DAQTask")]
for x,w,t,sub in devs:
    cx=x+w/2
    ad=s.shapes.add_shape(MSO_SHAPE.UP_DOWN_ARROW,Inches(cx-0.15),Inches(lane_y+bh+0.05),Inches(0.30),Inches(dev_y-(lane_y+bh)-0.1))
    ad.fill.solid(); ad.fill.fore_color.rgb=ICE; ad.line.color.rgb=TEAL; ad.line.width=Pt(1); ad.shadow.inherit=False
    box(s,x,dev_y,w,dh,fill=WHITE,line=LINEC,lw=1.25,rounded=True,rad=0.1)
    box(s,x,dev_y,0.12,dh,fill=AMBER)
    text(s,x+0.22,dev_y+0.14,w-0.3,0.4,[P([R(t,13.5,INK,True)])])
    text(s,x+0.22,dev_y+0.53,w-0.3,0.32,[P([R(sub,10.5,SLATE,False,MONO)])])
text(s,2.42,dev_y+dh+0.08,5.9,0.32,[P([R("挂起 ⇅ 恢复（一次 co_await）",10.5,SLATE,True)])])

# bottom dense note bar
box(s,0.85,6.25,11.63,0.78,fill=C("EAF6F4"),line=C("AEDBD4"),lw=1.25,rounded=True,rad=0.08)
text(s,1.12,6.36,11.1,0.58,[
    P([R("统一　",11,TEALD,True),R("单轴 / 四轴合为一条协程：差异收进 ",12,INK),R("RunPlan",12,TEALD,True,MONO),
       R("（1 或 4 个云台目标，已按水平角排序 + 校验俯仰）；一轮目标走完投 ",12,INK),
       R("submit(nullptr)",11.5,TEALD,True,MONO),R(" 触发风廓线计算。",12,INK)],lh=1.0)])

# ============================================================
# PAGE 2 — interrupt loop (2x2)
# ============================================================
s=slide(LIGHT)
kicker(s,"本周工作汇报 · 协程打断机制 ①","打断路径：三入口 · 绕一圈 · 不重入")
text(s,0.85,1.5,12.2,0.4,[P([R("打断信号无论从哪点切入，都沿同一个环走完整一圈；每点先 ",13,SLATE),
    R("①清状态(防重入)",13,CORALD,True),R(" 再 ",13,SLATE),R("②送回调",13,CORALD,True),
    R("，把环截断成 no-op。",13,SLATE)])])

# nodes
nw,nh=2.95,1.18
TLx,TLy=2.0,2.7; TRx,TRy=8.45,2.7; BLx,BLy=2.0,5.05; BRx,BRy=8.45,5.05
def node(x,y,zh,en,sub,interrupt,col):
    box(s,x,y,nw,nh,fill=WHITE,line=(CORAL if interrupt else LINEC),lw=(2.0 if interrupt else 1.25),rounded=True,rad=0.08)
    box(s,x,y,0.13,nh,fill=col)
    text(s,x+0.3,y+0.17,nw-0.45,0.4,[P([R(zh,15,INK,True,HEAD),R("  "+en,10,MUTE,True,MONO)])])
    subruns=[]
    if interrupt: subruns.append(R("清状态 ",10,SLATE,True))
    subruns.append(R(sub,11,(CORALD if interrupt else SLATE),False,MONO))
    text(s,x+0.3,y+0.64,nw-0.45,0.45,[P(subruns)])
    return (x+nw/2,y+nh/2)
TL=node(TLx,TLy,"协程句柄","promise","exchange(currentDevice_)",True,TEALD)
TR=node(TRx,TRy,"等待器","awaiter","take() 取结果",False,SLATE)
BL=node(BLx,BLy,"锁","DeviceLock","lock_.reset()",True,CORAL)
BR=node(BRx,BRy,"活跃设备","Device","clearTask()",True,AMBER)

# loop arrows: TL->BR->TR->BL->TL  (two verticals up + two crossing diagonals)
arrow(s,BRx+nw/2,BRy,TRx+nw/2,TRy+nh+0.02,color=TEAL,w=3)         # 活跃设备 -> 等待器 (right col up)
arrow(s,BLx+nw/2,BLy,TLx+nw/2,TLy+nh+0.02,color=TEAL,w=3)         # 锁 -> 协程句柄 (left col up)
arrow(s,TLx+nw-0.15,TLy+nh-0.12, BRx+0.2,BRy+0.16,color=TEAL,w=3) # 协程句柄 -> 活跃设备 (cross)
arrow(s,TRx+0.15,TRy+nh-0.12, BLx+nw-0.2,BLy+0.16,color=TEAL,w=3) # 等待器 -> 锁 (cross)

# arrow labels (step2 送回调) — verticals sit in the clear gaps, diagonals get a white backing
def alabel(x,y,w,t,bg=False):
    if bg: box(s,x,y+0.02,w,0.3,fill=WHITE,rounded=True,rad=0.3)
    text(s,x,y,w,0.34,[P([R(t,10,TEALD,True,MONO)],align=PP_ALIGN.CENTER)],align=PP_ALIGN.CENTER,anchor=MSO_ANCHOR.MIDDLE)
alabel(2.35,4.18,2.0,"requestCancel()")
alabel(8.7,4.18,2.4,"deliver(nullptr)")
alabel(4.95,3.98,1.95,"dev->cancel()",bg=True)
alabel(4.9,4.76,2.35,"co_return · ~Locker",bg=True)

# interrupt markers (coral) — pushed OUTSIDE the ring, poking inward
def badge(cx,cy):
    b=s.shapes.add_shape(MSO_SHAPE.OVAL,Inches(cx-0.18),Inches(cy-0.18),Inches(0.36),Inches(0.36))
    b.fill.solid(); b.fill.fore_color.rgb=CORAL; b.line.color.rgb=WHITE; b.line.width=Pt(2); b.shadow.inherit=False
    text(s,cx-0.18,cy-0.20,0.36,0.36,[P([R("!",14,WHITE,True)])],align=PP_ALIGN.CENTER,anchor=MSO_ANCHOR.MIDDLE)
def brklabel(x,y,w,lab):
    text(s,x,y,w,0.9,[P([R("可打断",9.5,CORALD,True)],sa=1,align=PP_ALIGN.CENTER),
                      P([R(lab,11,CORAL,True)],align=PP_ALIGN.CENTER,lh=1.0)],align=PP_ALIGN.CENTER,anchor=MSO_ANCHOR.MIDDLE)
# 协程句柄 (TL): above
badge(TLx+nw/2,TLy); brklabel(TLx,1.78,nw,"用户停止 / 退出")
# 锁 (BL): left
badge(BLx,BLy+nh/2); brklabel(0.0,BLy+nh/2-0.45,1.78,"设备断联\n(仅持锁)")
# 活跃设备 (BR): right
badge(BRx+nw,BRy+nh/2); brklabel(BRx+nw+0.12,BRy+nh/2-0.45,1.78,"设备断联\n(有 task)·兜底")
# awaiter not a breakpoint note (right)
text(s,TRx+nw+0.12,TRy+nh/2-0.3,1.78,0.6,[P([R("非打断点\n仅取结果",10,MUTE,True)],align=PP_ALIGN.CENTER,lh=1.0)],align=PP_ALIGN.CENTER,anchor=MSO_ANCHOR.MIDDLE)

# bottom caption
box(s,0.85,6.62,11.63,0.62,fill=NAVY,rounded=True,rad=0.1)
text(s,1.12,6.62,11.1,0.62,[P([R("三个打断点（协程句柄 / 活跃设备 / 锁）任意切入 → 沿环走完一圈；“清在前”令二次信号 currentDevice_ 已空 → no-op，最多转一圈，结构上不重入。",12,WHITE)])],anchor=MSO_ANCHOR.MIDDLE)

# ============================================================
# PAGE 3 — gimbal calibration (dense, 3 cards)
# ============================================================
s=slide(LIGHT)
kicker(s,"本周工作汇报 · 云台安装标定 ②","云台安装标定：校准参数 + 精确工具")
text(s,0.85,1.5,12.2,0.4,[P([R("云台 0°≠真北、安装面不水平 → 直接下发角度有系统性指向偏差；用",13,SLATE),
    R("零位姿态",13,INK,True),R("标定纠偏，采集只填世界目标。",13,SLATE)])])

cy=2.15; chh=4.95; cw=3.85; gx=0.85; gap=0.28
# Card A — params
xA=gx
box(s,xA,cy,cw,chh,fill=WHITE,line=LINEC,lw=1.25,rounded=True,rad=0.05)
box(s,xA,cy,cw,0.62,fill=TEAL,rounded=True,rad=0.05); box(s,xA,cy+0.33,cw,0.29,fill=TEAL)
text(s,xA+0.28,cy,cw-0.5,0.62,[P([R("校准参数 · 零位姿态三元组",13.5,WHITE,True,HEAD)])],anchor=MSO_ANCHOR.MIDDLE)
params=[("零位方位角","azimuth","boresight 指向方位（航向偏置）"),
        ("零位高度角","elevation","boresight 指向高度（前后倾）"),
        ("零位翻滚角","roll","绕 boresight 翻滚（左右倾）")]
yy=cy+0.95
for zh,en,d in params:
    box(s,xA+0.28,yy+0.05,0.1,0.85,fill=TEAL)
    text(s,xA+0.52,yy,cw-0.8,0.45,[P([R(zh,13,INK,True),R("  "+en,10,TEALD,True,MONO)])])
    text(s,xA+0.52,yy+0.42,cw-0.8,0.4,[P([R(d,10.5,SLATE)])])
    yy+=1.02
box(s,xA+0.28,yy+0.02,cw-0.56,0.86,fill=C("EAF6F4"),rounded=True,rad=0.1)
text(s,xA+0.5,yy+0.12,cw-1.0,0.7,[P([R("云台 0 位 boresight 的世界姿态；与旧 α₀/β/γ 无损双射（验证 1e-15）。",10.5,TEALD)],lh=1.05)])

# Card B — two ways to obtain
xB=gx+cw+gap
box(s,xB,cy,cw,chh,fill=WHITE,line=LINEC,lw=1.25,rounded=True,rad=0.05)
box(s,xB,cy,cw,0.62,fill=AMBER,rounded=True,rad=0.05); box(s,xB,cy+0.33,cw,0.29,fill=AMBER)
text(s,xB+0.28,cy,cw-0.5,0.62,[P([R("两种获取方式",13.5,WHITE,True,HEAD)])],anchor=MSO_ANCHOR.MIDDLE)
# 便捷
box(s,xB+0.28,cy+0.92,0.1,1.25,fill=TEAL)
text(s,xB+0.5,cy+0.9,cw-0.78,1.35,[P([R("便捷　一次测",12,TEALD,True)],sa=3),
    P([R("雷达罩顶与激光平行时，云台归零，手机贴罩顶一次读 罗盘 + 俯仰 + 翻滚。",11,INK)],lh=1.12,sa=2),
    P([R("快速、粗略，够简单地形。",10,SLATE)])])
# 精确
box(s,xB+0.28,cy+2.5,0.1,1.95,fill=AMBER)
text(s,xB+0.5,cy+2.48,cw-1.55,2.0,[P([R("精确　四点标定",12,AMBER,True)],sa=3),
    P([R("水平角固定 0/90/180/270，各测激光世界方位 + 高度，最小二乘拟合姿态。",11,INK)],lh=1.12,sa=4),
    P([R("给出拟合角残差，越小越可信、可查坏点。",11,INK)],lh=1.12)])
# mini dial top-right of 精确 area
dcx,dcy,drr=xB+cw-0.72,cy+3.35,0.5
ring=s.shapes.add_shape(MSO_SHAPE.OVAL,Inches(dcx-drr),Inches(dcy-drr),Inches(drr*2),Inches(drr*2))
ring.fill.background(); ring.line.color.rgb=C("D7DEE8"); ring.line.width=Pt(1.75); ring.shadow.inherit=False
for ang in (-90,0,90,180):
    a=math.radians(ang); px=dcx+drr*math.cos(a); py=dcy+drr*math.sin(a)
    d=s.shapes.add_shape(MSO_SHAPE.OVAL,Inches(px-0.08),Inches(py-0.08),Inches(0.16),Inches(0.16))
    d.fill.solid(); d.fill.fore_color.rgb=AMBER; d.line.fill.background(); d.shadow.inherit=False

# Card C — transform + benefit
xC=gx+2*(cw+gap)
box(s,xC,cy,cw,chh,fill=NAVY,rounded=True,rad=0.05)
box(s,xC,cy,0.14,chh,fill=TEAL)
text(s,xC+0.34,cy+0.24,cw-0.6,0.5,[P([R("坐标变换 · RunPlan",13.5,WHITE,True,HEAD)])])
text(s,xC+0.34,cy+0.85,cw-0.62,2.0,[
    P([R("用户只填 ",12,ICE),R("世界目标",12,TEAL,True),R("（方位角 / 高度角）",11,MUTE)],lh=1.15,sa=6),
    P([R("系统据标定反算真实云台指令；",12,ICE)],lh=1.15,sa=6),
    P([R("俯仰越界 (<0 或 >90°) → 拒绝采集。",11.5,CORAL,True)],lh=1.15)])
box(s,xC+0.28,cy+3.15,cw-0.56,1.5,fill=C("16324A"),rounded=True,rad=0.08)
box(s,xC+0.28,cy+3.15,0.1,1.5,fill=TEAL)
text(s,xC+0.5,cy+3.3,cw-0.85,1.25,[P([R("收益",10.5,TEAL,True)],sa=4),
    P([R("采集真正打到想要的世界方位；ProcessTask 带真实世界方向 → 风廓线反演正确。",11.5,WHITE)],lh=1.18)])

prs.save("周报.pptx")
print("saved", len(prs.slides._sldIdLst), "slides")
