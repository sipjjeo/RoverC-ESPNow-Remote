/*
 * rc_proto.h — RoverC 遥控链路协议 v4 (ESP-NOW 二进制帧 + 信道配对 + 夹爪)
 * 主控(StickC Plus2) 与 遥控(Cardputer ADV / StickS3) 共用, 三端必须同版本
 *
 * v4 变化:
 *   - CMD 帧新增 gripper 字段, 支持 RoverC Pro 的伺服夹爪
 *   - TELE 帧回传夹爪实际角度, 遥控端可显示夹爪状态
 *   - 新增 RC_FLAG_GRIP 标志位
 *
 * v3 变化:
 *   - 每帧带 type 字段, 区分 CMD / TELE / BEACON / HELLO
 *   - 不再硬编码信道: 两端各自扫 1~13, 握手成功后锁定并存入 NVS
 *   - 全部走广播, 不需要预先知道对方 MAC
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define RC_MAGIC 0xA7
#define RC_VER 4

#define RC_CH_MIN 1          // 可配对信道范围
#define RC_CH_MAX 13
#define RC_CH_DEFAULT 6      // 从未配对过时的首选信道

#define RC_CMD_HZ 50             // 遥控下发频率
#define RC_LINK_TIMEOUT 500      // ms, 主控收不到指令自动停车
#define RC_BEACON_MS 250         // 主控广播心跳周期
#define RC_PAIR_DWELL_MS 420     // 扫描时每个信道停留时间
#define RC_REPAIR_MS 4000        // 锁定后多久收不到对方就重新扫描

// ---- RoverC Pro 舵机夹爪 (SG92R) ----
// 官方实现: Servo_angle(ch, degree) -> Send_iic((ch-1)|0x10, min(90,max(0,degree)))
// 官方示例: Servo_angle(1, 90)=夹紧, Servo_angle(1, 0)=张开。
// 角度模式范围 0-90°(不是脉宽模式的 500-1000us)。v3.3.2 修正:
// 之前误限幅 0-45 / 夹紧只给 42° -> 只有一半行程, 实机"合不上"。
#define RC_GRIP_MIN_DEG   0
#define RC_GRIP_MAX_DEG   90
#define RC_GRIP_OPEN_DEG  0       // 张开(官方 0°)
#define RC_GRIP_CLOSE_DEG 85      // 夹紧(官方 90°, 留 5° 余量防顶死)
#define RC_GRIP_DEADBAND  1       // 渐进闭合每步 1°, 死区同步收紧
#define RC_GRIP_STEP_MS   20      // 渐进步进间隔: 0->85 约 1.7s, 慢速平稳
#define RC_GRIP_STEP_DEG  1       // 每步角度

enum {
    RC_PKT_CMD    = 1,   // 遥控 -> 主控
    RC_PKT_TELE   = 2,   // 主控 -> 遥控(状态回传)
    RC_PKT_BEACON = 3,   // 主控 -> 广播(我在这个信道, 带我的 MAC)
    RC_PKT_HELLO  = 4,   // 遥控 -> 广播(我在找主控)
};

enum {
    RC_FLAG_ESTOP = 1 << 0,
    RC_FLAG_TILT  = 1 << 1,
    RC_FLAG_CAL   = 1 << 2,
    RC_FLAG_PAIR  = 1 << 3,   // 遥控端处于配对扫描中
    RC_FLAG_GRIP  = 1 << 4,   // 本帧 gripper 字段有效
};

enum {
    RC_GRIP_HOLD  = 0,   // 保持当前角度不动
    RC_GRIP_OPEN  = 1,   // 张开
    RC_GRIP_CLOSE = 2,   // 夹紧
};

// 遥控 -> 主控
struct __attribute__((packed)) rc_cmd_t {
    uint8_t  magic;   // RC_MAGIC
    uint8_t  ver;     // RC_VER
    uint8_t  type;    // RC_PKT_CMD
    int8_t   x;       // 平移   -100..100
    int8_t   y;       // 前后   -100..100
    int8_t   z;       // 旋转   -100..100
    uint8_t  limit;   // 限速 10..100
    uint8_t  flags;
    uint8_t  gripper; // 夹爪: 0=保持 1=张开 2=夹紧
    uint8_t  gripDeg; // 夹爪目标角 0..90 (可选, 供细调)
    uint16_t seq;
    uint8_t  chk;
};

// 主控 -> 遥控
struct __attribute__((packed)) rc_tele_t {
    uint8_t  magic;
    uint8_t  ver;
    uint8_t  type;      // RC_PKT_TELE
    int8_t   x, y, z;   // 实际下发到电机
    uint8_t  limit;
    uint8_t  estop;
    uint8_t  i2cOk;     // 0x38 在线
    uint8_t  bat;       // 主控电量 %
    int16_t  mv;        // 主控电压 mV
    uint8_t  ch;        // 当前锁定信道
    int8_t   rssi;      // 预留(本版 ESP-IDF 取不到)
    uint8_t  gripDeg;   // 夹爪当前实际角度 0..90 (0xFF = 未启用/无舵机)
    uint8_t  gripOk;    // 1 = 舵机写入成功
    uint16_t seq;
    uint8_t  chk;
};

// 主控 -> 广播
struct __attribute__((packed)) rc_beacon_t {
    uint8_t  magic;
    uint8_t  ver;
    uint8_t  type;      // RC_PKT_BEACON
    uint8_t  ch;        // 主控当前信道
    uint8_t  mac[6];    // 主控 MAC
    uint8_t  i2cOk;
    uint8_t  bat;
    uint16_t uptime_s;
    uint16_t seq;
    uint8_t  chk;
};

// 遥控 -> 广播
struct __attribute__((packed)) rc_hello_t {
    uint8_t  magic;
    uint8_t  ver;
    uint8_t  type;      // RC_PKT_HELLO
    uint8_t  ch;        // 遥控当前所在信道
    uint8_t  mac[6];
    uint16_t seq;
    uint8_t  chk;
};

// 校验: 0x5A 起, 累加 p[i]*3, 不含最后一字节
static inline uint8_t rc_checksum(const uint8_t *p, size_t n) {
    uint8_t s = 0x5A;
    for (size_t i = 0; i < n - 1; i++) s = (uint8_t)(s + p[i] * 3);
    return s;
}

// 夹爪角度硬限幅 —— 防止协议被篡改或遥控端有 bug 时顶死舵机
static inline uint8_t rc_grip_deg(uint8_t deg) {
    if (deg > RC_GRIP_MAX_DEG) deg = RC_GRIP_MAX_DEG;
    return deg;
}
