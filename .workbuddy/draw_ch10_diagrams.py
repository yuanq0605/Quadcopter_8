# -*- coding: utf-8 -*-
"""挑战点10 笔记插图绘制脚本 v4（几何化重写版）。
v4 治理三类问题：
  1. 字小框大：框尺寸由文字实测（renderer 量宽高）+ 固定 padding 自动收缩；
  2. 箭头错位/悬空/穿框：node(cx,cy,w,h) 统一管理，connect() 从边缘锚点自动出线，
     折线只走空白走廊；删除 v3 残留的中心-中心箭头；
  3. 文字遮挡图形：标签统一放走廊，与图元保持间隙；流程起止边到边连线补全。
画布 11 单位/英寸；DPI 220。
运行：<venv>/python.exe draw_ch10_diagrams.py
输出：D:\\STM32Project\\Quadcopter_8\\challenge_point\\images\\图1~图5 .png
配色：琥珀 = 本挑战点新写；蓝 = 挑战点 1–9 成果移植/改写；灰 = CubeMX/工具链生成。
"""
import os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch, Ellipse, Rectangle, Polygon

plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei"]
plt.rcParams["axes.unicode_minus"] = False

OUT_DIR = r"D:\STM32Project\Quadcopter_8\challenge_point\images"

FS_TITLE = 16.0   # 图题
FS_BOX   = 11.0   # 框内主文字
FS_NAME  = 11.0   # 文件名
FS_SUB   = 9.0    # 次级描述 / 边标注
FS_HEAD  = 11.5   # 分层带标题

AMBER_FC, AMBER_EC = "#FCE8C0", "#B8760F"
BLUE_FC,  BLUE_EC  = "#CFE3F5", "#2E5A88"
GRAY_FC,  GRAY_EC  = "#E9E9E9", "#8A8A8A"
WHITE_FC, LINE_EC  = "#FFFFFF", "#2F2F2F"
DEC_FC              = "#F4F4F4"
INK                 = "#1F1F1F"
LW = 1.6

DIAGS = []   # (fig, ax, texts, segments, boxes) 冲突检测用


def new_ax(W, H):
    fig, ax = plt.subplots(figsize=(W / 11.0, H / 11.0), dpi=220)
    ax.set_xlim(0, W)
    ax.set_ylim(0, H)
    ax.axis("off")
    fig.subplots_adjust(left=0, right=1, top=1, bottom=0)
    fig.patch.set_facecolor("white")
    DIAGS.append([fig, ax, [], [], []])
    return fig, ax


# ---------- 文字实测：先画后量，返回数据单位的 (w, h) ----------
def measure(ax, text, fs, lines=1):
    t = ax.text(0, 0, text, fontsize=fs, ha="left", va="top", linespacing=1.35)
    fig = ax.figure
    fig.canvas.draw()
    bb = t.get_window_extent(renderer=fig.canvas.get_renderer())
    inv = ax.transData.inverted()
    p0 = inv.transform((bb.x0, bb.y0))
    p1 = inv.transform((bb.x1, bb.y1))
    t.remove()
    return p1[0] - p0[0], p1[1] - p0[1]


    # ---------- 节点：框按文字实测尺寸收缩 ----------
class Node:
    def __init__(self, ax, cx, cy, text, fc=WHITE_FC, ec=LINE_EC, fs=FS_BOX,
                 bold=False, lw=LW, ls="-", pad_x=1.6, pad_y=1.2, min_w=0, min_h=0,
                 register=True):
        lines = text.split("\n")
        w_max, h_tot = 0.0, 0.0
        for ln in lines:
            w, h = measure(ax, ln, fs)
            w_max = max(w_max, w)
            h_tot += h
        self.w = max(w_max + 2 * pad_x, min_w)
        self.h = max(h_tot + 2 * pad_y, min_h)
        self.cx, self.cy = cx, cy
        self.text = text
        ax.add_patch(FancyBboxPatch((cx - self.w / 2, cy - self.h / 2), self.w, self.h,
                                     boxstyle="round,pad=0,rounding_size=0.9",
                                     fc=fc, ec=ec, lw=lw, linestyle=ls, zorder=2))
        ax.text(cx, cy, text, ha="center", va="center", fontsize=fs, color=INK,
                fontweight="bold" if bold else "normal", linespacing=1.35, zorder=4)
        # 冲突检测登记：文字 bbox + 框 bbox
        if register:
            DIAGS[-1][2].append((cx - w_max / 2, cy - h_tot / 2,
                                 cx + w_max / 2, cy + h_tot / 2, text.replace("\n", "/")))
            DIAGS[-1][4].append((cx - self.w / 2, cy - self.h / 2,
                                 cx + self.w / 2, cy + self.h / 2, text.split("\n")[0]))

    # 边缘锚点
    def top(self):    return (self.cx, self.cy + self.h / 2)
    def bottom(self): return (self.cx, self.cy - self.h / 2)
    def left(self):   return (self.cx - self.w / 2, self.cy)
    def right(self):  return (self.cx + self.w / 2, self.cy)
    def tport(self, dx=0):  return (self.cx + dx, self.cy + self.h / 2)
    def bport(self, dx=0):  return (self.cx + dx, self.cy - self.h / 2)
    def lport(self, dy=0):  return (self.cx - self.w / 2, self.cy + dy)
    def rport(self, dy=0):  return (self.cx + self.w / 2, self.cy + dy)


# ---------- 连线：边缘到边缘，折线走走廊 ----------
def arr(ax, p1, p2, color=INK, lw=LW, ms=16, dashed=False, z=3):
    ax.add_patch(FancyArrowPatch(p1, p2, arrowstyle="-|>", mutation_scale=ms,
                                 lw=lw, color=color, zorder=z,
                                 linestyle="--" if dashed else "-", shrinkA=0, shrinkB=0))
    DIAGS[-1][3].append((p1, p2, color))


def elbow(ax, pts, color=INK, lw=LW, ms=16, dashed=False):
    ls = "--" if dashed else "-"
    for a, b in zip(pts[:-2], pts[1:-1]):
        ax.plot([a[0], b[0]], [a[1], b[1]], color=color, lw=lw, linestyle=ls,
                solid_capstyle="butt", zorder=2)
        DIAGS[-1][3].append((a, b, color))
    arr(ax, pts[-2], pts[-1], color=color, lw=lw, ms=ms, dashed=dashed)


def connect(ax, n1, n2, mode="tb", color=INK, dashed=False, ms=16):
    """tb: 上框底边 -> 下框顶边；lr: 左框右边 -> 右框左边。"""
    if mode == "tb":
        p1, p2 = n1.bottom(), n2.top()
    elif mode == "bt":
        p1, p2 = n1.top(), n2.bottom()
    elif mode == "lr":
        p1, p2 = n1.right(), n2.left()
    elif mode == "rl":
        p1, p2 = n1.left(), n2.right()
    else:
        raise ValueError(mode)
    arr(ax, p1, p2, color=color, dashed=dashed, ms=ms)


def lab(ax, x, y, s, fs=FS_SUB, ha="center", va="center", color=INK, box=True,
        corridor=False):
    ax.text(x, y, s, fontsize=fs, color=color, ha=ha, va=va, linespacing=1.32, zorder=6,
            bbox=dict(fc="white", ec="none", alpha=0.95, pad=1.2) if box else None)
    if corridor:   # 走廊标签不参与冲突检测（白底覆盖是有意设计）
        return
    # 实测文字 bbox 登记，参与文本×线段/框边冲突检测
    if s:
        w, h = measure(ax, s, fs)
        DIAGS[-1][2].append((x - w / 2 if ha == "center" else (x if ha == "left" else x - w),
                             y - h / 2,
                             x + w / 2 if ha == "center" else (x + w if ha == "left" else x),
                             y + h / 2, s.replace("\n", "/")))


def title(ax, x, y, s, fs=FS_TITLE):
    ax.text(x, y, s, fontsize=fs, fontweight="bold", ha="center", va="center",
            color=INK, zorder=6)


def save(name, check_label=None):
    """存图前做冲突检测：文本×线段、文本×框边、框×框 三类求交。"""
    fig, ax, texts, segs, boxes = DIAGS[-1]
    if check_label:
        fig.canvas.draw()
        problems = []
        # 自检注入：临时构造一条故意穿测试框左边(10,71.5)-(10,84.5)的线段(5,78)->(50,78)
        _selftest_seg = ((5, 78), (50, 78))
        _selftest_left_edge = ((10, 71.5), (10, 84.5))
        if not _seg_cross(_selftest_seg[0], _selftest_seg[1],
                          _selftest_left_edge[0], _selftest_left_edge[1]):
            raise RuntimeError("冲突检测器自检失败：穿框测试线段未被检出（假阴性）")
        for (x0, y0, x1, y1, t) in texts:
            if not t or (x1 - x0) <= 0:
                continue
            for (p1, p2, c) in segs:
                if _bbox_hits_segment(x0 - 0.6, y0 - 0.6, x1 + 0.6, y1 + 0.6, p1, p2):
                    problems.append(("文本×线段", t, f"{p1}->{p2}"))
            for (bx0, by0, bx1, by1, bt) in boxes:
                if not bt:
                    continue
                for sp in [((bx0, by0), (bx1, by0)), ((bx0, by1), (bx1, by1)),
                           ((bx0, by0), (bx0, by1)), ((bx1, by0), (bx1, by1))]:
                    if _bbox_hits_segment(x0 - 0.6, y0 - 0.6, x1 + 0.6, y1 + 0.6, sp[0], sp[1]):
                        problems.append(("文本×框边", t, bt))
        for i in range(len(boxes)):
            for j in range(i + 1, len(boxes)):
                a, b = boxes[i], boxes[j]
                if not a[4] or not b[4]:
                    continue
                if (a[0] - 0.4 < b[2]) and (b[0] - 0.4 < a[2]) and \
                   (a[1] - 0.4 < b[3]) and (b[1] - 0.4 < a[3]):
                    problems.append(("框×框", a[4], b[4]))
        # 线段×框边：连线穿越其他框的边缘（线段与框四边真求交）
        for (p1, p2, c) in segs:
            for (bx0, by0, bx1, by1, bt) in boxes:
                if not bt:
                    continue
                for sp in [((bx0, by0), (bx1, by0)), ((bx0, by1), (bx1, by1)),
                           ((bx0, by0), (bx0, by1)), ((bx1, by0), (bx1, by1))]:
                    if _seg_cross(p1, p2, sp[0], sp[1]):
                        problems.append(("线段×框边", f"{p1}->{p2}", bt))
        if problems:
            print(f"  [WARN] {name}: {len(problems)} 处冲突")
            for tp, x, y in problems[:14]:
                print(f"    [{tp}] '{x}'  x  '{y}'")
        else:
            print(f"  [OK] {name}: 文本/线段/框边/框间零冲突")
    path = os.path.join(OUT_DIR, name)
    fig.savefig(path, dpi=fig.dpi, facecolor="white", bbox_inches=None, pad_inches=0)
    plt.close(fig)
    print("saved:", path)


def _seg_cross(p1, p2, q1, q2):
    """两线段是否真正相交（含共享端点情形则视为接触不算）。"""
    (x1, y1), (x2, y2) = p1, p2
    (x3, y3), (x4, y4) = q1, q2
    d = (x2 - x1) * (y4 - y3) - (y2 - y1) * (x4 - x3)
    if abs(d) < 1e-12:
        return False
    t = ((x3 - x1) * (y4 - y3) - (y3 - y1) * (x4 - x3)) / d
    u = ((x3 - x1) * (y2 - y1) - (y3 - y1) * (x2 - x1)) / d
    return 0 < t < 1 and 0 < u < 1


def _bbox_hits_segment(x0, y0, x1, y1, p1, p2):
    """线段（水平或竖直）与矩形是否相交。"""
    (ax_, ay_), (bx_, by_) = p1, p2
    if abs(ay_ - by_) < 1e-9:   # 水平线 y=ay_
        return (y0 <= ay_ <= y1) and (max(ax_, bx_) >= x0) and (min(ax_, bx_) <= x1)
    if abs(ax_ - bx_) < 1e-9:   # 竖直线 x=ax_
        return (x0 <= ax_ <= x1) and (max(ay_, by_) >= y0) and (min(ay_, by_) <= y1)
    return False


# =====================================================================
# 图1 三层文件结构（v5：带高自适应 + 层间依赖表达 + L3~L0 层级）
# =====================================================================
def fig1():
    W, H = 182, 152
    fig, ax = new_ax(W, H)
    title(ax, W / 2, 147, "挑战点10 三层文件结构划分（quadcopter/）")

    # ---- 图例 ----
    ly = 138
    items = [(AMBER_FC, AMBER_EC, "本挑战点新写"),
             (BLUE_FC, BLUE_EC, "挑战点1–9移植/改写"),
             (GRAY_FC, GRAY_EC, "CubeMX/工具生成")]
    lx = 26
    for fc, ec, t in items:
        ax.add_patch(Rectangle((lx - 0.5, ly - 1.8), 4.2, 3.6, fc=fc, ec=ec, lw=1.0, zorder=3))
        ax.text(lx + 4.9, ly, t, fontsize=FS_SUB, ha="left", va="center", color=INK, zorder=3)
        lx += 4.9 + len(t) * 4.1 + 11

    # ---- 数据 ----
    app_specs = [
        ("app_state.c/.h", "六态状态机\n解锁判定"),
        ("app_link.c/.h", "蓝牙命令\n与遥测"),
        ("app_display.c/.h", "OLED布局\n与分片推送"),
        ("app_sched.c/.h", "初始化顺序\n周期调度"),
    ]
    mod_specs = [
        ("sbus.c/.h", "DMA+IDLE 帧接收\n（挑战点8）"),
        ("motor.c/.h", "四路PWM+爬坡\n（挑战点6）"),
        ("hm10.c/.h", "按行取命令\n（挑战点5）"),
        ("gy86.c/.h", "三器件驱动\n（挑战点4）"),
        ("oled.c/.h", "江协OLED改写\n（分片刷新）"),
    ]
    bsp_specs = [
        ("board.h", "引脚·阈值宏", AMBER_FC, AMBER_EC),
        ("led.c/.h", "PA5 指示灯\n（挑战点1/9）", BLUE_FC, BLUE_EC),
        ("timebase.c/.h", "10ms时基·DWT延时", AMBER_FC, AMBER_EC),
        ("soft_i2c.c/.h", "软件I2C·总线恢复\n（挑战点4）", BLUE_FC, BLUE_EC),
    ]

    # ---- 几何 ----
    BX, BW = 24, 138          # 主带区域（左侧留出 L 标签列）
    HDR_H = 6.0
    PAD_TOP, PAD_BOT = 2.6, 3.2
    GAP_BAND = 6.0             # 带间走廊（容纳层间“调用”箭头）

    def node_height(name, desc):
        w, h = measure(ax, name, FS_NAME - 1)
        for ln in desc.split("\n"):
            _, dh = measure(ax, ln, FS_NAME - 1)
            h += dh
        return h

    def col_cxs(n_cols):
        step = BW / n_cols
        return [BX + step * (i + 0.5) for i in range(n_cols)]

    def build_band(y_top, level_tag, header, specs, fcs, ecs):
        """带高 = 标题 + 最大框高 + padding；文件框居中；左侧 L 标签。返回带底 y0。"""
        fh = max(node_height(n, d) for n, d in specs)
        total = HDR_H + PAD_TOP + fh + PAD_BOT
        y0 = y_top - total
        ec = {"L3": "#9C5700", "L2": "#2E5A88", "L1": "#7A7A00"}[level_tag]
        ax.add_patch(FancyBboxPatch((BX, y0), BW, total,
                                    boxstyle="round,pad=0,rounding_size=1.6",
                                    fc="#FCFCFC", ec=ec, lw=1.8, zorder=1))
        ax.text(BX + 3, y_top - HDR_H / 2, header, fontsize=FS_HEAD, fontweight="bold",
                ha="left", va="center", color=ec, zorder=4)
        ax.text(13, y_top - total / 2, level_tag + "\n" +
                {"L3": "应用层", "L2": "驱动层", "L1": "板级层"}[level_tag],
                fontsize=FS_SUB, fontweight="bold", ha="center", va="center",
                color=ec, linespacing=1.6, zorder=4)
        cy = y0 + PAD_BOT + fh / 2
        nodes = []
        for (nm, ds), cx, fc, ecol in zip(specs, col_cxs(len(specs)), fcs, ecs):
            nodes.append(Node(ax, cx, cy, nm + "\n" + ds, fc=fc, ec=ecol,
                              fs=FS_NAME - 1, min_w=26))
        return y0, nodes

    # ---- 自上而下布局 ----
    y_top = 130
    y0_app, _ = build_band(y_top, "L3",
                           "application/  应用层 —— 决定“什么时候允许输出”",
                           app_specs, [AMBER_FC] * 4, [AMBER_EC] * 4)

    y_top_m = y0_app - GAP_BAND
    y0_mod, _ = build_band(y_top_m, "L2",
                           "modules/  驱动层 —— 只回答“输出多少脉宽”",
                           mod_specs, [BLUE_FC] * 5, [BLUE_EC] * 5)
    ax.text(col_cxs(5)[3], y0_mod - 2.6, "另含 oled_data.c/.h（字库）",
            fontsize=FS_SUB - 0.5, ha="center", va="center", color="#4A4A4A", zorder=4)

    y_top_b = y0_mod - GAP_BAND - 2.6
    y0_bsp, _ = build_band(y_top_b, "L1",
                           "bsp/  板级支持层 —— 换板子只改这一层",
                           [(n, d) for n, d, _, _ in bsp_specs],
                           [f for _, _, f, _ in bsp_specs],
                           [e for _, _, _, e in bsp_specs])

    # ---- Core 生成代码（L0） ----
    y_top_c = y0_bsp - GAP_BAND
    core_hdr = "Core/  CubeMX 生成 —— 手写代码仅限 USER CODE 段"
    core_body = "main.c · gpio.c · tim.c · usart.c · stm32f4xx_it.c · stm32f4xx_hal_conf.h …"
    _, h_b = measure(ax, core_body, FS_SUB - 0.5)
    total_c = HDR_H + 2.4 + h_b + PAD_BOT
    y0_c = y_top_c - total_c
    ax.add_patch(FancyBboxPatch((BX, y0_c), BW, total_c,
                                boxstyle="round,pad=0,rounding_size=1.6",
                                fc=GRAY_FC, ec=GRAY_EC, lw=1.8, zorder=1))
    ax.text(BX + 3, y_top_c - HDR_H / 2, core_hdr, fontsize=FS_HEAD, fontweight="bold",
            ha="left", va="center", color="#555555", zorder=4)
    ax.text(BX + 3, y0_c + PAD_BOT + h_b / 2, core_body, fontsize=FS_SUB - 0.5,
            ha="left", va="center", color="#555555", zorder=4)
    ax.text(13, y_top_c - total_c / 2, "L0\n生成代码", fontsize=FS_SUB, fontweight="bold",
            ha="center", va="center", color="#555555", linespacing=1.6, zorder=4)

    # 附属：启动文件 + Keil 工程（虚线框，归入 L0 生成代码）
    n_start = Node(ax, 62, y0_c - 13, "startup_stm32f401xe.s\n（启动文件，工具链生成）",
                   GRAY_FC, GRAY_EC, fs=FS_SUB, lw=1.3, ls="--")
    n_proj = Node(ax, 136, y0_c - 13, "MDK-ARM/quadcopter.uvprojx\n（Keil工程，含三层分组）",
                  GRAY_FC, GRAY_EC, fs=FS_SUB - 0.5, lw=1.3, ls="--")

    # ---- 层间“调用”箭头（中央走廊） ----
    mid = BX + BW / 2
    arr(ax, (mid, y0_app), (mid, y_top_m), color="#666666")
    lab(ax, mid + 4.2, (y0_app + y_top_m) / 2, "调用", fs=FS_SUB - 0.5, box=False,
        color="#666666")
    arr(ax, (mid, y0_mod - 2.6), (mid, y_top_b), color="#666666")
    lab(ax, mid + 4.2, (y0_mod - 2.6 + y_top_b) / 2, "调用", fs=FS_SUB - 0.5, box=False,
        color="#666666")

    # ---- 底部依赖方向说明 ----
    ax.text(W / 2, 8, "依赖方向：application → modules → bsp → 硬件（Core 提供外设初始化与中断入口）",
            fontsize=FS_SUB, ha="center", va="center", color="#4A4A4A", zorder=6,
            bbox=dict(fc="white", ec="none", alpha=0.95, pad=1.2))

    save("图1_文件结构.png", check_label=True)

# =====================================================================
# 图2 初始化流程
# =====================================================================
def fig2():
    W, H = 165, 208
    fig, ax = new_ax(W, H)
    title(ax, W / 2, 203, "上电初始化流程（main.c → App_Init）")

    # 左列主流程：node 自动收缩，间距=节点实际高度之和+gap
    left_specs = [
        ("上电 / 复位", WHITE_FC, LINE_EC, False),
        ("HAL_Init()（SysTick 1ms 开始）", WHITE_FC, LINE_EC, False),
        ("SystemClock_Config()（HSI 16MHz）", WHITE_FC, LINE_EC, False),
        ("MX_GPIO_Init()\nPA5推挽；PB3/PB6/PB9/PB10 开漏+上拉", WHITE_FC, LINE_EC, False),
        ("MX_USART1_UART_Init()\n（9600 8N1，蓝牙）", WHITE_FC, LINE_EC, False),
        ("MX_TIM3_Init()\nPSC=159，ARR=1999，Pulse=100", WHITE_FC, LINE_EC, False),
        ("MX_USART6_UART_Init()\n（100000 8E2，SBUS）", WHITE_FC, LINE_EC, False),
        ("App_Init()\n（展开见右侧）", AMBER_FC, AMBER_EC, True),
        ("清掉积压的 10ms 标志", AMBER_FC, AMBER_EC, False),
        ("while (1) { App_Loop(); }\n进入 10ms 主循环（→ 图3）", AMBER_FC, AMBER_EC, True),
    ]
    GAP = 4.5
    cx = 47
    nodes = []
    y = 196
    for t, fc, ec, b in left_specs:
        n = Node(ax, cx, y, t, fc=fc, ec=ec, fs=FS_BOX - 1, bold=b, min_w=52)
        nodes.append(n)
        y -= n.h + GAP
    for i in range(len(nodes) - 1):
        connect(ax, nodes[i], nodes[i + 1], "tb")

    # 右列 App_Init 展开
    right_specs = [
        ("Timebase_Init()（必须最先：\nDWT 微秒延时依赖）", True),
        ("LED_Init()", False),
        ("Motor_Init()（四路最低油门）", False),
        ("SBUS_Init()（DMA+空闲中断）", False),
        ("HM10_Init()（环形缓冲）", False),
        ("GY86_Init()（I2C 扫描配置）", False),
        ("Display_Init()（OLED）", False),
        ("Link_Init()", False),
        ("MainCtrl_Init()（汇总自检位图\n0x1F；通过则自动零偏校准）", False),
    ]
    rcx = 126
    rnodes = []
    y = 182
    for t, b in right_specs:
        n = Node(ax, rcx, y, t, fc=AMBER_FC, ec=AMBER_EC, fs=FS_BOX - 1, bold=b, min_w=54)
        rnodes.append(n)
        y -= n.h + 3.6
    for i in range(len(rnodes) - 1):
        connect(ax, rnodes[i], rnodes[i + 1], "tb")

    # App_Init 框 -> 右列首；右列尾 -> 清标志框（走两列之间的空白走廊）
    app_n = nodes[7]
    elbow(ax, [app_n.right(), (94, app_n.cy), (94, rnodes[0].cy), rnodes[0].left()])
    clear_n = nodes[8]
    elbow(ax, [rnodes[-1].left(), (86, rnodes[-1].cy), (86, clear_n.cy), clear_n.right()])
    save("图2_初始化流程.png", check_label=True)


# =====================================================================
# 图3 10ms 主循环调度
# =====================================================================
def fig3():
    W, H = 184, 158
    fig, ax = new_ax(W, H)
    title(ax, W / 2, 153, "10ms 主循环调度（App_Loop 的一个周期）")

    # 左列
    n_systick = Node(ax, 25, 126, "SysTick 中断\n每 1ms 一次", fs=FS_BOX - 1, min_w=34)
    n_div = Node(ax, 25, 103, "分频计数到 10\n置 flag_10ms", fs=FS_BOX - 1, min_w=34)
    n_take = Node(ax, 25, 80, "主循环取走标志\n（关中断临界区）", fs=FS_BOX - 1, min_w=34, bold=True)
    n_wfi = Node(ax, 25, 52, "标志未到 →\n__WFI() 睡眠等待", fs=FS_BOX - 1, min_w=34)

    connect(ax, n_systick, n_div, "tb")
    connect(ax, n_div, n_take, "tb")
    # 取标志 -> WFI：箭头贴框 + 分支标签
    arr(ax, n_take.bottom(), n_wfi.top(), dashed=True)
    lab(ax, 25 + 7.5, (n_take.cy - n_wfi.cy) / 2 + n_wfi.cy, "标志未到", fs=FS_SUB - 0.5,
        box=False, color="#4A4A4A", ha="left")
    # WFI 醒来后回到“取标志”：左侧框外走廊回环（走廊在两框左缘再外 4 单位）
    corr_x = min(n_wfi.cx - n_wfi.w / 2, n_take.cx - n_take.w / 2) - 4
    elbow(ax, [n_wfi.lport(-2.5), (corr_x, n_wfi.cy - 2.5), (corr_x, n_take.cy + 2.5),
               n_take.lport(2.5)], dashed=True)
    lab(ax, (corr_x + 5), (n_wfi.cy + n_take.cy) / 2, "醒来后\n重取标志", fs=FS_SUB - 0.5,
        box=False, color="#4A4A4A", ha="left")

    # 右侧容器
    ax.add_patch(FancyBboxPatch((56, 15), 122, 122,
                                boxstyle="round,pad=0,rounding_size=1.8",
                                fc="#FBFBFB", ec="#2E5A88", lw=1.8, zorder=1))
    ax.text(117, 131.5, "while (1) { App_Loop(); }  ——  每 10ms 一个周期",
            fontsize=FS_HEAD, fontweight="bold", ha="center", va="center", color="#2E5A88", zorder=4)

    tasks = [
        ("SBUS_Task()  取帧·校验·解包", "10ms · ≈0.7ms"),
        ("GY86_ReadImu()  读 IMU", "10ms · ≈0.8ms；HMC 20ms"),
        ("GY86_Task()  气压计状态机", "100ms一步 · ≈0.2ms"),
        ("MainCtrl_Run10ms()  状态机", "10ms · <0.1ms"),
        ("Motor_Task()  爬坡输出", "50ms一格 · <0.1ms"),
        ("Link_Task()  命令与遥测", "200ms遥测 · <0.2ms"),
        ("Display_Task()  显存推送", "10ms推32列 · ≈1.1ms"),
        ("CheckLoopTime()  周期核对", "10ms（E10）"),
    ]
    # 任务框：宽度统一 96（框内两栏文字：任务名 + 耗时注释，各留 2 单位内边距）
    BW = 96
    ys = [117, 104, 91, 78, 65, 52, 39, 26]
    for y, (t, note) in zip(ys, tasks):
        ax.add_patch(FancyBboxPatch((68, y - 5.5), BW, 11,
                                    boxstyle="round,pad=0,rounding_size=0.9",
                                    fc=WHITE_FC, ec=LINE_EC, lw=LW, zorder=2))
        ax.text(70, y, t, fontsize=FS_BOX - 1, ha="left", va="center", color=INK, zorder=4)
        ax.text(162, y, note, fontsize=FS_SUB - 0.5, ha="right", va="center", color="#4A4A4A", zorder=4)
    for a, b in zip(ys[:-1], ys[1:]):
        arr(ax, (117, a - 5.5), (117, b + 5.5))

    # 左列取标志 -> 容器首任务；容器尾 -> 回左列
    elbow(ax, [n_take.right(), (50, n_take.cy), (50, 117), (68, 117)])
    lab(ax, (50 + 2.5), (n_take.cy + 117) / 2, "标志到 →\n执行任务", fs=FS_SUB - 0.5,
        box=False, color="#4A4A4A", ha="left")
    elbow(ax, [(68, 26), (50, 26), (50, n_wfi.cy), n_wfi.right()])

    ax.text(92, 9, "flag==2（上一周期被错过）→ NoteOverrun()：与“本周期耗时”分别累计，\n连续 3 次 → PROTECTED（E10）",
            fontsize=FS_SUB, ha="center", va="center", color="#4A4A4A", zorder=6, linespacing=1.35,
            bbox=dict(fc="white", ec="none", alpha=0.95, pad=1.2))
    arr(ax, (117, 15.5), (117, 17.5), color="#4A4A4A", ms=14)
    save("图3_主循环调度.png", check_label=True)


# =====================================================================
# 图4 六态状态机
# =====================================================================
def fig4():
    W, H = 198, 164
    fig, ax = new_ax(W, H)
    title(ax, W / 2, 159, "六态状态机与迁移条件（app_state.c）")

    def state(cx, cy, name, sub):
        return Node(ax, cx, cy, name + "\n" + sub, fs=FS_BOX, bold=False, min_w=52, min_h=13)

    n_calib = state(36, 128, "CALIBRATING", "陀螺零偏校准·四路最低")
    n_locked = state(36, 78,  "LOCKED", "上电/复位进入（BR01）")
    n_test = state(36, 28,  "TEST", "单通道限幅限时")
    n_armed = state(104, 78, "ARMED", "解锁待命·四路仍最低")
    n_run = state(104, 128, "RUNNING", "油门映射1000–1300us")
    # PROTECTED：双圈吸收态（右移+微缩，避免与 ARMED 水平重叠）
    pcx, pcy = 168, 78
    ax.add_patch(Ellipse((pcx, pcy), 56, 26, fc=WHITE_FC, ec="#8B1A1A", lw=2.0, zorder=2))
    ax.add_patch(Ellipse((pcx, pcy), 48, 19, fc="#FFFFFF", ec="#8B1A1A", lw=1.3, zorder=3))
    ax.text(pcx, pcy + 2, "PROTECTED", fontsize=FS_BOX + 1, fontweight="bold", ha="center", va="center", zorder=5)
    ax.text(pcx, pcy - 4.5, "四路最低·锁存故障码", fontsize=FS_SUB, ha="center", va="center",
            color="#4A4A4A", zorder=5)
    # 椭圆按收缩矩形登记：箭头贴外圈曲线不算穿框，深穿越仍可检出
    DIAGS[-1][4].append((pcx - 23, pcy - 10, pcx + 23, pcy + 10, "PROTECTED椭圆"))

    # LOCKED <-> ARMED（上下双箭头：端点由框几何锚点派生，走 x∈[62,78] 走廊）
    arr(ax, n_locked.rport(4), n_armed.lport(4))          # (62,82) -> (78,82)
    lab(ax, 70, 89, "手势或 ARM 命令\n（五条件通过）", fs=FS_SUB - 0.5)
    arr(ax, n_armed.lport(-4), n_locked.rport(-4))        # (78,74) -> (62,74)
    lab(ax, 70, 68, "DISARM 命令", fs=FS_SUB - 0.5)

    # LOCKED <-> CALIBRATING（左右双竖线走 x=31/41 走廊，标签分置两侧避让）
    arr(ax, (31, 84.5), (31, 121.5))
    lab(ax, 29, 103, "CAL命令/自检通过\n后自动一次", fs=FS_SUB - 0.5, ha="right")
    arr(ax, (41, 121.5), (41, 84.5))
    lab(ax, 43.5, 103, "完成/超时（2s）", fs=FS_SUB - 0.5, ha="left")

    # LOCKED <-> TEST（同上，标签分置两侧）
    arr(ax, (31, 71.5), (31, 34.5))
    lab(ax, 29, 53, "TEST ch pulse dur 命令", fs=FS_SUB - 0.5, ha="right")
    arr(ax, (41, 34.5), (41, 71.5))
    lab(ax, 43.5, 53, "到时 / DISARM", fs=FS_SUB - 0.5, ha="left")

    # ARMED -> RUNNING
    arr(ax, (104, 84.5), (104, 121.5))
    lab(ax, 109, 103, "油门先回最低、\n再抬起", fs=FS_SUB - 0.5, ha="left")

    # RUNNING -> LOCKED（左下折线：RUNNING 底边出发，经 y=95 走廊入 LOCKED 顶边）
    elbow(ax, [n_run.bport(-8), (96, 95), (56, 95), n_locked.tport(20)])
    lab(ax, 76, 98.5, "油门最低保持 300ms", fs=FS_SUB - 0.5)

    # ARMED -> PROTECTED（链路超时）：上折线入场，起点由 ARMED 顶边锚点派生
    elbow(ax, [n_armed.tport(-18), (86, 92), (150, 92), (150, 88)], color="#8B1A1A")
    lab(ax, 114, 96, "链路超时", fs=FS_SUB - 0.5, color="#8B1A1A")
    # RUNNING -> PROTECTED（链路超时）：RUNNING 右缘出发，椭圆顶部入场
    elbow(ax, [n_run.rport(-4), (168, 124), (168, 91)], color="#8B1A1A")
    lab(ax, 150, 118, "链路超时", fs=FS_SUB - 0.5, color="#8B1A1A")

    # 任意非保护状态 -> PROTECTED（虚线）：椭圆底部入场（底点 y=65）
    Node(ax, 104, 26, "任意非保护状态：\nIMU 失效 >50ms（E01）；\n周期连续 3 次超时（E10）",
         "#FBECEC", "#8B1A1A", fs=FS_SUB - 0.5, ls="--", lw=1.4, min_w=60)
    elbow(ax, [(104, 33), (104, 55), (168, 55), (168, 65)], color="#8B1A1A", dashed=True)

    lab(ax, 168, 48, "吸收态：仅断电/复位退出（BR03）", fs=FS_SUB - 0.5, color="#8B1A1A")

    ax.text(99, 8, "状态只能由 app_state.c 内的 static 迁移函数改变；其他模块仅能通过命令函数提出请求",
            fontsize=FS_SUB, ha="center", va="center", color="#4A4A4A", zorder=6,
            bbox=dict(fc="white", ec="none", alpha=0.95, pad=1.2))
    save("图4_状态机.png", check_label=True)


# =====================================================================
# 图5 解锁（ARM）判定
# =====================================================================
def fig5():
    W, H = 158, 200
    fig, ax = new_ax(W, H)
    title(ax, W / 2, 195, "解锁（ARM）五项判定流程（ArmCheck）")

    n_req = Node(ax, 46, 176, "解锁请求\n手势：CH3最低≥500ms后抬起；或ARM命令", fs=FS_BOX - 1, min_w=60)

    def diamond(cy, text):
        cx = 46
        dw, dh = 60, 21
        pts = [(cx, cy + dh / 2), (cx + dw / 2, cy), (cx, cy - dh / 2), (cx - dw / 2, cy)]
        ax.add_patch(Polygon(pts, closed=True, fc=DEC_FC, ec=LINE_EC, lw=1.6, zorder=2))
        ax.text(cx, cy, text, fontsize=FS_BOX - 1, ha="center", va="center",
                linespacing=1.3, zorder=4)

    dec_ys = [150, 126, 102, 78, 54, 30]
    texts = ["当前状态 == LOCKED？", "自检位图 == 0x1F？",
             "陀螺零偏校准有效？\n（calib_valid==1）", "遥控链路有效？\n（link_ok==1）",
             "油门在最低？", "fault == NONE？"]
    for y, t in zip(dec_ys, texts):
        diamond(y, t)

    n_pass = Node(ax, 46, 12, "全部通过 → ToArmed()\n进入 ARMED（输出仍为最低油门）",
                  AMBER_FC, AMBER_EC, fs=FS_BOX - 1, bold=True, min_w=62)

    # 解锁请求 -> 第一个菱形（此前缺）
    arr(ax, n_req.bottom(), (46, dec_ys[0] + 10.5))
    for a, b in zip(dec_ys[:-1], dec_ys[1:]):
        arr(ax, (46, a - 10.5), (46, b + 10.5))
    arr(ax, (46, dec_ys[-1] - 10.5), n_pass.top())
    lab(ax, 49, 21, "是", fs=FS_SUB, box=False, ha="left")

    rejs = [
        (150, "ERR,E05,STATE\n（仅ARM命令路径）", 15),
        (126, "拒绝位 bit0\n（0x01）", 12),
        (102, "拒绝位 bit1\n（0x02）", 12),
        (78,  "拒绝位 bit2\n（0x04）", 12),
        (54,  "拒绝位 bit3\n（0x08）", 12),
        (30,  "拒绝位 bit4\n（0x10）", 12),
    ]
    for y, t, h in rejs:
        Node(ax, 122, y, t, "#FBECEC", "#8B1A1A", fs=FS_SUB, lw=1.4, min_w=54)
        arr(ax, (75, y), (95, y), color="#8B1A1A")
        lab(ax, 84, y + 5.5, "否", fs=FS_SUB, box=False, color="#8B1A1A")

    # 汇总框（上移进画布）
    Node(ax, 122, 11, "拒绝位图（可多项同置）\n应答 EVT,ARM,REJ=<hex2>\n与 ST 行 arm_reject 同源",
         "#FBECEC", "#8B1A1A", fs=FS_SUB - 0.5, ls="--", lw=1.4, min_w=56)
    bus_x = 149
    ax.plot([bus_x, bus_x], [11, 150], color="#8B1A1A", lw=1.1, linestyle="--", zorder=1)
    for y, _, h in rejs:
        ax.plot([149, bus_x], [y, y], color="#8B1A1A", lw=1.1, linestyle="--", zorder=1)

    save("图5_解锁判定.png", check_label=True)


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    fig1()
    fig2()
    fig3()
    fig4()
    fig5()
    print("done")
