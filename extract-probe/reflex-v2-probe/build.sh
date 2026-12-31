#!/bin/sh
# Needs arm-none-eabi-gcc, or falls back to: pip install ziglang
set -e; cd "$(dirname "$0")"
F="-std=c11 -O2 -Wall -Wextra -ffreestanding -nostdlib -fno-builtin -Wl,-T,src/link.ld -Wl,-e,Reset_Handler"
if command -v arm-none-eabi-gcc >/dev/null; then
  arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb $F src/main.c -lgcc -o probe.elf
  python3 tools/elf2bin.py probe.elf probe.bin
else
  python3 -m ziglang cc -target thumb-freestanding-eabi -mcpu=cortex_m4 -fno-sanitize=undefined $F src/main.c -o probe.elf
  python3 tools/elf2bin.py probe.elf probe.bin
fi
ls -l probe.bin
