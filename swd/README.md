# Reading the FMS Reflex V2 stock firmware over SWD

Target: Nations **N32L403K8Q7**, 64 KB flash @ `0x08000000`, 16 KB SRAM @ `0x20000000`.

Everything here is **read-only**. `n32l403k8-ro.cfg` declares no flash bank, so
OpenOCD has no driver that can erase, program or unlock the part — those
commands fail closed with "no flash bank found". No work area is declared
either, so nothing is staged into SRAM.

## Wiring

SWD is broken out at **output header position 7**, so no soldering to the
package is needed:

| ST-Link V2 | Signal | Output 7 pin | MCU pin | Port |
|---|---|---|---|---|
| SWDIO | SWDIO | outer  | 23 | PA13 |
| SWCLK | SWCLK | centre | 24 | PA14 |
| GND   | GND    | ground | 16, 32, or pad 33 | VSS |

Note that output 7's centre pin is SWCLK, **not** the 5 V a servo header
normally carries. There is no 5 V on this header at all, so power the board
over Type-C and leave the ST-Link's 3.3 V pin unconnected. Blue V2 clones
drive that pin as an output rather than sensing VTref.

**NRST (pin 4) is not broken out on this board.** Connect-under-reset is
therefore unavailable unless you solder to the package pin, which is why the
`UNDER_RESET 1` option below cannot be used as-is. If a plain attach fails,
that option is not the quick fallback it would normally be — see the note in
Troubleshooting.

No ESC, motor or servos connected. Prop off.

## Step 1 — first contact (no dump yet)

Run from the project root. Confirms the DAP answers and the core is a Cortex-M4
before touching flash.

    openocd -f swd/n32l403k8-ro.cfg -c init -c targets -c "mdw 0xE000ED00" -c shutdown

Expect `CPUID` = `0x410FC24x` (Cortex-M4 r0p1 = `0x410FC241`).

If this fails with "unable to connect to the target", re-check wiring, then
retry with NRST asserted:

    openocd -c "set UNDER_RESET 1" -f swd/n32l403k8-ro.cfg -c init -c "reset halt" -c targets -c shutdown

## Step 2 — the dump, twice

    openocd -f swd/n32l403k8-ro.cfg -c init -c halt -c "dump_image swd/dumps/stock1.bin 0x08000000 0x10000" -c resume -c shutdown
    openocd -f swd/n32l403k8-ro.cfg -c init -c halt -c "dump_image swd/dumps/stock2.bin 0x08000000 0x10000" -c resume -c shutdown

Under-reset variant: add `-c "set UNDER_RESET 1"` before `-f`, and replace
`-c init -c halt` with `-c init -c "reset halt"`.

## Step 3 — validate before anything else

    python -I swd/check_dump.py swd/dumps/stock1.bin swd/dumps/stock2.bin

Checks size, initial SP, the first six exception vectors, fill statistics, and
that both reads are byte-identical. An all-zero dump is the RDP level 1
signature — if you see that, stop.

Copy both files somewhere off this machine before going further.

## Step 4 — option bytes (optional, run only AFTER a good dump)

`0x40022000` is the confirmed peripheral base for the flash controller, but the
datasheet carries no register map, so the offsets below are inferred from the
STM32F1-compatible layout and are **not verified** for this part. Reading them
is harmless either way; an unimplemented address may raise a bus fault, which
is why this comes after the dump rather than before it.

    openocd -f swd/n32l403k8-ro.cfg -c init -c halt -c "mdw 0x4002201C 2" -c "mdw 0x1FFFF800 4" -c resume -c shutdown

If `FLASH_OBR` follows the F1 layout, bit 1 is the read-protect flag.

## Troubleshooting

| Symptom | Try |
|---|---|
| "unable to connect to the target" | wiring; `set SPEED 100`; NRST is not broken out, so under-reset needs a solder wire to pin 4 |
| Connects, then drops | firmware may sleep or reuse PA13/PA14 — needs NRST, which is not broken out |
| "DEPRECATED ... dapdirect" / adapter not found | old ST-Link firmware: `set HLA 1` |
| The two dumps differ | `set SPEED 100` and re-read both |
| Dump is all `0x00` | RDP level 1. Stop. |
