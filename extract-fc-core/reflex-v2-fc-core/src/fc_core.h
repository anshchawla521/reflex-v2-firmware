// Fixed-wing core ported from github.com/anshchawla521/DIY_FC (GPL-3.0).
// No hardware access here: the board layer feeds it bytes, IMU data and time.
#pragma once
#include <stdint.h>

enum FlightMode : uint8_t { MODE_MANUAL, MODE_RATE, MODE_LEVEL };
enum Airframe   : uint8_t { PLANE_NORMAL, PLANE_WING, PLANE_VTAIL };

struct Sbus {                       // 100000 baud, 8E2, inverted
    uint16_t ch[16];                // raw, 172..1811
    bool frame_lost, rx_failsafe, seen;
    uint32_t last_ms;
    void byte(uint8_t b, uint32_t now_ms);
    bool failsafe(uint32_t now_ms) const { return !seen || rx_failsafe || now_ms - last_ms > 100; }
    uint8_t buf[25], idx;
};

struct Config {
    Airframe airframe = PLANE_NORMAL;
    // all in stick units (-1..1 = full throw). STARTING POINTS, never flown.
    float level_p[2] = {0.015f, 0.015f};         // roll, pitch: per degree
    float level_i[2] = {0.002f, 0.002f};         // per degree-second
    float rate_d[3]  = {0.0015f, 0.0015f, 0.002f}; // roll, pitch, yaw: per deg/s
    float max_bank = 45, max_pitch = 25;         // degrees at full stick
    float i_max = 0.2f;                          // most throw the I term may use
    int8_t gyro_sign[3]  = {1, 1, 1};
    int8_t servo_dir[3]  = {1, 1, 1};            // aileron/left, elevator/right, rudder
    int16_t trim_us[3]   = {0, 0, 0};
};

struct Imu { float gx, gy, gz, ax, ay, az; };   // deg/s, g. x fwd, y left, z up

struct FlightCore {
    Config cfg;
    Sbus rx{};
    FlightMode mode = MODE_MANUAL;
    bool armed = false, failsafe = true;
    float roll = 0, pitch = 0;                   // degrees; roll right +, nose up +
    uint16_t servo_us[3] = {1500, 1500, 1500}, throttle_us = 1000;
    void step(const Imu &m, float dt, uint32_t now_ms);
private:
    float q0 = 1, q1 = 0, q2 = 0, q3 = 0, integ[2] = {0, 0};
    bool arm_ready = false;
    void attitude(const Imu &m, float dt);
};
