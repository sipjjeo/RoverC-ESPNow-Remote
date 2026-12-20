# 实机验证记录 — 全机型（v3.3.x）

> 最后更新：2026-12-20 · 覆盖 v3.3.0 ~ v3.3.3 的全部实机测试
> 硬件：M5StickC Plus2（主控）+ RoverC Pro（K036-B，SG92R 夹爪）+ 三支遥控端

## 零、先看这个：flash 模式不对 = 一切白搭

**这是本次排查花时间最多、也最值钱的一条经验。**

ESP32-S3 刷完固件后每 1.2 秒看门狗复位、串口一行应用输出都没有，
**十有八九不是固件问题，是 `--flash_mode` 没给对**。

### 症状

```
rst:0x7 (TG0WDT_SYS_RST), boot:0xb (SPI_FAST_FLASH_BOOT)
Saved PC:0x400454d5
SPIWP:0xee
mode:QIO, clock div:1
load:0x3fce3808,len:0x4bc
ets_loader.c 78        ← 卡在这里, 应用没跑起来
```

ROM 按 bootloader 头里声明的 `spi_mode` 去读 flash，读不通就一直复位。
关键特征是 **`ets_loader.c 78` + `mode:QIO`** 同时出现。

### 解法：模式要跟 flash 厂商匹配

| flash 厂商 | `flash_id` 的 Manufacturer | 正确 `--flash_mode` |
| --- | --- | --- |
| **XMC** | `20` | **`dio`** |
| **GD** | `c8` | **`dout`** |

```bash
# 查自己板子的 flash 厂商
esptool.py --chip esp32s3 --port COM8 flash_id
# Manufacturer: 20  → dio
# Manufacturer: c8  → dout
```

实测记录：

| 设备 | MAC | 厂商 | 试过的模式 | 成功 |
| --- | --- | --- | --- | --- |
| Cardputer ADV | `b8:1f:3f:6f:34:70` | XMC | QIO ❌ / DIO ❌ | **dio ✅** |
| Cardputer v1.1 | `b0:81:84:96:e6:34` | GD | QIO ❌ / DIO ❌ / QOUT ❌ | **dout ✅** |
| StickS3 | `1c:e4:cb:63:9d:b8` | XMC | — | **dio ✅** |
| StickC Plus2（主控，ESP32） | `00:4b:12:c3:c7:54` | — | — | **dio ✅** |

> ⚠️ 这条曾让我误判成「板子硬件坏了」—— 空芯片实验、DIO 头手改、USB 设备禁用启用… 全是弯路。
> 以后遇到周期性 `TG0WDT` 复位，**第一件事先换 `--flash_mode` 试 dio/dout/qout**。

### esptool 的两个坑

- `merge_bin --flash_mode dio` **不会**改写已有 bootloader 的 `spi_mode` 字节（只对从零构建的镜像生效）
- `write_flash --flash_mode dio` 也不改 `0x0` 处的 bootloader 头（该参数只作用于 app 段）
- 所以**烧录时一定要显式带 `--flash_mode`**，别指望镜像自带

## 一、主控验证（StickC Plus2 + RoverC Pro）

设备：COM9 = CH9102，ESP32-PICO-V3-02，MAC `00:4B:12:C3:C7:54`

### 1.1 烧录

```bash
esptool.py --chip esp32 --port COM9 --baud 921600 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB 0x0 RoverC_Master_merged.bin
# Wrote 1061232 bytes ... Hash of data verified.
```

### 1.2 启动正常

- 0 复位，心跳持续（`hz=32868` 主循环频率）
- 心跳带 v3.3.2 新字段：`grip=-1, gripok=0, tap=0, taps=0`

### 1.3 夹爪实测（核心）

通过串口命令直接驱动舵机：

| 命令 | 实测结果 | 判定 |
| --- | --- | --- |
| 基线 | `grip=-1, gripok=0` | 未写过舵机 |
| `G,close` | `grip=42, gripok=1` →（v3.3.2）`grip=85`，日志 `[GRIP] servo -> 85 deg (done)` | ✅ 渐进闭合到 85° |
| `G,open` | `grip=2` →（v3.3.2）`grip=0` | ✅ 张开到 0° |
| `G,200` | `grip=45` →（v3.3.2）`grip=90` | ✅ 限幅 90°，防烧舵机 |

**v3.3.2 之前合不上的根因**：官方 `Servo_angle(ch, degree)` 实际实现是
`Send_iic((ch-1)|0x10, min(90, max(0, degree)))`，角度模式范围 **0–90°**，
官方示例 `Servo_angle(1,90)` 就是夹紧、`Servo_angle(1,0)` 就是张开。
早期版本把**脉宽模式**的 500–1000 µs 误当成角度限幅，限到 0–45°、夹紧只给 42°，
只有一半行程，所以"开得了、合不上"。

### 1.4 IMU 敲击自动抓取（可选功能）

| 命令 | 实测输出 |
| --- | --- |
| `TAP,on` | `[TAP] auto mode ON (thresh=0.65g)`，心跳 `tap=1` |
| `TAP,65` | `[TAP] threshold=0.65g (saved)`（存 NVS） |
| `TAP,off` | `[TAP] auto mode OFF` |

> ⚠️ **IMU 只能感知敲击，感知不到物体是否还在爪子里**。所以实现的是 toggle
> （敲一下夹紧、再敲一下张开），不是"物体移开自动松开"——后者需要外接红外反射/ToF 传感器。
> 主控与遥控端无关，**任何遥控端都能用这个功能**。

## 二、Cardputer ADV 遥控端验证

设备：COM8，ESP32-S3 (QFN56)，MAC `b8:1f:3f:6f:34:70`，flash = XMC

### 2.1 烧录（dio）

```
Hash of data verified.
→ 0 复位 / 12 秒 12 个心跳 / mode:DIO
```

启动日志：

```
[remote] RoverC Remote v3.3.2 (Cardputer ADV, ch pairing + gripper)
[remote] IMU=BMI270 OK
[remote] saved ch=1
[remote] ESP-NOW ready mac=B8:1F:3F:6F:34:70
[KEY] mask=0x00 n=0 chars=          ← 键盘扫描工作正常, 无 TCA8418 初始化报错
```

### 2.2 自动配对成功

```
S,ch=1,state=linked,imu=1,x=0,y=0,z=0,lim=70,estop=0,link=1,lq=80,tx=49,pair=1,peer=1,grip=85,gripok=1
```

`imu=1`（BMI270 正常）、`gripok=1`（舵机在线）、`pair=1 peer=1`（单播 peer 已注册）。

### 2.3 Z 键夹爪（实机按键）

```
[GRIP] key Z -> CLOSE (cur=0)      ← 第一次按：夹紧
[GRIP] key Z -> OPEN  (cur=85)     ← 第二次按：张开
```

toggle 判断用**主控回传的实际角度**（0° → 夹紧，85° → 张开）。
这正是 v3.3.1 修的 bug —— 旧代码用本地 `gripCmd` 判断，而它发完一帧就被清成 HOLD，
导致永远只能发 CLOSE、永远无法张开。

### 2.4 键盘逐项验证（v3.1 时）

| 项目 | 结论 | 判据 |
| --- | --- | --- |
| 键盘矩阵 | 通过 | `[KEY] mask` 随 WASDQE 变化，无 TCA8418 报错 |
| 单次动作键 | 通过 | Z / X / G / P / T / R 均走边沿检测 |
| 仪表盘渲染 | 通过 | 240×135 sprite 正常，GRIP 面板显示钳口+角度+OPEN/HOLD |

## 三、Cardputer v1.1 遥控端验证（新增机型）

设备：COM3，ESP32-S3 (QFN56)，MAC `b0:81:84:96:e6:34`，flash = **GD**

### 3.1 为什么需要专用固件

| | Cardputer ADV | Cardputer v1.1 |
| --- | --- | --- |
| SoC / Flash / 屏幕 | ESP32-S3FN8 / 8MB / 240×135 | **完全相同** |
| 键盘 | TCA8418（I²C 0x34） | **74HC138（PIO 矩阵）** |
| IMU | BMI270 | **无** |

M5Unified 按板型自动选键盘驱动，所以 **WASD/QE/Z 两版通用**；但体感功能在 v1.1 上没有硬件支撑。
v3.3.3 加了 `env:cardputer-v11`（`extends` adv + `-DROVERC_NO_IMU`），
关掉体感逻辑，T 键在无 IMU 时给低音提示，dashboard 恒键盘模式。

### 3.2 烧录（dout — GD flash 必须用这个）

```
--flash_mode dout → Hash of data verified
→ 12 秒 0 复位 / 12 个心跳
```

### 3.3 自动配对成功

```
S,ch=5,state=linked,imu=0,x=0,y=0,z=0,lim=70,estop=0,link=1,lq=100,tx=50,pair=1,peer=1,grip=85,gripok=1
```

`imu=0` —— 正确识别为无 IMU 版本，v1.1 专用固件的降级逻辑生效。

## 四、StickS3 遥控端验证

设备：COM11，ESP32-S3-PICO-1 (LGA56)，MAC `1c:e4:cb:63:9d:b8`，flash = XMC

### 4.1 烧录（dio，一次成功）

```
RoverC_Remote_StickS3_merged.bin (1,019,568 B) → Hash of data verified
→ 0 复位 / 40 秒 40 个心跳稳定
```

运行状态：

```
S,ch=6,state=scan,imu=1,x=0,y=0,z=0,lim=70,estop=0,link=0,lq=0,tx=42,pair=0,peer=0,bat=100,chg=1
```

`imu=1`（BMI270 正常）、`bat=100 chg=1`（StickS3 特有字段）。

### 4.2 未配对（主控不在场）

40 秒扫 13 信道多轮仍 `state=scan`。主控 CH9102 (COM9) 当时已从 USB 断开，
需主控开机运行 v3.3.2 固件才能配上。

### 4.3 ESP32-S3 刷完要断电重启

USB-Serial-JTAG 上 `esptool` 的复位不生效，芯片会停在 `boot:0x0 (DOWNLOAD(USB/UART0))` + `waiting for download`。
`--after hard_reset`、四种 DTR/RTS 组合、`--after soft_reset`（S3 不支持）全试过都回不来，
**只有真正断电重启**（电源键关机再开）才行。之后会看到 `boot:0x8 (SPI_FAST_FLASH_BOOT)`。

> ⚠️ 但注意：**读串口这个动作本身会把芯片复位**（`rst:0x15 USB_UART_CHIP_RESET`）。
> 验证时应该"静置后看屏幕"，而不是一直开着串口读。

### 4.4 早期逐项验证（StickS3 v3.1，2026-12-05）

- 日期：2026-12-05 · 固件 `remote-sticks3` @ v3.1
- 主机：Windows 11 + PlatformIO Core（`espressif32@6.12.0`、M5Unified 0.3.1、M5GFX 0.3.1）
- 端口：COM11（`VID_303A&PID_1001`，ESP32-S3 USB-Serial-JTAG）

| 项目 | 结论 | 判据 |
| --- | --- | --- |
| 板型识别 | 通过 | `board=26` = `board_M5StickS3`，屏幕 `135x240` |
| IMU BMI270 | 通过 | `IMU=BMI270 OK`；倾斜时 `x=100,y=70,z=21`，松手回 0 |
| NVS 记忆信道 | 通过 | `saved ch=2`，开机直接在 ch=2 试听 |
| 信道配对 | 通过 | `[PAIR] locked ch=2 via beacon`；另有一次 `via tele` |
| 单播 peer | 通过 | `[LINK] peer … added, cmd -> unicast`，之后 `peer=1` |
| 链路质量 | 通过 | `link=1`、`lq=100`（偶见 80），`state=try→linked` 正常 |
| KEY1 急停 | 通过 | 日志连续三次 `[KEY] estop=0` / `[KEY] estop=1` 交替，急停时 `x/y/z` 立即归 0 |
| 电池与充电 | 通过 | `bat=71~100`、`chg` 随插拔在 0/1 之间跳变 |
| 发包速率 | 待优化 | `tx=38~40Hz`，协议目标 50Hz |
| KEY2 | 待复测 | 全程无 `[KEY] limit=` / `[KEY] calibrate` 事件 |
| 屏幕观感 | 待确认 | 预览是用同一套坐标渲染的，实机肉眼未逐项核对 |
| 续航 | 未测 | 250mAh，估算 1.5~2h |

启动日志（v3.1）：

```
[remote] RoverC Remote v3.1 (StickS3, ch pairing)
[remote] board=26  size=135x240
[remote] IMU=BMI270 OK
[remote] saved ch=2
[remote] ESP-NOW ready mac=1C:E4:CB:63:9D:B8
[LINK] peer 00:4B:12:C3:C7:54 added, cmd -> unicast
[PAIR] locked ch=2 via beacon, master=00:4B:12:C3:C7:54
```

心跳（1Hz）：

```
S,ch=2,state=linked,imu=1,x=0,y=0,z=0,lim=70,estop=0,link=1,lq=100,tx=40,pair=1,peer=1,bat=77,chg=1
```

### 4.5 早期排查记录：刷完完全没输出

烧录本身成功（`Writing at 0x… (100%)`、`Hash of data verified`），但读串口始终 0 字节。逐层排查：

| 步骤 | 结果 |
| --- | --- |
| 原固件读 12s | 0 字节 |
| `dtr=True` 单独置位读 14s | 0 字节 |
| 探测固件（分阶段打印 + 屏幕 "PROBE OK"） | 0 字节 |
| 裸固件（不引任何库，只打印 `[BARE] hello`） | 0 字节 |
| 读 flash 启动头 | `magic=E9` / `DIO` / 8MB / 80MHz，镜像正常 |
| `esptool chip_id` | 能正常读到 MAC，说明 USB-JTAG 通路是好的 |
| 显式翻转 DTR | 终于读到 ROM：`boot:0x0 (DOWNLOAD(USB/UART0))`、`waiting for download` |

结论：**芯片一直停在下载模式，用户程序从头到尾没执行过**。之前的所有"静默"都不是固件问题。

| 复位尝试 | 结果 |
| --- | --- |
| `esptool --after hard_reset` | 输出 `Hard resetting via RTS pin...`，实际无效——USB-JTAG 没有物理 RTS |
| `esptool --after soft_reset` | `Soft resetting is currently only supported on ESP8266` |
| DTR/RTS 四种组合（复位后释放） | 四种全部回到 `boot:0x0 DOWNLOAD` |

**唯一有效解：物理断电**。StickS3 带 250mAh 电池，拔 USB 只是换供电，芯片不会重启——必须用电源键彻底关机再开机。断电后启动头变成：

```
rst:0x15 (USB_UART_CHIP_RESET), boot:0x8 (SPI_FAST_FLASH_BOOT)
```

`boot:0x8` 即 `SPI_FAST_FLASH_BOOT`，应用起来了。

## 五、已知未验证 / 未解决

| 项 | 状态 |
| --- | --- |
| **四轮实际行走** | ⚠️ 链路层已通、夹爪已通，**电机地面动作仍未做地面验证** |
| **IMU 敲击自动抓取实机触发** | 命令链路已验证（`TAP,on` 生效），**敲击触发本身未实测** |
| StickS3 `tx≈38~40Hz` | 未达协议 50Hz 目标，原因待查 |
| StickS3 KEY2 事件 | 短按换挡 / 长按校准，实机日志中未复现 |
| Cardputer v1.1 的体感 | 硬件无 IMU，永久不可用（已优雅降级） |
| TCA8418 幽灵事件 | 同一坐标重复上报，后续考虑加两帧稳定去抖 |

## 六、复现步骤速查

```bash
# 0) 先查 flash 厂商，决定 --flash_mode
esptool.py --chip esp32s3 --port <COM> flash_id
#   Manufacturer: 20 (XMC) → dio
#   Manufacturer: c8 (GD)  → dout

# 1) 烧录（主控）
esptool.py --chip esp32 --port <COM> --baud 921600 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB 0x0 RoverC_Master_merged.bin

# 2) 烧录（ESP32-S3 遥控端，XMC 用 dio / GD 用 dout）
esptool.py --chip esp32s3 --port <COM> --baud 921600 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB 0x0 RoverC_Remote_CardputerADV_merged.bin

# 3) 读串口（务必 dtr=False, rts=False；ESP32-S3 最好断电重启后再读）
python -c "
import serial,time,sys
p=serial.Serial('COM8',115200,timeout=0.3); p.dtr=False; p.rts=False
time.sleep(2); p.reset_input_buffer()
t0=time.time()
while time.time()-t0<8:
    d=p.read(4096)
    if d: sys.stdout.write(d.decode('utf-8','replace'))
"
```

## 七、串口调试命令速查（主控）

| 命令 | 作用 |
| --- | --- |
| `V,x,y,z` | 直接下发速度 |
| `S` | 立即停车 |
| `X` | 急停锁切换 |
| `L,<n>` | 设限速 10–100 |
| `G,open` / `G,close` / `G,<角度>` | 夹爪 张开 / 夹紧 / 细调角度 |
| `TAP,on` / `TAP,off` / `TAP,65` | 敲击自动抓取 开关 / 阈值(×100, 范围 20–200) |
| `P` | 强制重新配对 |
