#!/usr/bin/env python3
"""Render a mock-up of the launcher screen from the generated assets (layout mirrors wii/main.c)."""
import struct, sys
from pathlib import Path
from PIL import Image, ImageDraw
A = Path(sys.argv[1]); prof = int(sys.argv[2]); cursor_id = int(sys.argv[3]); slots = [int(x) for x in sys.argv[4].split(",") if x] if len(sys.argv) > 4 else []
out = sys.argv[5] if len(sys.argv) > 5 else "preview.png"
lines = (A / "index.txt").read_text().splitlines(); sec = {}; figs = {}
for l in lines:
    p = l.split("\t")
    if p[0] == "S": sec[int(p[1])] = p[2]
    if p[0] == "F": figs[int(p[1])] = dict(label=p[5], name=p[6], sec=int(p[3]), mask=int(p[4]))
view = [i for i in sorted(figs) if figs[i]["mask"] >> prof & 1]; n = len(view); cursor = view.index(cursor_id)
tb = (A / "thumbs.bin").read_bytes()
def thumb(i):
    d = tb[16 + i * 18432: 16 + (i + 1) * 18432]; im = Image.new("RGB", (96, 96)); px = im.load(); k = 0
    for ty in range(0, 96, 4):
        for tx in range(0, 96, 4):
            for y in range(4):
                for x in range(4):
                    v = (d[k] << 8) | d[k + 1]; k += 2
                    px[tx + x, ty + y] = (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
    return im
fb = (A / "font.bin").read_bytes(); cw, ch, cols, first, count, aw = struct.unpack(">6H", fb[4:16]); adv = fb[16:16 + count]
rows = (count + cols - 1) // cols; atlas = Image.new("L", (aw, ch * rows)); ap = atlas.load(); k = 256
for ty in range(0, ch * rows, 4):
    for tx in range(0, aw, 8):
        for y in range(4):
            for x in range(8): ap[tx + x, ty + y] = fb[k]; k += 1
def text(img, x, y, s, scale, col):
    for c in s:
        i = ord(c) - first
        if not 0 <= i < count: i = 0
        if i:
            g = atlas.crop(((i % cols) * cw, (i // cols) * ch, (i % cols) * cw + cw, (i // cols) * ch + ch))
            g = g.resize((max(1, int(cw * scale)), max(1, int(ch * scale))), Image.LANCZOS)
            img.paste(Image.new("RGB", g.size, col), (int(x), int(y)), g)
        x += adv[i] * scale
def width(s, scale): return sum(adv[max(0, min(count - 1, ord(c) - first))] * scale for c in s)
def fit(img, x, y, s, scale, maxw, col, center=False):
    w = width(s, scale)
    if w > maxw: scale *= maxw / w; w = maxw
    text(img, x - w / 2 if center else x, y, s, scale, col)
WHITE, DIM, GOLD, GREEN = (255,) * 3, (150, 155, 175), (255, 205, 70), (120, 230, 140)
img = Image.new("RGB", (640, 480), (16, 18, 30)); d = ImageDraw.Draw(img)
COLS, ROWS = 5, 3; top = max(0, cursor // COLS - ROWS + 1) if cursor // COLS >= ROWS else 0
d.rectangle([0, 0, 640, 42], fill=(30, 34, 56)); text(img, 16, 8, "SKYLANDERS LOADOUT", 0.95, GOLD)
fit(img, 300, 12, ["Swap Force", "Trap Team"][prof] + ": " + sec[figs[cursor_id]["sec"]], 0.7, 324, WHITE)
for r in range(ROWS):
    for c in range(COLS):
        pos = (top + r) * COLS + c
        if pos >= n: continue
        i = view[pos]; x, y = 20 + c * 120, 50 + r * 112; img.paste(thumb(i), (x + 12, y))
        if i in slots:
            d.rectangle([x + 12, y, x + 12 + 95, y + 95], outline=GREEN, width=3); d.rectangle([x + 12, y, x + 34, y + 20], fill=GREEN)
            text(img, x + 17, y - 1, str(slots.index(i) + 1), 0.75, (10, 30, 10))
        if pos == cursor: d.rectangle([x + 8, y - 4, x + 8 + 104, y - 4 + 118], outline=GOLD, width=3)
        fit(img, x + 60, y + 97, figs[i]["label"], 0.55, 114, WHITE if pos == cursor else DIM, True)
fit(img, 20, 50 + 3 * 112 + 2, figs[cursor_id]["name"], 0.75, 410, WHITE)
act = len(slots)
for s in range(16):
    x, y = 16 + s * 38, 406; d.rectangle([x, y, x + 33, y + 33], fill=(38, 42, 66))
    if s < len(slots): img.paste(thumb(slots[s]).resize((34, 34), Image.LANCZOS), (x, y))
    if s == act: d.rectangle([x - 2, y - 2, x + 35, y + 35], outline=GOLD, width=2)
    text(img, x + 2, y + 34, str(s + 1), 0.42, GOLD if s == act else DIM)
text(img, 16, 452, "A add/remove   B clear slot   1/2 pick slot   +/- section   HOME save + exit", 0.5, DIM)
fit(img, 440, 50 + 3 * 112 + 6, "Saved", 0.6, 190, GREEN)
img.save(out)
