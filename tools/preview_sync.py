#!/usr/bin/env python3
"""The sync line's previews side by side (1.4.2, look B): from the frames tools/preview_sync.cpp
writes (each with and without the panel), the menu and the notice cut out of each frame.
  python3 tools/preview_sync.py FRAMES OUT_PREFIX
writes OUT_PREFIX-estados.png (every state, 1080p at 125%, medium size) and
OUT_PREFIX-tamanhos-1080p-125.png / -4k-175.png (the result and "not sure" at the four sizes)."""
import os, sys
from PIL import Image, ImageChops, ImageDraw

SIZES = ['pequena', 'media', 'grande', 'maior']

def cut(path):
    """the menu (lower part) and the notice (top), each where the frame differs from its bare twin"""
    a = Image.open(path).convert('RGB')
    b = Image.open(path.replace('.png', '-sem-painel.png')).convert('RGB')
    d = ImageChops.difference(a, b).convert('L').point(lambda v: 255 if v > 24 else 0)
    w, h = a.size
    out = []
    # (the notice sits at the top's middle; the window's buttons at its ends are left out)
    for left, top, right, bottom in ((w // 4, 0, 3 * w // 4, h // 4), (0, h // 4, w, h)):
        box = d.crop((left, top, right, bottom)).getbbox()
        if box:
            m = max(8, w // 160)
            out.append(a.crop((max(0, left + box[0] - m), max(0, top + box[1] - m), min(w, left + box[2] + m), min(h, top + box[3] + m))))
    return out

def sheet(cells, out, bg=(24, 26, 30)):
    gap = 24
    cols = [[c for c in cell[1]] for cell in cells]
    widths = [max(im.width for im in col) for col in cols]
    heights = [sum(im.height for im in col) + gap * (len(col) - 1) for col in cols]
    W = sum(widths) + gap * (len(cols) + 1)
    H = max(heights) + 3 * gap
    img = Image.new('RGB', (W, H), bg)
    draw = ImageDraw.Draw(img)
    x = gap
    for (name, col), cw in zip(cells, widths):
        draw.text((x, 6), name, fill=(200, 200, 200))
        y = 2 * gap
        for im in col:
            img.paste(im, (x, y)); y += im.height + gap
        x += cw + gap
    img.save(out)
    print(out, img.size)

def main():
    frames, prefix = sys.argv[1], sys.argv[2]
    states = sorted({f.split('-media-')[1][:-4] for f in os.listdir(frames)
                     if '-1080p-125-media-' in f and not f.endswith('-sem-painel.png')})
    sheet([(s, cut(os.path.join(frames, 'B-1080p-125-media-' + s + '.png'))) for s in states], prefix + '-estados.png')
    for screen in ('1080p-125', '4k-175'):
        cells = []
        for st in ('3-acertada', '4-sem-certeza'):
            for size in SIZES:
                f = os.path.join(frames, 'B-%s-%s-%s.png' % (screen, size, st))
                if os.path.exists(f): cells.append((st + ' ' + size, cut(f)))
        sheet(cells, prefix + '-tamanhos-' + screen + '.png')

main()
