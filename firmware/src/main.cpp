/*
 * ==================================================================
 *  RoverC Master 固件  v3.3.0  (ESP-NOW + 信道自动配对 + 舵机夹爪)
 *  硬件: M5StickC Plus2 (K016-P2) 直插 RoverC (K036) / RoverC Pro (K036-B) 底座
 *  链路: ESP-NOW  <->  M5Stack Cardputer ADV / StickS3 遥控端
 *        同时保留 USB 串口 ASCII 调试通道
 * ==================================================================
 *  接线 / 总线:
 *    RoverC HAT: SCL=G26, SDA=G0, 5V, GND   地址 0x38
 *  ⚠ Plus2 的 G0 兼作麦克风 CLK, 必须关闭 internal_mic
 *  ⚠ Plus2 无 AXP192, 必须把 HOLD(G4) 拉高
 *  ⚠ M5Unified: 内部 I2C=Wire1(21/22), HAT=Wire(0/26), 互不冲突
 *
 *  舵机夹爪 (仅 RoverC Pro, 标准版无此机构):
 *    舵机接在底座 "舵机接口 1" -> I2C 寄存器 0x10 (角度模式)
 *    SG92R 机械行程只有 0-45 度(500-1000us), 硬限幅在 RC_GRIP_MAX_DEG
 *    协议里只有 setServoAngle() 可用: 官方 setServoPulse() 只写 1 字节
 *    且字节序与协议大端要求相反, 属于官方库的 bug
 * ==================================================================
 *  信道配对 (v3 核心):
 *    1. 上电先读 NVS 里上次锁定的信道, 直接在那个信道上听 3 秒
 *    2. 听不到就把信道从 1 扫到 13, 每档停留 RC_PAIR_DWELL_MS,
 *       期间广播 rc_beacon_t(带自己的 MAC 和当前信道)
 *    3. 收到遥控端的 rc_cmd_t / rc_hello_t 即锁定该信道, 写入 NVS, 蜂鸣
 *    4. 锁定后每 250ms 广播一次 beacon, 遥控端靠它做重连
 *    5. 超过 RC_REPAIR_MS 收不到指令 -> 自动回到扫描
 *  长按 A 键 1.2s = 强制重新配对
 * ==================================================================
 */

#include <Arduino.h>
#include <M5Unified.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include "M5_RoverC.h"
#include "rc_proto.h"

// ---------------- 可调参数 ----------------
static const int PIN_SDA = 0;
static const int PIN_SCL = 26;
static const int PIN_HOLD = 4;

static const uint32_t TELEM_MS = 200;      // 回传周期
static const uint32_t UI_MS = 200;         // 刷屏周期
static const uint32_t MOTOR_MS = 20;       // 电机下发 50Hz
static const uint32_t REPROBE_MS = 2000;   // 未连上时重探 0x38
static const float SMOOTH_TAU_S = 0.08f;   // 速度平滑
// ------------------------------------------

M5_RoverC rover;
Preferences prefs;

bool roverOk = false;
bool estop = false;
int limitPct = 100;
int tgtX = 0, tgtY = 0, tgtZ = 0;
float outX = 0, outY = 0, outZ = 0;
uint32_t lastCmdMs = 0;
uint32_t lastTelemMs = 0;
uint32_t lastUiMs = 0;
uint32_t lastSmoothUs = 0;
uint32_t rxFrames = 0, rxRate = 0, lastRateMs = 0;
uint32_t i2cErrors = 0, loopHz = 0;
int lastSentX = 999, lastSentY = 999, lastSentZ = 999;

// ---- 舵机夹爪 (RoverC Pro 才有, 标准版写寄存器无人应答也无副作用) ----
// 当前实际角度 / 目标角度, 0xFF 表示从未写过舵机
uint8_t gripDeg = 0xFF;        // 已经下发到舵机的角度
uint8_t gripTarget = RC_GRIP_OPEN_DEG;
uint8_t gripCmd = RC_GRIP_HOLD; // 最近一次收到的夹爪指令
bool    gripSupported = false;  // 舵机寄存器写入成功过
bool    gripPending = false;    // 有待下发的夹爪动作
uint32_t gripMoveMs = 0;        // 夹爪正在运动的时间窗(用于轮速降额)

// ---- 信道配对状态 ----
enum LinkState { ST_SCAN = 0, ST_LINKED = 1 };
volatile LinkState linkState = ST_SCAN;
volatile uint8_t curCh = RC_CH_DEFAULT;    // 当前射频信道
uint8_t savedCh = 0;                       // NVS 里记住的信道, 0=没有
uint8_t scanCh = RC_CH_MIN;
uint32_t chDwellMs = 0;
uint32_t dwellNow = RC_PAIR_DWELL_MS;      // 每档实际驻留, 带随机抖动
uint32_t lastBeaconMs = 0;
uint32_t pairCount = 0;
uint8_t masterMac[6] = {0};
int8_t peerRssi = 0;

// ESP-NOW 接收上下文
volatile uint32_t lastRxMs = 0;
volatile uint16_t lastSeq = 0;
uint16_t teleSeq = 0, beaconSeq = 0;

// 回调里只置标志, 重活(NVS 写/蜂鸣/切信道)全部在 loop 里做
volatile bool pendingLock = false;
volatile uint8_t pendingLockCh = 0;
volatile uint8_t pendingLockWhy = 0;   // 1=cmd 2=hello

char lineBuf[48];
uint8_t lineLen = 0;
uint32_t bootMs = 0;

static inline int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// ================= 信道 =================
static void setChannel(uint8_t ch) {
    if (ch < RC_CH_MIN || ch > RC_CH_MAX) ch = RC_CH_DEFAULT;
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    curCh = ch;
}

// ================= I2C / 电机 =================
static bool probeRover() {
    Wire.beginTransmission(ROVER_ADDRESS);
    return Wire.endTransmission() == 0;
}

static void pushMotor() {
    if (!roverOk || estop) {
        if (lastSentX || lastSentY || lastSentZ) {
            rover.setSpeed(0, 0, 0);
            lastSentX = lastSentY = lastSentZ = 0;
        }
        return;
    }
    // 夹爪动作期间降轮速: 700mAh 电池同时供 4 电机 + 舵机,
    // 满载叠加容易把母线电压拉低导致欠压复位 / 电机变慢
    int lim = limitPct;
    if (gripMoveMs && (millis() - gripMoveMs) < 400) {
        if (lim > 30) lim = 30;
    }
    float k = lim / 100.0f;
    int x = clampi((int)lroundf(outX * k), -100, 100);
    int y = clampi((int)lroundf(outY * k), -100, 100);
    int z = clampi((int)lroundf(outZ * k), -100, 100);
    if (x == lastSentX && y == lastSentY && z == lastSentZ) return;
    rover.setSpeed(x, y, z);
    if (!probeRover()) {
        i2cErrors++;
        roverOk = false;
    }
    lastSentX = x;
    lastSentY = y;
    lastSentZ = z;
}

// ================= 舵机夹爪 (RoverC Pro) =================
// 舵机走 I2C 0x38 的 0x10 寄存器(角度模式)。
// 注意: 官方库的 setServoPulse() 有 bug(只写 1 字节 + 小端),
//       所以这里只用 setServoAngle(), 脉宽模式不要用。
static void gripSetTarget(uint8_t deg) {
    uint8_t d = rc_grip_deg(deg);          // 硬限幅 0..45
    if (gripDeg != 0xFF && abs((int)d - (int)gripDeg) < RC_GRIP_DEADBAND) {
        return;                              // 死区内不动, 省 I2C 也防舵机抖
    }
    gripTarget = d;
    gripPending = true;
}

// 实际写舵机。必须在主循环里调, 不能放 ESP-NOW 回调(高优先级 WiFi 任务)
static void pushGripper() {
    if (!gripPending) return;
    if (!roverOk) return;                    // 底座不在线, 等下次
    gripPending = false;
    uint8_t d = rc_grip_deg(gripTarget);
    rover.setServoAngle(0, d);              // pos=0 -> 寄存器 0x10 (舵机接口1)
    gripDeg = d;
    gripSupported = true;
    gripMoveMs = millis();
    Serial.printf("[GRIP] servo -> %u deg\n", (unsigned)d);
}

// ================= ESP-NOW =================
// 广播 peer 的 channel 填 0 = 跟随当前射频信道, 扫描换台时不用重建 peer
static void addBroadcastPeer() {
    esp_now_peer_info_t p{};
    memset(&p, 0, sizeof(p));
    memset(p.peer_addr, 0xFF, 6);
    p.channel = 0;
    p.encrypt = false;
    p.ifidx  = WIFI_IF_STA;
    if (esp_now_is_peer_exist(p.peer_addr)) esp_now_del_peer(p.peer_addr);
    esp_now_add_peer(&p);
}

static void broadcast(const void *data, size_t len) {
    uint8_t bc[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    esp_now_send(bc, (const uint8_t *)data, len);
}

static void sendBeacon() {
    rc_beacon_t b{};
    b.magic = RC_MAGIC;
    b.ver   = RC_VER;
    b.type  = RC_PKT_BEACON;
    b.ch    = curCh;
    memcpy(b.mac, masterMac, 6);
    b.i2cOk = roverOk ? 1 : 0;
    b.bat   = (uint8_t)constrain((int)M5.Power.getBatteryLevel(), 0, 100);
    b.uptime_s = (uint16_t)((millis() - bootMs) / 1000);
    b.seq   = beaconSeq++;
    b.chk   = rc_checksum((const uint8_t *)&b, sizeof(b));
    broadcast(&b, sizeof(b));
}

static void sendTelemetry() {
    rc_tele_t t{};
    t.magic = RC_MAGIC;
    t.ver   = RC_VER;
    t.type  = RC_PKT_TELE;
    t.x = (int8_t)lroundf(outX);
    t.y = (int8_t)lroundf(outY);
    t.z = (int8_t)lroundf(outZ);
    t.limit = (uint8_t)limitPct;
    t.estop = estop ? 1 : 0;
    t.i2cOk = roverOk ? 1 : 0;
    t.bat   = (uint8_t)constrain((int)M5.Power.getBatteryLevel(), 0, 100);
    t.mv    = (int16_t)constrain((int)M5.Power.getBatteryVoltage(), 0, 5000);
    t.ch    = curCh;
    t.rssi  = peerRssi;
    t.gripDeg = gripDeg;                  // 夹爪当前实际角度, 0xFF = 没写过
    t.gripOk  = gripSupported ? 1 : 0;
    t.seq   = teleSeq++;
    t.chk   = rc_checksum((const uint8_t *)&t, sizeof(t));
    broadcast(&t, sizeof(t));
}

static void lockChannel(uint8_t ch, const char *why) {
    if (ch < RC_CH_MIN || ch > RC_CH_MAX) return;
    setChannel(ch);
    linkState = ST_LINKED;
    pairCount++;
    if (savedCh != ch) {
        savedCh = ch;
        prefs.putUChar("ch", ch);
    }
    Serial.printf("[PAIR] locked ch=%d (%s), saved\n", ch, why);
    M5.Speaker.tone(2600, 70);
    delay(60);
    M5.Speaker.tone(3200, 90);
    lastUiMs = 0;
}

static void startScan() {
    linkState = ST_SCAN;
    // 起始信道随机: 两端若都从 1 开始且驻留时间相同, 相位会锁死永远碰不上
    scanCh = RC_CH_MIN + (esp_random() % (RC_CH_MAX - RC_CH_MIN + 1));
    chDwellMs = 0;
    dwellNow = RC_PAIR_DWELL_MS;
    tgtX = tgtY = tgtZ = 0;
    Serial.println("[PAIR] scanning ch 1..13");
}

static void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
    if (len < 4) return;
    if (data[0] != RC_MAGIC || data[1] != RC_VER) return;

    uint8_t type = data[2];

    if (type == RC_PKT_CMD) {
        if (len != sizeof(rc_cmd_t)) return;
        rc_cmd_t c;
        memcpy(&c, data, sizeof(c));
        if (c.chk != rc_checksum(data, sizeof(c))) return;

        if (linkState != ST_LINKED) {
            pendingLockCh  = curCh;
            pendingLockWhy = 1;
            pendingLock    = true;
        }

        tgtX = clampi(c.x, -100, 100);
        tgtY = clampi(c.y, -100, 100);
        tgtZ = clampi(c.z, -100, 100);
        limitPct = clampi(c.limit ? c.limit : 100, 10, 100);

        // ---- 夹爪 (RoverC Pro) ----
        // 只在 flags 带 GRIP 位时才处理, 且用边沿语义:
        // HOLD 表示"保持当前角度", 丢包时夹爪不会跳到未知角度。
        if (c.flags & RC_FLAG_GRIP) {
            gripCmd = c.gripper;
            if (gripCmd == RC_GRIP_OPEN) {
                gripSetTarget(RC_GRIP_OPEN_DEG);
            } else if (gripCmd == RC_GRIP_CLOSE) {
                gripSetTarget(RC_GRIP_CLOSE_DEG);
            } else if (c.gripDeg != 0xFF && c.gripDeg <= RC_GRIP_MAX_DEG) {
                gripSetTarget(c.gripDeg);    // 细调: 遥控端给了具体角度
            }
        }

        if (c.flags & RC_FLAG_ESTOP) {
            tgtX = tgtY = tgtZ = 0;
            estop = true;
        } else if (estop) {
            estop = false;
        }
        lastCmdMs = millis();
        lastRxMs  = lastCmdMs;
        lastSeq   = c.seq;
        rxFrames++;
    } else if (type == RC_PKT_HELLO) {
        if (len != sizeof(rc_hello_t)) return;
        rc_hello_t h;
        memcpy(&h, data, sizeof(h));
        if (h.chk != rc_checksum(data, sizeof(h))) return;
        // 遥控端在找主控: 只有当前信道正好对上才可能收到
        if (linkState != ST_LINKED) {
            pendingLockCh  = curCh;
            pendingLockWhy = 2;
            pendingLock    = true;
        }
        lastRxMs = millis();
    }
}

static void initEspNow() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(50);
    esp_wifi_set_ps(WIFI_PS_NONE);   // 关 modem sleep, 否则 ESP-NOW 收包丢得厉害
    WiFi.macAddress(masterMac);
    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESPNOW] init FAILED");
        return;
    }
    esp_now_register_recv_cb(onRecv);
    addBroadcastPeer();
    Serial.printf("[ESPNOW] ready mac=%s\n", WiFi.macAddress().c_str());
}

// ================= 串口调试通道 =================
static void handleLine(char *s) {
    if (s[0] == 'V' && s[1] == ',') {
        int x = 0, y = 0, z = 0;
        if (sscanf(s, "V,%d,%d,%d", &x, &y, &z) >= 2) {
            tgtX = clampi(x, -100, 100);
            tgtY = clampi(y, -100, 100);
            tgtZ = clampi(z, -100, 100);
            lastCmdMs = millis();
            rxFrames++;
        }
    } else if (s[0] == 'S') {
        tgtX = tgtY = tgtZ = 0;
        outX = outY = outZ = 0;
        rover.setSpeed(0, 0, 0);
        lastSentX = lastSentY = lastSentZ = 0;
        lastCmdMs = millis();
    } else if (s[0] == 'X') {
        estop = !estop;
        if (estop) tgtX = tgtY = tgtZ = 0;
        M5.Speaker.tone(estop ? 1200 : 2200, 80);
    } else if (s[0] == 'L' && s[1] == ',') {
        int n = 0;
        if (sscanf(s, "L,%d", &n) == 1) limitPct = clampi(n, 10, 100);
    } else if (s[0] == 'G' && s[1] == ',') {
        // 串口调试夹爪: G,open | G,close | G,<角度>
        if (s[2] == 'o')      gripSetTarget(RC_GRIP_OPEN_DEG);
        else if (s[2] == 'c') gripSetTarget(RC_GRIP_CLOSE_DEG);
        else {
            int n = 0;
            if (sscanf(s + 2, "%d", &n) == 1) gripSetTarget((uint8_t)n);
        }
    } else if (s[0] == 'P') {
        startScan();          // 串口 P = 强制重新配对
    } else if (s[0] == 'B') {
        M5.Speaker.tone(1800, 60);
    }
}

static void pollSerial() {
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            lineBuf[lineLen] = 0;
            if (lineLen) handleLine(lineBuf);
            lineLen = 0;
        } else if (lineLen < sizeof(lineBuf) - 1) {
            lineBuf[lineLen++] = c;
        } else {
            lineLen = 0;
        }
    }
}

static void sendSerialStatus() {
    uint8_t gch = 0;
    wifi_second_chan_t gsec;
    esp_wifi_get_channel(&gch, &gsec);      // 射频真实信道, 用来判断 set_channel 有没有生效
    Serial.printf("S,ch=%d,gch=%d,link=%d,i2c=%d,bat=%d,mv=%d,x=%d,y=%d,z=%d,lim=%d,estop=%d,grip=%d,gripok=%d,rx=%lu,hz=%lu,err=%lu,pair=%lu,saved=%d\n",
                  curCh, (int)gch, linkState == ST_LINKED ? 1 : 0, roverOk ? 1 : 0,
                  (int)M5.Power.getBatteryLevel(), (int)M5.Power.getBatteryVoltage(),
                  (int)outX, (int)outY, (int)outZ, limitPct,
                  estop ? 1 : 0,
                  (gripDeg == 0xFF) ? -1 : (int)gripDeg,
                  gripSupported ? 1 : 0,
                  (unsigned long)rxRate, (unsigned long)loopHz,
                  (unsigned long)i2cErrors, (unsigned long)pairCount, (int)savedCh);
}

// ================= UI =================
static void drawUi() {
    auto d = &M5.Display;
    bool linked = (linkState == ST_LINKED);
    d->setTextSize(1);

    d->setTextColor(TFT_WHITE, TFT_BLACK);
    d->setCursor(0, 4);
    d->printf("ROVERC MASTER   ");

    d->setCursor(0, 22);
    d->setTextColor(roverOk ? TFT_GREEN : TFT_RED, TFT_BLACK);
    d->printf("I2C:%s ", roverOk ? "OK " : "NG!");
    d->setTextColor(linked ? TFT_CYAN : TFT_ORANGE, TFT_BLACK);
    d->printf("CH%02d", curCh);
    d->setTextColor(linked ? TFT_CYAN : TFT_ORANGE, TFT_BLACK);
    d->print(linked ? " LK" : " SC");

    d->setTextColor(TFT_WHITE, TFT_BLACK);
    d->setCursor(0, 42);
    d->printf("X%+4d Y%+4d Z%+4d ", (int)outX, (int)outY, (int)outZ);

    d->setCursor(0, 58);
    d->printf("LIM %3d%%  RX %2luHz  ", limitPct, (unsigned long)rxRate);

    d->setCursor(0, 76);
    if (estop) {
        d->setTextColor(TFT_RED, TFT_BLACK);
        d->print("   ** E-STOP **     ");
    } else if (linked) {
        d->setTextColor(TFT_GREEN, TFT_BLACK);
        d->print("   RUN              ");
    } else {
        d->setTextColor(TFT_ORANGE, TFT_BLACK);
        d->print("   PAIRING...       ");
    }

    d->setTextColor(TFT_YELLOW, TFT_BLACK);
    d->setCursor(0, 94);
    d->printf("BAT %3d%%  %4dmV   ", (int)M5.Power.getBatteryLevel(),
              (int)M5.Power.getBatteryVoltage());

    d->setTextColor(TFT_DARKGREY, TFT_BLACK);
    d->setCursor(0, 112);
    if (linked) d->printf("peer ok  pair#%lu ", (unsigned long)pairCount);
    else        d->printf("scan ch%02d sav%d ", curCh, (int)savedCh);

    // ---------- 夹爪状态 (RoverC Pro) ----------
    d->setCursor(0, 128);
    if (gripDeg == 0xFF) {
        d->setTextColor(TFT_DARKGREY, TFT_BLACK);
        d->print("GRIP  --    ");
    } else {
        // 角度条: 0..45 度映射到 0..40 px
        int w = gripDeg * 40 / RC_GRIP_MAX_DEG;
        d->setTextColor(TFT_DARKGREY, TFT_BLACK);
        d->print("GRIP ");
        d->setTextColor(gripCmd == RC_GRIP_CLOSE ? TFT_ORANGE : TFT_CYAN, TFT_BLACK);
        d->printf("%2u", (unsigned)gripDeg);
        d->setTextColor(TFT_DARKGREY, TFT_BLACK);
        d->print(" ");
        d->fillRect(50, 129, 40, 8, 0x2124);
        d->fillRect(50, 129, w, 8, gripCmd == RC_GRIP_CLOSE ? TFT_ORANGE : TFT_CYAN);
        d->setTextColor(TFT_DARKGREY, TFT_BLACK);
        d->setCursor(94, 128);
        d->print("deg");
    }
}

// ================= setup / loop =================
void setup() {
    pinMode(PIN_HOLD, OUTPUT);
    digitalWrite(PIN_HOLD, HIGH);

    auto cfg = M5.config();
    cfg.internal_mic = false;   // 释放 G0 给 HAT I2C
    M5.begin(cfg);
    bootMs = millis();

    M5.Display.setRotation(0);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextSize(1);
    M5.Display.setCursor(4, 60);
    M5.Display.print("init RoverC...");

    roverOk = rover.begin(&Wire, PIN_SDA, PIN_SCL);
    if (roverOk) rover.setSpeed(0, 0, 0);

    // 夹爪初始状态: 张开。RoverC Pro 写了会动, 标准版写了没人应答也无副作用。
    gripTarget = RC_GRIP_OPEN_DEG;
    gripPending = false;
    gripDeg = 0xFF;
    gripSupported = false;

    Serial.begin(115200);
    delay(100);
    Serial.println("\n[RoverC] master v3.3.0 (ESP-NOW + channel pairing + gripper)");

    prefs.begin("roverc", false);
    savedCh = prefs.getUChar("ch", 0);
    Serial.printf("[PAIR] saved ch=%d\n", (int)savedCh);

    initEspNow();
    setChannel(savedCh ? savedCh : RC_CH_DEFAULT);
    if (!savedCh) startScan();
    lastCmdMs = millis();
    lastBeaconMs = millis();

    M5.Display.fillScreen(TFT_BLACK);
    drawUi();
    M5.Speaker.tone(2000, 60);
    Serial.printf("[RoverC] ready, I2C=%s, ch=%d\n", roverOk ? "OK" : "FAIL", curCh);
}

void loop() {
    static uint32_t loopCnt = 0, lastLoopMs = 0;
    loopCnt++;
    if (millis() - lastLoopMs >= 1000) {
        loopHz = loopCnt;
        loopCnt = 0;
        lastLoopMs = millis();
    }

    M5.update();
    pollSerial();

    // 收到握手帧 -> 在主循环里锁定信道(含 NVS 写入与蜂鸣)
    if (pendingLock) {
        pendingLock = false;
        if (linkState != ST_LINKED) {
            lockChannel(pendingLockCh, pendingLockWhy == 1 ? "cmd" : "hello");
            if (pendingLockWhy == 2) {
                sendBeacon();      // 立刻回一帧, 让遥控端马上确认
            }
        }
    }

    // ---- 按键 ----
    static bool aLatched = false;

    if (M5.BtnA.wasClicked() && !aLatched) {   // A 短按: 循环限速
        limitPct = (limitPct == 100) ? 70 : (limitPct == 70) ? 50 : (limitPct == 50) ? 30 : 100;
        M5.Speaker.tone(2400, 40);
        lastUiMs = 0;
    }
    // 长按 A(1.2s): 强制重新配对, 只在按下期间触发一次
    if (M5.BtnA.pressedFor(1200)) {
        if (!aLatched) {
            aLatched = true;
            M5.Speaker.tone(1400, 120);
            startScan();
            chDwellMs = 0;
        }
    } else if (M5.BtnA.isReleased()) {
        aLatched = false;
    }
    if (M5.BtnB.wasClicked()) {          // B: 急停
        estop = !estop;
        if (estop) tgtX = tgtY = tgtZ = 0;
        M5.Speaker.tone(estop ? 1200 : 2200, 80);
        lastUiMs = 0;
    }

    // 主控本地也能开合夹爪(方便调试, 无需遥控端配合)
    // 用法: 主控上短按 B 键的同时... 这里改用串口 G,open / G,close
    // 遥控端是主入口, 主控只做被动执行

    // ---- 信道配对状态机 ----
    if (linkState == ST_SCAN) {
        // 扫描期每 150ms 喊一次, 别只在换台瞬间喊两嗓子
        if (millis() - lastBeaconMs >= 150) {
            lastBeaconMs = millis();
            sendBeacon();
        }
        if (millis() - chDwellMs >= dwellNow) {
            chDwellMs = millis();
            // 驻留时间抖动: 打破两端同周期的相位锁定
            dwellNow = RC_PAIR_DWELL_MS + (esp_random() % 160);
            scanCh = (scanCh >= RC_CH_MAX) ? RC_CH_MIN : (scanCh + 1);
            setChannel(scanCh);
            sendBeacon();                 // 每档喊两嗓子
            sendBeacon();
            lastBeaconMs = millis();
            lastUiMs = 0;
        }
    } else {
        if (millis() - lastCmdMs > RC_REPAIR_MS) {
            Serial.println("[PAIR] link lost, rescan");
            M5.Speaker.tone(900, 120);
            startScan();
            chDwellMs = 0;
        }
    }

    // 链路看门狗
    if (millis() - lastCmdMs > RC_LINK_TIMEOUT) {
        tgtX = tgtY = tgtZ = 0;
    }

    // 速度平滑
    uint32_t now = micros();
    float dt = (now - lastSmoothUs) / 1e6f;
    lastSmoothUs = now;
    if (dt > 0.2f) dt = 0.2f;
    float a = 1.0f - expf(-dt / SMOOTH_TAU_S);
    outX += (tgtX - outX) * a;
    outY += (tgtY - outY) * a;
    outZ += (tgtZ - outZ) * a;

    // 电机 50Hz
    static uint32_t lastMotorMs = 0;
    if (millis() - lastMotorMs >= MOTOR_MS) {
        lastMotorMs = millis();
        pushMotor();
        pushGripper();      // 舵机写也放主循环, 不放 WiFi 回调
    }

    // 底座重探
    static uint32_t lastProbeMs = 0;
    if (!roverOk && millis() - lastProbeMs >= REPROBE_MS) {
        lastProbeMs = millis();
        if (probeRover()) {
            roverOk = true;
            rover.setSpeed(0, 0, 0);
            lastSentX = lastSentY = lastSentZ = 0;
            M5.Speaker.tone(2000, 60);
            lastUiMs = 0;
            Serial.println("[RoverC] RoverC re-connected (0x38)");
        }
    }

    // 心跳广播
    if (millis() - lastBeaconMs >= RC_BEACON_MS) {
        lastBeaconMs = millis();
        sendBeacon();
    }

    if (millis() - lastRateMs >= 1000) {
        rxRate = rxFrames;
        rxFrames = 0;
        lastRateMs = millis();
    }

    if (millis() - lastTelemMs >= TELEM_MS) {
        lastTelemMs = millis();
        if (linkState == ST_LINKED) sendTelemetry();
    }
    if (millis() - lastUiMs >= UI_MS) {
        lastUiMs = millis();
        drawUi();
    }

    static uint32_t lastDbgMs = 0;
    if (millis() - lastDbgMs >= 1000) {
        lastDbgMs = millis();
        sendSerialStatus();
    }
}