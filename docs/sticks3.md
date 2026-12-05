# StickS3 遥控端

同一套协议、同一套配对逻辑的第二个遥控端实现。**主控固件零改动**——`firmware/` 一行没动，StickS3 与 Cardputer ADV 可以互换使用，也可以同时在场（谁先握手谁连上）。

## 为什么单独做一支

Cardputer ADV 的优势是 56 键键盘，代价是体积大、必须双手拿。StickS3 只有 48×24×15mm，单手可握、背后有磁铁，适合"掏出来就能开"的场景。代价是没有键盘，所以操作全部压到两个按键 + 体感。

| | Cardputer ADV | StickS3 |
| --- | --- | --- |
| 屏幕 | 240×135 横屏 | **135×240 竖屏** |
| 输入 | 56 键 + BMI270 | **KEY1/KEY2 + BMI270** |
| 内存 | 8MB Flash / 无 PSRAM | 8MB Flash / **8MB PSRAM** |
| 音频 | ES8311 + 喇叭 | ES8311 + 喇叭 + **MEMS 麦克风** |
| 特殊 | — | **IR TX/RX**、Hat2-Bus、磁吸背板 |
| 电池 | 1500mAh | 250mAh |

## 操作映射

| 操作 | 功能 | 对应 Cardputer 的键 |
| --- | --- | --- |
| **KEY1 短按** | 急停锁切换 | `X` |
| **KEY1 长按 1.2s** | 强制重新配对 | `P` |
| **KEY2 短按** | 限速 30→50→70→85→100 循环 | `G` |
| **KEY2 长按 0.8s** | 体感归零校准（平放） | `C` |
| 摇晃设备 | 手势急停 | 摇晃设备 |

上电自动进体感模式并做一次归零校准，不需要先按键。`X/Y/Z` 三轴全部由倾角和角速度给出，没有键盘也能做全向运动 + 原地旋转。

## 界面

![sticks3](sticks3_dashboard.png)

135×240 竖排：顶部状态条（信道 / 链路格数 / 电量）→ 状态横幅（`TILT RUN` / `E-STOP` / `NO LINK`）→ X/Y/Z 双向条形 → 限速 → 四轮输出 → 链路质量与姿态角 → 按键提示。

预览由 `tools/render_sticks3.py` 按固件里的真实坐标渲染，改 UI 后跑一次就能看出有没有越界。

## 硬件特性盘点

StickS3 比 StickC 系列多出来的东西不少，下面按"已经在用 / 值得加 / 暂不建议"分三类。

### 已经在用

| 特性 | 用法 |
| --- | --- |
| BMI270 (0x68, SCL=G48/SDA=G47) | 三轴倾角 → 平移，角速度 → 旋转；摇晃手势 → 急停 |
| ST7789P3 135×240 | 20Hz 全屏推屏（64KB sprite，内部 RAM 够，无需 PSRAM） |
| ES8311 + AW8737 | 配对成功双音、急停/校准/换挡提示音 |
| M5PM1 (0x6e) | 电量百分比、充电状态，随心跳一起上报 |

### 值得加（按性价比排序）

1. **麦克风做拍手急停**：ES8311 已经在跑，读 I2S 能量谱，短时高频能量突增即判定。双手都被占住时，这是比"摇晃"更自然的紧急停车手势。要注意误触发，得配 300ms 内的二次确认。
2. **PSRAM 双缓冲**：现在 20Hz 直接推屏，单缓冲在推屏瞬间会阻塞采样。开 `board_build.arduino.memory_type = qio_opi` 后在 PSRAM 里开两块 sprite 交替推，能消掉这几十毫秒的采样空洞。这也是我把 PSRAM 配置留在 `platformio.ini` 里注释着的原因——等实测确认 PSRAM 起来再开，不要在没上机的板子上赌启动参数。
3. **Hat2-Bus 接摇杆或编码器**：16P 排针里有 G5/G4/G6/G1/G7/G8/G43/G44/G2/G3，足够挂一个模拟摇杆（双 ADC）+ 按键。这样能补回键盘那种"连续线性输入"，比体感更适合精细走位。
4. **PM1 低功耗档**：官方给的 L1 档 52µA、L2 档 102µA，比全载 519mA 低三个数量级。做"长时间待机、按 KEY1 唤醒"的固件时可以直接用。
5. **IR 做备用链路**：IR_TX=G46 / IR_RX=G42，速率低但抗 WiFi 干扰，可作为 ESP-NOW 完全失联时的应急通道（比如只传"停车"一个命令）。

### 暂不建议

- **IR 当主链路**：红外需要视距、速率低（NEC 协议约 1kbps 量级），而且官方明确两条限制——接收必须走 ESP32 的 **RMT 外设**（不能用 GPIO 中断），并且**用接收功能时必须关掉功放**。跟"50Hz 遥控"的需求不匹配。
- **麦克风做语音指令**：需要 esp-sr / WakeNet 模型，8MB Flash 塞得下但会吃掉大部分空间，且唤醒词识别在 240MHz 单核跑实时性吃紧。等有了明确的交互设计再说。
- **BLE HID 手柄**：技术上可行，但会把链路从"点对点直连"变成"要配对、要重连"，退回到当初放弃蓝牙的老路。

### 引脚备忘

| 功能 | 引脚 |
| --- | --- |
| LCD | MOSI=G39 SCK=G40 RS=G45 CS=G41 RST=G21 BL=G38 |
| IMU / PMIC | SCL=G48 SDA=G47（BMI270 0x68、M5PM1 0x6e） |
| 音频 | MCLK=G18 DOUT=G14 BCLK=G17 LRCK=G15 DIN=G16 |
| 按键 | KEY1=G11 KEY2=G12 |
| 红外 | TX=G46 RX=G42 |
| Grove | G9 / G10 |

⚠️ **EXT_5V 默认是输入模式**，红外收发器和 Grove 的 5V 都被关着。要用红外必须先 `M5.Power.setExtOutput(true)`，而且此时不能再从 Grove 口灌电，否则有短路风险。

## 编译烧录

```bash
cd remote-sticks3
pio run
pio run -t upload
```

和另外两个工程共用 `shared/rc_proto.h`，协议版本必须一致。

⚠️ **烧完必须断电重启一次**。StickS3 走的是 ESP32-S3 内置的 USB-Serial-JTAG，`esptool` 收尾那句 `Hard resetting via RTS pin...` 在这条通路上是空的——没有物理 RTS 引脚，芯片会一直停在下载模式：

```
rst:0x15 (USB_UART_CHIP_RESET), boot:0x0 (DOWNLOAD(USB/UART0))
waiting for download
```

`--after hard_reset`、`--after soft_reset`（S3 不支持，只给 ESP8266）、手动摆 DTR/RTS 四种组合，实测全部回不到应用模式。**拔掉 USB 再插回**（板子有 250mAh 电池，拔线不等于断电，要用电源键彻底关一次）之后才会出现：

```
rst:0x15 (USB_UART_CHIP_RESET), boot:0x8 (SPI_FAST_FLASH_BOOT)
load:0x3fce3808,len:0x4bc
entry 0x403c98d0
[remote] RoverC Remote v3.1 (StickS3, ch pairing)
```

看到 `boot:0x0` 就是没跑起来，别去怀疑代码。

## 实机验证（2026-12-05）

COM11 上实测，主控在场（`00:4B:12:C3:C7:54`）：

| 项目 | 结果 | 证据 |
| --- | --- | --- |
| 板型识别 | ✅ | `[remote] board=26  size=135x240`（`board_M5StickS3`） |
| 屏幕尺寸 | ✅ | 135×240，sprite 按该尺寸创建成功、无分配失败 |
| IMU | ✅ | `[remote] IMU=BMI270 OK`，倾角输出随姿态变化（`x=100,y=70,z=21`） |
| NVS 记忆信道 | ✅ | `[remote] saved ch=2`，开机直接试听 ch=2 |
| 信道配对 | ✅ | `[PAIR] locked ch=2 via beacon`，同时也收到过 `via tele` |
| 单播切换 | ✅ | `[LINK] peer 00:4B:12:C3:C7:54 added, cmd -> unicast` |
| 链路质量 | ✅ | `link=1,lq=100`（偶有 80），`state=try→linked` 转换正常 |
| 按键 KEY1 | ✅ | 连续三次 `[KEY] estop=0` / `[KEY] estop=1` 交替 |
| 姿态回中 | ✅ | 松手后 `x/y/z` 平滑回 0 |
| 电池 | ✅ | `bat=71~100`，`chg=0/1` 随插拔变化（M5PM1 读数正常） |
| 发包速率 | ⚠️ | `tx=38~40Hz`，协议目标是 50Hz |
| 按键 KEY2 | ⚠️ | 本次日志里没有 `[KEY] limit=` / `[KEY] calibrate` 事件，待复测 |
| 实机视觉 | ⚠️ | 布局用 `tools/render_sticks3.py` 按真实坐标核对过，屏幕肉眼看尚未逐项确认 |
| 250mAh 续航 | ⚠️ | 未做长跑测试 |

完整日志与排查过程见 [verification.md](verification.md)。

## 剩余待办

- [ ] `tx` 只有 38~40Hz：查是 `esp_now_send` 阻塞、还是 20Hz 刷屏占用了单核时间片
- [ ] KEY2 事件复测（短按换挡 / 长按校准）
- [ ] 实机肉眼确认 135×240 布局没有越界、字体基线没被裁
- [ ] 250mAh 电池下 50Hz 发送 + 20Hz 刷屏的续航实测（估计 1.5~2h）
- [ ] 体感手感微调：StickS3 比 Cardputer 轻，同一套角度死区可能需要放宽