"""
按 remote-sticks3/src/main.cpp 里的真实坐标渲染 StickS3 界面预览。
输出: docs/sticks3_dashboard.png  (405x720, 3 倍放大)
坐标改了记得同步这里, 否则预览会跟实机不一致。
"""
import os
from PIL import Image, ImageDraw, ImageFont

W, H = 135, 240
S = 3  # 放大倍数

C_BG   = (8, 12, 17)
C_HDR  = (24, 28, 33)
C_DIM  = (156, 156, 156)
C_X    = (0, 255, 255)
C_Y    = (255, 255, 0)
C_Z    = (255, 165, 0)
C_GRN  = (46, 255, 184)
C_ORG  = (255, 140, 0)
C_RED  = (255, 0, 0)
C_WHT  = (255, 255, 255)
C_TRK  = (33, 36, 43)
C_IDLE = (57, 60, 72)

FONT_PATHS = ["C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/arial.ttf"]
FONT_BOLD = ["C:/Windows/Fonts/consolab.ttf", "C:/Windows/Fonts/arialbd.ttf"]


def font(size, bold=False):
    for p in (FONT_BOLD if bold else FONT_PATHS):
        if os.path.exists(p):
            return ImageFont.truetype(p, size * S)
    return ImageFont.load_default()


def txt(d, x, y, s, color, size=8, bold=False):
    d.text((x * S, y * S), s, font=font(size, bold), fill=color)


def rect(d, x, y, w, h, color, fill=True):
    box = [x * S, y * S, (x + w) * S - 1, (y + h) * S - 1]
    d.rectangle(box, fill=color if fill else None, outline=None if fill else color)


def frame(d, x, y, w, h, color):
    d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], outline=color)


def bar(d, x, y, w, h, pct, col, bg=C_TRK):
    frame(d, x, y, w, h, C_DIM)
    fill = int((w - 2) * max(0, min(100, pct)) / 100)
    if fill:
        rect(d, x + 1, y + 1, fill, h - 2, col)
    if fill < w - 2:
        rect(d, x + 1 + fill, y + 1, w - 2 - fill, h - 2, bg)


img = Image.new("RGB", (W * S, H * S), C_BG)
d = ImageDraw.Draw(img)

# 模拟: 体感往右前偏 +7 度, 限速 70%, 链路正常
outX, outY, outZ = 42, 68, -15
limitPct = 70
curCh, linkQ, teleHz, txRate = 6, 100, 5, 50

# ---------- header ----------
rect(d, 0, 0, W, 15, C_HDR)
txt(d, 4, 4, "ROVERC", C_WHT)
txt(d, 48, 4, f"CH{curCh:02d}", C_DIM)
bars = 4
for i in range(4):
    bx = 82 + i * 5
    bh = 3 + i * 2
    rect(d, bx, 12 - bh, 3, bh, C_GRN if i < bars else C_IDLE)
txt(d, 108, 4, " 92%", C_DIM)

# ---------- banner ----------
rect(d, 0, 16, W, 22, C_GRN)
txt(d, 8, 19, "TILT RUN", (0, 0, 0), size=10, bold=True)

# ---------- XYZ ----------
rows = [("X", outX, C_X, 44), ("Y", outY, C_Y, 64), ("Z", outZ, C_Z, 84)]
for name, val, col, y in rows:
    txt(d, 4, y + 3, name, C_DIM)
    txt(d, 14, y, "%+4d" % val, col, size=10, bold=True)
    by = y + 3
    frame(d, 50, by, 82, 9, C_DIM)
    mid = 50 + 41
    v = max(-100, min(100, val))
    ln = int(abs(v) * 40 / 100)
    if v >= 0:
        rect(d, mid, by + 1, ln, 7, col)
    else:
        rect(d, mid - ln, by + 1, ln, 7, col)
    d.rectangle([mid * S, by * S, mid * S + S - 1, (by + 9) * S - 1], fill=C_HDR)

# ---------- 限速 ----------
txt(d, 4, 108, "SPD %3d%%" % limitPct, C_DIM)
bar(d, 50, 107, 82, 9, limitPct, C_Y)

# ---------- 四轮 ----------
w0 = max(-100, min(100, outY + outX - outZ))
w1 = max(-100, min(100, outY - outX + outZ))
w2 = max(-100, min(100, outY - outX - outZ))
w3 = max(-100, min(100, outY + outX + outZ))
for i, (nm, v) in enumerate(zip(["FL", "FR", "RL", "RR"], [w0, w1, w2, w3])):
    bx = 6 + i * 32
    txt(d, bx, 122, nm, C_DIM)
    frame(d, bx + 15, 121, 9, 16, C_DIM)
    h = int(abs(v) * 14 / 100)
    col = C_GRN if v >= 0 else C_RED
    if h:
        rect(d, bx + 16, 121 + (15 - h if v >= 0 else 1), 7, h, col)

# ---------- 链路 / 姿态 ----------
d.rectangle([0, 145 * S, W * S - 1, 145 * S + S - 1], fill=C_HDR)
txt(d, 4, 150, "LQ%3d%% %2dHz tx%2d" % (linkQ, teleHz, txRate), C_DIM)
txt(d, 4, 162, "P +07 R +12", C_WHT)
txt(d, 4, 174, "GYR  -15 dps", C_WHT)
txt(d, 4, 186, "CAR  99% I2C", C_DIM)

# ---------- 底栏 ----------
d.rectangle([0, 200 * S, W * S - 1, 200 * S + S - 1], fill=C_HDR)
txt(d, 4, 205, "K1 stop / hold pair", C_DIM)
txt(d, 4, 217, "K2 gear / hold calib", C_DIM)
txt(d, 4, 229, "StickS3 v3.2.1", C_IDLE)

out_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs")
os.makedirs(out_dir, exist_ok=True)
out = os.path.join(out_dir, "sticks3_dashboard.png")
img.save(out)
print("saved", out, img.size)
