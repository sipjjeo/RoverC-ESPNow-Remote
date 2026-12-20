# -*- coding: utf-8 -*-
"""
把 Cardputer ADV 遥控端的 dashboard 布局按同一套坐标渲染成 PNG 预览图。
仅用于预览(字体为桌面等宽字体近似), 真机以固件为准。

用法: python tools/render_dashboard.py
输出: docs/dashboard_preview.png  (720x405, 3 倍放大)
"""
import os
from PIL import Image, ImageDraw, ImageFont

# KEY_MODE=1 -> 渲染 v1.1 用的纯键盘 dashboard (无 TILT 模式, 无姿态数据)
KEY_MODE = os.environ.get("KEY_MODE", "0") == "1"
TAG = "key" if KEY_MODE else "tilt"

S = 3                      # 放大倍数
W, H = 240 * S, 135 * S


def rgb565(c):
    r = (c >> 11) & 0x1F
    g = (c >> 5) & 0x3F
    b = c & 0x1F
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)


C_BG, C_HDR, C_DIM = 0x0861, 0x18E3, 0x7BEF
C_X, C_Y, C_Z = 0x07FF, 0xFFE0, 0xFD20
C_GRN, C_ORG, C_RED, C_WHT = 0x2FE6, 0xFC60, 0xF800, 0xFFFF
C_BLU, C_CYN, C_PUR = 0x2945, 0x07FF, 0x8010
DARKBAR = 0x2124

FONT_PATHS = ["C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/arial.ttf"]
FONT_BOLD = ["C:/Windows/Fonts/consolab.ttf", "C:/Windows/Fonts/arialbd.ttf"]


def font(sz, bold=False):
    for p in (FONT_BOLD if bold else FONT_PATHS):
        if os.path.exists(p):
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


F1 = font(int(7.2 * S))
F1B = font(int(7.2 * S), True)
F2 = font(int(13 * S), True)

img = Image.new("RGB", (W, H), rgb565(C_BG))
d = ImageDraw.Draw(img)


def rect(x, y, w, h, c):
    d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], fill=rgb565(c))


def text(x, y, s, c, f=F1):
    d.text((x * S, y * S), s, font=f, fill=rgb565(c))


def tri(x0, y0, x1, y1, x2, y2, c):
    d.polygon([(x0 * S, y0 * S), (x1 * S, y1 * S), (x2 * S, y2 * S)], fill=rgb565(c))


def roundrect(x, y, w, h, r, c, outline=None):
    d.rounded_rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1],
                        radius=r * S, fill=rgb565(c),
                        outline=rgb565(outline) if outline is not None else None)


def claw_mini(cx, cy, deg, col):
    """夹爪图标: 上下两根钳指, 张口大小随角度变化
    deg=0(张开) 口最大, deg=90(夹紧) 口最小 —— 开口朝右, 像真的钳子"""
    gap = 1 + (90 - max(0, min(90, deg))) * 4 // 90     # 1..5
    # 上钳指
    d.polygon([((cx - 8) * S, (cy - 6) * S),
               ((cx + 2) * S, (cy - gap) * S),
               ((cx + 2) * S, (cy - gap + 1) * S),
               ((cx - 8) * S, (cy - 5) * S)], fill=rgb565(col))
    # 下钳指
    d.polygon([((cx - 8) * S, (cy + 6) * S),
               ((cx + 2) * S, (cy + gap) * S),
               ((cx + 2) * S, (cy + gap - 1) * S),
               ((cx - 8) * S, (cy + 5) * S)], fill=rgb565(col))
    # 夹着的物件(半开到夹紧之间画一个固定小方块, 不依赖 gap 避免负数)
    if 40 <= deg <= 82:
        rect(cx - 4, cy - 2, 5, 5, C_Y)


# ---------------- 顶栏 ----------------
rect(0, 0, 240, 15, C_HDR)
text(5, 4, "ROVERC", C_WHT)
for i in range(4):
    bh = 3 + i * 2
    rect(64 + i * 6, 12 - bh, 4, bh, C_GRN if i < 3 else 0x39E7)
text(96, 4, "VEH  87%", C_DIM)
rect(170, 2, 66, 11, C_GRN if not KEY_MODE else C_ORG)
text(178, 4, "KEY  MODE" if KEY_MODE else "TILT MODE", 0x0000, F1B)

# ---------------- 左：输出向量 ----------------
text(6, 21, "X", C_DIM)
text(6, 43, "Y", C_DIM)
text(6, 65, "Z", C_DIM)
text(18, 17, " +38", C_X, F2)
text(18, 39, " +72", C_Y, F2)
text(18, 61, " -15", C_Z, F2)

wheels = [("FL", 96), ("FR", -20), ("RL", 78), ("RR", 34)]
for i, (name, v) in enumerate(wheels):
    bx = 6 + i * 28
    text(bx, 86, name, C_DIM)
    d.rectangle([(bx + 10) * S, 85 * S, (bx + 17) * S, 100 * S], outline=rgb565(C_DIM))
    h = abs(v) * 14 // 100
    if h:
        y0 = 85 + (15 - h if v >= 0 else 1)
        rect(bx + 11, y0, 6, h, C_GRN if v >= 0 else C_RED)

# ---------------- 夹爪面板 (RoverC Pro) ----------------
PX, PY, PW, PH = 4, 102, 118, 11
roundrect(PX, PY, PW, PH, 3, C_BLU, C_DIM)
text(PX + 3, PY + 2, "GRIP", C_DIM)
# 演示: 夹紧状态 (42 度)
GRIP_DEG = 85
closed = GRIP_DEG >= 85 - 5
gc = C_PUR if closed else C_CYN
claw_mini(PX + 36, PY + 5, GRIP_DEG, gc)
text(PX + 46, PY + 2, "%2d" % GRIP_DEG, gc)
text(PX + 58, PY + 2, "d", C_DIM)
# 竖直开合条
BX, BW = PX + 70, 6
d.rectangle([BX * S, (PY + 2) * S, (BX + BW) * S - 1, (PY + 8) * S - 1], outline=rgb565(C_DIM))
fh = (7 - 2) * GRIP_DEG // 90
if fh > 0:
    rect(BX + 1, PY + 8 - fh, BW - 2, fh, gc)
text(PX + 80, PY + 2, "HOLD" if closed else "OPEN", gc)

# ---------------- 右：状态 ----------------
text(126, 20, "SPD  70%", C_DIM)
rect(126, 31, 106, 9, C_DIM)
d.rectangle([126 * S, 31 * S, 231 * S, 39 * S], outline=rgb565(C_DIM))
fill = 104 * 70 // 100
rect(127, 32, fill, 7, C_Y)
rect(127 + fill, 32, 104 - fill, 7, DARKBAR)

text(126, 45, "BAT REM  76%", C_DIM)
if KEY_MODE:
    text(126, 57, "WASD/QE  move", C_WHT)
    text(126, 69, "TX 50Hz  seq", C_WHT)
else:
    text(126, 57, "P +14 R -22", C_WHT)
    text(126, 69, "GYR   +38 dps", C_WHT)
text(126, 81, "LQ 100%  5Hz", C_DIM)

rect(126, 93, 106, 16, C_GRN)
text(146, 96, "RUN", 0x0000, F2)

# ---------------- 底栏 ----------------
d.line([0, 113 * S, W, 113 * S], fill=rgb565(C_HDR))
text(5, 117, "W A S D move   Q E turn   SPACE stop   Z grip", C_DIM)
if KEY_MODE:
    text(5, 127, "G gear X stop P pair R flip", C_DIM)
else:
    text(5, 127, "T tilt C cal G gear X stop P pair R flip", C_DIM)

out_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs")
os.makedirs(out_dir, exist_ok=True)
out = os.path.join(out_dir, "dashboard_preview_key.png" if KEY_MODE else "dashboard_preview.png")
img.save(out)
print("saved", out, img.size)


# ================= 配对界面 =================
img2 = Image.new("RGB", (W, H), rgb565(C_BG))
d2 = ImageDraw.Draw(img2)


def rect2(x, y, w, h, c):
    d2.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], fill=rgb565(c))


def text2(x, y, s, c, f=F1):
    d2.text((x * S, y * S), s, font=f, fill=rgb565(c))


rect2(0, 0, 240, 15, C_HDR)
text2(5, 4, "ROVERC  PAIRING", C_WHT)

text2(14, 32, "SEARCHING CAR", C_ORG, F2)
text2(14, 60, "CH 07", C_WHT, F2)
text2(78, 68, "/ 13", C_DIM)

d2.rectangle([14 * S, 88 * S, 225 * S, 97 * S], outline=rgb565(C_DIM))
fill2 = 210 * 50 // 100
rect2(15, 89, fill2, 8, C_GRN)
rect2(15 + fill2, 89, 210 - fill2, 8, DARKBAR)

text2(14, 104, "keep car powered on & nearby", C_DIM)
text2(14, 122, "P re-pair   R flip screen", C_DIM)

out2 = os.path.join(out_dir, "pairing_preview.png")
img2.save(out2)
print("saved", out2, img2.size)