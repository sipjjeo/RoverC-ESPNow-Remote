/*
 * ==================================================================
 *  RoverC Remote  v3.3.0   -   M5Stack Cardputer ADV
 *  ESP-NOW 信道自动配对 + 仪表盘 Dashboard + 陀螺仪体感控制 + 舵机夹爪
 * ==================================================================
 *  硬件: ESP32-S3FN8 / 1.14" 240x135 / 56 键(TCA8418) / BMI270
 *  链路: ESP-NOW 广播 rc_cmd_t (50Hz) -> RoverC 主控(StickC Plus2)
 *        主控广播 rc_tele_t (5Hz) / rc_beacon_t (4Hz) -> 本机
 *
 *  配对流程:
 *    上电先试 NVS 里记住的信道(没记过就试 6), 1.5 秒;
 *    不成则从 1 扫到 13, 每档 420ms, 期间发 hello + cmd;
 *    收到主控 tele/beacon 即锁定, 写入 NVS, 进入正常界面;
 *    锁定后 3 秒收不到主控 -> 自动重新扫描。
 *    P 键 = 立刻重新配对。
 *
 *  操作:
 *    W A S D        前后 / 左右平移
 *    Q E            原地左旋 / 右旋
 *    SPACE          立即停(按住即停)
 *    1~5 或 G       限速 30/50/70/85/100%
 *    T              切换 键盘模式 <-> 体感模式
 *    C              体感归零校准(平放按一下)
 *    X              急停锁
 *    R              屏幕上下翻转
 *    P              重新配对
 *    Z              夹爪 开 / 合 切换 (RoverC Pro)
 *    摇晃设备        触发急停(体感模式下的手势保险)
 * ==================================================================
 */

#include <Arduino.h>
#include <M5Cardputer.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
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
#define C_BLU 0x2945        // 夹爪面板底色(深, 不抢焦点)
#define C_CYN 0x07FF        // 夹爪-张开
#define C_PUR 0x8010        // 夹爪-夹紧

// ---------------- 体感参数 ----------------
static const float TILT_DZ_ANGLE = 4.0f;    // 角度死区(度)
static const float TILT_MAX_ANGLE = 32.0f;  // 满输出角度
static const float TILT_DZ_GYRO = 25.0f;    // 旋转死区(dps)
static const float TILT_MAX_GYRO = 200.0f;  // 满输出角速度
static const float SHAKE_G = 2.1f;          // 摇晃触发阈值(g)
static const uint8_t SHAKE_CNT = 4;         // 连续帧数

M5Canvas canvas(&M5.Display);
Preferences prefs;

int dispRot = 0;      // Cardputer ADV: rotation 0 本身就是 240x135 横屏

// ---------------- 状态 ----------------
enum Mode { MODE_KEY = 0, MODE_TILT = 1 };
Mode mode = MODE_KEY;

enum PairState { P_TRY = 0, P_SCAN = 1, P_LINKED = 2 };
PairState pState = P_TRY;

int outX = 0, outY = 0, outZ = 0;
int limitPct = 70;
bool estop = false;

// ---- 夹爪 (RoverC Pro 才有) ----
// 遥控端只发"开 / 合 / 保持"三态指令, 具体角度由主控限幅后决定
uint8_t gripCmd = RC_GRIP_HOLD;      // 最近一次发给主控的夹爪指令
uint8_t gripDeg = 0xFF;              // 主控回传的实际角度, 0xFF = 还没有
bool    gripOk = false;              // 主控报告舵机可用
bool    gripMoving = false;          // 夹爪正在动(等回传角度收敛)
uint32_t gripHoldUntil = 0;          // 指令保持到这个时刻(ms), 期间每帧都带 GRIP, 抗丢包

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

// 回调里只置标志, NVS 写/蜂鸣放到 loop
volatile bool pendingLock = false;
volatile uint8_t pendingWhy = 0;      // 1=tele 2=beacon

// 拿到主控 MAC 后注册成 peer, cmd 改走单播(有 ACK 重传, 比广播稳得多)
volatile bool pendingPeer = false;
uint8_t pendingPeerMac[6] = {0};
bool cmdUnicast = false;

uint16_t seq = 0, helloSeq = 0;
uint32_t txCount = 0, txRate = 0, lastRateMs = 0;
uint32_t teleRx = 0, teleHzNow = 0, lastTeleRateMs = 0;
int linkQ = 0;
uint32_t lastSendMs = 0, lastDrawMs = 0;
uint32_t pairCount = 0;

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
        // 夹爪实际角度回传
        gripDeg = t.gripDeg;
        gripOk = (t.gripOk != 0);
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
    c.flags = (estop ? RC_FLAG_ESTOP : 0) | (mode == MODE_TILT ? RC_FLAG_TILT : 0) |
              (calibrating ? RC_FLAG_CAL : 0) | (pState != P_LINKED ? RC_FLAG_PAIR : 0);
    // 夹爪: 只有在有明确指令时才带 GRIP 标志, 否则主控保持当前角度
    c.gripper = gripCmd;
    c.gripDeg = 0xFF;
    if (gripCmd != RC_GRIP_HOLD) {
        c.flags |= RC_FLAG_GRIP;
    }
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

// ================= 键盘 =================
static void updateKeys() {
    auto &kb = M5Cardputer.Keyboard;
    kb.updateKeyList();

    bool keyMode = (mode == MODE_KEY);
    int x = 0, y = 0, z = 0;
    // 键盘事件抓取：分辨"真人按键"与"TCA8418 幽灵事件"
    {
        static int lastMask = -1;
        int mask = 0;
        if (kb.isKeyPressed('w')) mask |= 0x01;
        if (kb.isKeyPressed('s')) mask |= 0x02;
        if (kb.isKeyPressed('a')) mask |= 0x04;
        if (kb.isKeyPressed('d')) mask |= 0x08;
        if (kb.isKeyPressed('q')) mask |= 0x10;
        if (kb.isKeyPressed('e')) mask |= 0x20;
        if (mask != lastMask) {
            Serial.printf("[KEY] mask=0x%02X n=%u chars=", mask, (unsigned)kb.keyList().size());
            for (auto &pt : kb.keyList()) Serial.printf("[%d,%d]", pt.x, pt.y);
            Serial.println();
            lastMask = mask;
        }
    }
    if (keyMode) {
        if (kb.isKeyPressed('w')) y += 100;
        if (kb.isKeyPressed('s')) y -= 100;
        if (kb.isKeyPressed('d')) x += 100;
        if (kb.isKeyPressed('a')) x -= 100;
        if (kb.isKeyPressed('e')) z += 100;
        if (kb.isKeyPressed('q')) z -= 100;

        // 斜向等比压缩
        float n = sqrtf((float)x * x + (float)y * y);
        if (n > 100.0f) {
            x = (int)(x * 100.0f / n);
            y = (int)(y * 100.0f / n);
        }
        if (x || y || z) {
            outX = x; outY = y; outZ = z;
        } else {
            outX = outY = outZ = 0;
        }
    }

    // 按住空格 = 立即停
    if (kb.isKeyPressed(' ')) {
        outX = outY = outZ = 0;
    }

    // 单次动作键：用"边沿检测"，避免依赖 keysState 的刷新时机
    static const char kActions[] = {'r', 'p', 't', 'c', 'x', 'g', 'z', '1', '2', '3', '4', '5'};
    static bool prevDown[sizeof(kActions)] = {false};
    for (unsigned i = 0; i < sizeof(kActions); i++) {
        bool down = kb.isKeyPressed(kActions[i]);
        bool edge = down && !prevDown[i];
        prevDown[i] = down;
        if (!edge) continue;
        char ch = kActions[i];
        {
            switch (ch) {
                case 'r':   // 屏幕上下翻转
                    dispRot = (dispRot == 0) ? 2 : 0;
                    M5.Display.setRotation(dispRot);
                    M5.Speaker.tone(2200, 50);
                    break;
                case 'p':   // 强制重新配对
                    M5.Speaker.tone(1400, 100);
                    beginScan();
                    chDwellMs = 0;
                    break;
                case 't':
#ifdef ROVERC_NO_IMU
                    // v1.1 无 BMI270: T 键保留但不切体感, 给个低音提示
                    mode = MODE_KEY;
                    M5.Speaker.tone(900, 80);
#else
                    mode = (mode == MODE_KEY) ? MODE_TILT : MODE_KEY;
                    outX = outY = outZ = 0;
                    M5.Speaker.tone(mode == MODE_TILT ? 2600 : 1800, 70);
#endif
                    break;
                case 'c':
#ifndef ROVERC_NO_IMU
                    if (mode == MODE_TILT) startCalibration();
#endif
                    break;
                case 'x':
                    estop = !estop;
                    M5.Speaker.tone(estop ? 1200 : 2400, 120);
                    break;
                case 'g':
                    limitPct = (limitPct == 100) ? 30 : (limitPct == 30) ? 50
                             : (limitPct == 50) ? 70 : (limitPct == 70) ? 85 : 100;
                    break;
                case 'z':   // 夹爪 开/合 切换 (RoverC Pro)
                    // 用主控回传的角度判断当前状态, 而不是本地 gripCmd(发完就被清成 HOLD)
                    // 回传无效时默认当作张开 -> 首次按 Z 先夹紧
                    {
                        bool isClosed = (gripDeg != 0xFF && gripDeg >= RC_GRIP_CLOSE_DEG - 3);
                        gripCmd = isClosed ? RC_GRIP_OPEN : RC_GRIP_CLOSE;
                        gripHoldUntil = millis() + 400;   // 连续发 400ms (~20 帧), 抗丢包
                        gripMoving = true;
                        M5.Speaker.tone(gripCmd == RC_GRIP_CLOSE ? 1700 : 2900, 90);
                        Serial.printf("[GRIP] key Z -> %s (cur=%d)\n",
                                      gripCmd == RC_GRIP_CLOSE ? "CLOSE" : "OPEN",
                                      (int)gripDeg);
                    }
                    break;
                case '1': limitPct = 30; break;
                case '2': limitPct = 50; break;
                case '3': limitPct = 70; break;
                case '4': limitPct = 85; break;
                case '5': limitPct = 100; break;
                default: break;
            }
        }
    }
}

// ================= Dashboard =================
static void bar(int x, int y, int w, int h, int pct, uint16_t col, uint16_t bg) {
    canvas.drawRect(x, y, w, h, C_DIM);
    int fill = (w - 2) * constrain(pct, 0, 100) / 100;
    canvas.fillRect(x + 1, y + 1, fill, h - 2, col);
    if (fill < w - 2) canvas.fillRect(x + 1 + fill, y + 1, w - 2 - fill, h - 2, bg);
}

// 紧凑版夹爪图标(横排, 高 11px): 上下两根钳指, 张口大小随角度变化
// gap = 5(全开) .. 1(夹紧), 开口朝右, 像真的钳子
static void drawClawMini(int cx, int cy, int deg, uint16_t col) {
    int gap = 1 + (RC_GRIP_MAX_DEG - constrain(deg, 0, RC_GRIP_MAX_DEG)) * 4 / RC_GRIP_MAX_DEG;
    // 上钳指
    canvas.fillTriangle(cx - 8, cy - 6, cx + 2, cy - gap, cx + 2, cy - gap + 1, col);
    canvas.fillTriangle(cx - 8, cy - 6, cx - 8, cy - 5, cx + 2, cy - gap + 1, col);
    // 下钳指
    canvas.fillTriangle(cx - 8, cy + 6, cx + 2, cy + gap, cx + 2, cy + gap - 1, col);
    canvas.fillTriangle(cx - 8, cy + 6, cx - 8, cy + 5, cx + 2, cy + gap - 1, col);
    // 夹着的物件(半开到夹紧之间画固定小方块, 不依赖 gap 避免负值)
    if (deg >= 40 && deg <= 82) canvas.fillRect(cx - 4, cy - 2, 5, 5, C_Y);
}

static void drawPairing() {
    canvas.fillSprite(C_BG);
    canvas.fillRect(0, 0, 240, 15, C_HDR);
    canvas.setTextSize(1);
    canvas.setTextColor(C_WHT, C_HDR);
    canvas.setCursor(5, 4);
    canvas.print("ROVERC  PAIRING");

    canvas.setTextColor(C_ORG, C_BG);
    canvas.setTextSize(2);
    canvas.setCursor(14, 32);
    canvas.print("SEARCHING CAR");

    canvas.setTextColor(C_WHT, C_BG);
    canvas.setCursor(14, 60);
    canvas.printf("CH %02d", curCh);

    canvas.setTextSize(1);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(78, 68);
    canvas.printf("/ %d", RC_CH_MAX);

    // 扫描进度
    int pct = (curCh - RC_CH_MIN) * 100 / (RC_CH_MAX - RC_CH_MIN);
    bar(14, 88, 212, 10, pct, C_GRN, 0x2124);

    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(14, 104);
    if (pState == P_TRY) canvas.print("trying last paired channel...");
    else                  canvas.print("keep car powered on & nearby");

    canvas.setCursor(14, 122);
    canvas.print("P re-pair   R flip screen");
}

static void drawDashboard() {
    canvas.fillSprite(C_BG);

    // ---------- 顶栏 ----------
    canvas.fillRect(0, 0, 240, 15, C_HDR);
    canvas.setTextSize(1);
    canvas.setTextColor(C_WHT, C_HDR);
    canvas.setCursor(4, 4);
    canvas.print("ROVERC");

    canvas.setTextColor(C_DIM, C_HDR);
    canvas.setCursor(42, 4);
    canvas.printf("CH%02d", curCh);

    // 链路格数(用回传帧速率估计链路质量: 满速 5Hz = 100%)
    int bars = !linkOk ? 0 : (linkQ >= 90 ? 4 : linkQ >= 70 ? 3 : linkQ >= 40 ? 2 : 1);
    for (int i = 0; i < 4; i++) {
        int bx = 70 + i * 6;
        int bh = 3 + i * 2;
        canvas.fillRect(bx, 12 - bh, 4, bh, i < bars ? C_GRN : 0x39E7);
    }

    canvas.setCursor(100, 4);
    canvas.setTextColor(C_DIM, C_HDR);
    canvas.printf("VEH %3d%%", teleValid ? tele.bat : 0);

    // 模式徽标
    uint16_t mcol = (mode == MODE_TILT) ? C_GRN : C_ORG;
    canvas.fillRect(156, 2, 80, 11, mcol);
    canvas.setTextColor(TFT_BLACK, mcol);
    canvas.setCursor(162, 4);
    canvas.print(mode == MODE_TILT ? "TILT MODE" : "KEY  MODE");

    // ---------- 左：输出向量 ----------
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(6, 21);  canvas.print("X");
    canvas.setCursor(6, 43);  canvas.print("Y");
    canvas.setCursor(6, 65);  canvas.print("Z");

    canvas.setTextSize(2);
    canvas.setTextColor(C_X, C_BG); canvas.setCursor(18, 17); canvas.printf("%+4d", outX);
    canvas.setTextColor(C_Y, C_BG); canvas.setCursor(18, 39); canvas.printf("%+4d", outY);
    canvas.setTextColor(C_Z, C_BG); canvas.setCursor(18, 61); canvas.printf("%+4d", outZ);
    canvas.setTextSize(1);

    // 四轮输出条(与固件混控一致)
    int w0 = constrain(outY + outX - outZ, -100, 100);
    int w1 = constrain(outY - outX + outZ, -100, 100);
    int w2 = constrain(outY - outX - outZ, -100, 100);
    int w3 = constrain(outY + outX + outZ, -100, 100);
    const int *wh[4] = {&w0, &w1, &w2, &w3};
    const char *wl[4] = {"FL", "FR", "RL", "RR"};
    for (int i = 0; i < 4; i++) {
        int bx = 6 + i * 28;
        canvas.setTextColor(C_DIM, C_BG);
        canvas.setCursor(bx, 86);
        canvas.print(wl[i]);
        int v = *wh[i];
        int h = abs(v) * 14 / 100;
        canvas.drawRect(bx + 10, 85, 8, 16, C_DIM);
        uint16_t c = v >= 0 ? C_GRN : C_RED;
        if (h > 0) canvas.fillRect(bx + 11, 85 + (v >= 0 ? 15 - h : 1), 6, h, c);
    }

    // ---------- 夹爪面板 (RoverC Pro) ----------
    // 放在四轮条正下方, 底栏之上。240x135 空间紧张, 用紧凑排版。
    {
        const int px = 4, py = 102, pw = 118, ph = 11;
        canvas.fillRoundRect(px, py, pw, ph, 3, C_BLU);
        canvas.drawRoundRect(px, py, pw, ph, 3, C_DIM);

        canvas.setTextColor(C_DIM, C_BLU);
        canvas.setCursor(px + 3, py + 2);
        canvas.print("GRIP");

        if (gripDeg == 0xFF) {
            canvas.setTextColor(0x4A69, C_BLU);
            canvas.setCursor(px + 30, py + 2);
            canvas.print("N/A  no servo");
        } else {
            bool closed = (gripDeg >= RC_GRIP_CLOSE_DEG - 3);
            uint16_t gc = closed ? C_PUR : C_CYN;
            // 钳口图标
            drawClawMini(px + 36, py + 5, gripDeg, gc);
            // 角度数值 + 单位
            canvas.setTextColor(gc, C_BLU);
            canvas.setCursor(px + 46, py + 2);
            canvas.printf("%2u", (unsigned)gripDeg);
            canvas.setTextColor(C_DIM, C_BLU);
            canvas.setCursor(px + 58, py + 2);
            canvas.print("d");
            // 竖直开合条: 直观表示钳口张开程度
            const int bx = px + 70, bw = 6;
            canvas.drawRect(bx, py + 2, bw, 7, C_DIM);
            int fh = (7 - 2) * gripDeg / RC_GRIP_MAX_DEG;
            if (fh > 0) canvas.fillRect(bx + 1, py + 8 - fh, bw - 2, fh, gc);
            // 状态文字
            canvas.setTextColor(gc, C_BLU);
            canvas.setCursor(px + 80, py + 2);
            canvas.print(closed ? "HOLD" : "OPEN");
        }
    }

    // ---------- 右：状态 ----------
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(126, 20);
    canvas.printf("SPD %3d%%", limitPct);
    bar(126, 31, 106, 9, limitPct, C_Y, 0x2124);

    canvas.setCursor(126, 45);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.printf("BAT REM %3d%%", (int)M5.Power.getBatteryLevel());

    if (mode == MODE_TILT) {
        canvas.setCursor(126, 57);
        canvas.setTextColor(imuOk ? C_WHT : C_RED, C_BG);
        canvas.printf("P%+4.0f R%+4.0f", fPitch, fRoll);
        canvas.setCursor(126, 69);
        canvas.printf("GYR %+5.0f dps", fYawRate);
    } else {
        canvas.setCursor(126, 57);
        canvas.setTextColor(C_WHT, C_BG);
        canvas.print("WASD/QE");
        canvas.setCursor(126, 69);
        canvas.printf("TX %2luHz  seq%u", (unsigned long)txRate, seq);
    }

    // 链路 / 状态条
    canvas.setCursor(126, 81);
    if (!linkOk) {
        canvas.setTextColor(C_ORG, C_BG);
        canvas.print("NO LINK");
    } else {
        canvas.setTextColor(C_DIM, C_BG);
        canvas.printf("LQ %3d%% %2luHz", linkQ, (unsigned long)teleHzNow);
    }

    uint16_t scol = estop ? C_RED : (linkOk ? C_GRN : C_DIM);
    canvas.fillRect(126, 93, 106, 16, scol);
    canvas.setTextColor(TFT_BLACK, scol);
    canvas.setTextSize(2);
    canvas.setCursor(estop ? 150 : 146, 95);
    canvas.print(estop ? "E-STOP" : (linkOk ? "RUN" : "IDLE"));
    canvas.setTextSize(1);

    // ---------- 底栏 ----------
    canvas.drawFastHLine(0, 113, 240, C_HDR);
    canvas.setTextColor(C_DIM, C_BG);
    canvas.setCursor(5, 117);
    canvas.print("W A S D move   Q E turn   SPACE stop   Z grip");
    canvas.setCursor(5, 127);
    canvas.print("T tilt C cal G gear X stop P pair R flip");
}

// ================= setup / loop =================
void setup() {
    auto cfg = M5.config();
#ifndef ROVERC_NO_IMU
    cfg.internal_imu = true;            // ADV: BMI270 体感
#else
    cfg.internal_imu = false;           // v1.1: 无 IMU
#endif
    cfg.internal_mic = false;
    M5Cardputer.begin(cfg, true);       // true = 启用键盘 (M5Unified 自动适配 TCA8418/74HC138)

    M5.Display.setRotation(dispRot);
    M5.Display.setBrightness(90);
    M5.Display.fillScreen(C_BG);

    canvas.setColorDepth(16);
    canvas.createSprite(240, 135);
    if (canvas.width() != 240) {
        Serial.println("[remote] sprite alloc FAILED");
    }

    Serial.begin(115200);
    delay(100);
#ifdef ROVERC_NO_IMU
    Serial.println("\n[remote] RoverC Remote v3.3.2 (Cardputer v1.1, keyboard + gripper)");
    imuOk = false;
    Serial.println("[remote] IMU=N/A (v1.1 has no BMI270, tilt disabled)");
#else
    Serial.println("\n[remote] RoverC Remote v3.3.2 (Cardputer ADV, ch pairing + gripper)");
    imuOk = M5.Imu.isEnabled();
    Serial.printf("[remote] IMU=%s\n", imuOk ? "BMI270 OK" : "NOT FOUND");
    if (imuOk) startCalibration();      // 开机自动归零, 需平放
#endif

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
    canvas.setCursor(20, 40);
    canvas.print("ROVERC REMOTE");
    canvas.setTextSize(1);
    canvas.setCursor(20, 70);
    canvas.printf("v3.3.0  ch pairing  saved=%d", (int)savedCh);
    canvas.pushSprite(0, 0);
    M5.Speaker.tone(2000, 80);
}

void loop() {
    M5Cardputer.update();
    applyPendingPeer();
    applyPendingLock();
    updateKeys();
    updatePairing();

    if (mode == MODE_TILT && imuOk) {
        updateTilt();
    }

    if (estop) {
        outX = outY = outZ = 0;
    }

    // 50Hz 下发
    if (millis() - lastSendMs >= (1000 / RC_CMD_HZ)) {
        lastSendMs = millis();
        sendCmd();
        // 夹爪指令连续发 gripHoldUntil (400ms ~20帧) 后回 HOLD。
        // 单帧边沿语义太脆弱: 那一帧丢了夹爪就永远不动 (实机 Z 键无反应的根因)。
        // 主控侧有死区 + 角度限幅, 重复收到同一目标角不会顶死舵机, 所以持续发是安全的。
        if (gripCmd != RC_GRIP_HOLD && millis() >= gripHoldUntil) {
            gripCmd = RC_GRIP_HOLD;
        }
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

    // 25Hz 刷屏
    if (millis() - lastDrawMs >= 40) {
        lastDrawMs = millis();
        if (pState == P_LINKED) drawDashboard();
        else                    drawPairing();
        canvas.pushSprite(0, 0);
    }

    // 1Hz 串口心跳
    static uint32_t lastDbgMs = 0;
    if (millis() - lastDbgMs >= 1000) {
        lastDbgMs = millis();
        Serial.printf("S,ch=%d,state=%s,imu=%d,x=%d,y=%d,z=%d,lim=%d,estop=%d,link=%d,lq=%d,tx=%lu,pair=%lu,peer=%d,grip=%d,gripok=%d\n",
                      curCh, pState == P_LINKED ? "linked" : (pState == P_SCAN ? "scan" : "try"),
                      imuOk ? 1 : 0, outX, outY, outZ, limitPct, estop ? 1 : 0,
                      linkOk ? 1 : 0, linkQ, (unsigned long)txRate, (unsigned long)pairCount,
                      cmdUnicast ? 1 : 0,
                      (gripDeg == 0xFF) ? -1 : (int)gripDeg, gripOk ? 1 : 0);
    }
}