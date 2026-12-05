# M5Burner 固件发布资料

两种机型分别发布一次, 表单字段如下。**先填主控, 再填遥控端。**

---

# 📌 发布一: 主控 (M5StickC Plus2)

| 表单字段 | 填写内容 |
| --- | --- |
| **固件名称** | `RoverC Master v3.1.0` |
| **固件类型** | 选 `工具` (工具类固件, 不涉及联网业务) |
| **适配设备** | `StickC-Plus2` (下拉里搜 "StickC-Plus2" 或 "StickC Plus2") |
| **版本号** | `3.1.0` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` |
| **固件文件** | `RoverC_Master_v3.1.0_M5Burner.bin` (1,058,944 B) |
| **封面图** | `m5burner_cover_master.png` (800×600) |

## 固件描述 (Markdown 预览)

```markdown
RoverC 麦轮小车 **主控固件** — 插在 M5Stack RoverC 底座上的 M5StickC Plus2。

通过 ESP-NOW 2.4G 直连接收遥控端指令 (50Hz)，驱动 4×N20 麦轮底盘。

**功能**

- 50Hz 接收 CMD 指令，做速度平滑 + 限速混控后输出到 4 个电机
- 500ms 收不到指令自动停车 (看门狗)
- I2C 0x38 底盘在线检测，每 2s 重探测，恢复后蜂鸣提示
- 限速 5 档: 30% / 50% / 70% / 85% / 100%
- 急停锁: BtnB 一键切换，锁定后拒绝一切运动指令
- 串口心跳 (115200 8N1)，每秒一行 `ch/gch/link/i2c/bat/rx/lim` 状态

**主控按键**

- BtnA 短按: 切换限速档位
- BtnA 长按 1.2s: 强制重新配对 (清空已记忆信道，从 1 重扫)
- BtnB: 急停锁定 / 解除

**接线 (与 RoverC HAT)**

- SDA = G0    SCL = G26
- RoverC 电源开关拨到 ON
- Plus2 无 AXP192 电源芯片，HOLD (G4) 需拉高才能保持供电
- 关闭 `internal_mic`，否则 G0 会与麦克风 CLK 冲突导致 I2C 不通

**配对**

上电后主控与遥控端各自扫描 1~13 信道，握手成功即锁定并写入 NVS，下次开机秒连。
主控侧也可长按 A 键强制重扫。

**烧录说明**

- 完整 flash 镜像，烧录地址 `0x0`
- **必须与 Cardputer ADV 遥控端固件烧同一版本**（协议头 `ver=3`），版本不一致帧会被直接丢弃
- 刷写会清空已记忆的信道，首次开机需重新配对
```

## 版本说明 (Markdown 预览)

```markdown
## v3.1.0 — 稳定性

- 🎲 扫描驻留加随机抖动 (`420 + rand(0..160)` ms)、起始信道随机，修复两端同周期导致的相位锁死
- 📡 扫描期改为每 150ms 持续发帧，不再只在换台瞬间广播
- 😴 关闭 WiFi modem sleep (`esp_wifi_set_ps(WIFI_PS_NONE)`)，避免省电模式掐断链路
- 🎯 遥控端拿到主控 MAC 后注册单播 peer，CMD 由广播改单播，恢复 ACK 重传
- 📊 串口心跳新增 `gch` (射频真实信道)，用于确认 `esp_wifi_set_channel` 是否生效
- 🔍 新增 `[KEY]` 按键事件日志

## v3.0.0 — ESP-NOW + 信道配对

- 📡 链路由经典蓝牙 SPP 改为 ESP-NOW，遥控端由 PC exe 改为 M5Stack Cardputer ADV
- 🧬 协议升级到 v3: 按 `type` 区分 CMD / TELE / BEACON / HELLO，全部广播，无需预知对方 MAC
- 🔗 两端对称配对状态机: NVS 记忆 → 扫描 1~13 → 锁定 → 落盘 → 断链重扫
- 🔘 长按 A 键 1.2s 强制重配; 短按切限速 (加锁存，避免长按误触发)
- 🐛 修复 `keysState()` 未刷新导致单次动作键失效、摇一摇误当开关、校准期沿用上帧输出、配色值写错

## v1.0.0 — 蓝牙方案 (已废弃)

- 📱 StickC Plus2 主控 + PC 端 tkinter 遥控台，经典蓝牙 SPP
- 📦 仅保留在 git 历史中作参考; ESP-NOW 在延迟与稳定性上全面更优
```

---

# 📌 发布二: 遥控端 (M5Stack Cardputer ADV)

| 表单字段 | 填写内容 |
| --- | --- |
| **固件名称** | `RoverC Remote v3.1.0` |
| **固件类型** | 选 `工具` |
| **适配设备** | `Cardputer ADV` (下拉里搜 "Cardputer ADV") |
| **版本号** | `3.1.0` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` |
| **固件文件** | `RoverC_Remote_v3.1.0_M5Burner.bin` (1,026,384 B) |
| **封面图** | `m5burner_cover_remote.png` (800×600) |

## 固件描述 (Markdown 预览)

```markdown
RoverC 麦轮小车 **遥控端固件** — M5Stack Cardputer ADV 手持遥控器。

通过 ESP-NOW 2.4G 直连控制 RoverC 麦轮小车，带 240×135 仪表盘、56 键键盘和 BMI270 陀螺仪体感操控。

**功能**

- 240×135 dashboard: 信道号、链路质量 LQ、双方电量、当前模式、XYZ 输出向量、四轮实际输出、限速条、RUN/IDLE/E-STOP 状态
- 双模操控: 键盘 (WASD/QE) 与陀螺仪体感 (倾角→平移、角速度→旋转) 随时切换
- 体感死区 4° / 25dps，满输出 32° / 200dps；开机自动校准一次
- 独立配对画面: 显示当前扫描信道与进度
- 扫描 1~13 信道自动握手，锁定后写入 NVS，断链 3s 自动重扫
- 串口心跳 (115200 8N1)，每秒一行 `ch/state/imu/lim/link/lq/tx/peer` 状态

**按键**

- `W` `A` `S` `D` 前后 / 左右平移
- `Q` `E` 原地左旋 / 右旋
- `Space` 按住即停
- `T` 键盘模式 ⇄ 体感模式
- `C` 体感归零校准 (平放按一下)
- `X` 急停锁切换
- `G` 限速轮换 30→50→70→85→100%
- `1`~`5` 直接设限速
- `P` 强制重新配对 (清空当前信道，从 1 重扫)
- `R` 屏幕上下翻转 180°
- 摇晃设备 = 手势急停 (只停，不解除锁定)

**体感操作**

前后倾→前后，左右倾→平移，扭手腕→旋转。
上电自动校准一次，所以**开机时平放桌面**；拿在手上开机就按 `C`。

**烧录说明**

- 完整 flash 镜像，烧录地址 `0x0`
- **必须与 StickC Plus2 主控固件烧同一版本**（协议头 `ver=3`）
- Cardputer ADV 的 `rotation 0` 本身就是 240×135 横屏，不要改成 1
- 刷写会清空已记忆的信道，首次开机需与主控重新配对
```

## 版本说明 (Markdown 预览)

```markdown
## v3.1.0 — 稳定性

- 🎲 扫描驻留加随机抖动 (`420 + rand(0..160)` ms)、起始信道随机，修复两端同周期导致的相位锁死
- 📡 扫描期改为每 150ms 持续发帧，不再只在换台瞬间广播
- 😴 关闭 WiFi modem sleep (`esp_wifi_set_ps(WIFI_PS_NONE)`)，避免省电模式掐断链路
- 🎯 拿到主控 MAC 后注册单播 peer (channel=0 跟随射频)，CMD 由广播改单播恢复 ACK 重传，收包率从 ~70% 提到接近满帧
- 📊 心跳新增 `peer` 字段标识单播是否生效; 新增 `[KEY]` 按键事件日志
- 📦 补齐 `merge_bin.py`，产出 M5Burner 可用的单文件合并固件

## v3.0.0 — ESP-NOW + 信道配对

- 📡 遥控端由 PC exe 改为 M5Stack Cardputer ADV
- 🧬 协议升级到 v3: 按 `type` 区分 CMD / TELE / BEACON / HELLO
- 🔗 对称配对状态机: NVS 记忆 → 扫描 1~13 → 锁定 → 落盘 → 断链重扫
- 🎮 全新 240×135 dashboard + 独立配对画面，BMI270 体感控制，`R` 键翻转屏幕
- 🐛 修复单次动作键失效、摇一摇误当开关、校准期沿用上帧输出、配色值写错、`peerRssi` 恒 0 改为按回传帧率算 LQ

## v2.0.0 — Cardputer 遥控端首版

- ⌨️ 固定信道 6，键盘 + 体感双模式，串口心跳
- 🔄 修正屏幕方向: `rotation 0` 才是 240×135 横屏
```

---

# ✅ 发布前自查

- [x] 固件是**完整 flash 镜像**（bootloader + 分区表 + boot_app0 + app），烧录地址 `0x0`
- [x] 已补 `boot_app0.bin`（OTA 数据分区，原镜像该区为空 0xFF）
- [x] app 段 esptool 校验 checksum / hash 均为 valid
- [x] 主控 bootloader 在 `0x1000`（ESP32），遥控端在 `0x0`（ESP32-S3），布局均正确
- [x] 封面图 800×600，中文正常显示，无文字截断/重叠
- [x] 描述中不含任何个人数据（Wi-Fi 名/密码等，本固件不使用 Wi-Fi）
- [x] 版本号与 GitHub Release `v3.1.0` 一致
- [x] 两份固件来自同一份源码同一 tag，协议版本相同

# ⚠️ 注意事项

1. **两个固件必须同时发**。M5Burner 上单独下载主控或遥控端都无法工作 —— 需要两块板子配对。
2. **M5Burner 烧录会清空 NVS**（已记忆的信道），首次开机需重新配对，通常 1~3 秒自动完成。
3. 若选固件类型没有"工具"，可选 `物联网` 或 `其他`；本固件不联网，选"工具"最贴近。
4. 发布后点 `Publish` 按钮把状态改为公开，再点 `Share` 可取 Share Code 分享给他人用 Share Burn 烧录。
