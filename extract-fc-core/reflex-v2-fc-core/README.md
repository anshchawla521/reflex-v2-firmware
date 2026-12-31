# DIY_FC core for the Reflex V2 (fixed wing)

Portable flight core adapted from github.com/anshchawla521/DIY_FC (GPL-3.0, see LICENSE).
**It cannot be flashed yet**: the board layer (IMU, SBUS UART, servo timers) needs the
pin map from the probe firmware or a stock firmware dump. Host-tested only, never flown.

    g++ -std=c++17 test/test.cpp src/fc_core.cpp -o t && ./t

Kept: Madgwick attitude, SBUS, angle PID structure, arming.
Changed: quad mixer -> aileron/elevator/rudder, flying wing, V-tail; one-shot motor pulses ->
1000-2000 us servo values; MANUAL / RATE / LEVEL on CH7; arm on CH6 (switch cycled, throttle low).
Dropped: BMI270 table, GPS, compass, baro, SD, OSD, Arduino.

Channels: 1 roll, 2 pitch, 3 throttle, 4 yaw, 6 arm, 7 mode.
Conventions: roll right +, nose up +, yaw right +. IMU axes x forward, y left, z up.
Gains are untuned starting points. Check every surface direction on the bench, prop off.
