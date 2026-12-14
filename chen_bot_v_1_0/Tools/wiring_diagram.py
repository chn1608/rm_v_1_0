"""chen_bot_v_1_0 wiring diagram V1.5.2 (wired PC remote, BLE remote, V3.2 pins).

Green = confirmed, yellow = pending, red = risk. All signals are MCU pin names.
Outputs go to ../diag_photo/wiring_v1.5.2.png and .pdf.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[2] / "diag_photo"
W, H = 2600, 2060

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

    d.text((40, 20), "chen_bot_v_1_0 接线图 V1.5.2（有线串口遥控 · BLE 遥控 · K1/K2 分切 · 急停仅显示）",
           font=F_T, fill=TEXT)
    d.text((44, 64), "版本 V1.5.2 ｜ 2026-12-14 ｜ 红=电源　蓝=信号　|　引脚一律用 MCU 引脚名　|　绿=已确认　黄=待确认　红=风险",
           font=F_S, fill=(90, 90, 90))
    lx = 44
    for text, color in (("绿框：已确认", GREEN), ("黄框：待确认", YELLOW), ("红框：风险", RED)):
        d.rounded_rectangle([lx, 96, lx + 26, 122], radius=5, outline=color, width=3)
        d.text((lx + 34, 99), text, font=F_S, fill=color)
        lx += 200

    # 电源链
    box(d, 40, 150, 380, 110, "4S 3300mAh 30C（16.8V 满电）",
        ["XT60 输出　主保险 15A 慢断", "PC4 = ADC1_INP4，11 倍分压"], GREEN)
    box(d, 40, 292, 380, 96, "MC02 VIN（12–24V）", ["分电 U4 常电，继电器前"], GREEN)
    box(d, 40, 420, 380, 96, "LM2596S → 13.0V", ["只给继电器线圈（经急停 NC1）"], GREEN)
    box(d, 40, 548, 380, 96, "DFR0831 → 5V / 4A", ["供 TB6612 VM（经 K1）与编码器"], GREEN)
    box(d, 40, 676, 380, 110, "K2 → UBEC-8A → 7.4V", ["16.8V 经 K2 触点", "输出只给 LD-220MG"], GREEN)
    for y0, y1 in ((260, 292), (388, 420), (516, 548), (644, 676)):
        arrow(d, 230, y0, 230, y1, POWER)

    # 急停与再使能
    box(d, 40, 820, 380, 130, "蘑菇头急停（2NC）",
        ["NC1：切 13V 线圈回路（硬件）", "NC2 → PE2：V1.5.2 仅显示", "V1.5.2 不再因急停锁存或拦截 ARM"], GREEN)
    line(d, [(420, 470), (420, 860)], POWER)
    label(d, 430, 796, "13V 线圈（经急停 NC1）", POWER)
    line(d, [(420, 880), (700, 880), (700, 620), (800, 620)], SIGNAL)
    label(d, 700, 592, "PE2", SIGNAL)

    box(d, 40, 980, 380, 110, "绿色再使能按钮（NO）",
        ["一端 → PE3，另一端 → GND", "按下闭合，边沿触发", "V1.5.2：ARM 不再要求，仅清硬故障"], GREEN)
    line(d, [(420, 1035), (700, 1035), (700, 650), (800, 650)], SIGNAL)
    label(d, 700, 1006, "PE3", SIGNAL)

    # 主控
    box(d, 800, 200, 620, 560, "主控 DM-MC-Board02（STM32H723VGT6）",
        ["VIN 12–24V；SYSCLK 480MHz，定时器 240MHz",
         "SWD：PA13 / PA14（只用 SWD，PB4 释放给编码器）",
         "上位机串口：USART1 TX=PA9 / RX=PA10（115200 8N1）",
         "蓝牙：UART7 TX=PE8 / RX=PE7；LINK=PD14 STA=PD15",
         "ADC：PC4 母线 / PA5 五向键（2 路；PA4/PA6 不接，V3.2 C01）",
         "电机 PWM：PA0(TIM5_CH1) / PA2(TIM5_CH3)",
         "AIN1/AIN2：PE13 / PE14　BIN1/BIN2：PC12 / PC11",
         "STBY：PC10　K1：PE1　K2：PE0",
         "急停显示：PE2　再使能：PE3（仅清硬故障）",
         "编码器：PB4/PB5 = TIM3　PB6/PB7 = TIM4（FT 引脚）",
         "舵机：PE9（TIM1_CH1，50Hz，500–2500µs）",
         "SPI1：PB3 PD7 PE15 PD10 PB10 PB11"], GREEN)
    line(d, [(420, 596), (640, 596), (640, 260), (800, 260)], POWER)
    label(d, 560, 234, "5V（DFR0831）", POWER)

    # 右侧：上位机 UART + 外设
    box(d, 1640, 150, 560, 130, "PC + USB-UART 桥",
        ["3.3V TTL，GH1.25 或 2.54 排针", "桥的 VCC 不接（主控自供电）",
         "上位机 V1.5.2（Python + pyserial，有线遥控）"], GREEN)
    line(d, [(1420, 215), (1640, 215)], SIGNAL)
    label(d, 1440, 186, "USART1", SIGNAL)

    box(d, 1640, 310, 560, 130, "LCD 240×280（SPI1）",
        ["CS←PE15　DC←PD10　SCK←PB3　MOSI←PD7", "BLK←PB10　RST←PB11　KEY→PA5",
         "ST7789V2，已实测可用"], GREEN)
    line(d, [(1420, 375), (1640, 375)], SIGNAL)

    box(d, 1640, 470, 560, 120, "LD-220MG 舵机",
        ["信号←PE9　电源←UBEC 7.4V（经 K2）", "500–2500µs，中位 1500µs"], GREEN)
    line(d, [(1420, 530), (1640, 530)], SIGNAL)

    box(d, 1640, 620, 560, 170, "ATK-BLE02 / MW579（BLE 透传）",
        ["UART7：PE8(TX)→模块RX　PE7(RX)←模块TX",
         "LINK→PD14（低=已连接）　STA→PD15（极性未确认）",
         "服务 9ECADC24-…-A3B50100406E",
         "TX 通知 …0300406E　RX 写 …0200406E"], GREEN)
    line(d, [(1420, 705), (1640, 705)], SIGNAL)

    # 电机与驱动
    box(d, 800, 900, 620, 190, "TB6612FNG 双通道",
        ["VM ← 5V（经 K1）　VCC ← 3.3V",
         "PWMA←PA0　AIN1←PE13　AIN2←PE14",
         "PWMB←PA2　BIN1←PC12　BIN2←PC11",
         "STBY←PC10　连续 1.0A/通道",
         "堵转 1.3A 超过连续值 → 软件限时 2s"], GREEN)

    box(d, 60, 1140, 640, 150, "行走电机 1:90 霍尔编码器 TT（×2）",
        ["额定 6V / 200mA，堵转 1.3A，180rpm", "编码器 13 线，4.5–5V 上拉，AB 90°",
         "四倍频 4680 计数/圈；PH2.0-6P"], GREEN)
    box(d, 60, 1320, 640, 150, "编码器接线（V3.0 定版）",
        ["左轮 E1A→PB4(TIM3_CH1)　E1B→PB5(TIM3_CH2)",
         "右轮 E2A→PB6(TIM4_CH1)　E2B→PB7(TIM4_CH2)",
         "FT 引脚可承 5V；建议串 100–330Ω"], YELLOW)
    line(d, [(700, 1215), (800, 1215)], POWER)

    # UART 接线细则
    box(d, 800, 1120, 620, 150, "USART1 与 USB-UART 桥 接线",
        ["MCU PA9 (TX) → 桥 RX", "MCU PA10 (RX) ← 桥 TX", "GND — GND（必须共地）",
         "3.3V TTL；桥的 VCC 不接（板自供电）"], GREEN)

    # 风险 / 待确认
    box(d, 1520, 900, 680, 120, "风险 1：堵转电流",
        ["1.3A > TB6612 连续 1.0A", "无电流采样 → 只能靠占空比限时 + 保险"], RED)
    box(d, 1520, 1040, 680, 120, "风险 2：编码器电平",
        ["5V 上拉接 3.3V GPIO（FT 引脚）", "已实测可容忍；仍建议保留串阻"], YELLOW)
    box(d, 1520, 1180, 680, 150, "待确认",
        ["急停仅显示 / PE3 只清硬故障（V1.5.2）", "STA 极性、BLE 模块版次",
         "轮径 65mm 未实测（只报 rpm，不报 m/s）"], YELLOW)

    # 表
    top = 1500
    d.rounded_rectangle([40, top, W - 40, H - 24], radius=10, outline=(70, 70, 70), width=2,
                        fill=(252, 252, 252))
    d.text((60, top + 8), "V1.5.2 关键连接表", font=F_B, fill=TEXT)
    rows = [
        (GREEN, "上位机", "PA9(TX)→桥 RX　PA10(RX)←桥 TX　GND—GND；115200 8N1，3.3V TTL"),
        (GREEN, "蓝牙", "TXD→PE7　RXD→PE8　LINK→PD14　STA→PD15（与 PC 串口独立）"),
        (GREEN, "电机", "PWMA←PA0　AIN1←PE13　AIN2←PE14　PWMB←PA2　BIN1←PC12　BIN2←PC11　STBY←PC10"),
        (GREEN, "编码器", "E1A/E1B→PB4/PB5(TIM3)　E2A/E2B→PB6/PB7(TIM4)；4680 计数/圈"),
        (GREEN, "安全", "K2(PE0)→100ms→K1(PE1)→STBY；V1.5.2：PE2 仅显示、PE3 只清硬故障"),
        (GREEN, "舵机", "信号←PE9　电源←UBEC 7.4V（经 K2）"),
        (GREEN, "电压", "PC4 母线(11 倍)；PA4/PA6 不接（仅摄像头座，无 K1/K2 回读）"),
        (GREEN, "保留", "TIM2 不复用（未来 CAN 电机节拍）；PA1/PB0/PA3 为 W25Q64，禁用"),
        (YELLOW, "待标定", "轮径；PID 增益（速度环默认关闭）；PC4 两点标定"),
    ]
    y = top + 40
    for color, tag, text in rows:
        d.rounded_rectangle([60, y + 1, 76, y + 17], radius=4, outline=color, width=2)
        d.text((88, y), tag, font=F_TB, fill=(120, 60, 30))
        d.text((176, y), text, font=F_TB, fill=TEXT)
        y += 29

    d.rounded_rectangle([W - 300, 150, W - 40, 212], radius=10, outline=GREEN, width=3)
    d.text((W - 288, 162), "V1.5.2  现行版", font=F_B, fill=GREEN)

    OUT.mkdir(parents=True, exist_ok=True)
    png = OUT / "wiring_v1.5.2.png"
    pdf = OUT / "wiring_v1.5.2.pdf"
    img.save(png)
    img.save(pdf, "PDF", resolution=150.0)
    print(png)
    print(pdf)


if __name__ == "__main__":
    main()
