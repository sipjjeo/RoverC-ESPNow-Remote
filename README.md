# 🤖📡 RoverC ESP-NOW Remote

> 🛹 **无线遥控麦轮小车** · 无路由器 · 无蓝牙配对 · 无需电脑 · 上电即连

用一块 **M5Stack Cardputer ADV** 或 **M5Stack StickS3** 当遥控器，无线驱动插在 **M5StickC Plus2** 上的 **RoverC 麦轮小车**。

链路走 ESP-NOW 直连，不需要路由器、不需要蓝牙配对、不需要电脑；两端上电自动扫信道握手，锁频后写进 NVS，断链自动重扫。遥控端带仪表盘、按键，ADV 与 StickS3 另有 BMI270 陀螺仪体感控制。三支遥控端共用同一套协议与配对逻辑，主控固件完全不用改。

![Build](https://github.com/sipjjeo/RoverC-ESPNow-Remote/actions/workflows/build.yml/badge.svg)

> 🤖 CI badge 由 GitHub Actions 自动点亮，无需手动配置。

---

## 🏁 特性

- 🛜 **ESP-NOW 直连**：2.4G 点对点，无 AP、无握手延迟，遥控端 50Hz 下发指令
- 🦾 **Pro 版伺服夹爪**：RoverC Pro (K036-B) 的 SG92R 夹爪可无线开合，dashboard 一目了然（标准版自动忽略）
- 📡 **信道自动配对**：1~13 全扫，握手成功锁定并写入 NVS，下次开机秒连；带随机抖动，避免两端相位锁死
- 🎯 **单播 + 广播混合**：配对期广播找对方，锁定后指令走单播吃 ACK 重传，实测收包率从 ~70% 提到接近满帧
- 🛑 **安全兜底**：500ms 收不到指令主控自动停车；急停锁、限速档、遥控端摇晃手势急停
- 🎮 **双模操控**：键盘（WASD/QE）与陀螺仪体感（倾角→平移、角速度→旋转）随时切换
- 🔍 **实机可观测**：两端都有 ASCII 串口心跳，`ch/link/rx/i2c/bat` 一眼看清链路状态
- 📱 **三支遥控端可互换**：Cardputer ADV（键盘+体感）、Cardputer v1.1（键盘，无体感）或 StickS3（体感+双键），同一主控都能配

## 🔧 硬件

| 角色 | 型号 | 关键规格 |
| --- | --- | --- |
| 主控 | M5StickC Plus2 (K016-P2) | ESP32-PICO-V3-02 / 8MB Flash / 200mAh |
| 底盘 | M5Stack RoverC (K036) | 4×N20 麦轮 / I2C 0x38 / SCL=G26 SDA=G0 |
| 底盘（Pro） | M5Stack RoverC **Pro** (K036-B) | 同上 + **SG92R 伺服夹爪** + 2× 舵机拓展口 + 16340 可换电池 |
| 遥控 A | M5Stack Cardputer **ADV** | ESP32-S3FN8 / 240×135 / TCA8418 键盘 / BMI270 |
| 遥控 B | M5Stack Cardputer **v1.1** | ESP32-S3FN8 / 240×135 / 74HC138 键盘 / **无 IMU** |
| 遥控 C | M5Stack StickS3 (K150) | ESP32-S3-PICO-1-N8R8 / 135×240 / BMI270 / IR / 250mAh |

### 🦾 RoverC Pro 的伺服夹爪

**标准版 RoverC 没有夹爪，Pro 版（K036-B）才有。** 固件对两者通用：
标准版写舵机寄存器没人应答，不会有任何副作用。

夹爪通过底座 I2C（`0x38`）的 `0x10` 寄存器控制（角度模式）：

| 项 | 值 |
| --- | --- |
| 舵机型号 | SG92R（PWM 50 Hz） |
| 角度模式范围 | **0–90°**（官方 `Servo_angle(ch,degree)` 限幅） |
| 张开 | 0°（官方示例 `Servo_angle(1,0)`） |
| 夹紧 | 85°（官方 90°，留 5° 余量不顶死） |
| 闭合速度 | 渐进式：每 20ms 走 1°，全程约 1.7 秒 |
| 协议 | `gripper` 三态：保持 / 张开 / 夹紧 |

> 📌 v3.3.2 修正：早期版本误把**脉宽模式**的 500–1000µs 当成角度限幅，限到 0–45°、夹紧只给 42°，
> 导致"开 OK 但合不上"。官方 `Servo_angle(1,90)` 就是夹紧，角度模式确为 0–90°。

主控在夹爪运动期间会把轮速压到 30%（700mAh 电池同时供 4 电机 + 舵机，满载叠加容易欠压）；
急停只停电机、**不动夹爪**，夹持的物品不会掉。

#### 👆 敲击自动抓取（可选）

主控 MPU6886 检测"碰一下机身"的加速度尖峰，自动开合夹爪——放东西进爪子时顺手敲一下机身即可夹紧，
再敲一下张开。用串口开启：`TAP,on`（阈值可调 `TAP,65` = 0.65g，范围 0.20–2.00g），设置存 NVS。

> ⚠️ IMU 只能感知敲击，**感知不到物体是否还在爪子里**，所以是 toggle（敲一下夹紧、再敲一下张开），
> 不是"物体移开自动松开"。后者需要外接红外反射/ToF 传感器。

### 📱 三支遥控端怎么选

| | Cardputer ADV | Cardputer v1.1 | StickS3 |
| --- | --- | --- | --- |
| 操作方式 | 键盘（WASD/QE）+ 体感 | 键盘（WASD/QE），**无体感** | 纯体感 + 两个按键 |
| 体积 | 大，需双手 | 大，需双手 | 48×24×15mm，单手，磁吸背板 |
| 屏幕 | 240×135 横屏 | 240×135 横屏 | 135×240 竖屏 |
| 键盘驱动 | TCA8418（I²C） | 74HC138（PIO 矩阵） | — |
| 适合 | 桌面调试、精细走位 | 有 ADV 但想省钱的键盘方案 | 随手拿起来就跑 |
| 固件 | `...CardputerADV_merged.bin` | `...CardputerV11_merged.bin` | `...StickS3_merged.bin` |

三者协议一致、可以互换；同一辆车上谁先握手谁连上，另一个会自动转入扫描等下一轮。详见 [docs/sticks3.md](docs/sticks3.md)。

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
pio run                 # 顺带产出 RoverC_Master_merged.bin（M5Burner 单文件）

# 遥控端 A：Cardputer ADV
cd ../remote-cardputer
pio run
pio run -t upload

# 遥控端 B：StickS3
cd ../remote-sticks3
pio run
pio run -t upload
```

依赖库由 `lib_deps` 自动拉取（`M5Unified`、`M5Cardputer`），`M5_RoverC` 已随仓库附带在 `firmware/lib/` 下，无需联网找库。

烧完之后两端各自上电即可，不用按任何键：主控先试听上次的信道，遥控端同时扫描，通常 1~3 秒内锁频，蜂鸣两短声表示配对成功。

### 📦 编译产物在哪

每个工程各自产出在 `.pio/build/<env>/` 下，源码改动后重新 `pio run` 就会刷新：

| 目标 | 源码 | 整包产物（烧 `0x0`） |
| --- | --- | --- |
| 主控 StickC Plus2 | `firmware/src/main.cpp` | `firmware/RoverC_Master_merged.bin` |
| 遥控 A Cardputer ADV | `remote-cardputer/src/main.cpp` | `remote-cardputer/RoverC_Remote_CardputerADV_merged.bin` |
| 遥控 A' Cardputer v1.1 | 同上（`-DROVERC_NO_IMU`） | `remote-cardputer/RoverC_Remote_CardputerV11_merged.bin` |
| 遥控 B StickS3 | `remote-sticks3/src/main.cpp` | `remote-sticks3/RoverC_Remote_StickS3_merged.bin` |

三个整包都是 `pio run` 后由各工程的 `merge_bin.py` 自动合并出的（bootloader + partitions + boot_app0 + app），
M5Burner 或 `esptool` 直接烧到 `0x0`。中间产物在 `.pio/build/<env>/` 下。

`.pio/` 和 `*.bin` 都在 `.gitignore` 里，仓库只放源码——固件要么本地编，要么从 Release 下。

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
| **`Z`** | **夹爪 张开 / 夹紧 切换**（RoverC Pro） |
| 摇晃设备 | 手势急停 |

主控：`BtnA` 短按切限速、长按 1.2s 重配；`BtnB` 急停。
串口调试：`G,open` / `G,close` / `G,<角度>` 开合夹爪；`TAP,on` / `TAP,off` / `TAP,65` 开关敲击自动抓取。

**StickS3 端**（没有键盘，操作压到两个键）：

| 操作 | 功能 |
| --- | --- |
| KEY1 短按 | 急停锁切换 |
| KEY1 长按 1.2s | 强制重新配对 |
| KEY2 短按 | 限速档位循环 |
| KEY2 长按 0.8s | 体感归零校准（平放） |
| 摇晃设备 | 手势急停 |

## 🖥️ 界面

| Cardputer — Dashboard | Cardputer — 配对中 |
| --- | --- |
| ![dashboard](docs/dashboard_preview.png) | ![pairing](docs/pairing_preview.png) |

| StickS3 — Dashboard |
| --- |
| ![sticks3](docs/sticks3_dashboard.png) |

预览图由 `tools/render_dashboard.py`（Cardputer）和 `tools/render_sticks3.py`（StickS3）按固件里的坐标渲染，改 UI 后可重新生成。

## 🩺 串口调试

两端 115200 8N1，每秒一行 ASCII 心跳：

```
# 主控
S,ch=6,gch=6,link=1,i2c=1,bat=99,mv=4098,x=0,y=0,z=0,lim=70,estop=0,grip=42,gripok=1,rx=49,hz=42000,err=0,pair=1,saved=6

# 遥控端 Cardputer ADV
S,ch=6,state=linked,imu=1,x=0,y=0,z=0,lim=70,estop=0,link=1,lq=100,tx=50,pair=1,peer=1

# 遥控端 StickS3（多 bat / chg 两个字段）
S,ch=2,state=linked,imu=1,x=0,y=0,z=0,lim=70,estop=0,link=1,lq=100,tx=40,pair=1,peer=1,bat=77,chg=1
```

> 主控心跳里的 `grip` 是夹爪当前角度（-1 = 还没写过舵机），`gripok` 表示舵机写入是否成功。

读串口有一个坑：打开后必须 `dtr=False, rts=False` 并等 ≥1.2s 再读，翻转 DTR/RTS 会把芯片留在 ROM 下载模式。

## ⚠️ 已知坑（都是踩过的）

- **StickC Plus2 的 G0 与麦克风 CLK 复用**，不关 `internal_mic` 会跟 RoverC 的 SDA 打架
- **Plus2 没有 AXP192**，必须把 `HOLD`(G4) 拉高才能保持供电
- **M5Unified 的内部 I2C 用 `Wire1`(21/22)，HAT 用 `Wire`(0/26)**，两者不冲突，别混用
- **Cardputer ADV 的 `rotation 0` 本身就是 240×135 横屏**，写成 1 会得到 135×240 并把 sprite 挤到角落
- **`keysState()` 只返回缓冲区**，单次动作键必须 `isKeyPressed()` 做边沿检测
- **ESP-NOW 默认开 modem sleep**，两端都要 `esp_wifi_set_ps(WIFI_PS_NONE)`
- **broadcast peer 的 `channel` 必须填 0**，否则切信道后发不出去
- **官方 `M5_RoverC::setServoPulse()` 有 bug**：声明写 `uint16_t` 却只传 `length=1`，而且是小端，与协议要求的大端（`0x20`=高字节、`0x21`=低字节）相反。**用角度模式（`setServoAngle`）绕开它**
- **夹爪角度模式是 0–90°**（不是 0–45°）：早期把脉宽模式的 500–1000µs 误当角度，限到 42° 导致合不上；官方 `Servo_angle(1,90)` 就是夹紧
- **夹爪 I2C 写不能放 ESP-NOW 回调**：回调跑在高优先级 WiFi 任务里，必须放主循环
- **IMU 敲击检测感知不到物体离开**：只做 toggle（敲一下夹紧、再敲一下张开），真正"物体移开自动松开"要外接传感器
- **flash 模式不对 = 每 1.2 秒看门狗复位**：刷完 ROM 停在 `ets_loader.c 78`、`mode:QIO`、
  `rst:0x7 (TG0WDT_SYS_RST)` 循环 —— ROM 按 bootloader 头声明的模式读 flash，读不通就一直复位。
  这是**烧录参数问题不是固件问题**：`--flash_mode` 要跟 flash 厂商匹配（GD 厂商用 `dout`，
  XMC 用 `dio`）。用 `flash_id` 看 Manufacturer 确认。详见上面「烧录」章节
- **ESP32-S3 的 USB-JTAG 上 `esptool` 复位不生效**：刷完 StickS3 串口一行都没有，读出来是 `boot:0x0 (DOWNLOAD(USB/UART0))` + `waiting for download`——芯片压根没离开下载模式。`--after hard_reset`、四种 DTR/RTS 组合、`--after soft_reset`（S3 不支持）全试过都回不来，**只有真正断电重启**才行。之后会看到 `boot:0x8 (SPI_FAST_FLASH_BOOT)`，一切正常

## 📊 项目状态

**已实机验证**（详见 [docs/verification.md](docs/verification.md)）

- ✅ **主控**：夹爪 `G,close`→85°、`G,open`→0°、`G,200`→限幅 90°、渐进闭合 1.7 秒、`TAP,on/off` 敲击模式开关
- ✅ **Cardputer ADV**：`IMU=BMI270 OK`、自动配对（`link=1 peer=1`）、**Z 键夹爪实测**（CLOSE↔OPEN）
- ✅ **Cardputer v1.1**：自动配对、`imu=0` 正确降级（无体感）、GD flash 用 `--flash_mode dout` 正常启动
- ✅ **StickS3**：`board=26`、`135x240`、`BMI270 OK`、ch=2 配对、单播 peer、KEY1 急停
- ✅ 主控 I2C 0x38 在线、电池读数正常

**未验证 / 已知问题**

- ⚠️ **四轮实际行走尚未做地面验证**（链路层与夹爪均已通，电机动作待测）
- ⚠️ IMU 敲击自动抓取的**触发动作本身未实测**（命令链路已通）
- 已知：StickS3 端 `tx≈38~40Hz`，未达到 50Hz 目标；StickS3 的 KEY2 尚未在日志中复现
- 已知：TCA8418 偶发单键幽灵事件（同一坐标重复上报），后续考虑加两帧稳定去抖
- 已知：Cardputer v1.1 无 IMU，体感功能永久不可用（已优雅降级为纯键盘）

## 📂 目录结构

```
.
├── firmware/                 主控（StickC Plus2）
│   ├── src/main.cpp
│   ├── lib/M5_RoverC/        官方库（MIT，vendored）
│   ├── merge_bin.py          合并单文件固件
│   └── platformio.ini
├── remote-cardputer/         遥控端 A（Cardputer ADV，键盘 + 体感）
│   ├── src/main.cpp
│   ├── merge_bin.py          合并单文件整包
│   └── platformio.ini
├── remote-sticks3/           遥控端 B（StickS3，体感 + 双键）
│   ├── src/main.cpp
│   ├── merge_bin.py          合并单文件整包
│   └── platformio.ini
├── shared/rc_proto.h         三端共用协议定义（必须同版本）
├── docs/
│   ├── protocol.md           帧布局 / 校验 / 配对时序
│   ├── sticks3.md            StickS3 特性盘点、操作映射、烧录避坑
│   ├── verification.md       实机验证记录（日期 / 环境 / 证据）
│   └── github-upload.md      上传 GitHub 的步骤与 Release 文案
├── .github/workflows/        build.yml（PR 编译）、release.yml（打 tag 出固件）
└── tools/                    预览图渲染脚本
```

## 📜 许可

本项目代码 MIT，见 [LICENSE](LICENSE)。`firmware/lib/M5_RoverC` 为 M5Stack 官方库，遵循其原始 MIT 许可。

协议细节见 [docs/protocol.md](docs/protocol.md)，版本变更见 [CHANGELOG.md](CHANGELOG.md)。

## 📥 下载

固件请从 [Releases](https://github.com/sipjjeo/RoverC-ESPNow-Remote/releases) 页面下载，或自行用 PlatformIO 编译。

| 附件 | 目标设备 | 烧录地址 |
| --- | --- | --- |
| `RoverC_Master_merged.bin` | M5StickC Plus2 主控 | `0x0` |
| `RoverC_Remote_CardputerADV_merged.bin` | M5Stack Cardputer **ADV** 遥控端 | `0x0` |
| `RoverC_Remote_CardputerV11_merged.bin` | M5Stack Cardputer **v1.1** 遥控端（无体感） | `0x0` |
| `RoverC_Remote_StickS3_merged.bin` | M5Stack StickS3 遥控端 | `0x0` |

四个 bin 都是 bootloader + partitions + boot_app0 + app 的完整整包，M5Burner 或 `esptool` 直接烧到 `0x0` 即可。

> ⚠️ StickS3 刷完必须**断电重启**（电源键关机再开），芯片才会离开下载模式跑起来。详见 [docs/sticks3.md](docs/sticks3.md)。

### 🔌 esptool 烧录时一定要带对 `--flash_mode`

不同批次的 flash 芯片（XMC / GD）支持的读写模式不一样，**模式不对会一直看门狗复位**：

```bash
# ESP32 主控 (StickC Plus2)
esptool.py --chip esp32   --port COM9 write_flash --flash_mode dio  --flash_freq 80m --flash_size 8MB 0x0 RoverC_Master_merged.bin

# ESP32-S3 遥控端 — 多数板子 DIO 即可
esptool.py --chip esp32s3 --port COM8 write_flash --flash_mode dio  --flash_freq 80m --flash_size 8MB 0x0 RoverC_Remote_CardputerADV_merged.bin

# 但 GD 厂商 flash 的板子(如 Cardputer v1.1, MAC b0:81:84:...) 必须用 DOUT
esptool.py --chip esp32s3 --port COM3 write_flash --flash_mode dout --flash_freq 80m --flash_size 8MB 0x0 RoverC_Remote_CardputerV11_merged.bin
```

> 🚨 **症状对照**：刷完每 1.2 秒一次 `rst:0x7 (TG0WDT_SYS_RST)`、ROM 停在 `ets_loader.c 78`、
> `mode:QIO` —— 就是 flash 模式不对。换 `--flash_mode dout` 或 `dio` 即可，**不用怀疑固件**。
> 用 `esptool.py --chip esp32s3 --port <COM> flash_id` 看 flash 厂商（`Manufacturer: c8` = GD，
> `20` = XMC）来判断。