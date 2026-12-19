# 📋 Changelog

## 📱 v3.3.3 — 新增 Cardputer v1.1 专用固件（2026-12-19）

**📱 新增 v1.1 遥控端固件**

- Cardputer v1.1（初代）硬件与 ADV 差异：键盘 `74HC138` GPIO 矩阵（ADV 是 `TCA8418` I²C）、
  **无 BMI270 IMU**；SoC / Flash / 屏幕（ESP32-S3FN8 / 8MB / 240×135）相同
- 实现方式：同一份源码加 `env:cardputer-v11`（`extends` adv + `-DROVERC_NO_IMU`），
  关掉体感逻辑，T 键在无 IMU 时给低音提示，dashboard 恒键盘模式
- M5Unified 按板型自动选键盘驱动 → **WASD/QE/Z 夹爪两版完全通用**
- `merge_bin.py` 按 `env["PIOENV"]` 区分产物名（注意：`os.environ` 在 post script 里不可靠）
- Release 新增附件 `RoverC_Remote_CardputerV11_merged.bin`（1,028,912 B）

**🔌 重要发现：flash 模式必须跟 flash 厂商匹配**

- Cardputer v1.1（MAC `b0:81:84:96:e6:34`）用 **GD 厂商 flash**，刷 QIO 会让 ROM 卡在
  `ets_loader.c 78` → 每 1.2 秒 `TG0WDT_SYS_RST` 复位，应用完全起不来
- 实测该板必须用 **`--flash_mode dout`**；QIO / DIO / QOUT 全部失败
- 同一固件换 `--flash_mode dout` 后立刻正常：12 秒 0 复位、心跳稳定、自动与主控配对成功
- 症状对照：`rst:0x7 (TG0WDT_SYS_RST)` + `mode:QIO` + 卡 `ets_loader.c 78`
  = flash 模式不对，**不是固件问题**
- 用 `esptool.py --chip esp32s3 --port <COM> flash_id` 看 Manufacturer 确认：
  `c8` = GD（用 `dout`）、`20` = XMC（用 `dio`）

## 🦾 v3.3.2 — 修正夹爪角度 + 渐进闭合 + 敲击自动抓取（2026-12-19）

**🐛 合不上 —— 根因是角度限幅错误（重要纠正）**：

- 官方 `Servo_angle(ch, degree)` 真实实现：`Send_iic((ch-1)|0x10, min(90,max(0,degree)))`，
  官方示例 `Servo_angle(1,90)`=夹紧、`Servo_angle(1,0)`=张开，角度范围 **0–90°**
- v3.3.0 调研把**脉宽模式**（500–1000µs）误当成角度限幅，把角度限到 0–45°、夹紧只给 42°
  → 只有一半行程，实机"开 OK 但合不上"。v3.3.2 修正：`RC_GRIP_MAX_DEG` 45→90，
  `RC_GRIP_OPEN_DEG` 2→0，`RC_GRIP_CLOSE_DEG` 42→85（留 5° 余量）
- 旧 CHANGELOG 里"0-45° 不适用于本夹爪、90° 会烧舵机"的结论**是错的**，以此条为准

**🐢 渐进式慢速闭合**：

- 主控不再一步写目标角，改为每 20ms 走 1°，0→85° 约 1.7 秒
- 好处：避免瞬间大电流冲击（700mAh 电池）；夹爪有时间贴合物体逐步加力，不会"弹开"

**👆 敲击自动抓取（可选，IMU 触发）**：

- 主控 MPU6886 检测"碰一下机身"的加速度尖峰（jerk），超过阈值触发夹爪开合 toggle
- 迟滞 + 700ms 冷却 + 行驶震动阈值过滤，避免误触发
- 串口命令 `TAP,on` / `TAP,off` / `TAP,65`（阈值 0.65g，范围 0.20–2.00g），设置存 NVS
- ⚠️ **限制**：IMU 只能感知敲击，感知不到物体是否还在爪子里 → 是"敲一下夹紧、再敲一下张开"，
  不是真正"物体移开自动松开"（那需要外接反射/ToF 传感器）。用户已确认接受 toggle 方案
- 主控心跳新增 `tap` / `taps` 字段，实机可观测触发次数

## 🔧 v3.3.1 — 修复 Z 键夹爪 + DIO 兼容模式（2026-12-19）

**🐛 Z 键夹爪无法开合（代码 bug，已修）**：

- 状态判断错误：原 `gripCmd` 发完一帧就清成 HOLD，下次按 Z 时永远判断成「当前 HOLD → 设 CLOSE」，
  **永远无法张开**。改用主控回传的实际角度 `gripDeg` 判断当前开合状态
- 单帧丢包：夹爪指令只发 1 帧就复位，那帧丢了爪子就永久不动。改为连续发 400ms（约 20 帧）抗丢包；
  主控侧有死区 + 角度限幅，重复发同一目标角不会顶死舵机
- 遥控端心跳新增 `grip` / `gripok` 字段，加 `[GRIP]` 按键日志，便于实机观测

**⚠️ 实机 debug 的重要结论：COM8 板反复重启是硬件问题，非固件**：

- 现象：Cardputer ADV（MAC `b8:1f:3f:6f:34:70`）刷任何固件后每 1.2 秒 `TG0WDT_SYS_RST` 复位
- 决定性实验：**完全擦除 flash 后空芯片**（无 app，ROM 只报 `invalid header: 0xffffffff`）
  仍每 1.2 秒复位 → 复位源在芯片/硬件层，与 flash 内容无关
- 排除项：裸固件（不引任何库）/ v3.2.1 / v3.3.0 / 四种 DTR-RTS 组合 / eFuse 加密 —— 全部同样复位
- 一度误判为 QIO flash 模式不兼容（改 DIO 后短暂窗口看似正常），后被空芯片实验证伪
- ✅ 处理：两个 ESP32-S3 遥控端的 `platformio.ini` 与 `merge_bin.py` 由 `qio` 改为 `dio`
  （DIO 是更保守的兼容模式，所有 flash 都能跑，对 50Hz 链路无感知影响；保留此改动无害）
- 👉 该板需用户物理排查：电源键彻底断电、换 USB 线/口、拔电池单用 USB 供电

> 📌 注：v3.3.1 固件已在 CI 编译发布，但 Z 键修复在这块故障板上无法完成实机验证。

## 🦾 v3.3.0 — RoverC Pro 舵机夹爪（2026-12-19）

给 **RoverC Pro (K036-B)** 增加伺服马达抓取机构控制。主控固件零外部依赖 ——
vendored 的 `M5_RoverC` 库本来就有舵机接口。

**协议（v3 → v4）**

- 📡 `RC_VER` 3 → 4；`rc_cmd_t` 新增 `gripper`（保持/张开/夹紧三态）与 `gripDeg`（细调角度），帧长 11 → 13 字节
- 🔗 新增 `RC_FLAG_GRIP` 标志位；`rc_tele_t` 回传 `gripDeg` / `gripOk`
- ⚠️ v3 与 v4 固件**不能混用**（`ver` 不一致的帧会被丢弃），必须三端同时刷
- 📊 50Hz 吞吐 650 B/s，占实测 214 kbps 约 2.4%，余量充足

**主控（StickC Plus2）**

- 🤖 解析夹爪指令 → 2° 死区比较 → `constrain(0,45)` 硬限幅 → 主循环内 `setServoAngle(0, deg)` 写 I2C `0x10`
- ⚠️ 夹爪 I2C 写放在主循环，**不放 ESP-NOW 回调**（回调跑在高优先级 WiFi 任务里）
- 🔋 夹爪运动期间（400ms）把轮速上限压到 30% —— 700mAh 电池同时供 4 电机 + 舵机，满载叠加会欠压
- 🛑 急停只停电机、**不动夹爪**，夹持的物品不会掉
- 🖥️ 主控屏幕加夹爪状态行（角度 + 进度条）
- 🩺 串口心跳加 `grip` / `gripok` 字段；串口调试支持 `G,open` / `G,close` / `G,<角度>`

**遥控端（Cardputer ADV）**

- ⌨️ 新增 `Z` 键切换夹爪开合
- 🖥️ dashboard 新增 GRIP 面板：钳口图标（开口大小随角度变化）+ 角度数值 + 竖直开合条 + OPEN/HOLD 状态
- 🟣 张开=青色，夹紧=紫色；标准版 RoverC 显示 `N/A no servo`
- 📡 夹爪指令用**边沿语义**：发一次就回到 HOLD，丢包时夹爪保持原位（安全侧）

**遥控端（StickS3）**

- 🔧 协议同步到 v4（`gripper` 字段固定为 HOLD），本机型暂未接入夹爪按键

**⚠️ 安全要点**

- 官方库 `setServoPulse()` 有 bug（只写 1 字节 + 小端，与协议大端要求相反）→ **本项目只用角度模式**
- 官方示例的 `Servo_angle(1, 90)` **不适用于本夹爪**：SG92R 机械行程只有 0-45°（500-1000 µs），
  顶到 90° 会堵转发热最终烧舵机 → 协议层与主控双重限幅

**待实机验证**

- ❓ 夹爪插在「舵机接口 1」还是 2（官方只说 2 个接口，未写哪个接夹爪）
- ❓ 实测安全行程（0-45° 出自 Unit Catch 文档，同款 SG92R 但机构可能略有差异）
- ❓ 0° 是张开还是夹紧（取决于齿轮装配方向）
- ❓ 电池压降实际幅度

## 🤖 v3.2.1 — 三端统一发布（2026-12-05）

- 🔢 **三端版本号统一为 v3.2.1**：主控 / Cardputer ADV 遥控端 / StickS3 遥控端的串口日志与屏幕显示此前各写各的（v3.0 / v3.0 / v3.1），现已对齐
- 📦 **三端产物统一为 0x0 起始的完整整包**：各工程 `merge_bin.py` 补上 `boot_app0`（0xe000 的 OTA 数据分区，此前该区是空的 0xFF，M5Burner 烧录后 OTA 分区缺失）
- 🔧 **恢复 `remote-cardputer/merge_bin.py` 的构建后置钩子**：脚本还在，但 `extra_scripts` 被删导致它再也不会执行，Cardputer 端从此产不出整包
- 📱 **新增 `remote-sticks3/merge_bin.py`**：StickS3 端补齐整包产出能力，三端产物格式一致
- 🔀 **`release.yml` 改为统一产出三端整包**：此前遥控端发的是 app-only 的 `firmware.bin`（只能烧 0x10000），三端格式不一致且 M5Burner 只收 0x0 整包
- 📝 **README 恢复 emoji 风格与真实 CI badge**：`sipjjeo` 用户名、📦下载章节、三端产物路径表、StickS3 心跳示例
- 🖼️ **新增 StickS3 的 M5Burner 封面图**（`tools/make_m5burner_cover.py`），三机型资料齐了
- 📄 **重写 `docs/github-upload.md`**：原文写的是另一台没装 git 的机器、路径指向已失效的 Doubao 目录；改为当前实际流程与 PAT 认证方式
- 📄 **`release/` 的 M5Burner 资料更新到 v3.2.1 三机型**：新增 `M5BURNER_03_sticks3.md`
- StickS3 端首次实机跑通：`board_M5StickS3` 识别、BMI270 初始化、135×240 布局、与主控 ch=2 双向配对、单播 peer 注册、KEY1 急停锁切换全部验证通过（详见 `docs/verification.md`）
- 记录并归档一个新踩的坑：**ESP32-S3 的 USB-Serial-JTAG 上 `esptool` 的 hard reset 不生效**，刷完芯片一直停在 `boot:0x0 (DOWNLOAD)`，必须真正断电重启才会进 `boot:0x8 (SPI_FAST_FLASH_BOOT)` 跑应用
- 已知未解决：StickS3 端实测发包 `tx≈38~40Hz`，低于协议的 50Hz 目标，原因待查
- 已知未验证：KEY2（短按换挡 / 长按校准）在实机日志中尚未出现事件，待复测
- 已知未验证：**四轮地面行走仍未做实测**（链路层已通，电机动作待测）

## 📱 v3.2 — StickS3 遥控端

- 新增 `remote-sticks3/`：M5Stack StickS3 (K150) 遥控端，协议与配对逻辑与 Cardputer 端完全一致
- 主控固件零改动，两支遥控端可互换使用
- 针对 135×240 竖屏重排 dashboard：状态横幅 + X/Y/Z 双向条 + 四轮输出 + 链路/姿态分区
- 没有键盘，操作重新映射：KEY1 短按急停、长按 1.2s 重配；KEY2 短按换挡、长按 0.8s 校准
- 上电自动进体感模式 + 一次归零校准，拿起即用
- 心跳新增 `bat` / `chg` 字段；提示音改走 ES8311 + AW8737
- 文档：`docs/sticks3.md` 盘点 StickS3 特性（麦克风、PSRAM、IR、Hat2-Bus、PM1 低功耗）与取舍

## 🛠️ v3.1 — 稳定性

- 扫描驻留加随机抖动（`420 + rand(0..160)` ms）、起始信道随机，修复两端同周期导致的相位锁死
- 扫描期改为每 150ms 持续发帧，不再只在换台瞬间广播
- 主控与遥控端均关闭 WiFi modem sleep（`esp_wifi_set_ps(WIFI_PS_NONE)`）
- 遥控端拿到主控 MAC 后注册单播 peer，CMD 由广播改单播，恢复 ACK 重传
- 主控串口心跳新增 `gch`（射频真实信道），用于确认 `esp_wifi_set_channel` 是否生效
- 遥控端心跳新增 `peer` 字段，标识单播是否生效；新增 `[KEY]` 按键事件日志

## 🆕 v3.0 — ESP-NOW + 信道配对

- 链路由经典蓝牙 SPP 改为 ESP-NOW，遥控端由 PC exe 改为 M5Stack Cardputer ADV
- 协议升级到 v3：按 `type` 区分 CMD / TELE / BEACON / HELLO，全部广播，无需预知对方 MAC
- 两端对称配对状态机：NVS 记忆 → 扫描 1~13 → 锁定 → 落盘 → 断链重扫
- 主控：长按 A 键 1.2s 强制重配；短按切限速（加锁存，避免长按误触发）
- 遥控端：全新 240×135 dashboard + 独立配对画面，BMI270 体感控制，`R` 键翻转屏幕
- 修复：`keysState()` 未刷新导致单次动作键失效、摇一摇误当开关、校准期沿用上帧输出、配色值写错、`peerRssi` 恒 0 改为按回传帧率算 LQ

## ⌨️ v2.0 — Cardputer 遥控端首版

- Cardputer ADV 固件：固定信道 6，键盘 + 体感双模式，串口心跳
- 修正屏幕方向：`rotation 0` 才是 240×135 横屏

## 🪦 v1.0 — 蓝牙方案（已废弃）

- StickC Plus2 主控 + PC 端 tkinter 遥控台，经典蓝牙 SPP
- 保留在 git 历史中，仅作参考；ESP-NOW 方案在延迟与稳定性上全面更优