#include "../src/fc_core.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
static int bad = 0;
#define CK(c, ...) do { bool ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); puts(""); bad += !ok_; } while (0)
static void frame(uint8_t *f, const int *c, uint8_t flags = 0) {
    for (int i = 0; i < 25; i++) f[i] = 0;
    f[0] = 0x0F; f[23] = flags;
    for (int i = 0; i < 16; i++) for (int b = 0; b < 11; b++) if (c[i] >> b & 1) f[1 + (i*11+b)/8] |= 1 << ((i*11+b)%8);
}
struct Rig { FlightCore fc; uint32_t ms = 0; int c[16]; Imu m{0,0,0,0,0,1};
    Rig() { for (int &x : c) x = 992; c[2] = c[5] = 172; c[6] = 172; }
    void run(int n, bool rx = true, uint8_t fl = 0) { for (int i = 0; i < n; i++, ms++) {
        if (rx && ms % 10 == 0) { uint8_t f[25]; frame(f, c, fl); for (uint8_t b : f) fc.rx.byte(b, ms); }
        fc.step(m, 0.001f, ms); } } };
int main() {
    { Rig r; for (int i = 0; i < 16; i++) r.c[i] = 172 + 100*i; r.run(1); bool ok = true;
      for (int i = 0; i < 16; i++) ok &= r.fc.rx.ch[i] == r.c[i]; CK(ok, "SBUS decodes 16 channels"); }
    { Sbus s{}; int c[16]; for (int &x : c) x = 0x0F0; uint8_t f[25]; frame(f, c); srand(1); int got = 0;
      for (int k = 0; k < 20000; k++) { uint8_t b = rand(); s.byte(b, 0); }
      for (int k = 0; k < 40; k++) for (uint8_t b : f) s.byte(b, 7);
      for (int i = 0; i < 16; i++) got += s.ch[i] == 0x0F0; CK(got == 16 && s.last_ms == 7, "SBUS resyncs after 20000 junk bytes"); }
    { Rig r; const float D = M_PI/180; r.m = {0,0,0,0,(float)sin(30*D),(float)cos(30*D)}; r.run(15000);
      CK(fabs(r.fc.roll-30) < .5 && fabs(r.fc.pitch) < .5, "attitude: right bank 30 -> %.2f / %.2f", r.fc.roll, r.fc.pitch);
      Rig p; p.m = {0,0,0,(float)sin(20*D),0,(float)cos(20*D)}; p.run(15000);
      CK(fabs(p.fc.pitch-20) < .5, "attitude: nose up 20 -> %.2f", p.fc.pitch);
      Rig g; g.m = {0,0,0,0,0,0}; g.m.gx = 90; g.run(500); CK(fabs(g.fc.roll-45) < .5, "gyro only 90 dps x 0.5 s -> %.2f", g.fc.roll);
      r.c[6] = 1811; r.run(50); CK(r.fc.mode == MODE_LEVEL && r.fc.servo_us[0] < 1500, "LEVEL: banked right -> left aileron %d", r.fc.servo_us[0]);
      p.c[6] = 1811; p.run(50); CK(p.fc.servo_us[1] < 1500, "LEVEL: nose high -> down elevator %d", p.fc.servo_us[1]);
      r.run(300, false); CK(r.fc.failsafe && r.fc.servo_us[0] < 1500 && r.fc.throttle_us == 1000, "link lost -> motor off, still levelling"); }
    { Rig r; r.c[0] = 1811; r.m.gx = 100; r.run(20); CK(r.fc.servo_us[0] == 1999 || r.fc.servo_us[0] == 2000, "MANUAL: gyro ignored %d", r.fc.servo_us[0]); }
    { Rig r; r.c[6] = 992; r.m.gx = 100; r.run(20); CK(r.fc.servo_us[0] < 1500, "RATE: opposes right roll %d", r.fc.servo_us[0]); }
    { Rig r; r.c[5] = 1811; r.run(20); CK(!r.fc.armed, "switch on at boot -> not armed");
      r.c[5] = 172; r.run(20); r.c[2] = 1000; r.c[5] = 1811; r.run(20); CK(!r.fc.armed, "throttle up -> refuses to arm");
      r.c[2] = 172; r.run(20); CK(r.fc.armed, "throttle low + switch cycled -> armed");
      r.c[2] = 1811; r.run(20); CK(r.fc.throttle_us > 1990, "throttle passes when armed");
      r.run(150, false); CK(r.fc.throttle_us == 1000, "dropout cuts motor");
      r.run(50); CK(r.fc.throttle_us == 1000, "link back -> motor stays off until re-armed");
      Rig f; f.run(20, true, 8); CK(f.fc.failsafe, "receiver failsafe flag honoured"); }
    { Rig r; r.m = {0,-90,0,0,0,0}; r.run(500); CK(fabs(r.fc.pitch-45) < .5, "gyro only nose up -> %.2f", r.fc.pitch); }
    { Rig r; r.fc.cfg.airframe = PLANE_WING; r.c[1] = 1400; r.run(20); auto s = r.fc.servo_us; bool same = s[0] == s[1] && s[0] > 1500; r.c[1] = 992; r.c[0] = 1400; r.run(20);
      CK(same && s[0] + s[1] == 3000 && s[0] > 1500, "flying wing: pitch together, roll opposite"); }
    { Rig r; r.fc.cfg.airframe = PLANE_VTAIL; r.c[3] = 1400; r.run(20); auto s = r.fc.servo_us; CK(s[1] + s[2] == 3000 && s[1] > 1500 && s[0] == 1500, "V-tail: yaw opposite"); }
    printf("%s\n", bad ? "FAILURES" : "all passed"); return bad;
}
