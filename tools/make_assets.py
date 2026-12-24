#!/usr/bin/env python3
"""Build the picture-launcher assets from your figure library and card art.

  python make_assets.py --library <sd>/skylanders/e11 --cards "<pack>/The Static Rift/Phone" --out <sd>/skylanders/launcher

Writes  index.txt  (names/sections, keyed by each figure's data hash),
        thumbs.bin (96x96 card thumbnails, GX RGB565 tiled),
        font.bin   (anti-aliased font atlas, GX I8 tiled).
Figures with no card art get a generated tile.  Nothing here touches figure files or saves.
"""
import argparse, json, re, struct, sys
from pathlib import Path, PureWindowsPath
from PIL import Image, ImageDraw, ImageFont

TW = TH = 96
FONT_CELL = (16, 24); FONT_COLS = 16; FONT_FIRST = 32; FONT_COUNT = 96
FONT_CANDIDATES = ["/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "C:/Windows/Fonts/arialbd.ttf",
                   "C:/Windows/Fonts/segoeuib.ttf", "/Library/Fonts/Arial Bold.ttf", "/System/Library/Fonts/Supplemental/Arial Bold.ttf"]

def norm(s): return re.sub(r"[^a-z0-9]", "", s.lower())

def gx_tiles(img, tw, th, pack):
    """Re-order an image into GX texel tiles: 4x4 for 16-bit formats (RGB565), 8x4 for 8-bit formats (I8)."""
    w, h = img.size; px = img.load(); out = bytearray()
    assert w % tw == 0 and h % th == 0
    for ty in range(0, h, th):
        for tx in range(0, w, tw):
            for y in range(th):
                for x in range(tw): out += pack(px[tx + x, ty + y])
    return bytes(out)

def rgb565(p): r, g, b = p[:3]; return struct.pack(">H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
def i8(p): return bytes((p,))                            # I8: intensity is used for colour AND alpha by the GPU

def load_font(size):
    for f in FONT_CANDIDATES:
        if Path(f).exists(): return ImageFont.truetype(f, size)
    return ImageFont.load_default(size)

# Games the launcher can be set up for. Each figure carries a bit per game it works in.
#   Swap Force plays Spyro's Adventure + Giants + Swap Force figures (not Trap Team; Sidekicks only work in Trap Team and later).
#   Trap Team plays everything from games 1-4.  "Unreleased" entries are debug leftovers, hidden everywhere.
PROFILES = ["Swap Force", "Trap Team"]

def profile_mask(parts):
    game = int(re.match(r"(\d+)", parts[0]).group(1)) if re.match(r"\d+", parts[0]) else 0
    cat = parts[1].lower() if len(parts) > 2 else ""
    if "unreleased" in cat or game > 4: return 0
    if game == 0: return 0b11                               # library without the pack's folder layout: show everywhere
    mask = 0b10                                             # Trap Team
    if game <= 3 and "sidekick" not in cat: mask |= 0b01    # Swap Force
    return mask

def is_swapper(stem): return stem.endswith(" Top") or stem.endswith(" Bottom")

def section_title(parts):
    game = re.sub(r"^\d+\.\s*", "", parts[0]); cat = re.sub(r"^\d+\)\s*", "", parts[1]) if len(parts) > 2 else ""
    return f"{game} - {cat}" if cat else game

SECTION_TINT = [(60, 90, 160), (150, 70, 60), (60, 130, 80), (130, 90, 150), (170, 130, 50), (50, 130, 140)]

def placeholder(label, tint):
    im = Image.new("RGB", (TW, TH), tint); d = ImageDraw.Draw(im)
    for y in range(TH):                                  # light vertical gradient
        d.line([(0, y), (TW, y)], fill=tuple(min(255, c + y // 3) for c in tint))
    f = load_font(13); words, lines, cur = label.split(), [], ""
    for w in words:
        t = (cur + " " + w).strip()
        if d.textlength(t, font=f) <= TW - 8: cur = t
        else: lines.append(cur); cur = w
    lines.append(cur)
    y = (TH - 15 * len(lines)) // 2
    for ln in lines: d.text(((TW - d.textlength(ln, font=f)) / 2, y), ln, font=f, fill=(255, 255, 255)); y += 15
    return im

def build_font(out):
    cw, ch = FONT_CELL; rows = (FONT_COUNT + FONT_COLS - 1) // FONT_COLS
    atlas = Image.new("L", (cw * FONT_COLS, ch * rows), 0); f = load_font(19); adv = bytearray()
    for i in range(FONT_COUNT):
        c = chr(FONT_FIRST + i); cell = Image.new("L", (cw, ch), 0); ImageDraw.Draw(cell).text((1, 1), c, font=f, fill=255)
        adv.append(max(4, min(cw, int(round(f.getlength(c))) + 1)))
        atlas.paste(cell, ((i % FONT_COLS) * cw, (i // FONT_COLS) * ch))
    atlas = atlas.point(lambda v: int(255 * (v / 255) ** 0.6))       # I8 modulates colour and alpha: brighten edges
    hdr = b"SKFN" + struct.pack(">6H", cw, ch, FONT_COLS, FONT_FIRST, FONT_COUNT, atlas.size[0]) + bytes(adv)
    (out / "font.bin").write_bytes(hdr.ljust(256, b"\0") + gx_tiles(atlas, 8, 4, i8))

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--library", required=True, type=Path)
    ap.add_argument("--cards", required=True, type=Path, help="folder that contains 'Cards 1' ... 'Cards 6' (e.g. The Static Rift/Phone)")
    ap.add_argument("--out", required=True, type=Path); a = ap.parse_args()
    lib = json.loads((a.library / "library.json").read_text(encoding="utf-8"))
    cards = {}
    for d in sorted(a.cards.iterdir()):
        if d.is_dir() and d.name.lower().startswith("cards"):
            for p in d.iterdir():
                if p.suffix.lower() in (".jpg", ".jpeg", ".png"): cards.setdefault(norm(p.stem), p)
    if not cards: sys.exit(f"no card art found under {a.cards}")
    a.out.mkdir(parents=True, exist_ok=True)
    sections, sec_of, rows, thumbs, missing = [], [], [], bytearray(), 0
    for e in lib:
        parts = PureWindowsPath(e["source"]).parts; title = section_title(parts)
        if not sections or sections[-1] != title: sections.append(title)
        sid = len(sections) - 1; stem = PureWindowsPath(e["source"]).stem
        label = e.get("display_name", e["name"])
        art = cards.get(norm(stem))
        if art:
            im = Image.open(art).convert("RGB")
            if is_swapper(stem): im = im.rotate(90)              # swapper cards are stored rotated 90 degrees clockwise
            im = im.resize((TW, TH), Image.LANCZOS)
        else: im = placeholder(stem, SECTION_TINT[sid % len(SECTION_TINT)]); missing += 1
        thumbs += gx_tiles(im, 4, 4, rgb565)
        full = re.sub(r"[^\x20-\x7e]", "", stem)
        rows.append(f"F\t{e['index']}\t{e['fnv']:08x}\t{sid}\t{profile_mask(parts)}\t{label}\t{full}")
    txt = ["SKLI 2", f"N\t{len(lib)}\t{len(sections)}\t{len(PROFILES)}"] + [f"P\t{i}\t{n}" for i, n in enumerate(PROFILES)] \
          + [f"S\t{i}\t{t}" for i, t in enumerate(sections)] + rows
    (a.out / "index.txt").write_text("\n".join(txt) + "\n", encoding="ascii", errors="replace")
    (a.out / "thumbs.bin").write_bytes(b"SKTH" + struct.pack(">IHH", len(lib), TW, TH) + bytes(4) + bytes(thumbs))
    build_font(a.out)
    print(f"{len(lib)} figures, {len(sections)} sections, {len(lib) - missing} with card art, {missing} generated tiles -> {a.out}")

if __name__ == "__main__": main()
