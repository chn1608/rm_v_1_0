"""chen_bot_v_1_0 power distribution diagram V1.5.4 (V3.2 §3.1 power tree).

V1.5.4 keeps the frozen V1.5.3M1/M1a hardware and the V3.2 power tree; the
revision completes the FUSE1-4 / UBEC / ULN2003A / TB-2512 / XT30 details and
records the restored V1.5.4 safety policy.

All currents, fuse ratings, contact states and the PC4 reading are V3.2
estimates / pending items, not measurements.  Green = documented / plan basis,
yellow = pending / hardware check, red = risk / hard constraint.

Outputs: ../diag_photo/power_distribution_<version>.png and .pdf (default v1.5.4).
The frozen V1.5.3 files are protected: the script refuses to write v1.5.3.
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

W, H = 2200, 1500

GREEN = (24, 120, 60)
YELLOW = (198, 140, 20)
RED = (200, 32, 32)
POWER = (176, 42, 42)
GROUND = (40, 40, 40)
TEXT = (25, 25, 25)
MUTED = (90, 90, 90)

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


F_T = font(32, True)
F_B = font(18, True)
F_L = font(15)
F_S = font(14)


def text(d, xy, s, fnt, fill=TEXT):
    x, y = xy
    d.text((x, y), s, font=fnt, fill=fill)
    bbox = d.textbbox((x, y), s, font=fnt)
    TEXT_LOG.append((bbox[0], bbox[1], bbox[2], bbox[3], s))


def box(d, x, y, w, h, title, lines, edge):
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, outline=edge, width=3, fill="white")
    BOXES.append((x, y, w, h, title))
    owned: set[int] = set()
    if d.textlength(title, font=F_B) > w - 20:
        BREAKS.append(f"box title overflow ({w}px): {title!r}")
    need = 32 + len(lines) * 20 + 6
    if need > h:
        BREAKS.append(f"box too short ({h}px need {need}px): {title!r}")
    owned.add(len(TEXT_LOG))
    text(d, (x + 10, y + 7), title, F_B)
    for i, line in enumerate(lines):
        if d.textlength(line, font=F_L) > w - 20:
            BREAKS.append(f"box line overflow ({w}px): {line!r}")
        owned.add(len(TEXT_LOG))
        text(d, (x + 10, y + 32 + i * 20), line, F_L)
    BOX_OWNED.update(owned)


def wire(d, pts, color, width=4):
    d.line(pts, fill=color, width=width, joint="curve")
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        SEG_LOG.append((x0, y0, x1, y1))


def _seg_rect_intersects(x0, y0, x1, y1, rx0, ry0, rx1, ry1):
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
    ap = argparse.ArgumentParser(description="Generate the chen_bot power distribution PNG/PDF.")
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
    ver = version[1:]
    vlabel = "V" + ver
    out_dir = Path(args.out)
    reset_audit()

    img = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(img)

    # ---------------------------------------------------------------- header
    text(d, (40, 22),
         f"chen_bot_v_1_0 配电图 {vlabel}（4S → 15A 主保险 → P41-201A 四路分线盒）", F_T)
    text(d, (44, 66),
         f"版本 {vlabel} ｜ {args.date} ｜ 冻结基线 {FROZEN_BASELINE}（硬件未改） ｜ 依据 V3.2 §3.1 电源树 ｜ "
         "红=正极 黑=负极（TB-2512 单点接地） ｜ 绿=资料口径 黄=待确认 红=风险/硬约束",
         F_S, MUTED)
    d.rounded_rectangle([W - 380, 22, W - 40, 78], radius=9, outline=GREEN, width=3)
    text(d, (W - 366, 29), f"{vlabel} 现行版", F_B, GREEN)
    text(d, (W - 366, 54), f"固件 / PC / Android {ver}", F_S, GREEN)

    # ---------------------------------------------------- battery / main fuse
    box(d, 60, 140, 420, 118, "格氏 ACE 4S 3300mAh 30C",
        ["14.8V 标称 / 16.8V 满电；XT60 输出",
         "30C ≈ 99A 放电能力（V3.2 工程估算）",
         "PC4 母线 11 倍分压（未两点标定）"], GREEN)
    box(d, 60, 290, 420, 96, "15A 慢断主保险（1 只）",
        ["串于电池正极与分线盒 DC-IN 之间",
         "H-01：保留在电池与 DC-IN 间（待复核）"], GREEN)
    wire(d, [(270, 258), (270, 290)], POWER)
    text(d, (285, 264), "电池正极 → 15A", F_S, POWER)

    # --------------------------------------------------------- fuse block
    box(d, 560, 140, 420, 210, "P41-201A 四路分线盒（1 进 4 出）",
        ["≤72V / ≤40A；单线 MAX 20A；自带 FUSE1–4",
         "FUSE1 → U1 → K2 → UBEC：建议 5A*",
         "FUSE2 → U2 → LM2596S：建议 1A*",
         "FUSE3 → U3 → DFR0831 IN（降压输入侧）：建议 5A*",
         "FUSE4 → U4 → MC02 VIN：建议 5A*",
         "* 安培数为 V3.2 建议/旧清单口径，实物待拆读（B-03）"], GREEN)
    wire(d, [(480, 338), (520, 338), (520, 245), (560, 245)], POWER)

    # ---------------------------------------------------------- four branches
    box(d, 1060, 110, 480, 120, "U1 → K2(30/87) → ASSAN UBEC-8A",
        ["6–36V → 7.4V；8A 连续 / 16A 峰值（V3.2）",
         "K2 断 16.8V 输入侧；输出只给舵机"], GREEN)
    box(d, 1060, 250, 480, 110, "U2 → LM2596S → 13.0V",
        ["可调；输出约 2.5A 长期（V3.2 口径）",
         "只给继电器线圈；13V 经 NC1 到线圈+"], GREEN)
    box(d, 1060, 380, 480, 110, "U3 → DFR0831 IN → 5V / 4A",
        ["FUSE3 在降压输入侧；逻辑 + 编码器 VCC",
         "另经 K1(30/87) → TB6612 VM"], GREEN)
    box(d, 1060, 510, 480, 110, "U4 → XT30 → MC02 VIN（12–24V）",
        ["FUSE4 常电（继电器前）；急停后主控仍工作（H-03）",
         "VIN 座型/极性待复核（B-05）"], GREEN)

    # P41 -> U1..U4
    wire(d, [(980, 245), (1010, 245)], POWER)
    wire(d, [(1010, 170), (1010, 565)], POWER)
    for y in (170, 305, 435, 565):
        wire(d, [(1010, y), (1060, y)], POWER)

    # ------------------------------------------------------------- loads
    box(d, 1620, 110, 520, 120, "LD-220MG 舵机（7.4V）",
        ["堵转按 2.4–3A 校核（V3.2 估算）；8A 余量 ≥2.7 倍",
         "K2 后 7.4V 直连舵机；无位置反馈"], GREEN)
    box(d, 1620, 250, 520, 160, "急停 NC1 → K1/K2 线圈+ → ULN2003A",
        ["13V → NC1 → K1/K2 线圈+；线圈− ← ULN OUT1/OUT2",
         "ULN：PE1→IN1→OUT1→K1；PE0→IN2→OUT2→K2；COM←13V",
         "COM 取电点在急停前（LM2596S 输出侧，V3.2 H-02 假设）",
         "GND → TB-2512 位5；PE1/PE0 仅命令意图，无触点回读"], GREEN)
    box(d, 1620, 420, 520, 120, "K1 后 5V → TB6612 VM",
        ["K1(30/87) 切 5V；K1/K2 无回读（V3.2 C01）",
         "VM 严禁接 4S（最大 15V）；1.2A 连续 / 3.2A 峰"], GREEN)
    box(d, 1620, 550, 520, 120, "MC02 主控 + LCD + 各 3.3V",
        ["VIN 由 U4/XT30 常电；急停后仍可记录/上报（H-03）",
         "板载 3.3V LDO；SWD 3.3V 仅参考"], GREEN)
    for y in (170, 305, 435, 565):
        wire(d, [(1540, y), (1620, y)], POWER)

    # --------------------------------------------------- star ground (TB-2512)
    box(d, 300, 740, 700, 220, "TB-2512 共地母排（位1–11 短接）",
        ["位1 ← 电池负极（14AWG，单点） / 位7 舵机黑",
         "位2 LM2596S OUT− / 位3 DFR0831 OUT− / 位4 UBEC OUT−",
         "位5 ULN2003A GND / 位6 TB6612 GND / 位8 编码器 GND ×2",
         "位9 USB-UART GND / 位10 急停 NC2·再使能 / 位11 BLE GND",
         "位1–11 由短接片连成一组母排；位1 单点接电池负极",
         "各支路 OUT− 均回母排：LM / DFR0831 / UBEC / ULN / TB6612",
         "电池主回路回流不借信号地排（V3.2 §8.3）"], GREEN)
    # battery negative goes to TB-2512 position 1 (single point, left margin)
    wire(d, [(60, 230), (48, 230), (48, 850), (300, 850)], GROUND)
    text(d, (68, 630), "电池负极 → 位1（单点，14AWG）", F_S, GROUND)
    # branch returns bundle to the star point
    wire(d, [(760, 400), (760, 740)], GROUND)
    text(d, (772, 480), "各支路 OUT− → 位2–6（束线）", F_S, GROUND)

    # ------------------------------------------- hard constraints (red)
    d.rounded_rectangle([1100, 740, W - 60, 1100], radius=10, outline=RED, width=3, fill="white")
    text(d, (1116, 748), "硬约束（违反即器件损坏或失去安全功能）", F_B, RED)
    notes = [
        "C2  TB6612 VM 绝对最大 15V，必须由 5V 供，严禁接 4S（16.8V）。",
        "C3  TB6612 VCC 必须 3.3V。",
        "C4  MC02 VIN 必须 12–24V，严禁 5V 供；由 U4/XT30 常电供。",
        "C5  LD-220MG 工作 6–7.4V，UBEC 严禁拨 8.4V 档。",
        "C6  急停只切约 140mA 线圈回路（DC-13；V3.2 估算），严禁用触点直接切 16.8V 主回路。",
        "C7  所有 GND 汇入 TB-2512 后单点接电池负极（星形单点接地）。",
        "C8  USB-UART 桥 VCC 不接（主控自供电，防 5V 倒灌）。",
        "C9  ShortSaver 2 仅调试期串入，确认无短路后必须移除。",
        "C10 编码器 5V→3.3V：仅 PB4–PB7 FT；输出类型/串阻/掉电电平待硬件确认。",
        "C11 PB4=LCD MISO、PB5=CAN2_RX（PB6/PB7 板载复用）须硬件确认；未闭合前不带载。",
        "C12 K1/K2 无触点回读（V3.2 C01）：不得把 PE1/PE0 当吸合证据；PE2 为物理证据。",
    ]
    y = 774
    for note in notes:
        if d.textlength(note, font=F_L) > W - 60 - 24 - 1116:
            BREAKS.append(f"red note overflow: {note!r}")
        text(d, (1116, y), note, F_L)
        y += 27

    # ------------------------------------------- pending (yellow)
    d.rounded_rectangle([1100, 1120, W - 60, 1360], radius=10, outline=YELLOW, width=3, fill="white")
    text(d, (1116, 1128), "待硬件确认（不得当作已验证）", F_B, YELLOW)
    pending = [
        "FUSE1–4 实物安培数待拆读（V3.2 B-03）；图中 5A/1A/5A/5A 为 V3.2 建议值，非实测；5V 支路建议 5A（H-06）。",
        "V3.2 §9.1 另提“电机 10A 维持原值”，但 §3.1 电源树中电机经 5V/K1 无独立电机支路；以实物与拆读为准。",
        "ULN COM 取电点在急停之前（V3.2 H-02 假设）；若接急停后，急停瞬间线圈无续流路径，须硬件确认。",
        "PC4 两点标定未做；有效过压 17400mV（min(17500, 默认17400)；未标定；目标16800）；编码器 5V/FT 与 PB4/PB5 复用待核。",
        "BLE 供电（PC13–15 可控 5V 未启用）、STA 极性、模块版次；K1/K2 吸合、电流、温升、30min 均待实测。",
    ]
    y = 1154
    for note in pending:
        if d.textlength(note, font=F_L) > W - 60 - 24 - 1116:
            BREAKS.append(f"pending note overflow: {note!r}")
        text(d, (1116, y), note, F_L)
        y += 27

    # ------------------------------------------- V1.5.4 safety (green)
    d.rounded_rectangle([60, 1000, 1000, 1280], radius=10, outline=GREEN, width=3, fill="white")
    text(d, (76, 1008),
         f"V1.5.4 安全口径（硬件沿用 {FROZEN_BASELINE}；固件/PC/Android {ver}）", F_B, GREEN)
    safety = [
        "PE2（NC2）恢复互锁：断开 → FAULT_ESTOP，释放 K1/K2；主控走 U4 常电仍可记录/上报",
        "PE3 必按：上电/复位、硬故障锁存、10s 长断链、链路重连、急停释放；一次性确认（60s 窗口）",
        "普通 STOP / 软故障（200ms 超时、堵转、编码器）→ 可直接再 ARM，无需 PE3",
        "PC 有线与 BLE 同为 remote owner（单 owner 互斥）；V3.2 §6.2 写 PC 不可 ARM 为旧口径",
        "V1.5.3 台架放宽（PE2 仅显示、ARM 不需 PE3）已被 V1.5.4 撤销；上实车前按 V3.2 复核",
        "急停只切线圈；旋出/再使能/ARM 成功与否以固件与实测为准；本图不宣称实物验证",
        "电流/温升/保险值/触点吸合/PC4 电压均未实测；图中数值为 V3.2 估算或建议值",
    ]
    y = 1034
    for note in safety:
        if d.textlength(note, font=F_L) > 940 - 24 - 16:
            BREAKS.append(f"safety note overflow: {note!r}")
        text(d, (76, y), note, F_L)
        y += 27

    # ------------------------------------------------------ bottom notes
    bottom = [
        "功率路径（V3.2 估算，未实测）：电池 41.6W ≈2.5A（16.8V 侧），计入效率/容差按 3.0A 设计；"
        "唯一紧张点 5V 支路（峰值 ≈2.9A / 4A）。",
        "分切时序：上电 ① 舵机 1500µs → ② PE3 再使能 → ③ K2 → ④ 100ms → ⑤ K1 → ⑥ STBY；"
        "断电 ① K1 → ② 100ms → ③ K2。",
        "K1/K2 吸合无回读：仅 PE1/PE0 命令意图 + PE2 物理证据（V3.2 C01）；"
        "急停只切线圈，不切 16.8V 主回路。",
    ]
    y = 1360
    for note in bottom:
        if d.textlength(note, font=F_L) > W - 120:
            BREAKS.append(f"bottom note overflow: {note!r}")
        text(d, (60, y), note, F_L)
        y += 32
    text(d, (60, y + 6),
         "注：本图为 V1.5.4 配电/安全口径参考；待确认项见框；不替代硬件实测与验收。"
         "V1.5.3 冻结文件（wiring_v1.5.3.* / power_distribution_v1.5.3.*）保留不动。",
         F_S, MUTED)

    audit(W, H, f"power_distribution_{version}")

    out_dir.mkdir(parents=True, exist_ok=True)
    png = out_dir / f"power_distribution_{version}.png"
    pdf = out_dir / f"power_distribution_{version}.pdf"
    img.save(png)
    img.save(pdf, "PDF", resolution=150.0)
    print(png)
    print(pdf)


if __name__ == "__main__":
    main()
