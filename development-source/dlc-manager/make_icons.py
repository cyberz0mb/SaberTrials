"""Generate the monochrome masks used by the native DLC library at any UI scale."""
from pathlib import Path
from math import hypot
import struct

output = Path(__file__).resolve().parents[2] / "ui/assets/sabertrials/dlc"
size = 64

def segment(x, y, a, b):
    dx, dy = b[0]-a[0], b[1]-a[1]
    t = max(0, min(1, ((x-a[0])*dx+(y-a[1])*dy)/(dx*dx+dy*dy)))
    return hypot(x-a[0]-t*dx, y-a[1]-t*dy)

def ink(shape, x, y):
    if shape == "search":
        return abs(hypot(x-27,y-26)-14)<3 or segment(x,y,(37,36),(51,50))<3
    if abs(hypot(x-32,y-32)-26)<2.7:
        return True
    if shape == "enabled":
        return min(segment(x,y,(18,32),(28,42)),segment(x,y,(28,42),(46,22)))<3
    if shape == "disabled":
        return min(segment(x,y,(22,22),(42,42)),segment(x,y,(22,42),(42,22)))<3
    if shape == "warning":
        return segment(x,y,(32,18),(32,34))<3.1 or hypot(x-32,y-43)<3.4
    return segment(x,y,(20,32),(44,32))<2.7

output.mkdir(parents=True, exist_ok=True)
for name in ("enabled","disabled","warning","inactive","search"):
    pixels=bytearray()
    for y in range(size):
        for x in range(size):
            coverage=sum(ink(name,x+(i+.5)/4,y+(j+.5)/4) for j in range(4) for i in range(4))
            pixels.extend((255,255,255,round(255*coverage/16)))
    header=struct.pack("<BBB5xHHHHBB",0,0,2,0,0,size,size,32,0x28)
    (output / (name+".tga")).write_bytes(header+pixels)

