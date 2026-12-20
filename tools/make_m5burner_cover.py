# -*- coding: utf-8 -*-
"""
生成 M5Burner 发布页用的封面图 (800x600)。

两种封面:
  m5burner_cover_master.png  -> M5StickC Plus2 主控 (竖屏 135x240 真实界面)
  m5burner_cover_remote.png  -> Cardputer ADV 遥控器 (横屏 240x135 真实界面)

画面按固件里的实际布局渲染, 保证封面展示的就是真实界面。

用法: python tools/make_m5burner_cover.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

W, H = 800, 600
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DOCS = os.path.join(ROOT, "docs")

BG = (14, 17, 23)
PANEL = (24, 29, 38)
BORDER = (44, 54, 70)
WHITE = (236, 240, 246)
DIM = (146, 158, 176)
ACCENT = (86, 214, 148)
ACCENT2 = (94, 160, 255)
WARN = (255, 176, 62)
RED = (255, 92, 92)
CYAN = (86, 220, 255)
ORANGE = (255, 170, 70)
YELLOW = (250, 230, 120)

FDIR = "C:/Windows/Fonts/"


def font(name, size, fallback="arial.ttf"):
    p = os.path.join(FDIR, name)
    if os.path.exists(p):
        return ImageFont.truetype(p, size)
    p2 = os.path.join(FDIR, fallback)
    if os.path.exists(p2):
        return ImageFont.truetype(p2, size)
    return ImageFont.load_default()


# 等宽英文用 consola, 中文用微软雅黑
def mono(size):
    return font("consola.ttf", size)


def cjk(size, bold=False):
    return font("msyhbd.ttc" if bold else "msyh.ttc", size)


F_TITLE = font("consolab.ttf", 28)
F_SUB = mono(15)
F_BODY = cjk(14)
F_BODY_B = cjk(15, True)
F_MONO = font("consolab.ttf", 18)
F_LBL = cjk(13)


def header(img, d, title, subtitle, accent):
    d.rectangle([0, 0, W, 72], fill=PANEL)
    d.rectangle([0, 71, W, 73], fill=accent)
    d.text((24, 14), title, font=F_TITLE, fill=WHITE)
    d.text((26, 46), subtitle, font=F_SUB, fill=DIM)


def frame(img, d, box, label=None):
    x0, y0, x1, y1 = box
    d.rectangle([x0 - 4, y0 - 4, x1 + 3, y1 + 3], fill=BORDER)
    d.rectangle([x0, y0, x1, y1], fill=(0, 0, 0))
    if label:
        d.text((x0, y1 + 10), label, font=F_LBL, fill=DIM)


def render_master():
    """按 firmware/src/main.cpp drawUi() 还原主控 135x240 竖屏"""
    SW, SH = 135, 240
    s = 3
    im = Image.new("RGB", (SW * s, SH * s), (0, 0, 0))
    d = ImageDraw.Draw(im)
    f = mono(8 * s)

    def put(x, y, t, c=WHITE):
        d.text((x * s, y * s), t, font=f, fill=c)

    put(0, 4, "ROVERC MASTER", WHITE)
    put(0, 22, "I2C:OK ", ACCENT)
    put(30, 22, "CH06", CYAN)
    put(50, 22, " LK", CYAN)
    put(0, 42, "X  +38 Y  +72 Z  -15", WHITE)
    put(0, 58, "LIM  70%  RX 50Hz", WHITE)
    put(0, 76, "   RUN             ", ACCENT)
    put(0, 94, "BAT  99%  4098mV", YELLOW)
    put(0, 112, "peer ok  pair#1", (70, 70, 70))
    return im


def render_remote(key_only=False):
    """遥控端 dashboard, 直接用 render_dashboard.py 的输出"""
    name = "dashboard_preview_key.png" if key_only else "dashboard_preview.png"
    return Image.open(os.path.join(DOCS, name)).convert("RGB")


def render_pairing():
    return Image.open(os.path.join(DOCS, "pairing_preview.png")).convert("RGB")


def make_master():
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    header(img, d, "ROVERC MASTER", "M5StickC Plus2  +  RoverC HAT", ACCENT2)

    d.text((24, 90), "主控固件   v3.3.3", font=F_BODY_B, fill=WHITE)
    d.text((24, 112), "ESP32-PICO-V3-02   /   8MB Flash   /   I2C 0x38 (G0/G26)",
           font=F_BODY, fill=DIM)

    # 竖屏主控界面, 放大居左
    m = render_master()
    tw, th = m.size
    nh = 360
    nw = int(tw * nh / th)
    m = m.resize((nw, nh), Image.LANCZOS)
    ox, oy = 30, 150
    frame(img, d, (ox, oy, ox + nw - 1, oy + nh - 1), "主控屏幕  135x240")
    img.paste(m, (ox, oy))

    x = ox + nw + 40
    d.text((x, 152), "链路", font=F_BODY_B, fill=ACCENT)
    d.text((x, 180), "ESP-NOW 2.4G 直连", font=F_BODY, fill=WHITE)
    d.text((x, 202), "50Hz CMD 下发", font=F_BODY, fill=WHITE)
    d.text((x, 224), "速度平滑 + 限速混控", font=F_BODY, fill=WHITE)

    d.text((x, 264), "安全兜底", font=F_BODY_B, fill=ACCENT)
    d.text((x, 292), "500ms 无指令自动停车", font=F_BODY, fill=WHITE)
    d.text((x, 314), "急停锁 / 限速 30-100%", font=F_BODY, fill=WHITE)
    d.text((x, 336), "I2C 0x38 每 2s 重探测", font=F_BODY, fill=WHITE)

    d.text((x, 376), "接线", font=F_BODY_B, fill=ACCENT)
    d.text((x, 404), "SDA = G0    SCL = G26", font=F_BODY, fill=WHITE)
    d.text((x, 426), "HOLD(G4) 拉高保持供电", font=F_BODY, fill=WHITE)
    d.text((x, 448), "底座电源拨到 ON", font=F_BODY, fill=WHITE)

    d.rectangle([24, 540, 776, 540], fill=BORDER)
    d.text((24, 552), "烧录地址 0x0   |   必须与 Cardputer ADV 遥控端烧同一版本",
           font=F_BODY, fill=WARN)

    path = os.path.join(DOCS, "m5burner_cover_master.png")
    img.save(path)
    print("saved", path, img.size)


def make_remote(v11=False):
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    if v11:
        header(img, d, "ROVERC REMOTE", "M5Stack Cardputer v1.1", ACCENT)
        d.text((24, 90), "遥控固件   v3.3.3", font=F_BODY_B, fill=WHITE)
        d.text((24, 112), "ESP32-S3FN8   /   240x135   /   74HC138 键盘   /   无 IMU (纯键盘)",
               font=F_BODY, fill=DIM)
    else:
        header(img, d, "ROVERC REMOTE", "M5Stack Cardputer ADV", ACCENT)
        d.text((24, 90), "遥控固件   v3.3.3", font=F_BODY_B, fill=WHITE)
        d.text((24, 112), "ESP32-S3FN8   /   240x135   /   TCA8418 键盘   /   BMI270 体感",
               font=F_BODY, fill=DIM)

    dash = render_remote(v11)
    pair = render_pairing()
    tw, th = dash.size
    nw = 360
    nh = int(th * nw / tw)
    dash = dash.resize((nw, nh), Image.LANCZOS)
    pair = pair.resize((nw, nh), Image.LANCZOS)

    oy = 152
    frame(img, d, (24, oy, 24 + nw - 1, oy + nh - 1), "Dashboard 运行界面")
    img.paste(dash, (24, oy))

    ox2 = 24 + nw + 30
    frame(img, d, (ox2, oy, ox2 + nw - 1, oy + nh - 1), "配对界面")
    img.paste(pair, (ox2, oy))

    y = oy + nh + 30
    d.text((24, y), "操控", font=F_BODY_B, fill=ACCENT)
    if v11:
        d.text((24, y + 24), "WASD 前后左右平移  Q/E 原地旋转  Space 按住停车  X 急停  G 循环限速  P 重新配对  R 翻转屏幕  Z 夹爪",
               font=cjk(13), fill=WHITE)
    else:
        d.text((24, y + 24), "WASD 前后左右平移  Q/E 原地旋转  Space 按住停车  T 键盘⇄体感  C 体感归零  X 急停  G 循环限速  P 重新配对  R 翻转屏幕  Z 夹爪",
               font=cjk(13), fill=WHITE)

    y += 52
    d.text((24, y), "链路", font=F_BODY_B, fill=ACCENT)
    d.text((24, y + 24), "扫描 1~13 信道自动握手, 锁定后写 NVS, 断链 3s 自动重扫; 顶栏显示信道 / 链路质量 LQ / 电量 / 当前模式",
           font=F_BODY, fill=WHITE)

    y += 52
    d.text((24, y), "安全", font=F_BODY_B, fill=ACCENT)
    if v11:
        d.text((24, y + 24), "无体感, 全部靠键盘; 夹爪用主控 IMU 敲击触发 (主控发 TAP,on)",
               font=F_BODY, fill=WARN)
    else:
        d.text((24, y + 24), "摇晃设备 = 手势急停 (只停车, 不解除锁定)", font=F_BODY, fill=WARN)

    y += 52
    if v11:
        d.text((24, y), "烧录地址 0x0   |   本板 flash 为 GD 厂商, 需 --flash_mode dout",
               font=F_BODY, fill=DIM)
    else:
        d.text((24, y), "烧录地址 0x0   |   必须与 StickC Plus2 主控烧同一版本 (协议 ver=4)",
               font=F_BODY, fill=DIM)

    path = os.path.join(DOCS, "m5burner_cover_cardputerv11.png" if v11
                        else "m5burner_cover_remote.png")
    img.save(path)
    print("saved", path, img.size)


def make_sticks3():
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    header(img, d, "ROVERC REMOTE", "M5Stack StickS3 (K150)", ACCENT)

    d.text((24, 90), "遥控固件   v3.3.3", font=F_BODY_B, fill=WHITE)
    d.text((24, 112), "ESP32-S3-PICO-1-N8R8   /   135x240 竖屏   /   BMI270 体感   /   250mAh",
           font=F_BODY, fill=DIM)

    # StickS3 竖屏界面
    src = Image.open(os.path.join(DOCS, "sticks3_dashboard.png")).convert("RGB")
    tw, th = src.size
    nh = 360
    nw = int(tw * nh / th)
    m = src.resize((nw, nh), Image.LANCZOS)
    ox, oy = 30, 150
    frame(img, d, (ox, oy, ox + nw - 1, oy + nh - 1), "StickS3 屏幕  135x240")
    img.paste(m, (ox, oy))

    x = ox + nw + 40
    d.text((x, 152), "操控", font=F_BODY_B, fill=ACCENT)
    d.text((x, 180), "纯体感 + 两个按键", font=F_BODY, fill=WHITE)
    d.text((x, 202), "上电自动进体感模式并归零", font=F_BODY, fill=WHITE)
    d.text((x, 224), "48x24x15mm 磁吸背板，单手", font=F_BODY, fill=WHITE)

    d.text((x, 264), "按键", font=F_BODY_B, fill=ACCENT)
    d.text((x, 292), "KEY1 短按 = 急停锁", font=F_BODY, fill=WHITE)
    d.text((x, 314), "KEY1 长按 1.2s = 重新配对", font=F_BODY, fill=WHITE)
    d.text((x, 336), "KEY2 短按 = 限速档位循环", font=F_BODY, fill=WHITE)
    d.text((x, 358), "KEY2 长按 0.8s = 体感归零", font=F_BODY, fill=WHITE)

    d.text((x, 398), "链路", font=F_BODY_B, fill=ACCENT)
    d.text((x, 426), "与 Cardputer ADV 同协议", font=F_BODY, fill=WHITE)
    d.text((x, 448), "同一辆车两支遥控端可互换", font=F_BODY, fill=WHITE)

    d.rectangle([24, 540, 776, 540], fill=BORDER)
    d.text((24, 552), "烧录地址 0x0   |   刷完必须断电重启（芯片才会离开下载模式）",
           font=F_BODY, fill=WARN)

    path = os.path.join(DOCS, "m5burner_cover_sticks3.png")
    img.save(path)
    print("saved", path, img.size)


if __name__ == "__main__":
    make_master()
    make_remote()
    make_remote(v11=True)
    make_sticks3()
