#include "fc_core.h"

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float sqrtf_(float x) { return __builtin_sqrtf(x); }      // one VSQRT instruction
static float absf(float x) { return x < 0 ? -x : x; }
static float atan2_deg(float y, float x) {                       // error < 0.01 deg
    float ay = absf(y), ax = absf(x), mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (mx == 0) return 0;
    float a = mn / mx, s = a * a;
    float r = ((((((0.0028662257f*s - 0.0161657367f)*s + 0.0429096138f)*s - 0.0752896400f)*s
              + 0.1065626393f)*s - 0.1420889944f)*s + 0.1999355085f)*s - 0.3333314528f;
    r = (r * s * a + a) * 57.29578f;
    if (ay > ax) r = 90 - r;
    if (x < 0) r = 180 - r;
    return y < 0 ? -r : r;
}

void Sbus::byte(uint8_t b, uint32_t now) {
    if (idx == 0 && b != 0x0F) return;
    buf[idx++] = b;
    if (idx < 25) return;
    if (buf[24] != 0x00) {                       // out of sync: restart at next 0x0F
        uint8_t i = 1;
        while (i < 25 && buf[i] != 0x0F) i++;
        for (uint8_t j = i; j < 25; j++) buf[j - i] = buf[j];
        idx = (uint8_t)(25 - i);
        return;
    }
    idx = 0;
    uint32_t acc = 0; uint8_t bits = 0, c = 0;
    for (uint8_t i = 1; i < 23; i++) {
        acc |= (uint32_t)buf[i] << bits; bits = (uint8_t)(bits + 8);
        if (bits >= 11) { ch[c++] = acc & 0x7FF; acc >>= 11; bits = (uint8_t)(bits - 11); }
    }
    frame_lost = buf[23] & 4; rx_failsafe = buf[23] & 8;
    last_ms = now; seen = true;
}

void FlightCore::attitude(const Imu &m, float dt) {              // Madgwick, 6-axis
    const float D = 0.0174532925f, beta = 0.1f;
    float gx = m.gx * D, gy = m.gy * D, gz = m.gz * D;
    float d0 = 0.5f * (-q1*gx - q2*gy - q3*gz), d1 = 0.5f * ( q0*gx + q2*gz - q3*gy);
    float d2 = 0.5f * ( q0*gy - q1*gz + q3*gx), d3 = 0.5f * ( q0*gz + q1*gy - q2*gx);
    float n = sqrtf_(m.ax*m.ax + m.ay*m.ay + m.az*m.az);
    if (n > 0.7f && n < 1.3f) {                  // ignore accel in hard turns / vibration
        float ax = m.ax / n, ay = m.ay / n, az = m.az / n;
        float f0 = 2*(q1*q3 - q0*q2) - ax, f1 = 2*(q0*q1 + q2*q3) - ay, f2 = 1 - 2*(q1*q1 + q2*q2) - az;
        float s0 = -2*q2*f0 + 2*q1*f1, s1 = 2*q3*f0 + 2*q0*f1 - 4*q1*f2;
        float s2 = -2*q0*f0 + 2*q3*f1 - 4*q2*f2, s3 = 2*q1*f0 + 2*q2*f1;
        float sn = sqrtf_(s0*s0 + s1*s1 + s2*s2 + s3*s3);
        if (sn > 1e-9f) { d0 -= beta*s0/sn; d1 -= beta*s1/sn; d2 -= beta*s2/sn; d3 -= beta*s3/sn; }
    }
    q0 += d0*dt; q1 += d1*dt; q2 += d2*dt; q3 += d3*dt;
    float qn = 1 / sqrtf_(q0*q0 + q1*q1 + q2*q2 + q3*q3);
    q0 *= qn; q1 *= qn; q2 *= qn; q3 *= qn;
    roll = atan2_deg(2*(q0*q1 + q2*q3), 1 - 2*(q1*q1 + q2*q2));
    float sp = clampf(2*(q0*q2 - q1*q3), -1, 1);
    pitch = -atan2_deg(sp, sqrtf_(1 - sp*sp));   // y-left frame: nose up is -rotation
}

void FlightCore::step(const Imu &raw, float dt, uint32_t now) {
    dt = clampf(dt, 0.0001f, 0.02f);
    Imu m = raw;
    m.gx *= cfg.gyro_sign[0]; m.gy *= cfg.gyro_sign[1]; m.gz *= cfg.gyro_sign[2];
    attitude(m, dt);

    auto stick = [&](int c) { return clampf(((float)rx.ch[c] - 992) / 819.5f, -1, 1); };
    failsafe = rx.failsafe(now);
    float sr = 0, sp = 0, sy = 0, thr = 0;       // failsafe: sticks centred, motor off
    FlightMode want = MODE_LEVEL;                // ... and hold wings level
    if (!failsafe) {
        sr = stick(0); sp = stick(1); thr = (stick(2) + 1) * 0.5f; sy = stick(3);
        bool sw = stick(5) > 0.5f;               // CH6 arm, only with throttle low
        if (!sw) { armed = false; arm_ready = true; }
        else if (arm_ready && !armed && thr < 0.05f) armed = true;
        float md = stick(6);                     // CH7 low/mid/high
        want = md < -0.33f ? MODE_MANUAL : md < 0.33f ? MODE_RATE : MODE_LEVEL;
    } else { armed = false; arm_ready = false; } // must cycle the switch after a dropout
    if (want != mode) { integ[0] = integ[1] = 0; mode = want; }

    float r = sr, p = sp, y = sy;                // + = roll right, nose up, yaw right
    if (mode != MODE_MANUAL) {
        float pitch_rate = -m.gy, yaw_rate = -m.gz;
        if (mode == MODE_LEVEL) {
            float e[2] = { sr * cfg.max_bank - roll, sp * cfg.max_pitch - pitch }, u[2];
            for (int i = 0; i < 2; i++) {
                if (armed) integ[i] = clampf(integ[i] + cfg.level_i[i] * e[i] * dt, -cfg.i_max, cfg.i_max);
                else integ[i] = 0;
                u[i] = cfg.level_p[i] * e[i] + integ[i];
            }
            r = u[0]; p = u[1];
        }
        r -= cfg.rate_d[0] * m.gx; p -= cfg.rate_d[1] * pitch_rate; y -= cfg.rate_d[2] * yaw_rate;
    }
    float o[3] = { r, p, y };
    if (cfg.airframe == PLANE_WING)  { o[0] = p + r; o[1] = p - r; }
    if (cfg.airframe == PLANE_VTAIL) { o[1] = p + y; o[2] = p - y; }
    for (int i = 0; i < 3; i++)
        servo_us[i] = (uint16_t)(0.5f + clampf(1500 + cfg.trim_us[i] + 500 * cfg.servo_dir[i] * clampf(o[i], -1, 1), 1000, 2000));
    throttle_us = armed ? (uint16_t)(1000 + 1000 * thr) : 1000;
}
