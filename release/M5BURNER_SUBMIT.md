# 📤 M5Burner 固件发布资料 — v3.3.4

**四个机型分别发布一次**，各自一个条目。详细的可复制内容在：

| 文件 | 机型 | 适配设备 | 固件 |
| --- | --- | --- | --- |
| [`M5BURNER_01_master.md`](M5BURNER_01_master.md) | 主控 | `StickC-Plus2` | 1,061,232 B |
| [`M5BURNER_02_remote.md`](M5BURNER_02_remote.md) | 遥控端 A | `Cardputer ADV` | 1,029,008 B |
| [`M5BURNER_03_cardputer_v11.md`](M5BURNER_03_cardputer_v11.md) | 遥控端 B | `Cardputer` (v1.1) | 1,028,912 B |
| [`M5BURNER_04_sticks3.md`](M5BURNER_04_sticks3.md) | 遥控端 C | `StickS3` | 1,019,568 B |

---

## 📋 汇总表

| 表单字段 | 发布一 主控 | 发布二 ADV | 发布三 v1.1 | 发布四 StickS3 |
| --- | --- | --- | --- | --- |
| **固件名称** | `RoverC Master v3.3.4` | `RoverC Remote (Cardputer ADV) v3.3.4` | `RoverC Remote (Cardputer v1.1) v3.3.4` | `RoverC Remote (StickS3) v3.3.4` |
| **固件类型** | `工具` | `工具` | `工具` | `工具` |
| **适配设备** | `StickC-Plus2` | `Cardputer ADV` | `Cardputer` | `StickS3` |
| **版本号** | `3.3.4` | `3.3.4` | `3.3.4` | `3.3.4` |
| **项目链接** | `https://github.com/sipjjeo/RoverC-ESPNow-Remote` | 同左 | 同左 | 同左 |
| **封面图** | `m5burner_cover_master.png` | `m5burner_cover_remote.png` | `m5burner_cover_cardputerv11.png` | `m5burner_cover_sticks3.png` |
| **固件文件** | `RoverC_Master_merged.bin` | `RoverC_Remote_CardputerADV_merged.bin` | `RoverC_Remote_CardputerV11_merged.bin` | `RoverC_Remote_StickS3_merged.bin` |

固件描述与版本说明见各自文件里的「固件描述」「版本说明」代码块，直接复制粘贴。

---

## 🔌 各机型烧录参数（esptool 手动烧录时用）

flash 厂商不同，写入模式也不同，**模式错了会一直看门狗复位**：

```bash
# 先查厂商
esptool.py --chip esp32s3 --port <COM> flash_id
#   Manufacturer: 20 (XMC) → --flash_mode dio
#   Manufacturer: c8  (GD)  → --flash_mode dout
```

| 机型 | flash 厂商 | `--flash_mode` |
| --- | --- | --- |
| 主控 StickC Plus2 | — | `dio` |
| Cardputer ADV | XMC | `dio` |
| **Cardputer v1.1** | **GD** | **`dout`** |
| StickS3 | XMC | `dio` |

---

## ✅ 发布前自查

- [x] 四个固件都是**完整整包**（bootloader + partitions + boot_app0 + app），烧录地址统一 `0x0`
- [x] 已补 `boot_app0.bin`（OTA 数据分区），0xe000 不再是空 0xFF
- [x] app 段 esptool 校验 checksum / hash 均为 valid
- [x] bootloader 偏移正确：主控（ESP32）在 `0x1000`，三个遥控端（ESP32-S3）在 `0x0`
- [x] 封面图 800×600，中文正常显示，无文字截断/重叠
- [x] 描述中不含任何个人数据（本固件不联网，不存凭据）
- [x] 版本号四端统一 v3.3.4，与 GitHub Release 一致
- [x] 四份固件来自同一份源码同一 tag，协议版本相同（`ver=4`）
- [x] SHA256 已与线上 Release 附件逐字节回验一致

---

## ⚠️ 注意事项

1. **至少要发主控 + 一个遥控端**。M5Burner 上单独装任一端都无法工作 —— 需要两块板子配对。
2. **固件类型没有"工具"就选"其他"**。本固件不联网，选"工具"最贴近。
3. **Cardputer 有两条目**：`Cardputer ADV` 和 `Cardputer`（标准版 v1.1），别选错。
   ADV 版有 BMI270 体感，v1.1 版没有 —— 两份固件不可混用。
4. **StickS3 刷完必须断电重启**（电源键关机再开），ESP32-S3 的 USB-Serial-JTAG 上 `esptool` 复位不生效，
   芯片会停在 `boot:0x0 (DOWNLOAD)` 不跑应用。用 M5Burner 烧完后也要手动断电重启。
5. **Cardputer v1.1 用 M5Burner 烧录后若反复重启**：该板 flash 是 GD 厂商，
   需要 `dout` 模式。M5Burner 内部模式不可控，必要时改用 esptool 手动烧录。
6. **刷写会清空 NVS**（已记忆的信道），首次开机需重新配对，通常 1~3 秒自动完成。
7. 发布后点 `Publish` 改为公开，再点 `Share` 取 Share Code 分享给他人用 Share Burn 烧录。

---

## 🔗 相关文档

- 实机验证记录：[../docs/verification.md](../docs/verification.md)
- 通信协议：[../docs/protocol.md](../docs/protocol.md)
- 变更记录：[../CHANGELOG.md](../CHANGELOG.md)
