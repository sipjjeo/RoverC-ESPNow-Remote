# 📤 M5Burner 发布资料 — ② 遥控端 A (Cardputer ADV)

> 版本 v3.3.3 · 复制本文件里的内容，按表单顺序填。固件文件在同目录 `release/`。

---

## 表单填写

| 表单字段 | 填写内容 |
| --- | --- |
| **固件名称** | `RoverC Remote (Cardputer ADV) v3.3.3` |
| **固件类型** | `工具` |
| **适配设备** | `Cardputer ADV` |
| **固件描述** | 见下方「固件描述」 |
| **版本号** | `3.3.3` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` |
| **版本说明** | 见下方「版本说明」 |
| **封面图** | `release/m5burner_cover_remote.png` (800×600) |
| **固件文件** | `release/RoverC_Remote_CardputerADV_merged.bin` (1,029,008 B) |
| **校验 SHA256** | `a2a4984c1206c863e92ba37c46f0af3c23ca5a5ce97fc99687b2430b6d3bf2fb` |
> **适配设备** 在下拉里搜 `Cardputer ADV`（页面显示为 "Cardputer ADV"）。
> ⚠️ 别选成 `Cardputer`（标准版无 BMI270 体感），本固件需要 ADV 版 —— 标准版请用 `M5BURNER_03_cardputer_v11.md`。
---

## 固件描述

```markdown
RoverC 麦轮小车 **遥控端固件** — M5Stack Cardputer ADV 手持遥控器。

通过 ESP-NOW 2.4G 直连控制 RoverC 麦轮小车，带 240×135 仪表盘、56 键键盘和 BMI270 陀螺仪体感操控。
与 Cardputer v1.1 / StickS3 遥控端同协议、可互换，同一辆车上多支同时开机也能各自工作。

**功能**

- 240×135 dashboard：信道号、链路质量 LQ、双方电量、当前模式、XYZ 输出向量、四轮实际输出、限速条、RUN / IDLE / E-STOP 状态
- 双模操控：键盘（WASD/QE）与陀螺仪体感（倾角→平移、角速度→旋转）随时切换
- 体感死区 4° / 25dps，满输出 32° / 200dps；开机自动校准一次
- 独立配对画面：显示当前扫描信道与扫描进度
- 扫描 1~13 信道自动握手，锁定后写入 NVS，断链 3s 自动重扫
- 串口心跳（115200 8N1），每秒一行 `ch/state/imu/lim/link/lq/tx/peer/grip/gripok` 状态

**按键**

- `W` `A` `S` `D` 前后 / 左右平移
- `Q` `E` 原地左旋 / 右旋
- `Space` 按住即停
- `T` 键盘模式 ⇄ 体感模式
- `C` 体感归零校准（平放按一下）
- `X` 急停锁切换
- `G` 限速轮换 30→50→70→85→100%
- `1`~`5` 直接设限速
- `P` 强制重新配对（清空当前信道，从 1 重扫）
- `R` 屏幕上下翻转 180°
- **`Z` 夹爪 张开 / 夹紧 切换**（RoverC Pro）
- 摇晃设备 = 手势急停（只停，不解除锁定）

**🦾 RoverC Pro 伺服夹爪**

**🦾 RoverC Pro 伺服夹爪**

dashboard 底部有独立的 GRIP 面板：钳口图标（开口大小随角度变化）+ 角度数值 + 竖直开合条 + OPEN/HOLD 状态。
张开显示青色，夹紧显示紫色；标准版 RoverC 显示 `N/A no servo`。

- 官方角度模式 **0–90°**（`Servo_angle(1,90)` 夹紧 / `Servo_angle(1,0)` 张开），本固件夹紧 85°、张开 0°
- **渐进式闭合**：每 20ms 走 1°，0→85° 约 1.7 秒，慢速平稳、不会弹开
- 主控侧做了 1° 死区与 0–90° 硬限幅，防舵机堵转发热
- 夹爪运动期间轮速自动压到 30%（保护 700mAh 电池）；急停只停电机、**不动夹爪**

**体感操作**

前后倾→前后，左右倾→平移，扭手腕→旋转。
上电自动校准一次，所以**开机时平放桌面**；拿在手上开机就按 `C`。

**烧录说明**

- 完整 flash 镜像（bootloader + 分区表 + boot_app0 + app），烧录地址 `0x0`
- **必须与 StickC Plus2 主控固件烧同一版本**（协议头 `ver=4`）
- Cardputer ADV 的 `rotation 0` 本身就是 240×135 横屏，不要改成 1，否则画面会被挤到角落
- ⚠️ **若刷完每 1.2 秒反复 `TG0WDT_SYS_RST` 复位**：多半是 flash 模式不对，
  用 `esptool.py --chip esp32s3 --port <COM> flash_id` 看厂商，XMC 用 `--flash_mode dio`
- 刷写会清空已记忆的信道，首次开机需与主控重新配对
```

---

## 版本说明

```markdown
## v3.3.3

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
| 文件名 | `RoverC_Remote_CardputerADV_merged.bin` |
| 大小 | 1,029,008 B |
| SHA256 | `a2a4984c1206c863e92ba37c46f0af3c23ca5a5ce97fc99687b2430b6d3bf2fb` |
| 芯片 | ESP32-S3FN8 (M5Stack Cardputer ADV) |
| 烧录地址 | `0x0`（完整整包） |
| 下载 | https://github.com/sipjjeo/RoverC-ESPNow-Remote/releases/download/v3.3.3/RoverC_Remote_CardputerADV_merged.bin |

整包结构：bootloader @ `0x0` · 分区表 @ `0x8000` · boot_app0 @ `0xe000` · app @ `0x10000`。
