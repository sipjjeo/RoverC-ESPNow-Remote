# 📤 M5Burner 发布资料 — ④ 遥控端 C (StickS3)

> 版本 v3.3.4 · 复制本文件里的内容，按表单顺序填。固件文件在同目录 `release/`。

---

## 表单填写

| 表单字段 | 填写内容 |
| --- | --- |
| **固件名称** | `RoverC Remote (StickS3) v3.3.4` |
| **固件类型** | `工具` |
| **适配设备** | `StickS3` |
| **固件描述** | 见下方「固件描述」 |
| **版本号** | `3.3.4` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` |
| **版本说明** | 见下方「版本说明」 |
| **封面图** | `release/m5burner_cover_sticks3.png` (800×600) |
| **固件文件** | `release/RoverC_Remote_StickS3_merged.bin` (1,019,568 B) |
| **校验 SHA256** | `bcac3ab7691115b74716dcb66530a1b7f126aceb77ab465cc109f8935beb48ca` |
> **适配设备** 在下拉里搜 `StickS3`。
> ⚠️ 注意别选成 `StickS3 Lite`（不同型号）。
---

## 固件描述

```markdown
RoverC 麦轮小车 **遥控端固件** — M5Stack StickS3 (K150) 手持遥控器。

通过 ESP-NOW 2.4G 直连控制 RoverC 麦轮小车。48×24×15mm 单手小卡片，磁吸背板，
135×240 竖屏，纯体感操控 + 两个按键。

**功能**

- 135×240 竖屏 dashboard：信道、链路质量、双方电量、XYZ 输出、四轮输出、限速、RUN / IDLE / E-STOP
- **纯体感操控**：倾角→平移，角速度→旋转；上电自动进体感模式并归零校准
- 体感死区 4° / 25dps，满输出 32° / 200dps
- 独立配对画面：显示当前扫描信道与扫描进度
- 扫描 1~13 信道自动握手，锁定后写入 NVS，断链 3s 自动重扫
- 串口心跳（115200 8N1），每秒一行 `ch/state/imu/.../bat/chg` 状态（含电池电量与充电状态）

**按键**（只有两个）

- `KEY1` 短按 = 急停锁切换
- `KEY1` 长按 1.2s = 强制重新配对
- `KEY2` 短按 = 限速档位循环 30→50→70→85→100%
- `KEY2` 长按 0.8s = 体感归零校准

**🦾 RoverC Pro 伺服夹爪**

本板没有键盘，用 **主控端的 IMU 敲击** 控制夹爪 —— 主控发送 `TAP,on` 开启后，
碰一下主控机身即夹紧，再敲一下张开（详见主控固件说明）。

**烧录说明**

- 完整 flash 镜像（bootloader + 分区表 + boot_app0 + app），烧录地址 `0x0`
- **必须与 StickC Plus2 主控固件烧同一版本**（协议头 `ver=4`）
- ⚠️ **刷完必须断电重启**（电源键关机再开）：ESP32-S3 的 USB-Serial-JTAG 上 `esptool` 复位不生效，
  芯片会停在 `boot:0x0 (DOWNLOAD)` 不跑应用
- ⚠️ 若每 1.2 秒反复 `TG0WDT_SYS_RST`：查 flash 厂商，XMC 用 `--flash_mode dio`
- 刷写会清空已记忆的信道，首次开机需与主控重新配对
```

---

## 版本说明

```markdown
## v3.3.4

- 📱 新增 Cardputer v1.1 专用固件（无 IMU 版，纯键盘）
- 🔧 修正夹爪角度：官方角度模式 0–90°（夹紧 90 / 张开 0），之前误限到 45° 导致合不上
- 🐢 渐进式慢速闭合：每 20ms 走 1°，全程约 1.7s，防电流冲击 + 贴合加力
- 🔧 修复 Z 键夹爪无法张开（状态判断改用回传角度 + 指令连发 400ms 抗丢包）
- 🩺 遥控端心跳新增 `grip` / `gripok` 字段

## v3.3.2

- 🦾 新增 RoverC Pro 伺服夹爪控制（协议 v3 → v4，帧长 11 → 13 字节）
- 👆 新增 IMU 敲击自动抓取（可选）：碰一下主控机身夹紧，再敲一下张开
- 📦 整包补齐 `boot_app0`（OTA 数据分区），M5Burner 烧录后 OTA 分区不再为空
- 🤖 三端固件版本号统一

## v3.2 — StickS3 遥控端

- 📱 新增 M5Stack StickS3 (K150) 遥控端，与本端同协议、可互换
- 🔧 主控固件零改动，各遥控端共用同一套协议与配对逻辑

## v3.1 — 稳定性

- 🎲 扫描驻留加随机抖动（`420 + rand(0..160)` ms）、起始信道随机，修复两端同周期导致的相位锁死
- 📡 扫描期改为每 150ms 持续发帧，不再只在换台瞬间广播
- 😴 关闭 WiFi modem sleep（`esp_wifi_set_ps(WIFI_PS_NONE)`），避免省电模式掐断链路
- 🎯 拿到主控 MAC 后注册单播 peer（`channel=0` 跟随射频），CMD 由广播改单播恢复 ACK 重传，收包率从 ~70% 提到接近满帧
- 📊 心跳新增 `peer` 字段标识单播是否生效；新增 `[KEY]` 按键事件日志

## v3.0 — ESP-NOW + 信道配对

- 📡 遥控端由 PC exe 改为 M5Stack Cardputer
- 🧬 协议升级到 v3：按 `type` 区分 CMD / TELE / BEACON / HELLO
- 🔗 对称配对状态机：NVS 记忆 → 扫描 1~13 → 锁定 → 落盘 → 断链重扫
- 🎮 全新 dashboard + 独立配对画面，BMI270 体感控制，`R` 键翻转屏幕
```

---

## 📦 固件信息

| 项 | 值 |
| --- | --- |
| 文件名 | `RoverC_Remote_StickS3_merged.bin` |
| 大小 | 1,019,568 B |
| SHA256 | `bcac3ab7691115b74716dcb66530a1b7f126aceb77ab465cc109f8935beb48ca` |
| 芯片 | ESP32-S3-PICO-1-N8R8 (M5Stack StickS3) |
| 烧录地址 | `0x0`（完整整包） |
| 下载 | https://github.com/sipjjeo/RoverC-ESPNow-Remote/releases/download/v3.3.4/RoverC_Remote_StickS3_merged.bin |

整包结构：bootloader @ `0x0` · 分区表 @ `0x8000` · boot_app0 @ `0xe000` · app @ `0x10000`。
