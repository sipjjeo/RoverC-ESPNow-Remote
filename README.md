# 🤖📡 RoverC ESP-NOW Remote

> 🛹 **无线遥控麦轮小车** · 无路由器 · 无蓝牙配对 · 无需电脑 · 上电即连

用一块 **M5Stack Cardputer ADV** 当遥控器，无线驱动插在 **M5StickC Plus2** 上的 **RoverC 麦轮小车**。

链路走 ESP-NOW 直连，不需要路由器、不需要蓝牙配对、不需要电脑；两端上电自动扫信道握手，锁频后写进 NVS，断链自动重扫。遥控端带 240×135 仪表盘、56 键键盘和 BMI270 陀螺仪体感控制。

![Build](https://github.com/sipjjeo/RoverC-ESPNow-Remote/actions/workflows/build.yml/badge.svg)

> 🤖 CI badge 由 GitHub Actions 自动点亮，无需手动配置。

---

## 🏁 特性

- 🛜 **ESP-NOW 直连**：2.4G 点对点，无 AP、无握手延迟，遥控端 50Hz 下发指令
- 📡 **信道自动配对**：1~13 全扫，握手成功锁定并写入 NVS，下次开机秒连；带随机抖动，避免两端相位锁死
- 🎯 **单播 + 广播混合**：配对期广播找对方，锁定后指令走单播吃 ACK 重传，实测收包率从 ~70% 提到接近满帧
- 🛑 **安全兜底**：500ms 收不到指令主控自动停车；急停锁、限速档、遥控端摇晃手势急停
- 🎮 **双模操控**：键盘（WASD/QE）与陀螺仪体感（倾角→平移、角速度→旋转）随时切换
- 🔍 **实机可观测**：两端都有 ASCII 串口心跳，`ch/link/rx/i2c/bat` 一眼看清链路状态

## 🔧 硬件

| 角色 | 型号 | 关键规格 |
| --- | --- | --- |
| 主控 | M5StickC Plus2 (K016-P2) | ESP32-PICO-V3-02 / 8MB Flash / 200mAh |
| 底盘 | M5Stack RoverC (K036) | 4×N20 麦轮 / I2C 0x38 / SCL=G26 SDA=G0 |
| 遥控 | M5Stack Cardputer ADV | ESP32-S3FN8 / 8MB Flash / 240×135 / TCA8418 键盘 / BMI270 |

## 🏗️ 系统结构

```
┌──────────────────────────┐        ESP-NOW 2.4G         ┌──────────────────────────┐
│  Cardputer ADV (遥控)     │  ──── CMD 50Hz 单播 ────▶   │  StickC Plus2 (主控)      │
│  · 键盘 / BMI270 体感     │  ◀─── TELE 5Hz 广播 ────    │  · 速度平滑 + 限速        │
│  · 240×135 dashboard     │  ◀─── BEACON 4Hz ─────      │  · 500ms 看门狗停车       │
│  · 信道扫描 / NVS 记忆    │                             │  · I2C → RoverC 0x38      │
└──────────────────────────┘                             └───────────┬──────────────┘
                                                                     │ I2C (G0/G26)
                                                             ┌───────▼──────────────┐
                                                             │ RoverC 麦轮底盘       │
                                                             │ 4× N20 电机           │
                                                             └──────────────────────┘
```

## 🚀 快速开始

需要 [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/)（`pip install platformio`）。

```bash
# 主控
cd firmware
pio run                 # 编译
pio run -t upload       # 烧录（自动找串口）
pio run -t merge        # 额外产出 M5Burner 可用的单文件 bin

# 遥控端
cd ../remote-cardputer
pio run
pio run -t upload
```

依赖库由 `lib_deps` 自动拉取（`M5Unified`、`M5Cardputer`），`M5_RoverC` 已随仓库附带在 `firmware/lib/` 下，无需联网找库。

烧完之后两端各自上电即可，不用按任何键：主控先试听上次的信道，遥控端同时扫描，通常 1~3 秒内锁频，蜂鸣两短声表示配对成功。

## 🔗 配对原理

| 阶段 | 主控 | 遥控端 |
| --- | --- | --- |
| 记忆试听 | 读 NVS，在记住的信道上听 4s | 读 NVS，试 1.5s |
| 扫描 | 1~13 循环，每档 `420 + rand(0..160)` ms | 同左，起始信道随机 |
| 锁定条件 | 收到 `CMD` 或 `HELLO` | 收到 `TELE` 或 `BEACON` |
| 锁定后 | 写 NVS、双音、每 250ms 播 `BEACON` | 写 NVS、双音、50Hz 发 `CMD`（单播） |
| 掉线重扫 | 4s 无 `CMD` → 重新扫描 | 3s 无 `TELE`/`BEACON` → 重新扫描 |
| 强制重配 | 长按 A 键 1.2s | 按 `P` 键 |

两个容易踩的坑，代码里已经处理：

- **相位锁死**：两端若都是固定 420ms 驻留、13 档同周期，相对相位恒定，开机错开一个信道就永远碰不上。所以驻留带随机抖动、起始信道随机、扫描期每 150ms 持续发帧。
- **广播丢包**：ESP-NOW 广播没有 ACK，实测约 30% 丢帧。收到 `BEACON` 里的主控 MAC 后注册 peer（`channel=0` 跟随射频），指令改单播即可吃重传。

## 🎮 操作

| 按键 | 功能 |
| --- | --- |
| `W` `A` `S` `D` | 前后 / 左右平移 |
| `Q` `E` | 原地左旋 / 右旋 |
| `Space` | 按住即停 |
| `1`~`5` 或 `G` | 限速 30 / 50 / 70 / 85 / 100% |
| `T` | 键盘模式 ⇄ 体感模式 |
| `C` | 体感归零校准（平放按一下） |
| `X` | 急停锁切换 |
| `R` | 屏幕上下翻转 |
| `P` | 强制重新配对 |
| 摇晃设备 | 手势急停 |

主控：`BtnA` 短按切限速、长按 1.2s 重配；`BtnB` 急停。

## 🖥️ 界面

| Dashboard | 配对中 |
| --- | --- |
| ![dashboard](docs/dashboard_preview.png) | ![pairing](docs/pairing_preview.png) |

预览图由 `tools/render_dashboard.py` 按固件里的坐标渲染，改 UI 后可重新生成。

## 🩺 串口调试

两端 115200 8N1，每秒一行 ASCII 心跳：

```
# 主控
S,ch=6,gch=6,link=1,i2c=1,bat=99,mv=4098,x=0,y=0,z=0,lim=70,estop=0,rx=49,hz=42000,err=0,pair=1,saved=6

# 遥控端
S,ch=6,state=linked,imu=1,x=0,y=0,z=0,lim=70,estop=0,link=1,lq=100,tx=50,pair=1,peer=1
```

读串口有一个坑：打开后必须 `dtr=False, rts=False` 并等 ≥1.2s 再读，翻转 DTR/RTS 会把芯片留在 ROM 下载模式。

## ⚠️ 已知坑（都是踩过的）

- **StickC Plus2 的 G0 与麦克风 CLK 复用**，不关 `internal_mic` 会跟 RoverC 的 SDA 打架
- **Plus2 没有 AXP192**，必须把 `HOLD`(G4) 拉高才能保持供电
- **M5Unified 的内部 I2C 用 `Wire1`(21/22)，HAT 用 `Wire`(0/26)**，两者不冲突，别混用
- **Cardputer ADV 的 `rotation 0` 本身就是 240×135 横屏**，写成 1 会得到 135×240 并把 sprite 挤到角落
- **`keysState()` 只返回缓冲区**，单次动作键必须 `isKeyPressed()` 做边沿检测
- **ESP-NOW 默认开 modem sleep**，两端都要 `esp_wifi_set_ps(WIFI_PS_NONE)`
- **broadcast peer 的 `channel` 必须填 0**，否则切信道后发不出去

## 📊 项目状态

- 信道配对、体感、键盘、dashboard：已在实机跑通
- 主控 I2C 0x38 在线、电池读数正常
- **四轮实际行走尚未做地面验证**（链路层已通，电机动作待测）
- 已知：TCA8418 偶发单键幽灵事件（同一坐标重复上报），后续考虑加两帧稳定去抖

## 📂 目录结构

```
.
├── firmware/                 主控（StickC Plus2）
│   ├── src/main.cpp
│   ├── lib/M5_RoverC/        官方库（MIT，vendored）
│   ├── merge_bin.py          合并单文件固件
│   └── platformio.ini
├── remote-cardputer/         遥控端（Cardputer ADV）
│   ├── src/main.cpp
│   ├── merge_bin.py          合并单文件固件
│   └── platformio.ini
├── shared/rc_proto.h         两端共用协议定义（必须同版本）
├── docs/                     界面预览、协议说明
└── tools/render_dashboard.py 预览图渲染脚本
```

## 📜 许可

本项目代码 MIT，见 [LICENSE](LICENSE)。`firmware/lib/M5_RoverC` 为 M5Stack 官方库，遵循其原始 MIT 许可。

协议细节见 [docs/protocol.md](docs/protocol.md)，版本变更见 [CHANGELOG.md](CHANGELOG.md)。

## 📦 下载

固件请从 [Releases](https://github.com/sipjjeo/RoverC-ESPNow-Remote/releases) 页面下载 `.bin`，或自行用 PlatformIO 编译。

| 附件 | 目标设备 | 烧录地址 |
| --- | --- | --- |
| `RoverC_Master_merged.bin` | M5StickC Plus2 主控 | `0x0` |
| `RoverC_Remote_merged.bin` | M5Stack Cardputer ADV 遥控器 | `0x0` |

两个 bin 都是 bootloader + partitions + app 的合并镜像，M5Burner 或 `esptool` 直接烧到 `0x0` 即可。