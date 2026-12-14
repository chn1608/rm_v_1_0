"""chen_bot_v_1_0 power distribution diagram V1.5.3 (V3.2 §3.1 power tree).

Battery -> main fuse -> four-way fuse block -> four branches, plus the star
ground bus (TB-2512). Outputs diag_photo/power_distribution_v1.5.3.png/.pdf.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[2] / "diag_photo"
W, H = 2200, 1500

GREEN = (24, 120, 60)
YELLOW = (198, 140, 20)
RED = (200, 32, 32)
POWER = (176, 42, 42)
GROUND = (40, 40, 40)
TEXT = (25, 25, 25)


def font(size, bold=False):
    return ImageFont.truetype(rf"C:\Windows\Fonts\{'msyhbd.ttc' if bold else 'msyh.ttc'}", size)


F_T = font(32, True)
F_B = font(18, True)
F_L = font(15)
F_S = font(14)


def box(d, x, y, w, h, title, lines, edge):
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, outline=edge, width=3, fill="white")
    d.text((x + 10, y + 7), title, font=F_B, fill=TEXT)
    for i, line in enumerate(lines):
        d.text((x + 10, y + 32 + i * 20), line, font=F_L, fill=TEXT)


def wire(d, pts, color, width=4):
    d.line(pts, fill=color, width=width, joint="curve")


def main():
    img = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(img)

    d.text((40, 22), "chen_bot_v_1_0 配电图 V1.5.3（4S → 15A 主保险 → P41-201A 四路分线盒）",
           font=F_T, fill=TEXT)
    d.text((44, 66), "版本 V1.5.3 ｜ 2026-12-14 ｜ 依据 V3.2 §3.1 电源树 ｜ 红=正极　黑=负极（TB-2512 单点接地）",
           font=F_S, fill=(90, 90, 90))

    # 电池与主保险
    box(d, 60, 140, 420, 110, "格氏 ACE 4S 3300mAh 30C",
        ["14.8V 标称 / 16.8V 满电", "XT60 输出，30C ≈ 99A 放电能力"], GREEN)
    box(d, 60, 290, 420, 96, "15A 慢断主保险", ["串于电池正极与分线盒 DC-IN 之间"], GREEN)
    wire(d, [(270, 250), (270, 290)], POWER)

    # 分线盒
    box(d, 560, 140, 400, 250, "P41-201A 四路分线盒",
        ["1 进 4 出，≤72V / ≤40A", "单线 MAX 20A，自带 FUSE1–4",
         "FUSE1 5A（建议）→ 舵机", "FUSE2 1A → 线圈",
         "FUSE3 5A（建议）→ 5V", "FUSE4 5A → 主控"], GREEN)
    wire(d, [(480, 330), (520, 330), (520, 260), (560, 260)], POWER)

    # 四个支路
    box(d, 1060, 110, 480, 90, "U1 → K2(30/87) → UBEC-8A",
        ["16.8V 经 K2 触点进 UBEC，输出 7.4V 4A/8A"], GREEN)
    box(d, 1060, 230, 480, 90, "U2 → LM2596S → 13.0V",
        ["可调，输出约 2.5A 长期；只给继电器线圈"], GREEN)
    box(d, 1060, 350, 480, 90, "U3 → DFR0831 → 5V/4A",
        ["逻辑 + 编码器；另经 K1(30/87) 供 TB6612 VM"], GREEN)
    box(d, 1060, 470, 480, 90, "U4 → MC02 VIN（12–24V）",
        ["继电器前常电：急停后主控仍在工作"], GREEN)
    for y in (155, 275, 395, 515):
        wire(d, [(960, 265), (1010, 265), (1010, y), (1060, y)], POWER)

    # 负载
    box(d, 1620, 110, 520, 90, "LD-220MG 舵机（7.4V）",
        ["堵转按 2.4–3A 校核；UBEC 8A 余量 ≥2.7 倍"], GREEN)
    box(d, 1620, 230, 520, 90, "急停 NC1 → K1/K2 线圈（13V）",
        ["线圈约 140mA/只；急停只切线圈，不切主回路"], GREEN)
    box(d, 1620, 350, 520, 90, "K1 后 5V → TB6612 VM",
        ["K1/K2 无回读（V3.2 C01）；VM 严禁接 4S（绝对最大 15V）"], GREEN)
    box(d, 1620, 470, 520, 90, "MC02 主控 + LCD + 各 3.3V",
        ["板载 3.3V LDO；SWD 3.3V 仅参考"], GREEN)
    for y in (155, 275, 395, 515):
        wire(d, [(1540, y), (1620, y)], POWER)

    # 接地母排
    box(d, 300, 700, 700, 300, "TB-2512 共地母排（位 1–11 短接）",
        ["位1 ← 电池负极（14AWG，单点）", "位2 LM2596S OUT−　位3 DFR0831 OUT−",
         "位4 UBEC OUT−　位5 ULN2003A GND", "位6 TB6612 GND　位7 舵机黑",
         "位8 编码器 GND ×2　位9 USB-UART GND", "位10 急停 NC2 回路 / 再使能回路",
         "位11 BLE GND"], GROUND)
    wire(d, [(210, 386), (210, 850), (300, 850)], GROUND)
    # Branch returns land on the same star point; one bundle keeps the diagram
    # readable instead of eight crossing wires.
    wire(d, [(760, 390), (760, 700)], GROUND, 3)
    d.text((772, 520), "各支路 OUT− → 位2/3/4", font=F_S, fill=GROUND)

    # 说明
    d.rounded_rectangle([1100, 700, W - 60, 1000], radius=10, outline=RED, width=3, fill="white")
    d.text((1116, 710), "硬约束（违反即器件损坏或失去安全功能）", font=F_B, fill=RED)
    notes = [
        "C2  TB6612 VM 绝对最大 15V，必须由 5V 供，严禁接 4S（16.8V）。",
        "C3  TB6612 VCC 必须 3.3V。",
        "C4  MC02 VIN 必须 12–24V，严禁 5V 供。",
        "C5  LD-220MG 工作 6–7.4V，UBEC 严禁拨 8.4V 档。",
        "C6  急停只切约 140mA 线圈回路（DC-13），严禁用触点直接切 16.8V 主回路。",
        "C7  所有 GND 汇入 TB-2512 后单点接电池负极（星形单点接地）。",
        "C8  USB-UART 桥 VCC 不接（主控自供电，防 5V 倒灌）。",
        "C9  ShortSaver 2 仅调试期串入，确认无短路后必须移除。",
        "C10 编码器 5V→3.3V 兼容：PB4–PB7 为 FT 引脚，已实测；建议保留串阻。",
    ]
    y = 744
    for note in notes:
        d.text((1116, y), note, font=F_L, fill=TEXT)
        y += 27

    d.rounded_rectangle([1100, 1030, W - 60, 1180], radius=10, outline=YELLOW, width=3, fill="white")
    d.text((1116, 1040), "待硬件确认", font=F_B, fill=YELLOW)
    for i, note in enumerate([
        "FUSE1–4 实物安培数待拆读（B-03）；软件过流阈值独立设定，不引用保险值。",
        "ULN COM 取电点建议在急停之前（LM2596S 输出侧），否则急停瞬间线圈储能无续流路径。",
        "PA4/PA6 仅在摄像头座：K1/K2 无回读，U4/XT30 已接入，PC4 只测母线（11 倍）。",
    ]):
        d.text((1116, 1074 + i * 27), note, font=F_L, fill=TEXT)

    d.text((60, 1240), "功率路径：电池 41.6W 折算 ≈2.5A（16.8V 侧），计入效率与容差按 3.0A 设计；"
                       "唯一紧张点是 5V 支路（峰值 ≈2.9A / 4A），软件已实现满占空比限时与占空比预算。",
           font=F_L, fill=TEXT)
    d.text((60, 1272), "分切顺序：上电 ① 舵机 1500µs → ② ARM（V1.5.3 无需 PE3）→ ③ K2 → ④ 100ms → ⑤ K1 → ⑥ STBY；"
                       "断电 ① K1 → ② 100ms → ③ K2。",
           font=F_L, fill=TEXT)
    d.text((60, 1304), "急停按下：硬件 NC1 断 13V → K1/K2 释放；主控走 U4 常电，V1.5.3 软件仅显示急停、不锁存故障。",
           font=F_L, fill=TEXT)

    OUT.mkdir(parents=True, exist_ok=True)
    png = OUT / "power_distribution_v1.5.3.png"
    pdf = OUT / "power_distribution_v1.5.3.pdf"
    img.save(png)
    img.save(pdf, "PDF", resolution=150.0)
    print(png)
    print(pdf)


if __name__ == "__main__":
    main()
