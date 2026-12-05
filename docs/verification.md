# 实机验证记录 — StickS3 遥控端

- 日期：2026-12-05
- 固件：`remote-sticks3` @ v3.1（`[remote] RoverC Remote v3.1 (StickS3, ch pairing)`）
- 主机：Windows 11 + PlatformIO Core（`espressif32@6.12.0`、M5Unified 0.3.1、M5GFX 0.3.1）
- 端口：COM11（`VID_303A&PID_1001`，ESP32-S3 USB-Serial-JTAG）
- 设备 MAC：`1C:E4:CB:63:9D:B8`
- 对端：主控 StickC Plus2，MAC `00:4B:12:C3:C7:54`

## 一、先卡住的地方：刷完完全没输出

烧录本身是成功的（`Writing at 0x… (100%)`、`Hash of data verified`），但读串口始终 0 字节。逐层排查：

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

## 二、为什么软件复位救不回来

| 尝试 | 结果 |
| --- | --- |
| `esptool --after hard_reset` | 输出 `Hard resetting via RTS pin...`，实际无效——USB-JTAG 没有物理 RTS |
| `esptool --after soft_reset` | `Soft resetting is currently only supported on ESP8266` |
| DTR/RTS 四种组合（复位后释放） | 四种全部回到 `boot:0x0 DOWNLOAD` |

**唯一有效解：物理断电**。StickS3 带 250mAh 电池，拔 USB 只是换供电，芯片不会重启——必须用电源键彻底关机再开机。断电后启动头变成：

```
rst:0x15 (USB_UART_CHIP_RESET), boot:0x8 (SPI_FAST_FLASH_BOOT)
```

`boot:0x8` 即 `SPI_FAST_FLASH_BOOT`，应用起来了。

## 三、验证结果

启动日志：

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

## 四、复现步骤

```powershell
# 1. 编译并烧录
cd RoverC-ESPNow-Remote\remote-sticks3
pio run -t upload --upload-port COM11

# 2. 必须断电重启（电源键关机再开，或拔 USB 后用电源键开）
#    直到串口出现 boot:0x8 (SPI_FAST_FLASH_BOOT)

# 3. 读日志：dtr=False, rts=False，别去翻转控制线
```

读串口用 pyserial 时只设 `dtr=False, rts=False`，任何翻转都会把芯片推回下载模式：

```python
import serial
p = serial.Serial("COM11", 115200, timeout=0.2)
p.dtr = False; p.rts = False
print(p.read(4096).decode("utf-8", "replace"))
```