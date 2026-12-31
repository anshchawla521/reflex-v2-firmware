#!/usr/bin/env python3
"""Decode a probe dump: python decode.py report.bin   (0x248 bytes from 0x20000000)"""
import struct, sys
PINS=[*range(0,13),15,*range(16,32),0x2D,0x2E,0x2F,0x3E,0x3F]
nm=lambda p:f"P{'ABCD'[p>>4]}{p&15}"
d=open(sys.argv[1],'rb').read()
if len(d)<0x248: sys.exit("dump too short, need 0x248 bytes")
magic,stage,_,_,_,st,ni,ns=struct.unpack_from('<8I',d,0)
if magic!=0x32584652: sys.exit(f"bad magic {magic:#x}: probe is not running")
print("stage:",{1:'pin levels',2:'I2C scan',3:'SPI scan',4:'live (scan finished)'}.get(stage,stage))
print("servo pulse:",['off','running','REFUSED: pin is held by something else'][st])
up=struct.unpack_from('<4H',d,0x20); dn=struct.unpack_from('<4H',d,0x28)
b=lambda a,p:(a[p>>4]>>(p&15))&1
print("held LOW :",*[nm(p) for p in PINS if not b(up,p)])
print("held HIGH:",*[nm(p) for p in PINS if b(dn,p)])
print("\nI2C hits:",ni)
for i in range(ni):
    c,a,ad,w,x,y=d[0x30+8*i:0x36+8*i]
    print(f"  SCL={nm(c)} SDA={nm(a)} addr={ad:#04x}  [0x75]={w:#04x} [0x0F]={x:#04x} [0x00]={y:#04x}")
print("SPI hits:",ns)
for i in range(ns):
    c,k,o,m,r,v=d[0xB0+8*i:0xB6+8*i]
    print(f"  CS={nm(c)} SCK={nm(k)} MOSI={nm(o)} MISO={nm(m)}  reg {r:#04x} = {v:#04x}")
e=struct.unpack_from('<35I',d,0x130); h=struct.unpack_from('<35I',d,0x1BC)
print("\nactive pins:")
for p,x,y in zip(PINS,e,h):
    if x: print(f"  {nm(p):5} edges={x:<8} last high pulse={y} us")
