#!/usr/bin/env python3
"""Turn the screens tools/emu.mjs saved into one PNG. Usage: python3 tools/shots.py BUILD/shots OUT.png"""
import glob
import os
import struct
import sys
from PIL import Image, ImageDraw

files = sorted(glob.glob(os.path.join(sys.argv[1], "*.rgb565")))
scale, pad, cols = 3, 20, 4
w = 128 * scale
rows = -(-len(files) // cols)
sheet = Image.new("RGB", (cols * (w + pad) + pad, rows * (w + pad + 14) + pad), (60, 60, 60))
draw = ImageDraw.Draw(sheet)
for i, f in enumerate(files):
    raw = open(f, "rb").read()
    px = struct.unpack(">%dH" % (128 * 128), raw)
    im = Image.new("RGB", (128, 128))
    im.putdata([((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31) for p in px])
    x, y = pad + (i % cols) * (w + pad), pad + (i // cols) * (w + pad + 14)
    draw.text((x, y), os.path.basename(f)[:-7], fill=(230, 230, 230))
    sheet.paste(im.resize((w, w), Image.NEAREST), (x, y + 14))
sheet.save(sys.argv[2])
print(sys.argv[2], len(files), "screens")
