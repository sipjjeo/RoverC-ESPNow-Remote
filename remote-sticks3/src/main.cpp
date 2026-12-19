/*
 * ==================================================================
 *  RoverC Remote  v3.2.1  -   M5Stack StickS3  (K150)
 *  ESP-NOW 信道自动配对 + 135x240 仪表盘 + BMI270 体感控制
 * ==================================================================
 *  硬件: ESP32-S3-PICO-1-N8R8 / 8MB Flash / 8MB PSRAM
 *        1.14" ST7789P3 135x240 / BMI270 / ES8311+AW8737 / M5PM1
 *  链路: 与 Cardputer ADV 遥控端完全一致 (协议 v3, 同一份 rc_proto.h)
 *        本机发 CMD 50Hz -> RoverC 主控; 收 TELE 5Hz / BEACON 4Hz
 *
 *  与 Cardputer ADV 的区别: 没有键盘, 操作全部压到两个按键 + 体感
 *    KEY1 (BtnA) 短按   急停锁切换
 *    KEY1 (BtnA) 长按   1.2s 强制重新配对 (与主控同手感)
 *    KEY2 (BtnB) 短按   限速档位 30/50/70/85/100 循环
 *    KEY2 (BtnB) 长按   0.8s 体感归零校准(平放)
 *    摇晃设备           手势急停
 *  上电自动进体感模式并做一次归零校准, 所以拿起来就能用。
 * ==================================================================
 */

#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <math.h>
#include "rc_proto.h"

// ---------------- 配色 ----------------
#define C_BG 0x0861
#define C_HDR 0x18E3
#define C_DIM 0x7BEF
#define C_X 0x07FF
#define C_Y 0xFFE0
#define C_Z 0xFD20
#define C_GRN 0x2FE6
#define C_ORG 0xFC60
#define C_RED 0xF800
#define C_WHT 0xFFFF

// ---------------- 体感参数 ----------------
static const float TILT_DZ_ANGLE = 4.0f;    // 角度死区(度)
static const float TILT_MAX_ANGLE = 32.0f;  // 满输出角度
static const float TILT_DZ_GYRO = 25.0f;    // 旋转死区(dps)
static const float TILT_MAX_GYRO = 200.0f;  // 满输出角速度
static const float SHAKE_G = 2.1f;          // 摇晃触发阈值(g)
static const uint8_t SHAKE_CNT = 4;         // 连续帧数

// ---------------- 屏幕 ----------------
static const int SCR_W = 135;
static const int SCR_H = 240;
M5Canvas canvas(&M5.Display);
Preferences prefs;

int dispRot = 0;      // StickS3 原生 135x240 竖屏

// ---------------- 状态 ----------------
int outX = 0, outY = 0, outZ = 0;
int limitPct = 70;
bool estop = false;

bool imuOk = false;
float accBias[3] = {0, 0, 0};
float gyroBias[3] = {0, 0, 0};
float fPitch = 0, fRoll = 0, fYawRate = 0;
float rawPitch = 0, rawRoll = 0;
bool calibrating = false;
int calCount = 0;
float calSum[6] = {0};
uint8_t shakeCnt = 0;

// 链路 / 信道
uint8_t curCh = RC_CH_DEFAULT;
uint8_t savedCh = 0;
uint8_t scanCh = RC_CH_MIN;
uint32_t chDwellMs = 0;
uint32_t dwellNow = RC_PAIR_DWELL_MS;      // 每档实际驻留, 带随机抖动
uint32_t lastHelloMs = 0;
uint32_t linkAtMs = 0;
uint8_t masterMac[6] = {0};
bool masterKnown = false;

rc_tele_t tele{};
bool teleValid = false;
uint32_t lastTeleMs = 0;
bool linkOk = false;

enum PairState { P_TRY = 0, P_SCAN = 1, P_LINKED = 2 };
PairState pState = P_TRY;

// 回调里只置标志, NVS 写/蜂鸣放到 loop
volatile bool pendingLock = false;
volatile uint8_t pendingWhy = 0;      // 1=tele 2=beacon

// 拿到主控 MAC 后注册成 peer, cmd 改走单播(有 ACK 重传, 比广播稳得多)
volatile bool pendingPeer = false;
uint8_t pendingPeerMac[6] = {0};
bool cmdUnicast = false;

uint16_t seq = 0, helloSeq = 0;
uint32_t txCount = 0, txRate = 0, lastRateMs = 0;
uint32_t teleRx = 0, teleHzNow = 0;
int linkQ = 0;
uint32_t lastSendMs = 0, lastDrawMs = 0;
uint32_t pairCount = 0;

// 按键锁存
bool aLatched = false, bLatched = false;

// ================= 工具 =================
static float deadzone(float v, float dz, float mx) {
    float a = fabsf(v);
    if (a <= dz) return 0.0f;
    float t = (a - dz) / (mx - dz);
    if (t > 1.0f) t = 1.0f;
    return (v > 0 ? 1.0f : -1.0f) * t * 100.0f;
}

// ================= ESP-NOW =================
static void setChannel(uint8_t ch) {
    if (ch < RC_CH_MIN || ch > RC_CH_MAX) ch = RC_CH_DEFAULT;
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    curCh = ch;
}

// 广播 peer 的 channel = 0 -> 跟随当前射频信道, 扫描换台时不用重建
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

static void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
    if (len < 4) return;
    if (data[0] != RC_MAGIC || data[1] != RC_VER) return;

    uint8_t type = data[2];

    if (type == RC_PKT_TELE) {
        if (len != sizeof(rc_tele_t)) return;
        rc_tele_t t;
        memcpy(&t, data, sizeof(t));
        if (t.chk != rc_checksum(data, sizeof(t))) return;
        tele = t;
        teleValid = true;
        lastTeleMs = millis();
        teleRx++;
        if (!masterKnown) {
            memcpy(masterMac, mac, 6);
            memcpy(pendingPeerMac, mac, 6);
            masterKnown = true;
            pendingPeer = true;
        }
        if (pState != P_LINKED) {
            pendingWhy  = 1;
            pendingLock = true;
        }
    } else if (type == RC_PKT_BEACON) {
        if (len != sizeof(rc_beacon_t)) return;
        rc_beacon_t b;
        memcpy(&b, data, sizeof(b));
        if (b.chk != rc_checksum(data, sizeof(b))) return;
        if (!masterKnown || memcmp(masterMac, mac, 6) != 0) {
            memcpy(masterMac, mac, 6);
            memcpy(pendingPeerMac, mac, 6);
            masterKnown = true;
            pendingPeer = true;
        }
        if (pState != P_LINKED) {
            lastTeleMs  = millis();
            pendingWhy  = 2;
            pendingLock = true;
        }
    }
}

static void initEspNow() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(50);
    esp_wifi_set_ps(WIFI_PS_NONE);   // 关 modem sleep, 否则 ESP-NOW 收包丢得厉害
    if (esp_now_init() != ESP_OK) {
        Serial.println("[remote] esp_now_init FAILED");
        return;
    }
    esp_now_register_recv_cb(onRecv);
    addBroadcastPeer();
    Serial.printf("[remote] ESP-NOW ready mac=%s\n", WiFi.macAddress().c_str());
}

static void applyPendingPeer() {
    if (!pendingPeer) return;
    pendingPeer = false;
    esp_now_peer_info_t p{};
    memset(&p, 0, sizeof(p));
    memcpy(p.peer_addr, pendingPeerMac, 6);
    p.channel = 0;          // 跟随当前信道, 换台不用重建
    p.encrypt = false;
    p.ifidx  = WIFI_IF_STA;
    if (esp_now_is_peer_exist(pendingPeerMac)) esp_now_del_peer(pendingPeerMac);
    if (esp_now_add_peer(&p) == ESP_OK) {
        cmdUnicast = true;
        Serial.printf("[LINK] peer %02X:%02X:%02X:%02X:%02X:%02X added, cmd -> unicast\n",
                      pendingPeerMac[0], pendingPeerMac[1], pendingPeerMac[2],
                      pendingPeerMac[3], pendingPeerMac[4], pendingPeerMac[5]);
    }
}

static void sendCmd() {
    rc_cmd_t c{};
    c.magic = RC_MAGIC;
    c.ver = RC_VER;
    c.type = RC_PKT_CMD;
    c.x = (int8_t)outX;
    c.y = (int8_t)outY;
    c.z = (int8_t)outZ;
    c.limit = (uint8_t)limitPct;
    c.flags = (estop ? RC_FLAG_ESTOP : 0) | RC_FLAG_TILT |   // 本机只有体感
              (calibrating ? RC_FLAG_CAL : 0) | (pState != P_LINKED ? RC_FLAG_PAIR : 0);
    // 夹爪: 本机型暂未接入夹爪按键, 始终 HOLD(保持当前角度)
    c.gripper = RC_GRIP_HOLD;
    c.gripDeg = 0xFF;
    c.seq = seq++;
    c.chk = rc_checksum((const uint8_t *)&c, sizeof(c));
    if (cmdUnicast && masterKnown) {
        esp_now_send(masterMac, (const uint8_t *)&c, sizeof(c));   // 单播: 有 ACK 重传
    } else {
        broadcast(&c, sizeof(c));
    }
    txCount++;
}

static void sendHello() {
    rc_hello_t h{};
    h.magic = RC_MAGIC;
    h.ver = RC_VER;
    h.type = RC_PKT_HELLO;
    h.ch = curCh;
    WiFi.macAddress(h.mac);
    h.seq = helloSeq++;
    h.chk = rc_checksum((const uint8_t *)&h, sizeof(h));
    broadcast(&h, sizeof(h));
}

static void applyPendingLock() {
    if (!pendingLock) return;
    pendingLock = false;
    if (pState == P_LINKED) return;
    pState = P_LINKED;
    pairCount++;
    savedCh = curCh;
    prefs.putUChar("ch", curCh);      // NVS 写在主循环, 不在 WiFi 回调里
    M5.Speaker.tone(2600, 70);
    delay(50);
    M5.Speaker.tone(3200, 90);
    Serial.printf("[PAIR] locked ch=%d via %s, master=%02X:%02X:%02X:%02X:%02X:%02X\n",
                  curCh, pendingWhy == 1 ? "tele" : "beacon",
                  masterMac[0], masterMac[1], masterMac[2],
                  masterMac[3], masterMac[4], masterMac[5]);
}

// ================= 配对状态机 =================
static void beginScan() {
    pState = P_SCAN;
    // 起始信道随机: 两端同周期同起点会让相位锁死, 永远碰不上
    scanCh = RC_CH_MIN + (esp_random() % (RC_CH_MAX - RC_CH_MIN + 1));
    chDwellMs = 0;
    dwellNow = RC_PAIR_DWELL_MS;
    outX = outY = outZ = 0;
    Serial.println("[PAIR] scanning ch 1..13");
}

static void updatePairing() {
    if (pState == P_LINKED) {
        if (millis() - lastTeleMs > 3000) {
            Serial.println("[PAIR] master silent, rescan");
            M5.Speaker.tone(900, 120);
            beginScan();
            chDwellMs = 0;
        }
        return;
    }

    // P_TRY: 先在记住的信道上听 1.5 秒
    if (pState == P_TRY) {
        if (millis() - linkAtMs > 1500) {
            beginScan();
            chDwellMs = 0;
        }
        return;
    }

    // P_SCAN
    if (millis() - lastHelloMs >= 150) {
        lastHelloMs = millis();
        sendHello();               // 扫描期持续喊, 不是只在换台瞬间喊
    }
    if (millis() - chDwellMs >= dwellNow) {
        chDwellMs = millis();
        // 驻留时间抖动: 打破两端同周期的相位锁定
        dwellNow = RC_PAIR_DWELL_MS + (esp_random() % 160);
        scanCh = (scanCh >= RC_CH_MAX) ? RC_CH_MIN : (scanCh + 1);
        setChannel(scanCh);
        sendHello();
        sendCmd();
        sendHello();
    }
}

// ================= 体感 =================
static void startCalibration() {
    calibrating = true;
    calCount = 0;
    memset(calSum, 0, sizeof(calSum));
}

static void updateTilt() {
    float ax, ay, az, gx, gy, gz;
    if (!M5.Imu.getAccel(&ax, &ay, &az) || !M5.Imu.getGyro(&gx, &gy, &gz)) {
        return;
    }

    if (calibrating) {
        calSum[0] += ax; calSum[1] += ay; calSum[2] += az;
        calSum[3] += gx; calSum[4] += gy; calSum[5] += gz;
        if (++calCount >= 60) {
            for (int i = 0; i < 3; i++) {
                accBias[i] = calSum[i] / calCount;
                gyroBias[i] = calSum[i + 3] / calCount;
            }
            accBias[2] -= 1.0f;   // 去掉 1g 重力分量
            calibrating = false;
            M5.Speaker.tone(2400, 60);
        }
        outX = outY = outZ = 0;   // 校准期间必须静止
        return;
    }

    float axc = ax - accBias[0];
    float ayc = ay - accBias[1];
    float azc = az - accBias[2];

    // 摇晃手势 -> 只触发急停, 不会误解除
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    if (fabsf(mag - 1.0f) > (SHAKE_G - 1.0f)) {
        if (++shakeCnt >= SHAKE_CNT) {
            shakeCnt = 0;
            if (!estop) {
                estop = true;
                outX = outY = outZ = 0;
                M5.Speaker.tone(1200, 150);
            }
        }
    } else {
        shakeCnt = 0;
    }

    rawPitch = atan2f(-axc, azc + 1e-4f) * 57.2958f;
    rawRoll  = atan2f(ayc, azc + 1e-4f) * 57.2958f;
    fPitch = fPitch * 0.82f + rawPitch * 0.18f;
    fRoll  = fRoll * 0.82f + rawRoll * 0.18f;
    fYawRate = (gz - gyroBias[2]) * 0.5f + fYawRate * 0.5f;

    outY = (int)deadzone(fPitch, TILT_DZ_ANGLE, TILT_MAX_ANGLE);
    outX = (int)deadzone(fRoll, TILT_DZ_ANGLE, TILT_MAX_ANGLE);
    outZ = (int)deadzone(fYawRate, TILT_DZ_GYRO, TILT_MAX_GYRO);
}

// ================= 按键 =================
static void cycleLimit() {
    limitPct = (limitPct == 30) ? 50 : (limitPct == 50) ? 70
             : (limitPct == 70) ? 85 : (limitPct == 85) ? 100 : 30;
    M5.Speaker.tone(1900, 45);
    Serial.printf("[KEY] limit=%d\n", limitPct);
}

static void updateButtons() {
    // KEY1: 短按急停, 长按 1.2s 重配
    if (M5.BtnA.pressedFor(1200)) {
        if (!aLatched) {
            aLatched = true;
            M5.Speaker.tone(1400, 100);
            beginScan();
            chDwellMs = 0;
            Serial.println("[KEY] force re-pair");
        }
    } else if (M5.BtnA.wasReleased()) {
        if (!aLatched) {
            estop = !estop;
            if (estop) outX = outY = outZ = 0;
            M5.Speaker.tone(estop ? 1200 : 2400, 120);
            Serial.printf("[KEY] estop=%d\n", estop ? 1 : 0);
        }
        aLatched = false;
    }

    // KEY2: 短按限速循环, 长按 0.8s 校准
    if (M5.BtnB.pressedFor(800)) {
        if (!bLatched) {
            bLatched = true;
            startCalibration();
            Serial.println("[KEY] calibrate");
        }
    } else if (M5.BtnB.wasReleased()) {
        if (!bLatched) cycleLimit();
        bLatched = false;
    }
}

// ================= Dashboard (135x240) =================
static void bar(int x, int y, int w, int h, int pct, uint16_t col, uint16_t bg) {
    canvas.drawRect(x, y, w, h, C_DIM);
    int fill = (w - 2) * constrain(pct, 0, 100) / 100;
    canvas.fillRect(x + 1, y + 1, fill, h - 2, col);
    if (fill < w - 2) canvas.fillRect(x + 1 + fill, y + 1, w - 2 - fill, h - 2, bg);
}

static void drawHeader() {
    canvas.fillRect(0, 0, SCR_W, 15, C_HDR);
    canvas.setTextSize(1);
    canvas.setTextColor(C_WHT, C_HDR);
    canvas.setCursor(4, 4);
    canvas.print("ROVERC");

    canvas.setTextColor(C_DIM, C_HDR);
    canvas.setCursor(48, 4);
    canvas.printf("CH%02d", curCh);

    // 链路格数(用回传帧速率估计链路质量: 满速 5Hz = 100%)
    int bars = !linkOk ? 0 : (linkQ >= 90 ? 4 : linkQ >= 70 ? 3 : linkQ >= 40 ? 2 : 1);
    for (int i = 0; i < 4; i++) {
        int bx = 82 + i * 5;
        int bh = 3 + i * 2;
        canvas.fillRect(bx, 12 - bh, 3, bh, i < bars ? C_GRN : 0x39E7);
    }

    canvas.setTextColor(C_DIM, C_HDR);
    canvas.setCursor(108, 4);
    canvas.printf("%3d%%", (int)M5.Power.getBatteryLevel());
}

static void drawPairing() {
    canvas.fillSprite(C_BG);
    drawHeader();

    canvas.setTextColor(C_ORG, C_BG);
    canvas.setTextSize(2);
    canvas.setCursor(8, 34);
    canvas.print("SEARCHING");

    canvas.setTextColor(C_WHT, C_BG);
    canvas.setCursor(8, 60);
    canvas.print("CAR");

    canvas.setTextSize(3);
    canvas.setTextColor(C_GRN, C_BG);
    canvas.setCursor(8, 84);
    canvas.printf("CH%02d", curCh);

    canvas.setTextSize(1);
    int pct = (curCh - RC_CH_MIN) * 100 / (RC_CH_MAX - RC_CH_MIN);
    bar(8, 118, SCR_W - 16, 9, pct, C_GRN, 0x2124);

    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(8, 136);
    if (pState == P_TRY) canvas.print("try last channel");
    else                 canvas.print("keep car powered");

    canvas.setCursor(8, 150);
    canvas.print("WIFI-STA 2.4G");

    canvas.drawFastHLine(0, SCR_H - 40, SCR_W, C_HDR);
    canvas.setCursor(8, SCR_H - 32);
    canvas.print("KEY1 hold: re-pair");
    canvas.setCursor(8, SCR_H - 20);
    canvas.print("KEY2 hold: calib");
}

static void drawDashboard() {
    canvas.fillSprite(C_BG);
    drawHeader();

    // ---------- 状态横幅 ----------
    uint16_t bcol = estop ? C_RED : (linkOk ? C_GRN : C_DIM);
    canvas.fillRect(0, 16, SCR_W, 22, bcol);
    canvas.setTextColor(TFT_BLACK, bcol);
    canvas.setTextSize(2);
    canvas.setCursor(8, 19);
    canvas.print(estop ? "E-STOP" : (linkOk ? "TILT RUN" : "NO LINK"));

    // ---------- 输出向量 ----------
    struct Row { const char *name; int val; uint16_t col; int y; };
    Row rows[3] = {
        {"X", outX, C_X, 44},
        {"Y", outY, C_Y, 64},
        {"Z", outZ, C_Z, 84},
    };
    for (int i = 0; i < 3; i++) {
        canvas.setTextSize(1);
        canvas.setTextColor(C_DIM, C_BG);
        canvas.setCursor(4, rows[i].y + 3);
        canvas.print(rows[i].name);

        canvas.setTextSize(2);
        canvas.setTextColor(rows[i].col, C_BG);
        canvas.setCursor(14, rows[i].y);
        canvas.printf("%+4d", rows[i].val);

        // 双向条: 中线在 74
        int y = rows[i].y + 3;
        canvas.drawRect(50, y, 82, 9, C_DIM);
        int mid = 50 + 41;
        int v = constrain(rows[i].val, -100, 100);
        int len = abs(v) * 40 / 100;
        if (v >= 0) canvas.fillRect(mid, y + 1, len, 7, rows[i].col);
        else        canvas.fillRect(mid - len, y + 1, len, 7, rows[i].col);
        canvas.drawFastVLine(mid, y, 9, C_HDR);
    }

    // ---------- 限速 ----------
    canvas.setTextSize(1);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(4, 108);
    canvas.printf("SPD %3d%%", limitPct);
    bar(50, 107, 82, 9, limitPct, C_Y, 0x2124);

    // ---------- 四轮输出(与固件混控一致) ----------
    int w0 = constrain(outY + outX - outZ, -100, 100);
    int w1 = constrain(outY - outX + outZ, -100, 100);
    int w2 = constrain(outY - outX - outZ, -100, 100);
    int w3 = constrain(outY + outX + outZ, -100, 100);
    const int  *wh[4] = {&w0, &w1, &w2, &w3};
    const char *wl[4] = {"FL", "FR", "RL", "RR"};
    for (int i = 0; i < 4; i++) {
        int bx = 6 + i * 32;
        canvas.setTextColor(C_DIM, C_BG);
        canvas.setCursor(bx, 122);
        canvas.print(wl[i]);

        canvas.drawRect(bx + 15, 121, 9, 16, C_DIM);
        int v = *wh[i];
        int h = abs(v) * 14 / 100;
        uint16_t c = v >= 0 ? C_GRN : C_RED;
        if (h > 0) canvas.fillRect(bx + 16, 121 + (v >= 0 ? 15 - h : 1), 7, h, c);
    }

    // ---------- 链路 / 姿态 ----------
    canvas.drawFastHLine(0, 145, SCR_W, C_HDR);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(4, 150);
    canvas.printf("LQ%3d%% %2luHz tx%2lu", linkQ, (unsigned long)teleHzNow,
                  (unsigned long)txRate);

    canvas.setCursor(4, 162);
    canvas.setTextColor(imuOk ? C_WHT : C_RED, C_BG);
    canvas.printf("P%+4.0f R%+4.0f", fPitch, fRoll);

    canvas.setCursor(4, 174);
    canvas.setTextColor(imuOk ? C_WHT : C_RED, C_BG);
    canvas.printf("GYR%+5.0f dps", fYawRate);

    canvas.setCursor(4, 186);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.printf("CAR %3d%% %s", teleValid ? tele.bat : 0, tele.i2cOk ? "I2C" : "---");

    // ---------- 底栏 ----------
    canvas.drawFastHLine(0, 200, SCR_W, C_HDR);
    canvas.setCursor(4, 205);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.print("K1 stop / hold pair");
    canvas.setCursor(4, 217);
    canvas.print("K2 gear / hold calib");
    canvas.setTextColor(0x39E7, C_BG);
    canvas.setCursor(4, 229);
    canvas.printf("StickS3 v3.3.0 %s", calibrating ? "CAL..." : "");
}

// ================= setup / loop =================
void setup() {
    auto cfg = M5.config();
    cfg.internal_imu  = true;
    cfg.internal_mic  = false;      // 本固件不用麦克风, 省电也省总线
    cfg.internal_spk  = true;       // ES8311 + AW8737, 提示音走喇叭
    M5.begin(cfg);

    M5.Display.setRotation(dispRot);
    M5.Display.setBrightness(90);
    M5.Display.fillScreen(C_BG);

    canvas.setColorDepth(16);
    canvas.createSprite(SCR_W, SCR_H);
    if (canvas.width() != SCR_W) {
        Serial.println("[remote] sprite alloc FAILED");
    }

    Serial.begin(115200);
    delay(100);
    Serial.println("\n[remote] RoverC Remote v3.3.0 (StickS3, ch pairing)");
    Serial.printf("[remote] board=%d  size=%dx%d\n", (int)M5.getBoard(),
                  (int)M5.Display.width(), (int)M5.Display.height());

    imuOk = M5.Imu.isEnabled();
    Serial.printf("[remote] IMU=%s\n", imuOk ? "BMI270 OK" : "NOT FOUND");
    if (imuOk) startCalibration();      // 开机自动归零, 需平放

    prefs.begin("roverc_remote", false);
    savedCh = prefs.getUChar("ch", 0);
    Serial.printf("[remote] saved ch=%d\n", (int)savedCh);

    initEspNow();
    setChannel(savedCh ? savedCh : RC_CH_DEFAULT);
    if (savedCh) {
        pState = P_TRY;
    } else {
        beginScan();
    }
    linkAtMs = millis();
    chDwellMs = millis();

    canvas.fillSprite(C_BG);
    canvas.setTextColor(C_WHT, C_BG);
    canvas.setTextSize(2);
    canvas.setCursor(8, 70);
    canvas.print("ROVERC");
    canvas.setCursor(8, 94);
    canvas.print("REMOTE");
    canvas.setTextSize(1);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(8, 126);
    canvas.print("StickS3  v3.3.0");
    canvas.setCursor(8, 140);
    canvas.printf("ch pairing saved=%d", (int)savedCh);
    canvas.pushSprite(0, 0);
    M5.Speaker.tone(2000, 80);
}

void loop() {
    M5.update();
    applyPendingPeer();
    applyPendingLock();
    updateButtons();
    updatePairing();

    if (imuOk) updateTilt();

    if (estop) {
        outX = outY = outZ = 0;
    }

    // 50Hz 下发
    if (millis() - lastSendMs >= (1000 / RC_CMD_HZ)) {
        lastSendMs = millis();
        sendCmd();
    }

    // 链路超时
    linkOk = (pState == P_LINKED) && teleValid && (millis() - lastTeleMs < 1000);

    // 速率统计
    if (millis() - lastRateMs >= 1000) {
        txRate = txCount;
        txCount = 0;
        lastRateMs = millis();

        teleHzNow = teleRx;
        teleRx = 0;
        linkQ = constrain((int)(teleHzNow * 20), 0, 100);   // 5Hz 回传 = 100%
    }

    // 20Hz 刷屏(135x240 全屏推屏比 240x135 慢一点, 20Hz 足够)
    if (millis() - lastDrawMs >= 50) {
        lastDrawMs = millis();
        if (pState == P_LINKED) drawDashboard();
        else                    drawPairing();
        canvas.pushSprite(0, 0);
    }

    // 1Hz 串口心跳(格式与 Cardputer 端一致, 方便同一套日志脚本)
    static uint32_t lastDbgMs = 0;
    if (millis() - lastDbgMs >= 1000) {
        lastDbgMs = millis();
        Serial.printf("S,ch=%d,state=%s,imu=%d,x=%d,y=%d,z=%d,lim=%d,estop=%d,link=%d,lq=%d,tx=%lu,pair=%lu,peer=%d,bat=%d,chg=%d\n",
                      curCh, pState == P_LINKED ? "linked" : (pState == P_SCAN ? "scan" : "try"),
                      imuOk ? 1 : 0, outX, outY, outZ, limitPct, estop ? 1 : 0,
                      linkOk ? 1 : 0, linkQ, (unsigned long)txRate, (unsigned long)pairCount,
                      cmdUnicast ? 1 : 0, (int)M5.Power.getBatteryLevel(),
                      M5.Power.isCharging() ? 1 : 0);
    }
}