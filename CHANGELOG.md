# 📋 Changelog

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