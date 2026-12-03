"""chen_bot_v_1_0 wiring diagram V3.0 (UART PC link, CAN removed).

Green = confirmed, yellow = pending, red = risk. All signals are MCU pin names.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[2] / "diag_photo"
W, H = 2600, 1980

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

    d.text((40, 20), "chen_bot_v_1_0 接线图 V1.4.2（UART 上位机 · BLE 遥控 · K1/K2 分切 · 急停优先）",
           font=F_T, fill=TEXT)
    d.text((44, 64), "版本 V1.4.2 ｜ 2026-12-03 ｜ 红=电源　蓝=信号　|　引脚一律用 MCU 引脚名　|　绿=已确认　黄=待确认　红=风险",
           font=F_S, fill=(90, 90, 90))
    lx = 44
    for text, color in (("绿框：已确认", GREEN), ("黄框：待确认", YELLOW), ("红框：风险", RED)):
        d.rounded_rectangle([lx, 96, lx + 26, 122], radius=5, outline=color, width=3)
        d.text((lx + 34, 99), text, font=F_S, fill=color)
        lx += 200

    # 电源链
    box(d, 40, 150, 380, 110, "4S 3300mAh 30C（16.8V 满电）",
        ["XT60 输出　主保险 15A 慢断", "PC4 = ADC1_INP4，11 倍分压"], GREEN)
    box(d, 40, 292, 380, 96, "MC02 VIN（12–24V）", ["主母线直供，拔 USB 仍工作"], GREEN)
    box(d, 40, 420, 380, 96, "LM2596S → 13.0V", ["只给继电器线圈（经急停 NC1）"], GREEN)
    box(d, 40, 548, 380, 96, "DFR0831 → 5V / 4A", ["供 TB6612 VM（经 K1）与编码器"], GREEN)
    box(d, 40, 676, 380, 110, "K2 → UBEC-8A → 7.4V", ["16.8V 经 K2 触点", "输出只给 LD-220MG"], GREEN)
    for y0, y1 in ((260, 292), (388, 420), (516, 548), (644, 676)):
        arrow(d, 230, y0, 230, y1, POWER)

    # 急停
    box(d, 40, 820, 380, 120, "蘑菇头急停（2NC）",
        ["NC1：切 13V 线圈回路", "NC2：干接点 → PE2", "旋出后仍需人工再使能"], GREEN)
    line(d, [(420, 470), (420, 860)], POWER)
    label(d, 430, 796, "13V 线圈（经急停 NC1）", POWER)
    line(d, [(420, 900), (700, 900), (700, 620), (800, 620)], SIGNAL)
    label(d, 700, 592, "PE2", SIGNAL)

    # 主控
    box(d, 800, 200, 620, 520, "主控 DM-MC-Board02（STM32H723VGT6）",
        ["VIN 12–24V；SYSCLK 480MHz，定时器 240MHz",
         "SWD：PA13 / PA14",
         "上位机串口：USART1 TX=PA9 / RX=PA10（115200 8N1）",
         "蓝牙：UART7 TX=PE8 / RX=PE7；LINK=PD14 STA=PD15",
         "ADC：PC4 母线 / PA4 K1 后 / PA6 K2 后",
         "电机 PWM：PA0(TIM5_CH1) / PA2(TIM5_CH3)",
         "AIN1/AIN2：PE13 / PE14　BIN1/BIN2：PC12 / PC11",
         "STBY：PC10　K1：PE1　K2：PE0",
         "急停健康：PE2　人工再使能：PE3",
         "舵机：PE9（TIM1_CH1，50Hz）",
         "SPI1：PB3 PD7 PE15 PD10 PB10 PB11"], GREEN)
    line(d, [(420, 596), (640, 596), (640, 260), (800, 260)], POWER)
    label(d, 560, 234, "5V（DFR0831）", POWER)

    # 右侧：上位机 UART + 外设
    box(d, 1640, 150, 560, 150, "PC + USB-UART 桥（UART 透传）",
        ["达妙 USB2CAN 适配器的 UART 透传口", "（官方工具“串口窗口”模式）",
         "或任意 3.3V USB-TTL"], GREEN)
    line(d, [(1420, 225), (1640, 225)], SIGNAL)
    label(d, 1440, 196, "USART1", SIGNAL)

    box(d, 1640, 330, 560, 130, "LCD 240×280（SPI1）",
        ["CS←PE15　DC←PD10　SCK←PB3　MOSI←PD7", "BLK←PB10　RST←PB11　KEY→PA5",
         "驱动 IC / 序列待官方例程"], YELLOW)
    line(d, [(1420, 395), (1640, 395)], SIGNAL)

    box(d, 1640, 490, 560, 120, "LD-220MG 舵机",
        ["信号←PE9　电源←UBEC 7.4V", "500–2500µs，中位 1500µs"], GREEN)
    line(d, [(1420, 550), (1640, 550)], SIGNAL)

    box(d, 1640, 640, 560, 160, "ATK-BLE02 / MW579（BLE 透传）",
        ["UART7：PE8(TX)→模块RX　PE7(RX)←模块TX",
         "LINK→PD14（低=已连接）　STA→PD15",
         "服务 9ECADC24-…-A3B50100406E",
         "TX 通知 …0300406E　RX 写 …0200406E"], GREEN)
    line(d, [(1420, 705), (1640, 705)], SIGNAL)

    # 电机与驱动
    box(d, 800, 900, 620, 190, "TB6612FNG 双通道",
        ["VM ← 5V（经 K1）　VCC ← 3.3V",
         "PWMA←PA0　AIN1←PE13　AIN2←PE14",
         "PWMB←PA2　BIN1←PC12　BIN2←PC11",
         "STBY←PC10　连续 1.0A/通道",
         "堵转 1.3A 超过连续值 → 必须限时"], GREEN)

    box(d, 60, 980, 640, 150, "行走电机 1:90 霍尔编码器 TT（×2）",
        ["额定 6V / 200mA，堵转 1.3A，180rpm", "编码器 13 线，4.5–5V 上拉，AB 90°",
         "四倍频 4680 计数/圈；PH2.0-6P"], GREEN)
    box(d, 60, 1160, 640, 180, "PH2.0-6P 线序（手册 §5）",
        ["1 电机+ → TB6612 A01/B01", "2 编码器负极 → GND", "3 编码器 B 相 → 待分配",
         "4 编码器 A 相 → 待分配", "5 编码器正极 → 4.5–5V", "6 电机- → TB6612 A02/B02"], YELLOW)
    line(d, [(700, 1055), (800, 1055)], POWER)

    # UART 接线细则
    box(d, 800, 1120, 620, 150, "USART1 与 USB-UART 桥 接线",
        ["MCU PA9 (TX) → 桥 RX", "MCU PA10 (RX) ← 桥 TX", "GND — GND（必须共地）",
         "3.3V TTL；桥的 VCC 不接（板自供电）"], GREEN)

    # 风险
    box(d, 1520, 900, 680, 120, "风险 1：编码器电平",
        ["4.5–5V 上拉输出直接进 3.3V GPIO", "未确认容忍度前禁止接线"], RED)
    box(d, 1520, 1040, 680, 110, "风险 2：堵转电流",
        ["1.3A > TB6612 连续 1.0A", "无电流传感器：只能限时 + 保险"], RED)
    box(d, 1520, 1170, 680, 130, "待确认",
        ["实物芯片 BLE02 / MW579 待核", "STA 极性、20 字节分包配置", "PC4/PA4/PA6 两点标定"], YELLOW)

    # 表
    top = 1380
    d.rounded_rectangle([40, top, W - 40, H - 24], radius=10, outline=(70, 70, 70), width=2,
                        fill=(252, 252, 252))
    d.text((60, top + 8), "V1.4.2 关键连接表", font=F_B, fill=TEXT)
    rows = [
        (GREEN, "上位机", "PA9(TX)→桥 RX　PA10(RX)←桥 TX　GND—GND；115200 8N1，3.3V TTL"),
        (GREEN, "蓝牙", "TXD→PE7　RXD→PE8　LINK→PD14　STA→PD15（与 PC 串口独立）"),
        (GREEN, "电机", "PWMA←PA0　AIN1←PE13　AIN2←PE14　PWMB←PA2　BIN1←PC12　BIN2←PC11　STBY←PC10"),
        (GREEN, "安全", "K2(PE0)→100ms→K1(PE1)→STBY；急停 NC2→PE2；再使能 PE3"),
        (GREEN, "舵机", "信号←PE9　电源←UBEC 7.4V（经 K2）"),
        (GREEN, "电压", "PC4 母线(11 倍)　PA4 K1 后　PA6 K2 后"),
        (YELLOW, "编码器", "PH2.0-6P：1 电机+ / 2 GND / 3 B / 4 A / 5 4.5–5V / 6 电机-；A/B 待分配"),
        (RED, "编码器电平", "5V 上拉接 3.3V GPIO 有损坏风险，未确认前禁止接线"),
        (GREEN, "已移除", "CAN/FDCAN 全部删除；PD0/PD1 释放为普通 GPIO 预留"),
    ]
    y = top + 40
    for color, tag, text in rows:
        d.rounded_rectangle([60, y + 1, 76, y + 17], radius=4, outline=color, width=2)
        d.text((88, y), tag, font=F_TB, fill=(120, 60, 30))
        d.text((176, y), text, font=F_TB, fill=TEXT)
        y += 29

    d.rounded_rectangle([W - 300, 150, W - 40, 212], radius=10, outline=GREEN, width=3)
    d.text((W - 288, 162), "V1.4.2  现行版", font=F_B, fill=GREEN)

    OUT.mkdir(parents=True, exist_ok=True)
    png = OUT / "wiring_v1.4.2.png"
    pdf = OUT / "wiring_v1.4.2.pdf"
    img.save(png)
    try:
        img.save(pdf, "PDF", resolution=150.0)
    except PermissionError:
        pdf = OUT / "wiring_v1.4.2.pdf"
        img.save(pdf, "PDF", resolution=150.0)
        print("locked, wrote", pdf)
    print(png)
    print(pdf)


if __name__ == "__main__":
    main()
