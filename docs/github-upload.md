# 上传到 GitHub

仓库已就位：<https://github.com/sipjjeo/RoverC-ESPNow-Remote>（public，MIT）。

## 一、仓库信息

| 项 | 值 |
| --- | --- |
| Repository | `sipjjeo/RoverC-ESPNow-Remote` |
| Description | `🤖📡 ESP-NOW 无线遥控麦轮小车 — M5StickC Plus2 主控 + Cardputer ADV / StickS3 遥控端，扫信道自动配对，无需路由/蓝牙/绑定` |
| Visibility | Public |
| License | MIT（`LICENSE` 已就位，Copyright 2026 Michael He） |
| 默认分支 | `main` |

Topics（已设置）：`esp32` `esp-now` `m5stack` `rover` `mecanum` `robot` `cardputer` `stickc` `telemetry` `remote-control` `iot` `embedded`

> 新增 `sticks3` topic 的命令：
> `PUT https://api.github.com/repos/sipjjeo/RoverC-ESPNow-Remote/topics`，body `{"names":["esp32","esp-now","m5stack","rover","mecanum","robot","cardputer","sticks3","stickc","telemetry","remote-control","iot","embedded"]}`

## 二、日常发布流程

### 1. 提交并推送

```bash
cd E:/AI_PROD/M5-RoverC/RoverC-ESPNow-Remote
git add -A
git status              # 确认没有 .pio/ 和 *.bin 混进来
git commit -m "your message"
git push origin main
```

`.gitignore` 已经挡住 `.pio/`、`*.bin`、`*.elf`、`*.map`、`release/*.bin`、`__pycache__/`、`.vscode/`。
`git status` 里看不到这些就说明干净。

### 2. 打 tag 触发自动发布

```bash
git tag -a v3.2.1 -m "v3.2.1: StickS3 遥控端"
git push origin v3.2.1
```

推完 tag，`.github/workflows/release.yml` 会自动编译三端固件、合并成 0x0 起始的完整整包，
挂到 Release 页面。**只需要第一次打 tag 时做这一步**，之后 M5Burner 会自动拉新版本。

### 3. 验证

- Actions 页面两个 workflow 都应该是绿色（`build` 编译三端、`release` 出固件）
- Release 页面应有 3 个附件：
  - `RoverC_Master_merged.bin`
  - `RoverC_Remote_CardputerADV_merged.bin`
  - `RoverC_Remote_StickS3_merged.bin`
- 每个附件下载下来核对 SHA256 与 release notes 一致

## 三、产物格式（重要）

三个附件都是 **完整整包**，烧录地址统一 `0x0`：

| 目标 | 芯片 | bootloader 偏移 | 整包 |
| --- | --- | --- | --- |
| 主控 StickC Plus2 | ESP32 | `0x1000` | `firmware/RoverC_Master_merged.bin` |
| 遥控 A Cardputer ADV | ESP32-S3 | `0x0` | `remote-cardputer/RoverC_Remote_CardputerADV_merged.bin` |
| 遥控 B StickS3 | ESP32-S3 | `0x0` | `remote-sticks3/RoverC_Remote_StickS3_merged.bin` |

每包四段：`bootloader` + `partitions` + `boot_app0` + `app`。

**⚠️ 两个坑**

1. **不要发 `pio run` 出来的 `firmware.bin`**。那只是 app 段，烧到 `0x0` 会
   `Invalid image block, can't boot`（ESP32-S3 尤其容易变砖）。必须用 `merge_bin.py` 合并出的整包。
2. **`boot_app0` 不能少**。它是 `0xe000` 的 OTA 数据分区，分区表 `default_8MB.csv` 里有它，
   不补的话 M5Burner 烧完 OTA 分区是空的 0xFF。

三个工程的 `merge_bin.py` 都会自动找
`~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin` 并补进去。

## 四、认证方式

本机 GitHub 写权限通过 **git credential helper** 提供：

```bash
printf 'protocol=https\nhost=github.com\n\n' | git credential fill
# → username=x-access-token
# → password=github_pat_...
```

拿到 PAT 后可直接调 REST API（建仓库、传附件、改 description/topics 等）：

```bash
TOKEN=$(printf 'protocol=https\nhost=github.com\n\n' | git credential fill | grep password | cut -d= -f2)
curl -H "Authorization: Bearer $TOKEN" https://api.github.com/user
```

上传 release 附件走 `uploads.github.com`：

```bash
curl -X POST \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/octet-stream" \
  -H "X-GitHub-Api-Version: 2022-11-28" \
  --data-binary @dist/RoverC_Master_merged.bin \
  "https://uploads.github.com/repos/sipjjeo/RoverC-ESPNow-Remote/releases/<release_id>/assets?name=RoverC_Master_merged.bin"
```

> ⚠️ WorkBuddy 的 GitHub 连接器是**只读**的（所有写操作返回 `403 Resource not accessible by integration`），
> 且工具集里没有创建 release / 上传附件的能力。写操作一律走上面的 PAT + REST API。

## 五、M5Burner 发布

见 `release/` 目录：

| 文件 | 对应机型 |
| --- | --- |
| `M5BURNER_01_master.md` | 主控 StickC Plus2 |
| `M5BURNER_02_remote.md` | 遥控端 A Cardputer ADV |
| `M5BURNER_03_sticks3.md` | 遥控端 B StickS3 |

封面图由 `tools/make_m5burner_cover.py` 生成（800×600），改 UI 后重新跑一遍即可刷新。

## 六、上传前自查清单

- [x] `LICENSE`（MIT，含 M5_RoverC 归属说明）
- [x] `README.md`（特性 / 硬件 / 产物路径 / 配对原理 / 按键 / 调试 / 踩坑 / 状态 / 目录 / 下载）
- [x] `CHANGELOG.md`（v3.2.1 → v1.0）
- [x] `docs/protocol.md`、`docs/sticks3.md`、`docs/verification.md`、`docs/github-upload.md`
- [x] `docs/*.png`（dashboard / pairing / sticks3_dashboard / 三张 M5Burner 封面）
- [x] `.github/workflows/build.yml`（PR 编译三端）、`release.yml`（打 tag 出整包）
- [x] `.gitignore`（排除 `.pio/`、`*.bin`、`*.elf`、`*.map`、`release/*.bin`、`.vscode/`）
- [x] 三个工程都有 `merge_bin.py`，产物是含 boot_app0 的完整整包
- [x] 三端版本号统一 v3.2.1
- [x] README badge 已指向 `sipjjeo`（无 `<your-name>` 占位符）
