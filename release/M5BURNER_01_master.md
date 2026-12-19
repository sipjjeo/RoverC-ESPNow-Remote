# 📤 M5Burner 发布资料 ① — 主控 (M5StickC Plus2)

> 版本 v3.3.1 · 复制本文件里的内容，按表单顺序填。固件文件在同目录 `release/`。

---

## 表单填写

| 表单字段 | 填写内容 |
| --- | --- |
| **固件名称** | `RoverC Master v3.3.1` |
| **固件类型** | `工具` |
| **适配设备** | `StickC-Plus2` |
| **固件描述** | 见下方「固件描述」 |
| **版本号** | `3.3.1` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` |
| **版本说明** | 见下方「版本说明」 |
| **封面图** | `release/m5burner_cover_master.png` (800×600) |
| **固件文件** | `release/RoverC_Master_merged.bin` (1,059,808 B) |
| **校验 SHA256** | `940f237ad8d50435c42a030e08d5e3ce715841ad68f7367ac89699a79126fa82` |

> **适配设备** 在下拉里搜 `StickC-Plus2`（页面显示为 "StickC-Plus2"，共 227 个固件）。

---

## 固件描述

```markdown
RoverC 麦轮小车 **主控固件** — 插在 M5Stack RoverC 底座上的 M5StickC Plus2。

通过 ESP-NOW 2.4G 直连接收遥控端指令（50Hz），驱动 4×N20 麦轮底盘。
支持两支可互换的遥控端：M5Stack Cardputer ADV（键盘+体感）与 M5Stack StickS3（体感+双键）。

**功能**

- 50Hz 接收 CMD 指令，速度平滑 + 限速混控后输出到 4 个电机
- 500ms 收不到指令自动停车（看门狗）
- I2C 0x38 底盘在线检测，每 2s 重探测，恢复后蜂鸣提示
- 限速 5 档：30% / 50% / 70% / 85% / 100%
- 急停锁：BtnB 一键切换，锁定后拒绝一切运动指令
- 串口心跳（115200 8N1），每秒一行 `ch/gch/link/i2c/bat/rx/lim` 状态

**主控按键**

- BtnA 短按：切换限速档位
- BtnA 长按 1.2s：强制重新配对（清空已记忆信道，从 1 重扫）
- BtnB：急停锁定 / 解除

**接线（与 RoverC HAT）**

- SDA = G0　SCL = G26
- RoverC 电源开关拨到 ON
- Plus2 无 AXP192 电源芯片，HOLD (G4) 需拉高才能保持供电
- 必须关闭 `internal_mic`，否则 G0 与麦克风 CLK 冲突导致 I2C 不通

**配对**

上电后主控与遥控端各自扫描 1~13 信道，握手成功即锁定并写入 NVS，下次开机秒连。
主控侧也可长按 A 键强制重扫。同一辆车上若同时开两支遥控端，谁先握手谁连上，另一支自动转入扫描等下一轮。

**🦾 RoverC Pro 伺服夹爪**（仅 K036-B Pro 版有）

本固件支持 RoverC **Pro** 版本自带的 SG92R 舵机夹爪，通过底座 I2C（`0x38`）的 `0x10` 寄存器控制。
标准版 RoverC 无此机构，写入无人应答，不会有任何副作用。

- 遥控端按 `Z` 键切换 **张开 / 夹紧**
- 机械行程 **0–45°**（500–1000 µs）：张开 2°，夹紧 42°（留余量不顶死）
- 夹爪运动期间轮速自动压到 30%（700mAh 电池同时供 4 电机 + 舵机，满载叠加容易欠压）
- 急停只停电机、**不动夹爪**，夹持的物品不会掉
- 指令用边沿语义：丢包时夹爪保持原位，不会跳到未知角度

**烧录说明**

- 完整 flash 镜像（bootloader + 分区表 + boot_app0 + app），烧录地址 `0x0`
- **必须与遥控端固件烧同一版本**（协议 `ver=4`），v3.2.1 及更早的遥控端固件不兼容
- **必须与遥控端固件烧同一版本**（协议头 `ver=3`），版本不一致的帧会被直接丢弃
- 刷写会清空已记忆的信道，首次开机需重新配对
```

---

## 版本说明

```markdown
## v3.3.1

- 🔧 修复 Z 键夹爪无法张开（状态判断改用回传角度 + 指令连发 400ms 抗丢包）
- 🔧 两个 ESP32-S3 遥控端 flash 模式改 DIO 兼容模式
- 🩺 遥控端心跳新增 `grip` / `gripok` 字段

## v3.3.1

- 🤖 三端固件版本号统一为 v3.3.1
- 📦 整包补齐 `boot_app0`（OTA 数据分区）
- 📄 文档与发布流程同步更新

## v3.2 — StickS3 遥控端

- 📱 新增 M5Stack StickS3 (K150) 遥控端，与 Cardputer ADV 同协议、可互换
- 🔧 主控固件零改动，两支遥控端共用同一套协议与配对逻辑
- 🔍 附带 StickS3 特性盘点（麦克风 / PSRAM / IR / Hat2-Bus / PM1 低功耗）与取舍说明

## v3.1 — 稳定性

- 🎲 扫描驻留加随机抖动（`420 + rand(0..160)` ms）、起始信道随机，修复两端同周期导致的相位锁死
- 📡 扫描期改为每 150ms 持续发帧，不再只在换台瞬间广播
- 😴 关闭 WiFi modem sleep（`esp_wifi_set_ps(WIFI_PS_NONE)`），避免省电模式掐断链路
- 🎯 遥控端拿到主控 MAC 后注册单播 peer，CMD 由广播改单播，恢复 ACK 重传
- 📊 串口心跳新增 `gch`（射频真实信道），用于确认 `esp_wifi_set_channel` 是否生效
- 🔍 新增 `[KEY]` 按键事件日志

## v3.0 — ESP-NOW + 信道配对

- 📡 链路由经典蓝牙 SPP 改为 ESP-NOW，遥控端由 PC exe 改为 M5Stack Cardputer ADV
- 🧬 协议升级到 v3：按 `type` 区分 CMD / TELE / BEACON / HELLO，全部广播，无需预知对方 MAC
- 🔗 两端对称配对状态机：NVS 记忆 → 扫描 1~13 → 锁定 → 落盘 → 断链重扫
- 🔘 长按 A 键 1.2s 强制重配；短按切限速（加锁存，避免长按误触发）
- 🐛 修复 `keysState()` 未刷新导致单次动作键失效、摇一摇误当开关、校准期沿用上帧输出、配色值写错

## v1.0 — 蓝牙方案（已废弃）

- 📱 StickC Plus2 主控 + PC 端 tkinter 遥控台，经典蓝牙 SPP
- 📦 仅保留在 git 历史中作参考；ESP-NOW 在延迟与稳定性上全面更优
```

---

## 📦 固件信息

| 项 | 值 |
| --- | --- |
| 文件名 | `RoverC_Master_merged.bin` |
| 大小 | 1,059,808 B |
| SHA256 | `940f237ad8d50435c42a030e08d5e3ce715841ad68f7367ac89699a79126fa82` |
| 芯片 | ESP32-PICO-V3-02 (M5StickC Plus2) |
| 烧录地址 | `0x0`（完整整包） |
| 下载 | https://github.com/sipjjeo/RoverC-ESPNow-Remote/releases/download/v3.3.1/RoverC_Master_merged.bin |

整包结构：bootloader @ `0x1000` · 分区表 @ `0x8000` · boot_app0 @ `0xe000` · app @ `0x10000`。
