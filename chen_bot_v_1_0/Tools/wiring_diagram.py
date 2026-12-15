"""chen_bot_v_1_0 wiring diagram V1.5.4 (PC wired + BLE remote, V3.2 hardware).

V1.5.4 is a motor/safety revision on the frozen V1.5.3M1/M1a hardware baseline:
no connector, pin, power rail or firmware peripheral is changed.  The drawing
adds the TB6612 H1/H2 terminal map, the ULN2003A -> K1/K2 coil path, the
encoder VCC/GND/A/B view and the restored V1.5.4 safety policy.

Green = documented / plan basis (not physical verification), yellow = pending /
hardware check, red = risk / hard constraint.  All signals use MCU pin names.

Outputs: ../diag_photo/wiring_<version>.png and .pdf (default v1.5.4).
The frozen V1.5.3 files are protected: the script refuses to write v1.5.3.

Usage:
    python wiring_diagram.py                 # v1.5.4, 2026-12-15
    python wiring_diagram.py --version v1.5.4 --date 2026-12-15
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[2] / "diag_photo"
DEFAULT_VERSION = "v1.5.4"
DEFAULT_DATE = "2026-12-15"
FROZEN_BASELINE = "V1.5.3M1/M1a"
FROZEN_OUTPUT_VERSIONS = ("v1.5.3",)

W, H = 2600, 2140

GREEN = (24, 120, 60)
YELLOW = (198, 140, 20)
RED = (200, 32, 32)
POWER = (176, 42, 42)
SIGNAL = (30, 78, 150)
TEXT = (25, 25, 25)
MUTED = (90, 90, 90)

# Audit records (reset at the start of main()).
TEXT_LOG: list[tuple[float, float, float, float, str]] = []
SEG_LOG: list[tuple[float, float, float, float]] = []
BOXES: list[tuple[float, float, float, float, str]] = []
BOX_OWNED: set[int] = set()
BREAKS: list[str] = []


def reset_audit() -> None:
    TEXT_LOG.clear()
    SEG_LOG.clear()
    BOXES.clear()
    BOX_OWNED.clear()
    BREAKS.clear()


def font(size, bold=False):
    return ImageFont.truetype(rf"C:\Windows\Fonts\{'msyhbd.ttc' if bold else 'msyh.ttc'}", size)


F_T = font(34, True)
F_B = font(19, True)
F_L = font(16)
F_S = font(15)
F_TB = font(16)


def text(d, xy, s, fnt, fill=TEXT):
    """Draw one text item and record its bbox for the layout audit."""
    x, y = xy
    d.text((x, y), s, font=fnt, fill=fill)
    bbox = d.textbbox((x, y), s, font=fnt)
    TEXT_LOG.append((bbox[0], bbox[1], bbox[2], bbox[3], s))


def box(d, x, y, w, h, title, lines, edge):
    """Rounded module box; records width/height overflow for the audit."""
    d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=edge, width=3, fill="white")
    BOXES.append((x, y, w, h, title))
    owned: set[int] = set()
    if d.textlength(title, font=F_B) > w - 24:
        BREAKS.append(f"box title overflow ({w}px): {title!r}")
    need = 34 + len(lines) * 21 + 6
    if need > h:
        BREAKS.append(f"box too short ({h}px need {need}px): {title!r}")
    owned.add(len(TEXT_LOG))
    text(d, (x + 12, y + 8), title, F_B)
    for i, line in enumerate(lines):
        if d.textlength(line, font=F_L) > w - 24:
            BREAKS.append(f"box line overflow ({w}px): {line!r}")
        owned.add(len(TEXT_LOG))
        text(d, (x + 12, y + 34 + i * 21), line, F_L)
    BOX_OWNED.update(owned)


def seg(d, x0, y0, x1, y1, color, width=3):
    d.line([(x0, y0), (x1, y1)], fill=color, width=width)
    SEG_LOG.append((x0, y0, x1, y1))


def line(d, pts, color, width=3):
    d.line(pts, fill=color, width=width, joint="curve")
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        SEG_LOG.append((x0, y0, x1, y1))


def arrow(d, x0, y0, x1, y1, color):
    seg(d, x0, y0, x1, y1, color)
    d.ellipse([x1 - 5, y1 - 5, x1 + 5, y1 + 5], fill=color)


def label(d, x, y, s, color):
    text(d, (x, y), s, F_S, color)


def _seg_rect_intersects(x0, y0, x1, y1, rx0, ry0, rx1, ry1):
    """Liang-Barsky segment/rect intersection."""
    dx, dy = x1 - x0, y1 - y0
    p = (-dx, dx, -dy, dy)
    q = (x0 - rx0, rx1 - x0, y0 - ry0, ry1 - y0)
    u0, u1 = 0.0, 1.0
    for pi, qi in zip(p, q):
        if pi == 0:
            if qi < 0:
                return False
        else:
            t = qi / pi
            if pi < 0:
                if t > u1:
                    return False
                if t > u0:
                    u0 = t
            else:
                if t < u0:
                    return False
                if t < u1:
                    u1 = t
    return True


def audit(w, h, name):
    problems = list(BREAKS)
    for x0, y0, x1, y1, s in TEXT_LOG:
        if x0 < 2 or y0 < 2 or x1 > w - 2 or y1 > h - 2:
            problems.append(f"text out of canvas: {s!r} ({x0:.0f},{y0:.0f},{x1:.0f},{y1:.0f})")
    n = len(TEXT_LOG)
    for i in range(n):
        a = TEXT_LOG[i]
        for j in range(i + 1, n):
            b = TEXT_LOG[j]
            ox = min(a[2], b[2]) - max(a[0], b[0])
            oy = min(a[3], b[3]) - max(a[1], b[1])
            if ox > 2 and oy > 2:
                problems.append(f"text overlap {ox:.0f}x{oy:.0f}: {a[4]!r} <-> {b[4]!r}")
    for x0, y0, x1, y1, s in TEXT_LOG:
        for sx0, sy0, sx1, sy1 in SEG_LOG:
            if _seg_rect_intersects(sx0, sy0, sx1, sy1, x0 - 2, y0 - 2, x1 + 2, y1 + 2):
                problems.append(
                    f"wire crosses text: {s!r} {sx0:.0f},{sy0:.0f}-{sx1:.0f},{sy1:.0f}")
    for idx, (x0, y0, x1, y1, s) in enumerate(TEXT_LOG):
        if idx in BOX_OWNED:
            continue
        for bx, by, bw, bh, bt in BOXES:
            if x1 > bx + 1 and x0 < bx + bw - 1 and y1 > by + 1 and y0 < by + bh - 1:
                problems.append(f"free text overlaps box {bt!r}: {s!r}")
    if problems:
        print(f"[audit] {name}: {len(problems)} issue(s)", file=sys.stderr)
        for item in problems[:40]:
            print("  -", item, file=sys.stderr)
        raise SystemExit(1)
    print(f"[audit] {name}: text/wire/box layout OK "
          f"({len(TEXT_LOG)} texts, {len(SEG_LOG)} wire segments, {len(BOXES)} boxes)")


def parse_args():
    ap = argparse.ArgumentParser(description="Generate the chen_bot wiring diagram PNG/PDF.")
    ap.add_argument("--version", default=DEFAULT_VERSION,
                    help="output version, e.g. v1.5.4 (default: v1.5.4); v1.5.3 is frozen")
    ap.add_argument("--date", default=DEFAULT_DATE, help="revision date shown in the header")
    ap.add_argument("--out", default=str(OUT), help="output directory (default: diag_photo)")
    return ap.parse_args()


def resolve_version(raw):
    v = raw.strip().lower()
    if not v.startswith("v"):
        v = "v" + v
    if not re.fullmatch(r"v\d+\.\d+\.\d+", v):
        raise SystemExit(f"invalid --version {raw!r}; expected e.g. v1.5.4")
    if v in FROZEN_OUTPUT_VERSIONS or v.startswith("v1.5.3"):
        raise SystemExit(
            f"refusing to write {v}: the frozen V1.5.3 PNG/PDF files must stay byte-identical")
    return v


def main():
    args = parse_args()
    version = resolve_version(args.version)
    ver = version[1:]               # 1.5.4
    vlabel = "V" + ver              # V1.5.4
    out_dir = Path(args.out)
    reset_audit()

    img = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(img)

    # ---------------------------------------------------------------- header
    text(d, (40, 20),
         f"chen_bot_v_1_0 接线图 {vlabel}（PC 有线 + BLE 遥控 · PE2 互锁恢复 · 硬件沿用 {FROZEN_BASELINE}）",
         F_T)
    text(d, (44, 64),
         f"版本 {vlabel} ｜ {args.date} ｜ 冻结基线 {FROZEN_BASELINE}（硬件未改） ｜ 红=电源 蓝=信号 ｜ "
         "引脚一律用 MCU 引脚名 ｜ 绿=资料口径 黄=待确认 红=风险/硬约束",
         F_S, MUTED)
    lx = 44
    for legend, color in (("绿框：资料/方案口径", GREEN),
                          ("黄框：待确认/硬件复核", YELLOW),
                          ("红框：风险/硬约束", RED)):
        d.rounded_rectangle([lx, 96, lx + 26, 122], radius=5, outline=color, width=3)
        text(d, (lx + 34, 99), legend, F_S, color)
        lx += 240

    d.rounded_rectangle([W - 390, 88, W - 40, 146], radius=10, outline=GREEN, width=3)
    text(d, (W - 374, 96), f"{vlabel} 现行版", F_B, GREEN)
    text(d, (W - 374, 122), f"固件 / PC / Android {ver}", F_S, GREEN)

    # ------------------------------------------------------ left: power feeds
    # Branch boxes are deliberately not chained with series arrows: FUSE1-4
    # are four parallel branches of P41-201A (see the power diagram).
    box(d, 40, 150, 420, 142, "4S 3300mAh 30C（16.8V 满电）",
        ["XT60 输出；15A 慢断主保险串电池正极",
         "P41-201A 四路分线：FUSE1–4 → U1–U4",
         "PC4 = ADC1_INP4，11 倍分压（未两点标定）",
         "FUSE1–4 实际安培数待拆读（V3.2 B-03）"], GREEN)
    box(d, 40, 318, 420, 118, "FUSE4 → U4 → XT30 → MC02 VIN",
        ["12–24V 常电（H-03）；急停后主控仍工作",
         "VIN 座型/极性待复核（V3.2 B-05）",
         "板载 3.3V LDO；可控 5V@2A 未启用（PC13–15）"], GREEN)
    box(d, 40, 462, 420, 118, "FUSE2 → U2 → LM2596S → 13.0V",
        ["只给继电器线圈（经急停 NC1）",
         "长期 ≤2.5A（V3.2 口径，未实测）",
         "线圈约 140mA/只（V3.2 估算，未实测）"], GREEN)
    box(d, 40, 606, 420, 142, "FUSE3 → U3 → DFR0831 → 5V / 4A",
        ["FUSE3 在降压输入侧；编码器 VCC 取 5V",
         "另经 K1(30/87) → TB6612 VM（5V）",
         "5V 支路峰值按 V3.2 估算 ≈2.9A / 4A",
         "过流靠限时/占空比预算，不依赖保险值"], GREEN)
    box(d, 40, 774, 420, 162, "FUSE1 → U1 → K2(30/87) → UBEC-8A",
        ["ASSAN UBEC-8A：6–36V → 7.4V，8A/16A 峰",
         "K2 断 16.8V 输入侧；输出只给 LD-220MG",
         "堵转按 2.4–3A 校核，8A 余量 ≥2.7 倍（估算）",
         "FUSE1 实际安培数待拆读（B-03）",
         "输出− → TB-2512 位4；严禁拨 8.4V 档"], GREEN)

    # -------------------------------------------------- left: safety chain
    box(d, 40, 962, 420, 162, "蘑菇头急停 LA38（2NC）",
        ["NC1：串 13V 线圈回路（硬件切断）",
         "NC2 → PE2：闭合=健康；断开=FAULT_ESTOP",
         "V1.5.4：PE2 恢复互锁，断动力并清指令",
         "急停旋出后不自动恢复，须再按 PE3 才能 ARM",
         "急停只切约 140mA 线圈回路（V3.2 估算）"], GREEN)
    box(d, 40, 1150, 420, 184, "绿色再使能按钮 ZA2EE101（NO）",
        ["一端 → PE3，另一端 → TB-2512 位10",
         "按下闭合（40ms 消抖）；单次确认 60s 窗口",
         "V1.5.4 必按：上电/复位、硬故障、长断链、重连",
         "以及急停释放后；普通 STOP/软故障可直接再 ARM",
         "PE3 仅在非激活状态有效；运行中须用 STOP/DISARM"], GREEN)
    box(d, 40, 1360, 420, 162, "TB-2512 共地母排（位1–11 短接）",
        ["位1 ← 电池负极（14AWG 单点）；位1–11 短接",
         "位2 LM2596S / 位3 DFR0831 / 位4 UBEC OUT−",
         "位5 ULN2003A / 位6 TB6612 / 位7 舵机黑",
         "位8 编码器 GND×2 / 位9 USB-UART GND",
         "位10 急停 NC2·再使能 / 位11 BLE GND"], GREEN)

    # -------------------------------------------------------- center: MCU
    box(d, 780, 150, 800, 420, "主控 DM-MC-Board02（STM32H723VGT6）",
        ["VIN 12–24V（U4/XT30 常电）；SYSCLK 480MHz，定时器 240MHz",
         "SWD：PA13/PA14；只用 SWD（PB4 释放给编码器，未启用 JTAG）",
         "上位机 USART1：PA9(TX) / PA10(RX)，115200 8N1",
         "蓝牙 UART7：PE8(TX) / PE7(RX)，115200 8N1；LINK=PD14，STA=PD15",
         "ADC：PC4 母线 / PA5 五向键（PA4/PA6 不接，V3.2 C01；2 级序列）",
         "电机 PWM：PA0(TIM5_CH1) / PA2(TIM5_CH3)，20kHz",
         "左路：AIN1=PE13 / AIN2=PE14；右路：BIN1=PC12 / BIN2=PC11",
         "STBY=PC10（高=使能，上电先低）；K1=PE1，K2=PE0",
         "急停健康 PE2（NC2 干接点，V1.5.4 互锁）；再使能 PE3",
         "编码器：PB4/PB5=TIM3，PB6/PB7=TIM4（FT、5V 上拉；复用冲突待核）",
         "舵机：PE9（TIM1_CH1，50Hz，500–2500µs，中位 1500µs）",
         "LCD SPI1：PB3/PD7/PE15/PD10/PB10/PB11/PA5（U13 9 芯）",
         "SPI2 BMI088：PB13/PC1/PC2_C，CS=PC0/PC3（X02 待补位图）",
         "保留：TIM2 不复用；PA1/PB0/PA3=W25Q64；PB15/PA15 板载",
         "K1/K2 后级无 ADC 回读；无电流采样（V3.2 C01 / §9.4）",
         "PB4/PB5 板载复用（LCD MISO / CAN2_RX）见编码器框，待硬件核"], GREEN)

    # ------------------------------------------- center: ULN2003A -> K1/K2
    box(d, 780, 610, 800, 210, "ULN2003A → K1/K2 线圈（PE1/PE0 命令意图；K1/K2 无回读）",
        ["PE1 → IN1 → OUT1 → K1 线圈−；PE0 → IN2 → OUT2 → K2 线圈−",
         "线圈+ ← 急停 NC1 ← 13V（FUSE2/U2/LM2596S 输出侧）",
         "COM ← 13V（取电点在急停之前；V3.2 H-02 假设，待硬件确认）",
         "GND → TB-2512 位5；IN1/IN2 各 10kΩ 下拉（P28）；内含续流二极管",
         "K1 触点 30/87：5V → TB6612 VM；K2 触点 30/87：16.8V → UBEC 输入",
         "PE1/PE0 仅命令意图；无 K1/K2 触点回读（V3.2 C01）",
         "H-02 风险：COM 若接急停后，急停瞬间线圈无续流路径"], GREEN)

    # --------------------------------------------- center: TB6612 + H1/H2
    box(d, 780, 860, 800, 300, "TB6612FNG 双通道（SSOP-24；VM=5V，VCC=3.3V）",
        ["VM ← 5V（K1 30/87 后）；VCC ← 3.3V；GND → TB-2512 位6",
         "连续 1.2A/通道，峰值 3.2A（手册/V3.2）；堵转 1.3A > 连续 1.2A",
         "PWM：PA0(TIM5_CH1)→PWMA，PA2(TIM5_CH3)→PWMB，20kHz",
         "左路：AIN1←PE13，AIN2←PE14；右路：BIN1←PC12，BIN2←PC11",
         "STBY←PC10（高=使能；上电先保持低）",
         "H1 排针（按模块原理图 V1.0，8→1）：H1.8 PWMA / H1.7 AIN2 / H1.6 AIN1",
         "H1.5 STBY / H1.4 BIN1 / H1.3 BIN2 / H1.2 PWMB / H1.1 GND",
         "H2 排针（1→8）：1 VM / 2 VCC / 3 GND / 4 AO1 / 5 AO2 / 6 BO2 / 7 BO1 / 8 GND",
         "AO1/AO2 → 左电机（PH2.0-6P 1/6 脚）；BO1/BO2 → 右电机（1/6 脚）",
         "注：V3.2 §5.1 记 BIN1→H1.3、BIN2→H1.4；本模块原理图 V1.0 为",
         "BIN1→H1.4、BIN2→H1.3（H1 引脚 8→1），两表相反，待硬件复核"], GREEN)

    # ------------------------------------------------- center: motors
    box(d, 780, 1190, 800, 170, "行走电机 1:90 霍尔编码器 TT（×2；PH2.0-6P）",
        ["额定 6V / 200mA，堵转 1.3A，空载 180rpm；13 线 AB 正交",
         "PH2.0-6P：1 电机+ / 2 编码器− / 3 B相 / 4 A相 / 5 编码器+（4.5–5V）/ 6 电机−",
         "左电机：1→AO1、6→AO2；右电机：1→BO1、6→BO2",
         "四倍频 13×90×4=4680 计数/圈；编码器输出带上拉（手册）",
         "电机极性/正反转方向以实车标定为准；本图不宣称方向已验证"], GREEN)

    # ------------------------------------------------- center: encoders
    box(d, 780, 1390, 800, 260, "编码器接线与硬件复核（PB4–PB7，TIM3/TIM4；5V 上拉/FT）",
        ["左：E1A→PB4(TIM3_CH1)，E1B→PB5(TIM3_CH2)；右：E2A→PB6(TIM4_CH1)，E2B→PB7(TIM4_CH2)",
         "VCC ← DFR0831 5V（4.5–5V，PH2.0 第5脚）；GND → TB-2512 位8（第2脚）",
         "A/B：5V 上拉输出（手册）/ FT 引脚（绝对最大 5.5V；V3.2 M15 口径）",
         "待硬件确认：输出类型（推挽/开集）、串阻 100–330Ω 是否已装、掉电电平",
         "PB5 = CAN2_RX（板载 CAN2 收发器网络）→ 与 E1B 复用，待硬件确认",
         "PB4 = SPI1_MISO（LCD U13 第5脚，串 22R）→ 与 E1A 复用，待硬件确认",
         "PB6 = CAN2_TX，PB7 = DCMI_VSYNC（摄像头座）→ 同类复用，待硬件核",
         "PB4 默认 NJTRST；本工程只用 SWD（PA13/PA14），未启用 JTAG",
         "未确认前不带载；计数异常固件报 encoder 软故障（V1.5.4 保留）"], YELLOW)

    # -------------------------------------------------------- right: links
    box(d, 1680, 150, 880, 140, "PC + USB-UART 桥（PC 上位机 V1.5.4）",
        ["USB-UART 桥：3.3V TTL，GH1.25 或 2.54 排针；桥 VCC 不接",
         "USART1：PA9(TX)→桥 RX；PA10(RX)←桥 TX；GND—GND",
         "PC 上位机 V1.5.4（Python + pyserial；有线遥控 owner）",
         "PC 与 BLE 同为 remote owner，单 owner 互斥（V3.2 §6.2 旧口径差异）"], GREEN)
    box(d, 1680, 300, 880, 140, "LCD 240×280（SPI1；ST7789V2）",
        ["CS←PE15　DC←PD10　SCK←PB3　MOSI←PD7；KEY→PA5",
         "BLK←PB10　RST←PB11；9 芯排线直插 U13",
         "U13 第5脚 SPI1_MISO=PB4（与编码器 E1A 同网，见编码器框）",
         "显示未用 MISO，但板载网络仍在；硬件复核后再带载"], GREEN)
    box(d, 1680, 450, 880, 140, "LD-220MG 舵机（7.4V）",
        ["信号←PE9（TIM1_CH1，50Hz，500–2500µs；中位 1500µs）",
         "电源←UBEC 7.4V（经 K2 触点）；GND→TB-2512 位7",
         "LD-220MG 20kg·cm；无位置反馈（只显示指令角）",
         "堵转按 2.4–3A 校核（V3.2 估算，未实测）"], GREEN)
    box(d, 1680, 600, 880, 210, "ATK-BLE02 / MW579（BLE 透传；UART7 115200 8N1）",
        ["MCU PE8(TX)→模块 RX；MCU PE7(RX)←模块 TX",
         "接线口径：模块侧 TX→PE7，模块侧 RX→PE8",
         "LINK→PD14（低=已连接）；STA→PD15（极性待确认）",
         "服务 9ECADC24-…-A3B50100406E；TX 通知 …0300406E / RX 写 …0200406E",
         "供电待确认：PC13–15 可控 5V 未启用；模块供电路径须实测",
         "模块版次（BLE02/MW579）、20B 分包、STA 极性待确认（B-01）",
         "V3.2 记 BLE 链路 L2；实际接线与 LINK 状态待现场复核（X01 待回填）"], GREEN)

    # --------------------------------------------- right: V1.5.4 safety
    box(d, 1680, 840, 880, 230, "V1.5.4 安全口径（固件 1.5.4 / PC V1.5.4 / Android 1.5.4）",
        ["基线：硬件沿用 V1.5.3M1/M1a 冻结基线，不改接线/引脚/电源/固件外设",
         "PE2（NC2）恢复互锁：断开 → FAULT_ESTOP（0x20）→ 断动力、清指令",
         "PE3 必按：上电/复位、硬故障锁存、10s 长断链、链路重连、急停释放",
         "普通 STOP / 软故障（200ms 超时、堵转、编码器）→ 可直接再 ARM，无需 PE3",
         "PE3 为一次性确认（60s 窗口），仅在非激活状态有效；清硬故障回 STANDBY",
         "PC 有线与 BLE 均为 remote owner（单 owner 互斥）；V1.5.3 台架放宽（PE2 仅显示、ARM 不需 PE3）已撤销",
         "V3.2 §6.2 写 PC 不可 ARM/MOTION/SERVO；V1.5.1+ 实为同级 remote owner（已知口径差异）",
         "急停/再使能/断链/重连行为以固件与实测为准；本图不替代验收"], GREEN)

    # --------------------------------------------- right: pending
    box(d, 1680, 1100, 880, 230, "待确认 / 硬件实测（不得当作已验证）",
        ["FUSE1–4 实际安培数未回填（B-03）；5V 支路建议 5A（H-06）待拆读",
         "ULN COM 取电点（急停前）为 V3.2 H-02 假设，实施前硬件确认",
         "编码器输出类型、串阻 100–330Ω、掉电电平、PB4/PB5 复用未确认",
         "BLE 供电（PC13–15 可控 5V 未启用）、STA 极性、模块版次待确认",
         "PC4 两点标定未做；有效过压 17400mV（min(17500, 默认17400)；未标定；目标16800）",
         "轮径 65mm、速度环/PID、最高转速未标定（只报 rpm）",
         "K1/K2 触点吸合无回读；仅 PE1/PE0 命令意图 + PE2 物理证据",
         "电流/温升/30min/带载/急停/再使能均待硬件实测；本图不宣称已通过"], YELLOW)

    # --------------------------------------------- right: risk
    box(d, 1680, 1360, 880, 190, "风险 / 硬约束（违反即损坏或失去安全功能）",
        ["TB6612 VM 绝对最大 15V，必须 5V（经 K1）；VCC 必须 3.3V；严禁 4S",
         "TB6612 连续 1.2A < 堵转 1.3A；无电流采样 → 软件堵转限时（2s 级）",
         "MC02 VIN 必须 12–24V；UBEC 严禁拨 8.4V；LD-220MG 6–7.4V",
         "急停只切约 140mA 线圈回路，严禁触点直接切 16.8V 主回路",
         "5V 支路峰值按 V3.2 估算 ≈2.9A/4A，偏紧；靠限时与占空比预算",
         "编码器 5V 进 3.3V GPIO：仅 FT + 串阻；复用冲突未闭合前不带载"], RED)

    # ------------------------------------------------------------- wires
    # U4/XT30 -> MCU VIN
    line(d, [(460, 377), (700, 377), (700, 200)], POWER)
    arrow(d, 700, 200, 780, 200, POWER)
    label(d, 480, 346, "VIN 12–24V（U4 常电）", POWER)

    # 13V -> e-stop NC1 -> coil+ (13V enters the e-stop box)
    line(d, [(460, 521), (480, 521), (480, 975), (460, 975)], POWER)
    label(d, 486, 498, "13V", POWER)

    # e-stop NC1 -> coil+ -> ULN (coil+ path)
    line(d, [(460, 1070), (700, 1070), (700, 760)], POWER)
    arrow(d, 700, 760, 780, 760, POWER)
    label(d, 475, 1082, "NC1 → 线圈+", POWER)

    # e-stop NC2 -> PE2
    line(d, [(460, 1010), (650, 1010), (650, 480)], SIGNAL)
    arrow(d, 650, 480, 780, 480, SIGNAL)
    label(d, 475, 1018, "PE2（NC2）", SIGNAL)

    # re-enable NO -> PE3
    line(d, [(460, 1240), (680, 1240), (680, 500)], SIGNAL)
    arrow(d, 680, 500, 780, 500, SIGNAL)
    label(d, 475, 1252, "PE3（NO）", SIGNAL)

    # DFR0831 5V -> TB6612 VM (via K1) and -> encoder VCC
    line(d, [(460, 677), (600, 677), (600, 900)], POWER)
    arrow(d, 600, 900, 780, 900, POWER)
    label(d, 510, 645, "5V（经 K1）", POWER)
    line(d, [(600, 900), (600, 1420)], POWER)
    arrow(d, 600, 1420, 780, 1420, POWER)
    label(d, 610, 1432, "5V → 编码器 VCC", POWER)

    # UBEC 7.4V -> servo (branch marker; full path in power diagram)
    arrow(d, 460, 855, 540, 855, POWER)
    label(d, 500, 820, "7.4V → 舵机", POWER)

    # MCU PE1/PE0 -> ULN IN1/IN2
    arrow(d, 880, 570, 880, 610, SIGNAL)
    label(d, 900, 578, "PE1/PE0 → IN1/IN2", SIGNAL)

    # ULN/K1 contact -> TB6612 VM
    arrow(d, 1200, 820, 1200, 860, POWER)
    label(d, 1215, 828, "K1 30/87 → VM（5V）", POWER)

    # TB6612 outputs -> motors
    arrow(d, 850, 1160, 850, 1190, POWER)
    arrow(d, 1400, 1160, 1400, 1190, POWER)
    label(d, 900, 1163, "AO/BO → 左/右电机（PH2.0-6P 1/6 脚）", POWER)

    # motor PH2.0-6P -> encoder detail
    arrow(d, 1000, 1360, 1000, 1390, SIGNAL)
    label(d, 1015, 1363, "PH2.0-6P 编码器 2/3/4/5 脚", SIGNAL)

    # MCU -> PC / LCD / servo / BLE
    for y, name in ((220, "USART1"), (370, "SPI1"), (520, "PE9"), (660, "UART7")):
        arrow(d, 1580, y, 1680, y, SIGNAL)
        label(d, 1590, y - 30, name, SIGNAL)

    # ------------------------------------------------------------- table
    top = 1680
    d.rounded_rectangle([40, top, W - 40, H - 24], radius=10, outline=(70, 70, 70), width=2,
                        fill=(252, 252, 252))
    text(d, (60, top + 8),
         f"{vlabel} 关键连接表（绿=资料/方案口径 / 黄=待确认；以固件与实测为准）", F_B)
    rows = [
        (GREEN, "上位机",
         "USART1：PA9(TX)→桥 RX，PA10(RX)←桥 TX，GND—GND；PC V1.5.4；115200 8N1，3.3V TTL"),
        (GREEN, "蓝牙",
         "UART7：PE8(TX)→模块 RX，PE7(RX)←模块 TX（模块侧 TX→PE7，RX→PE8）；LINK→PD14，STA→PD15；供电待确认"),
        (GREEN, "电机",
         "PWMA←PA0、AIN1←PE13、AIN2←PE14；PWMB←PA2、BIN1←PC12、BIN2←PC11；STBY←PC10；PWM 20kHz"),
        (GREEN, "电机输出",
         "H1/H2 端子见框；AO1/AO2→左电机，BO1/BO2→右电机（PH2.0-6P 1/6 脚）；TB6612 1.2A 连续 / 3.2A 峰值"),
        (YELLOW, "编码器",
         "E1A/E1B→PB4/PB5(TIM3)，E2A/E2B→PB6/PB7(TIM4)；VCC←5V，GND→位8；5V 上拉/FT；PB4/PB5 复用待核"),
        (GREEN, "安全",
         "PE2(NC2) 互锁：断开→FAULT_ESTOP/断动力；PE3 必按：上电/复位、硬故障、长断链、重连、急停释放"),
        (GREEN, "安全(续)",
         "普通 STOP/软故障可直接再 ARM；PE1→ULN IN1→OUT1→K1，PE0→IN2→OUT2→K2；COM←13V（急停前，H-02 假设）"),
        (GREEN, "继电器",
         "K1 30/87 切 5V→TB6612 VM；K2 30/87 切 16.8V→UBEC 输入；K1/K2 无触点回读（V3.2 C01）"),
        (GREEN, "供电",
         "U4→XT30→MC02 VIN（常电）；TB-2512 位1–11 短接、位1 接电池负极；15A 主保险 + P41-201A"),
        (GREEN, "舵机",
         "信号←PE9（TIM1_CH1，50Hz，500–2500µs）；电源←UBEC 7.4V 8A/16A 峰（经 K2）"),
        (YELLOW, "版本/基线",
         "固件 V1.5.4 / PC V1.5.4 / Android V1.5.4；硬件沿用 V1.5.3M1/M1a；PC 与 BLE 同为 remote owner（V3.2 §6.2 差异）"),
        (YELLOW, "待确认",
         "FUSE1–4、ULN COM、编码器输出/串阻/掉电/PB4-PB5 复用、BLE 供电、PC4 标定、轮径；均待硬件实测"),
    ]
    y = top + 40
    for color, tag, body in rows:
        d.rounded_rectangle([60, y + 1, 76, y + 17], radius=4, outline=color, width=2)
        text(d, (88, y), tag, F_TB, (120, 60, 30))
        if d.textlength(body, font=F_TB) > W - 40 - 24 - 176:
            BREAKS.append(f"table row overflow: {body!r}")
        text(d, (176, y), body, F_TB)
        y += 29
    text(d, (60, y + 8),
         "注：绿框=资料/方案口径，非实物验收；黄框待确认项须按 V3.2 / 硬件实测闭合；"
         "V1.5.3 冻结文件（wiring_v1.5.3.* / power_distribution_v1.5.3.*）保留不动。",
         F_S, MUTED)

    audit(W, H, f"wiring_{version}")

    out_dir.mkdir(parents=True, exist_ok=True)
    png = out_dir / f"wiring_{version}.png"
    pdf = out_dir / f"wiring_{version}.pdf"
    img.save(png)
    img.save(pdf, "PDF", resolution=150.0)
    print(png)
    print(pdf)


if __name__ == "__main__":
    main()
