# Reflex V2 board probe (N32L403K8Q7)

Finds the IMU, receiver and servo pins. It is **not flight firmware**.
Tested only in a CPU emulator with fake SPI and I2C sensors, never on a real board.

## Before you start
- No ESC, no motor, no servos connected. Power the board from 3.3 V / 5 V bench supply.
- Flashing erases the FMS firmware. No copy of it is included here.

## 1. Connect SWD
PA13 = SWDIO, PA14 = SWCLK, plus GND, 3V3 and ideally NRST.
Check the QFN32 pin numbers in the N32L40x datasheet, then beep them out to a pad.

## 2. Try to back up the stock firmware
    pyocd pack update
    pyocd pack install n32l403k8
    pyocd cmd -t n32l403k8 -c "savemem 0x08000000 0x10000 stock.bin"
If the read fails or is all 00/FF, read protection is on. Removing it wipes the
chip, so decide then whether you accept losing the stock firmware for good.
(The pack name is from Keil's device list; the pyocd steps are untested on this chip.
A J-Link or the vendor's own tool are alternatives.)

## 3. Flash and read
    pyocd flash -t n32l403k8 --base-address 0x08000000 probe.bin
Power cycle, wait about a minute, then:
    pyocd cmd -t n32l403k8 -c "savemem 0x20000000 0x248 report.bin"
    python3 tools/decode.py report.bin

## 4. Find receiver inputs
Connect the receiver, move one stick at a time, dump again. The active pin's
pulse width follows the stick (PWM), or edges climb fast (SBUS / PPM).

## 5. Find servo outputs
Connect ONE spare servo. Pin code = port*16 + pin (PA8=0x08, PB0=0x10).
    write32 0x20000008 0x10      # pin
    write32 0x2000000C 1700      # microseconds, 900-2100
    write32 0x20000010 0xA5A5    # start (0 = stop)
Pins that something else is holding are refused.

## Build
    sh build.sh       # arm-none-eabi-gcc, or: pip install ziglang
