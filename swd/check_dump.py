#!/usr/bin/env python3
"""Validate an N32L403K8Q7 flash dump (64 KB @ 0x08000000).

    python -I swd/check_dump.py swd/dumps/stock1.bin [swd/dumps/stock2.bin]

Exit code 0 = looks like a real firmware image, 1 = something is wrong.
"""
import hashlib
import struct
import sys

FLASH_BASE = 0x08000000
FLASH_SIZE = 0x10000          # 64 KB
RAM_BASE = 0x20000000
RAM_TOP = 0x20004000          # 16 KB

VEC_NAMES = ["Reset", "NMI", "HardFault", "MemManage", "BusFault", "UsageFault"]


def load(path):
    with open(path, "rb") as f:
        return f.read()


def check(path, data):
    problems = []
    notes = []

    print(f"\n=== {path} ===")
    print(f"size        {len(data)} bytes", end="")
    if len(data) != FLASH_SIZE:
        print(f"   *** expected {FLASH_SIZE} ***")
        problems.append(f"size is {len(data)}, expected {FLASH_SIZE}")
    else:
        print("   ok")

    print(f"sha256      {hashlib.sha256(data).hexdigest()}")

    if len(data) < 32:
        problems.append("too short to hold a vector table")
        return problems, notes

    # --- blank / protected detection -------------------------------------
    n_ff = data.count(0xFF)
    n_00 = data.count(0x00)
    print(f"fill        0xFF {n_ff} ({100*n_ff/len(data):.1f}%)   "
          f"0x00 {n_00} ({100*n_00/len(data):.1f}%)")
    if n_ff == len(data):
        problems.append("entirely 0xFF -- chip is erased, or reads are being "
                        "faked by read protection")
    elif n_00 == len(data):
        problems.append("entirely 0x00 -- classic RDP level 1 signature "
                        "(debug attaches, flash reads return zero). STOP.")
    elif n_00 > 0.99 * len(data):
        problems.append(f"{100*n_00/len(data):.1f}% zeros -- suspiciously "
                        "close to an RDP-blocked read")

    # --- vector table -----------------------------------------------------
    words = struct.unpack_from("<8I", data, 0)
    sp = words[0]
    print(f"\nword 0 (SP) 0x{sp:08X}", end="")
    if RAM_BASE < sp <= RAM_TOP and sp % 4 == 0:
        print(f"   ok (inside 16 KB SRAM, {RAM_TOP - sp} bytes below top)")
    else:
        print("   *** not a plausible stack pointer for 16 KB @ 0x20000000 ***")
        problems.append(f"initial SP 0x{sp:08X} outside "
                        f"0x{RAM_BASE:08X}..0x{RAM_TOP:08X}")

    thumb_ok = 0
    for i, name in enumerate(VEC_NAMES, start=1):
        v = words[i]
        in_flash = FLASH_BASE <= (v & ~1) < FLASH_BASE + FLASH_SIZE
        thumb = bool(v & 1)
        ok = in_flash and thumb
        thumb_ok += ok
        flag = "ok" if ok else ("*** not a thumb address in flash ***"
                                if v not in (0, 0xFFFFFFFF) else "(unused)")
        print(f"word {i} {name:<10} 0x{v:08X}   {flag}")

    if thumb_ok == 0:
        problems.append("no exception vector points into flash with the thumb "
                        "bit set -- this is not a vector table")
    elif thumb_ok < 3:
        notes.append(f"only {thumb_ok}/{len(VEC_NAMES)} vectors look valid; "
                     "check the dump started at 0x08000000")

    # --- where does the code stop? ---------------------------------------
    tail = len(data)
    while tail > 0 and data[tail - 1] == 0xFF:
        tail -= 1
    if tail < len(data):
        print(f"\ncode extent ~{tail} bytes "
              f"({100*tail/len(data):.1f}% of flash), "
              f"{len(data)-tail} bytes of 0xFF tail")
    else:
        print("\ncode extent no 0xFF tail -- flash is full to the last byte")

    return problems, notes


def main(argv):
    if not 1 <= len(argv) <= 2:
        print(__doc__)
        return 2

    blobs = []
    all_problems = []
    all_notes = []
    for p in argv:
        try:
            d = load(p)
        except OSError as e:
            print(f"cannot read {p}: {e}")
            return 1
        blobs.append((p, d))
        pr, nt = check(p, d)
        all_problems += [f"{p}: {x}" for x in pr]
        all_notes += [f"{p}: {x}" for x in nt]

    if len(blobs) == 2:
        (p1, d1), (p2, d2) = blobs
        print("\n=== dump comparison ===")
        if d1 == d2:
            print("identical -- both reads agree, the link is stable")
        else:
            diff = [i for i in range(min(len(d1), len(d2))) if d1[i] != d2[i]]
            print(f"*** DIFFER at {len(diff)} byte(s), first at "
                  f"0x{diff[0]:04X} (flash 0x{FLASH_BASE+diff[0]:08X}) ***"
                  if diff else "*** lengths differ ***")
            all_problems.append("the two dumps are not identical -- the SWD "
                                "link is marginal, slow the adapter down and "
                                "re-read")

    print("\n" + "=" * 60)
    for n in all_notes:
        print(f"note:    {n}")
    if all_problems:
        for x in all_problems:
            print(f"PROBLEM: {x}")
        print("\nVERDICT: do NOT treat this as a good dump.")
        return 1
    print("VERDICT: looks like a valid 64 KB firmware image.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
