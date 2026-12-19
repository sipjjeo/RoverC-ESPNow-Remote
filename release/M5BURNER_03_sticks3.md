# 📤 M5Burner 发布资料 ③ — 遥控端 B (M5Stack StickS3)

> 版本 v3.3.2 · 复制本文件里的内容，按表单顺序填。固件文件在同目录 `release/`。

---

## 表单填写

| 表单字段 | 填写内容 |
| --- | --- |
| **固件名称** | `RoverC Remote (StickS3) v3.3.2` |
| **固件类型** | `工具` |
| **适配设备** | `StickS3` |
| **固件描述** | 见下方「固件描述」 |
| **版本号** | `3.3.2` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` |
| **版本说明** | 见下方「版本说明」 |
| **封面图** | `release/m5burner_cover_sticks3.png` (800×600) |
| **固件文件** | `release/RoverC_Remote_StickS3_merged.bin` (1,019,568 B) |
| **校验 SHA256** | `bcac3ab7691115b74716dcb66530a1b7f126aceb77ab465cc109f8935beb48ca` |

> **适配设备** 在下拉里搜 `StickS3`（页面显示为 "StickS3"，共 210 个固件）。
> ⚠️ 不要选 `StickC-Plus2`（那是主控）、`StickS3 Lite` 或 `StickC` 系列。

---

## 固件描述

```markdown
RoverC 麦轮小车 **遥控端固件** — M5Stack StickS3 (K150) 迷你遥控器。

通过 ESP-NOW 2.4G 直连控制 RoverC 麦轮小车。48×24×15mm 磁吸背板，单手就能操控，
不用键盘，纯靠 BMI270 体感 + 两个按键驱动四驱麦轮。

与 M5Stack Cardputer ADV 遥控端**同协议、可互换**，同一辆车上两支同时开机也能各自工作。

**功能**

- 135×240 竖屏 dashboard：信道号、链路质量 LQ、电池与充电状态、当前模式、TILT RUN 横幅、X/Y/Z 三轴双向条、四轮实际输出、限速条、姿态角与角速度
- 纯体感操控：倾角→平移，扭手腕→旋转；死区 4° / 25dps，满输出 32° / 200dps
- 上电自动进入体感模式并做一次归零校准，拿起即用，不用先按键
- 扫描 1~13 信道自动握手，锁定后写入 NVS，断链 3s 自动重扫
- 串口心跳（115200 8N1），每秒一行 `ch/state/imu/lim/link/lq/tx/peer/bat/chg` 状态
- 提示音走 ES8311 音频 DAC + AW8737 放大器

**按键（无键盘，两个键承担全部操作）**

- KEY1 短按：急停锁切换（锁定后拒绝一切运动指令）
- KEY1 长按 1.2s：强制重新配对（清空已记忆信道，从 1 重扫）
- KEY2 短按：限速档位循环 30→50→70→85→100%
- KEY2 长按 0.8s：体感归零校准（把设备平放桌面再长按）
- 摇晃设备：手势急停（只停，不解除锁定）

**体感操作**

前后倾→前后，左右倾→平移，扭手腕→原地旋转。
上电会自动校准一次，所以**开机时先平放在桌面上**；拿在手上开机请长按 KEY2 重新归零。

**烧录说明**

- 完整 flash 镜像（bootloader + 分区表 + boot_app0 + app），烧录地址 `0x0`
- 整包结构：bootloader @ `0x0` · 分区表 @ `0x8000` · boot_app0 @ `0xe000` · app @ `0x10000`
- **必须与 StickC Plus2 主控固件烧同一版本**（协议头 `ver=3`）
- ⚠️ **刷完必须断电重启**：StickS3 走 ESP32-S3 内置 USB-Serial-JTAG，`esptool` 的复位信号不生效，
  芯片会一直停在 `boot:0x0 (DOWNLOAD)` 不跑应用。用电源键关机再开机，直到串口出现
  `boot:0x8 (SPI_FAST_FLASH_BOOT)` 才算成功
- 读串口时 pyserial 只设 `dtr=False, rts=False`，任何翻转都会把芯片推回下载模式
- 刷写会清空已记忆的信道，首次开机需与主控重新配对
```

---

## 版本说明

```markdown
## v3.3.2

- 🦾 修正夹爪角度: 官方角度模式 0-90°(夹紧90/张开0), 之前限到45°导致合不上
- 🐢 渐进式慢速闭合: 每20ms走1°, 全程约1.7s, 防电流冲击+贴合加力
- 👆 新增 IMU 敲击自动抓取(可选): 碰一下机身夹紧, 再敲一下张开
## v3.3.2

- 🔧 修复 Z 键夹爪无法张开（状态判断改用回传角度 + 指令连发 400ms 抗丢包）
- 🔧 两个 ESP32-S3 遥控端 flash 模式改 DIO 兼容模式
- 🩺 遥控端心跳新增 `grip` / `gripok` 字段

## v3.3.2

- 🤖 三端固件版本号统一为 v3.3.2（主控 / Cardputer ADV 遥控端 / StickS3 遥控端）
- 📦 整包补齐 `boot_app0`（OTA 数据分区），M5Burner 烧录后 OTA 分区不再为空
- 🔧 新增 `merge_bin.py` 构建后置脚本，`pio run` 会自动产出 0x0 起始的完整整包
- 📄 文档与发布流程同步更新

## v3.2 — StickS3 遥控端（首次发布）

- 📱 新增 M5Stack StickS3 (K150) 遥控端工程，与 Cardputer ADV 同协议、可互换
- 🖥️ 针对 135×240 竖屏重排 dashboard：状态横幅 + X/Y/Z 双向条 + 四轮输出 + 链路/姿态分区
- 🎮 没有键盘，操作压到两个键：KEY1 短按急停 / 长按 1.2s 重配；KEY2 短按换挡 / 长按 0.8s 校准
- 🔋 上电自动进体感模式 + 一次归零校准，拿起即用
- 📊 心跳新增 `bat` / `chg` 字段；提示音改走 ES8311 + AW8737
- 🔍 主控固件零改动，两支遥控端共用同一套协议与配对逻辑
- ⚠️ 已知：实测发包 `tx≈38~40Hz`，低于协议的 50Hz 目标，原因待查
- ⚠️ 已知：KEY2（短按换挡 / 长按校准）在实机日志中尚未出现事件，待复测
```

---

## 📌 本机实机验证记录摘要

摘自 `docs/verification.md`（2026-12-05）：

| 项目 | 结论 | 判据 |
| --- | --- | --- |
| 板型识别 | ✅ | `board=26` = `board_M5StickS3`，屏幕 `135x240` |
| IMU BMI270 | ✅ | `IMU=BMI270 OK`；倾斜时 `x=100,y=70,z=21`，松手回 0 |
| NVS 记忆信道 | ✅ | `saved ch=2`，开机直接在 ch=2 试听 |
| 信道配对 | ✅ | `[PAIR] locked ch=2 via beacon` |
| 单播 peer | ✅ | `[LINK] peer … added, cmd -> unicast`，之后 `peer=1` |
| 链路质量 | ✅ | `link=1`、`lq=100`（偶见 80） |
| KEY1 急停 | ✅ | 日志连续三次 `[KEY] estop=0` / `estop=1` 交替，急停时 `x/y/z` 立即归 0 |
| 电池与充电 | ✅ | `bat=71~100`、`chg` 随插拔在 0/1 之间跳变 |
| 发包速率 | ⚠️ | `tx=38~40Hz`，协议目标 50Hz |
| KEY2 | ⚠️ | 全程无 `[KEY] limit=` / `calibrate` 事件，待复测 |

---

## 📦 固件信息

| 项 | 值 |
| --- | --- |
| 文件名 | `RoverC_Remote_StickS3_merged.bin` |
| 大小 | 1,019,568 B |
| SHA256 | `bcac3ab7691115b74716dcb66530a1b7f126aceb77ab465cc109f8935beb48ca` |
| 芯片 | ESP32-S3-PICO-1-N8R8 |
| 烧录地址 | `0x0`（完整整包） |
| 下载 | https://github.com/sipjjeo/RoverC-ESPNow-Remote/releases/download/v3.3.2/RoverC_Remote_StickS3_merged.bin |

M5Burner 上传时直接选这个 `.bin` 即可，不用改任何偏移。

⚠️ **本固件与 M5Burner 上的其他项目有个重要区别**：这个 `.bin` 是**完整整包**（含 bootloader），
不是 app-only。M5Burner 会把它烧到 `0x0`，所以 bootloader 不会被覆盖掉 —— 这是正确的。

如果误烧了 app-only 的 `firmware.bin`（没有 bootloader），芯片会停在 `boot:0x0 (DOWNLOAD)` 不跑应用，
而且 USB-Serial-JTAG 上 `esptool` 复位不生效，**只能断电重启**才能救回来。
