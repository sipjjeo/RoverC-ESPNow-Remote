# 📤 M5Burner 固件发布资料 — v3.2.1

**三款机型分别发布一次**，各自一个条目。详细的可复制内容在：

| 文件 | 机型 | 适配设备 |
| --- | --- | --- |
| [`M5BURNER_01_master.md`](M5BURNER_01_master.md) | 主控 | `StickC-Plus2` |
| [`M5BURNER_02_remote.md`](M5BURNER_02_remote.md) | 遥控端 A | `Cardputer ADV` |
| [`M5BURNER_03_sticks3.md`](M5BURNER_03_sticks3.md) | 遥控端 B | `StickS3` |

---

## 📋 汇总表

| 表单字段 | 发布一 主控 | 发布二 Cardputer | 发布三 StickS3 |
| --- | --- | --- | --- |
| **固件名称** | `RoverC Master v3.2.1` | `RoverC Remote (Cardputer ADV) v3.2.1` | `RoverC Remote (StickS3) v3.2.1` |
| **固件类型** | `工具` | `工具` | `工具` |
| **适配设备** | `StickC-Plus2` | `Cardputer ADV` | `StickS3` |
| **版本号** | `3.2.1` | `3.2.1` | `3.2.1` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` | 同左 | 同左 |
| **封面图** | `m5burner_cover_master.png` | `m5burner_cover_remote.png` | `m5burner_cover_sticks3.png` |
| **固件文件** | `RoverC_Master_merged.bin` | `RoverC_Remote_CardputerADV_merged.bin` | `RoverC_Remote_StickS3_merged.bin` |

固件描述与版本说明见各自文件里的「固件描述」「版本说明」代码块，直接复制粘贴。

---

## ✅ 发布前自查

- [x] 三个固件都是**完整整包**（bootloader + partitions + boot_app0 + app），烧录地址统一 `0x0`
- [x] 已补 `boot_app0.bin`（OTA 数据分区），0xe000 不再是空 0xFF
- [x] app 段 esptool 校验 checksum / hash 均为 valid
- [x] bootloader 偏移正确：主控（ESP32）在 `0x1000`，两个遥控端（ESP32-S3）在 `0x0`
- [x] 封面图 800×600，中文正常显示，无文字截断/重叠
- [x] 描述中不含任何个人数据（本固件不使用 Wi-Fi，不存凭据）
- [x] 版本号三端统一 v3.2.1，与 GitHub Release 一致
- [x] 三份固件来自同一份源码同一 tag，协议版本相同（`ver=3`）

---

## ⚠️ 注意事项

1. **三个条目要一起发**。M5Burner 上单独装任一个都无法工作 —— 需要主控 + 遥控端两块板子配对。
2. **固件类型没有"工具"就选"其他"**。本固件不联网，选"工具"最贴近。
3. **StickS3 刷完必须断电重启**（电源键关机再开），ESP32-S3 的 USB-Serial-JTAG 上 `esptool` 复位不生效，
   芯片会停在 `boot:0x0 (DOWNLOAD)` 不跑应用。用 M5Burner 烧完后也要手动断电重启。
4. **Cardputer 别选成标准版**。设备下拉里 `Cardputer` 和 `Cardputer ADV` 是两条，本固件需要 ADV 版（有 BMI270 体感）。
5. **刷写会清空 NVS**（已记忆的信道），首次开机需重新配对，通常 1~3 秒自动完成。
6. 发布后点 `Publish` 改为公开，再点 `Share` 取 Share Code 分享给他人用 Share Burn 烧录。
