"""chen_bot_v_1_0 wiring diagram, V2.0 hardware baseline.

Colour code:
  green  = confirmed by datasheet / already working
  yellow = pending or questionable
  red    = serious problem (damage risk or protection gap)
All signals use MCU pin names; no connector-position notation.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[1] / "docs"
W, H = 2600, 2000

GREEN = (24, 120, 60)
YELLOW = (198, 140, 20)
RED = (200, 32, 32)
POWER = (176, 42, 42)
SIGNAL = (30, 78, 150)
TEXT = (25, 25, 25)


def font(size, bold=False):
    return ImageFont.truetype(rf"C:\Windows\Fonts\{'msyhbd.ttc' if bold else 'msyh.ttc'}", size)


F_T = font(34, True)
F_B = font(19, True)
F_L = font(16)
F_S = font(15)
F_TB = font(16)


def box(d, x, y, w, h, title, lines, edge):
    d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=edge, width=3, fill="white")
    d.text((x + 12, y + 8), title, font=F_B, fill=TEXT)
    for i, line in enumerate(lines):
        d.text((x + 12, y + 34 + i * 21), line, font=F_L, fill=TEXT)


def line(d, pts, color, width=3):
    d.line(pts, fill=color, width=width, joint="curve")


def arrow(d, x0, y0, x1, y1, color):
    d.line([(x0, y0), (x1, y1)], fill=color, width=3)
    d.ellipse([x1 - 5, y1 - 5, x1 + 5, y1 + 5], fill=color)


def label(d, x, y, text, color):
    d.text((x, y), text, font=F_S, fill=color)


def main():
    img = Image.new("RGB", (W, H), "white")
    d = ImageDraw.Draw(img)

    d.text((40, 20), "chen_bot_v_1_0 接线图 V2.0（4S 16.8V · 强弱电分离 · K1/K2 分切 · 急停优先）",
           font=F_T, fill=TEXT)
    d.text((44, 64), "红=动力/电源　蓝=信号　绿=地　|　引脚一律用 MCU 引脚名　|　黄=待确认　红框=风险",
           font=F_S, fill=(90, 90, 90))
    lx = 44
    for text, color in (("绿框：已确认", GREEN), ("黄框：待确认", YELLOW), ("红框：风险/必须处理", RED)):
        d.rounded_rectangle([lx, 96, lx + 26, 122], radius=5, outline=color, width=3)
        d.text((lx + 34, 99), text, font=F_S, fill=color)
        lx += 220

    box(d, 40, 150, 380, 110, "4S 3300mAh 30C（16.8V 满电）",
        ["XT60 输出　主保险 15A 慢断", "PC4 = ADC1_INP4，11 倍分压（100k/10k）"], GREEN)
    box(d, 40, 292, 380, 96, "MC02 VIN（12–24V）",
        ["主母线直供，拔 USB 仍工作", "板载 5V/3.3V 常在"], GREEN)
    box(d, 40, 420, 380, 96, "LM2596S → 13.0V",
        ["只给继电器线圈（经急停 NC）", "线圈 85Ω / 141mA"], GREEN)
    box(d, 40, 548, 380, 96, "DFR0831 → 5V / 4A",
        ["常在，过载表现为复位", "5V 供 TB6612 VM（经 K1）与编码器"], GREEN)
    box(d, 40, 676, 380, 110, "K2 → UBEC-8A → 7.4V",
        ["16.8V 经 K2 触点进 UBEC", "输出 7.4V 只给 LD-220MG"], GREEN)

    arrow(d, 230, 260, 230, 292, POWER)
    arrow(d, 230, 388, 230, 420, POWER)
    arrow(d, 230, 516, 230, 548, POWER)
    arrow(d, 230, 644, 230, 676, POWER)

    box(d, 40, 820, 380, 120, "蘑菇头急停（2NC）",
        ["NC1：切 13V 线圈回路", "NC2：干接点 → PE2 健康监督",
         "旋出后仍需人工再使能"], GREEN)
    line(d, [(420, 470), (420, 860)], POWER)
    label(d, 300, 782, "13V 线圈（经急停 NC1）", POWER)
    line(d, [(420, 900), (700, 900), (700, 620), (800, 620)], SIGNAL)
    label(d, 700, 592, "PE2", SIGNAL)

    box(d, 800, 200, 620, 560, "主控 DM-MC-Board02（STM32H723VGT6）",
        ["VIN 12–24V；SYSCLK 480MHz，定时器 240MHz",
         "SWD：PA13 / PA14（SPI1 启用后放弃 SWO）",
         "CAN1：PD0(RX) / PD1(TX)，TIM2 保留 1ms 节拍",
         "ADC：PC4 母线 / PA4 K1 后 / PA6 K2 后",
         "电机 PWM：PA0(TIM5_CH1) / PA2(TIM5_CH3)",
         "AIN1/AIN2：PE13 / PE14　BIN1/BIN2：PC12 / PC11",
         "STBY：PC10　K1：PE1　K2：PE0",
         "急停健康：PE2　人工再使能：PE3",
         "舵机：PE9（TIM1_CH1，50Hz）",
         "SPI1：PB3 PD7 PE15 PD10 PB10 PB11",
         "UART7：PE7 PE8，LINK/STA：PD14 PD15"], GREEN)
    line(d, [(420, 596), (640, 596), (640, 260), (800, 260)], POWER)
    label(d, 560, 234, "5V（DFR0831）", POWER)

    right = [
        ("LCD 240×280（SPI1）",
         ["CS←PE15　DC←PD10　SCK←PB3　MOSI←PD7",
          "BLK←PB10　RST←PB11　KEY→PA5", "驱动 IC / 序列待达妙例程"], 180, 120, YELLOW),
        ("TB6612FNG（VM=5V，经 K1）",
         ["PWMA←PA0　PWMB←PA2", "AIN1←PE13　AIN2←PE14",
          "BIN1←PC12　BIN2←PC11　STBY←PC10"], 330, 110, GREEN),
        ("LD-220MG 舵机",
         ["信号←PE9　电源←UBEC 7.4V", "500–2500µs，中位 1500µs", "堵转 2.4–3A，无位置反馈"], 470, 110, GREEN),
        ("BLE（型号待定）",
         ["TXD→PE7　RXD→PE8", "LINK→PD14　STA→PD15", "型号/极性未锁，确认前不接"], 610, 110, YELLOW),
    ]
    for title, lines, y, h, color in right:
        box(d, 1640, y, 560, h, title, lines, color)
        ymid = y + h / 2
        line(d, [(1420, ymid), (1640, ymid)], color)
        d.ellipse([1415, ymid - 5, 1425, ymid + 5], fill=color)

    box(d, 60, 1000, 520, 150, "行走电机 1:90 霍尔编码器 TT（×2）",
        ["额定 6V / 200mA，堵转 1.3A，180rpm",
         "编码器 13 线，4.5–5V 上拉，AB 90°",
         "四倍频 4680 计数/圈；接口 PH2.0-6P"], GREEN)
    box(d, 60, 1180, 520, 190, "PH2.0-6P 线序（手册 §5）",
        ["1 电机+ → TB6612 A01 / B01",
         "2 编码器负极 → GND（与 MCU 共地）",
         "3 编码器 B 相 → 待分配",
         "4 编码器 A 相 → 待分配",
         "5 编码器正极 → 4.5–5V",
         "6 电机- → TB6612 A02 / B02"], YELLOW)

    box(d, 800, 940, 620, 200, "TB6612FNG 通道",
        ["VM ← 5V（经 K1 触点）　VCC ← 3.3V",
         "A01/A02 → 左电机　B01/B02 → 右电机",
         "连续 1.0A/通道，脉冲 3.2A/10ms",
         "堵转 1.3A 超过连续值 → 必须限时",
         "占空比 ≠ 电流反馈"], GREEN)
    line(d, [(580, 1075), (800, 1075)], POWER)

    box(d, 800, 1180, 620, 120, "编码器接入（待分配）",
        ["TIM 编码器模式 CH1/CH2，四倍频",
         "5V 输出接 3.3V GPIO 前必须确认容忍度",
         "未确认前不接线、不写死引脚常量"], RED)

    box(d, 1640, 1000, 560, 150, "风险 1：编码器电平",
        ["4.5–5V 上拉输出直接进 3.3V GPIO", "可能损坏引脚；需确认 5V 容忍或加分压"], RED)
    box(d, 1640, 1180, 560, 130, "风险 2：堵转电流",
        ["堵转 1.3A > TB6612 连续 1.0A", "无电流传感器：只能靠限时与保险"], RED)
    box(d, 1640, 1340, 560, 130, "待确认",
        ["BLE 型号/供电/LINK 极性", "LCD 驱动 IC 与初始化序列",
         "PC4/PA4/PA6 两点标定"], YELLOW)

    top = 1450
    d.rounded_rectangle([40, top, W - 40, H - 24], radius=10, outline=(70, 70, 70), width=2,
                        fill=(252, 252, 252))
    d.text((60, top + 8), "V2.0 关键连接表（绿=已确认 / 黄=待确认 / 红=风险）", font=F_B, fill=TEXT)

    rows = [
        (GREEN, "电源", "4S → 15A 保险 → MC02 VIN；LM2596S 13V 只供线圈；DFR0831 5V 供 VM(经 K1) 与编码器"),
        (GREEN, "安全", "K2(PE0) 先吸合 → 100ms → K1(PE1) → STBY(PC10)；断电顺序相反"),
        (GREEN, "急停", "2NC：NC1 切 13V 线圈；NC2 接 PE2（闭合=健康），旋出后须人工再使能(PE3)"),
        (GREEN, "电机", "PWMA←PA0(TIM5_CH1)　PWMB←PA2(TIM5_CH3)　AIN1←PE13　AIN2←PE14　BIN1←PC12　BIN2←PC11　STBY←PC10"),
        (GREEN, "舵机", "信号←PE9(TIM1_CH1)　电源←UBEC 7.4V（经 K2）"),
        (GREEN, "电压", "PC4=母线(11 倍)　PA4=K1 后　PA6=K2 后　两点标定后使用"),
        (YELLOW, "编码器", "PH2.0-6P：1 电机+ / 2 GND / 3 B 相 / 4 A 相 / 5 4.5–5V / 6 电机-；A/B 引脚待分配"),
        (RED, "编码器电平", "5V 上拉输出接 3.3V GPIO 存在损坏风险，未确认前禁止接线"),
        (RED, "堵转", "1.3A > TB6612 连续 1.0A；无电流传感器，只能限时 + 保险"),
        (YELLOW, "BLE", "PE7/PE8 + PD14/PD15；型号与 LINK/STA 极性待实物确认"),
        (YELLOW, "LCD", "PE15/PB3/PD7/PD10/PB10/PB11/PA5；驱动 IC 与序列待官方例程"),
        (GREEN, "禁止占用", "PA1 / PB0 / PA3 为板载 W25Q64，不得作控制信号"),
    ]
    y = top + 40
    for color, tag, text in rows:
        d.rounded_rectangle([60, y + 1, 76, y + 17], radius=4, outline=color, width=2)
        d.text((88, y), tag, font=F_TB, fill=(120, 60, 30))
        d.text((176, y), text, font=F_TB, fill=TEXT)
        y += 29

    OUT.mkdir(parents=True, exist_ok=True)
    png = OUT / "wiring_chen_bot_v1_0.png"
    pdf = OUT / "wiring_chen_bot_v1_0.pdf"
    img.save(png)
    try:
        img.save(pdf, "PDF", resolution=150.0)
    except PermissionError:
        pdf = OUT / "wiring_chen_bot_v1_0_new.pdf"
        img.save(pdf, "PDF", resolution=150.0)
        print("locked, wrote", pdf)
    print(png)
    print(pdf)


if __name__ == "__main__":
    main()
