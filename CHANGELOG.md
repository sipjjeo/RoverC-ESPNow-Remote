# 📋 Changelog

## 🛠️ v3.1.0 — 稳定性

- 🎲 扫描驻留加随机抖动（`420 + rand(0..160)` ms）、起始信道随机，修复两端同周期导致的相位锁死
- 📡 扫描期改为每 150ms 持续发帧，不再只在换台瞬间广播
- 😴 主控与遥控端均关闭 WiFi modem sleep（`esp_wifi_set_ps(WIFI_PS_NONE)`）
- 🎯 遥控端拿到主控 MAC 后注册单播 peer，CMD 由广播改单播，恢复 ACK 重传
- 📊 主控串口心跳新增 `gch`（射频真实信道），用于确认 `esp_wifi_set_channel` 是否生效
- 🔍 遥控端心跳新增 `peer` 字段，标识单播是否生效；新增 `[KEY]` 按键事件日志
- 📦 遥控端补齐 `merge_bin.py`，两端都能产出 M5Burner 单文件 bin

## 🆕 v3.0.0 — ESP-NOW + 信道配对

- 📡 链路由经典蓝牙 SPP 改为 ESP-NOW，遥控端由 PC exe 改为 M5Stack Cardputer ADV
- 🧬 协议升级到 v3：按 `type` 区分 CMD / TELE / BEACON / HELLO，全部广播，无需预知对方 MAC
- 🔗 两端对称配对状态机：NVS 记忆 → 扫描 1~13 → 锁定 → 落盘 → 断链重扫
- 🔘 主控：长按 A 键 1.2s 强制重配；短按切限速（加锁存，避免长按误触发）
- 🎮 遥控端：全新 240×135 dashboard + 独立配对画面，BMI270 体感控制，`R` 键翻转屏幕
- 🐛 修复：`keysState()` 未刷新导致单次动作键失效、摇一摇误当开关、校准期沿用上帧输出、配色值写错、`peerRssi` 恒 0 改为按回传帧率算 LQ

## 🎮 v2.0.0 — Cardputer 遥控端首版

- ⌨️ Cardputer ADV 固件：固定信道 6，键盘 + 体感双模式，串口心跳
- 🔄 修正屏幕方向：`rotation 0` 才是 240×135 横屏

## 🪦 v1.0.0 — 蓝牙方案（已废弃）

- 📱 StickC Plus2 主控 + PC 端 tkinter 遥控台，经典蓝牙 SPP
- 📦 保留在 git 历史中，仅作参考；ESP-NOW 方案在延迟与稳定性上全面更优
