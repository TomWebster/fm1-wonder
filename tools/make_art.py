#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Draws the seven stained-glass pictures: art/*.png and app/art.h (64 colours each, LZ4).

A picture is a map of shapes (each a colour). The glass is cut from it: every shape is split into panes, each pane its
own depth of colour, with lead between them and light falling from the picture's lamp."""
import math, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.spatial import cKDTree
ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "base/tools"))
import lz4blk
W, H, S = 240, 168, 4


class Pic:
    def __init__(s, bg, seed):
        s.im = Image.new("I", (W * S, H * S), 0); s.d = ImageDraw.Draw(s.im)
        s.col, s.cell, s.lit = [bg], [15], [0.0]; s.rng = np.random.default_rng(seed); s.top = []
    def add(s, col, cell=0, lit=0.0):
        if isinstance(col, int): return col       # a shape made of several strokes, no lead between them
        s.col.append(col); s.cell.append(cell); s.lit.append(lit); return len(s.col) - 1
    def pts(s, p): return [(x * S, y * S) for x, y in p]
    def poly(s, p, col, cell=0, lit=0.0): s.d.polygon(s.pts(p), fill=s.add(col, cell, lit))
    def disc(s, x, y, r, col, cell=0, lit=0.0, ry=None):
        ry = ry or r; s.d.ellipse([(x - r) * S, (y - ry) * S, (x + r) * S, (y + ry) * S], fill=s.add(col, cell, lit))
    def line(s, p, w, col, lit=0.0):
        i = s.add(col, 0, lit); s.d.line(s.pts(p), fill=i, width=round(w * S), joint="curve")
        for x, y in p: s.d.ellipse([(x - w / 2) * S, (y - w / 2) * S, (x + w / 2) * S, (y + w / 2) * S], fill=i)
    def arch(s, cx, base, w, h, col, cell=0, lit=0.0, k=1.0):
        """a pointed arch: two arcs meeting at the top"""
        spring = base - (h - w * .9 * k); p = [(cx - w / 2, base), (cx - w / 2, spring)]
        for i in range(1, 25):
            a = i / 24; p.append((cx - w / 2 * math.cos(a * math.pi / 2) ** 1.25, spring - w * .9 * k * math.sin(a * math.pi / 2) ** 1.05))
        s.poly(p + [(2 * cx - x, y) for x, y in reversed(p)], col, cell, lit)
    def star(s, x, y, r, n, col, inner=.4, lit=1.0, rot=0):
        if r < 6: s.top.append(len(s.col))        # the small stars shine over the lead
        s.poly([(x + (r if i % 2 == 0 else r * inner) * math.sin(math.pi * i / n + rot), y - (r if i % 2 == 0 else r * inner) * math.cos(math.pi * i / n + rot)) for i in range(2 * n)], col, 0, lit)
    def render(s, lamps, ambient=.62, lead=(14, 11, 20), thin=1.1, thick=2.2):
        ids = np.array(s.im); hh, ww = ids.shape; yy, xx = np.mgrid[0:hh, 0:ww]
        out = np.array(s.col, float)[ids] / 255; lit = np.array(s.lit)[ids]; pane = ids.astype(np.int64) * 100000
        for c in sorted({c for c in s.cell if c}):
            m = np.isin(ids, [i for i, k in enumerate(s.cell) if k == c]); st = c * S
            gx, gy = np.meshgrid(np.arange(-1, ww / st + 2), np.arange(-1, hh / st + 2))
            pt = np.stack([(gx + (gy % 2) * .5 + s.rng.uniform(-.32, .32, gx.shape)) * st, (gy + s.rng.uniform(-.32, .32, gx.shape)) * st], -1).reshape(-1, 2)
            _, j = cKDTree(pt).query(np.stack([xx[m], yy[m]], -1), workers=-1)
            pane[m] += j + 1; tone = s.rng.normal(0, 1, len(pt))[j]; warm = s.rng.normal(0, 1, len(pt))[j]
            out[m] *= (1 + .17 * tone)[:, None]; out[m] += np.stack([.035 * warm, 0 * warm, -.035 * warm], -1)
        light = np.full((hh, ww), ambient)
        for x, y, r, g in lamps: light += g * np.exp(-((xx / S - x) ** 2 + (yy / S - y) ** 2) / (2 * r * r))
        out *= (np.maximum(light, lit * 1.15))[..., None]
        def edge(a):
            e = np.zeros(a.shape, bool); e[1:] |= a[1:] != a[:-1]; e[:, 1:] |= a[:, 1:] != a[:, :-1]; return e
        lead = np.array(lead) / 255
        for e, w in ((edge(pane), thin), (edge(ids), thick)):
            k = np.clip(w * S / 2 - nd.distance_transform_edt(~e) + .5, 0, 1)[..., None] if e.any() else 0
            out = out * (1 - .94 * k) + lead * .94 * k
        k = nd.gaussian_filter(np.isin(ids, s.top).astype(float), S * .35)[..., None]
        out = out * (1 - k) + np.array(PALE) / 255 * k
        out = out + .16 * (nd.gaussian_filter(np.clip(out - .5, 0, 1), (7 * S, 7 * S, 0)) * 4)      # the light blooms
        im = Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).resize((W, H), Image.LANCZOS)
        return im.quantize(64, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE)


GOLD, PALE, SKIN = (255, 196, 74), (255, 240, 190), (240, 190, 150)
def person(p, x, y, h, robe, hood, face=1, lean=0):
    """a simple robed figure, kneeling height h, feet at y"""
    p.poly([(x - h * .30, y), (x - h * .22 + lean, y - h * .55), (x + lean, y - h * .78), (x + h * .22 + lean, y - h * .55), (x + h * .30, y)], robe, 9)
    p.disc(x + lean * 1.4, y - h * .84, h * .17, hood); p.disc(x + lean * 1.4 + face * h * .045, y - h * .82, h * .105, SKIN)
def halo(p, x, y, r): p.disc(x, y, r, GOLD, 0, .95); p.disc(x, y, r * .78, (255, 226, 140), 0, .9)
def pine(p, x, y, h, c=(28, 88, 84)):
    for i in range(3): w = h * (.20 + .09 * i); t = y - h + i * h * .24; p.poly([(x, t), (x + w, t + h * .42), (x - w, t + h * .42)], c, 0)
    for i in range(3): w = h * (.20 + .09 * i) * .42; t = y - h + i * h * .24; p.poly([(x, t), (x + w, t + h * .16), (x - w * .8, t + h * .18)], (226, 238, 250))


def silent():
    p = Pic((30, 52, 132), 3)
    for a in range(9): t = math.radians(-80 + a * 20); p.poly([(120, 24), (120 + 260 * math.sin(t - .05), 24 + 260 * math.cos(t - .05)), (120 + 260 * math.sin(t + .05), 24 + 260 * math.cos(t + .05))], (66, 104, 190), 13)
    p.poly([(0, 142), (60, 132), (120, 136), (180, 132), (240, 142), (240, 168), (0, 168)], (120, 82, 44), 12)
    p.poly([(56, 146), (56, 84), (120, 54), (184, 84), (184, 146)], (226, 138, 44), 12)
    p.poly([(36, 92), (120, 46), (204, 92), (204, 80), (120, 34), (36, 80)], (118, 60, 40), 11)
    p.poly([(56, 146), (56, 82), (64, 78), (64, 146)], (96, 50, 36)); p.poly([(184, 146), (184, 82), (176, 78), (176, 146)], (96, 50, 36))
    halo(p, 86, 90, 14); person(p, 84, 146, 66, (42, 92, 200), (70, 130, 228), 1, 2)
    halo(p, 155, 88, 14); person(p, 157, 146, 68, (150, 48, 56), (112, 70, 48), -1, -2)
    halo(p, 120, 114, 17)
    p.poly([(98, 126), (142, 126), (136, 146), (104, 146)], (140, 84, 40), 8); p.poly([(98, 126), (108, 118), (120, 122), (132, 118), (142, 126)], (250, 214, 110), 6)
    p.disc(120, 121, 12, (250, 246, 232), 0, .9, 6); p.disc(111, 118, 5.2, SKIN, 0, .95)
    p.star(120, 20, 19, 8, GOLD, .32); p.star(120, 20, 9, 4, (255, 250, 224), .4)
    for x, y in ((24, 22), (62, 42), (188, 36), (218, 18), (18, 64), (224, 62)): p.star(x, y, 5, 4, PALE, .35, .9)
    return p.render([(120, 112, 44, .62), (120, 20, 34, .7)], .55)
def hark():
    p = Pic((64, 38, 128), 5)
    for a in range(16):
        t = a * math.pi / 8; c = ((196, 66, 74), (48, 82, 176))[a % 2]
        p.poly([(120, 70), (120 + 280 * math.sin(t - .17), 70 + 280 * math.cos(t - .17)), (120 + 280 * math.sin(t + .17), 70 + 280 * math.cos(t + .17))], c, 16)
    p.disc(120, 70, 56, (236, 150, 62), 13); p.disc(120, 66, 40, (252, 200, 96), 12)
    for side in (-1, 1):                          # wings: three rows of feathers, fanned
        for row, (n, l, w, cols) in enumerate(((9, 106, 8.5, ((112, 160, 226), (236, 240, 250))), (8, 76, 8, ((240, 206, 226), (214, 130, 170))), (6, 48, 7.5, ((255, 236, 190), (246, 190, 96))))):
            for i in range(n):
                a = math.radians(-34 + i * (118 / n)); x0, y0 = 120 + side * 9, 74
                dx, dy = math.cos(a) * side, math.sin(a); L = l * (1 - .045 * i); nx, ny = -dy, dx
                q = [(x0, y0)] + [(x0 + dx * L * t + nx * w * k, y0 + dy * L * t + ny * w * k) for t, k in ((.45, .75), (.8, 1), (.94, .72), (1, 0), (.94, -.72), (.8, -1), (.45, -.75))]
                p.poly(q, cols[i % 2], 0)
    for x, y, r in ((20, 160, 26), (62, 166, 24), (178, 166, 24), (220, 160, 26), (98, 174, 22), (142, 174, 22)): p.disc(x, y, r, (206, 214, 240), 12)
    p.poly([(120, 58), (138, 84), (148, 158), (134, 164), (120, 160), (106, 164), (92, 158), (102, 84)], (250, 246, 236), 11)
    p.poly([(112, 70), (128, 70), (124, 160), (116, 160)], (214, 58, 66), 9)
    p.line([(108, 78), (128, 66), (146, 58)], 6.5, (244, 238, 226)); p.disc(146, 57, 3.4, SKIN)
    halo(p, 120, 46, 19); p.disc(120, 47, 11.5, (150, 84, 40)); p.disc(121, 49, 8.6, SKIN)
    p.line([(128, 52), (176, 33)], 3.4, GOLD, .95); p.poly([(172, 35), (188, 18), (197, 40), (176, 33)], GOLD, 0, .95)
    return p.render([(120, 58, 50, .55)], .66)
def wenceslas():
    p = Pic((24, 58, 116), 8)
    p.disc(182, 40, 56, (38, 84, 150), 15); p.disc(182, 40, 38, (72, 126, 186), 14); p.disc(182, 40, 23, (255, 244, 206), 10, .95)
    for x, y in ((20, 18), (54, 38), (92, 14), (128, 34), (226, 88), (30, 62)): p.star(x, y, 4.5, 4, PALE, .35, .9)
    p.poly([(196, 98), (196, 74), (203, 62), (210, 74), (210, 84), (222, 84), (222, 72), (228, 62), (234, 72), (234, 98)], (72, 62, 112)); 
    for x, y in ((203, 80), (228, 80)): p.disc(x, y, 2.3, GOLD, 0, 1)
    p.poly([(0, 104), (50, 88), (110, 100), (170, 92), (240, 100), (240, 168), (0, 168)], (128, 168, 214), 16)
    pine(p, 24, 110, 48); pine(p, 48, 104, 34); pine(p, 170, 104, 30); pine(p, 226, 118, 40)
    p.poly([(0, 128), (70, 112), (150, 122), (240, 116), (240, 168), (0, 168)], (206, 224, 244), 15)
    for i in range(9): x = 224 - i * 13.5; y = 160 - i * 3.4 + (i % 2) * 5; p.disc(x, y, 5.2 - i * .3, (255, 190, 70), 0, 1, 2.8 - i * .12)
    # the king
    p.poly([(82, 146), (70, 146), (76, 92), (90, 76), (106, 92), (116, 146)], (190, 36, 48), 10); p.poly([(88, 146), (89, 84), (99, 84), (104, 146)], (238, 200, 104), 8)
    p.poly([(68, 146), (118, 146), (119, 151), (67, 151)], (246, 244, 238)); p.poly([(78, 90), (104, 90), (107, 97), (75, 97)], (246, 244, 238))
    p.disc(91, 72, 9.5, SKIN); p.poly([(83, 74), (99, 74), (96, 88), (89, 91), (84, 86)], (240, 236, 226))
    p.poly([(80, 66), (79, 52), (85, 59), (91, 49), (97, 59), (103, 52), (102, 66)], GOLD, 0, .95)
    p.line([(70, 84), (64, 150)], 3, (128, 78, 40)); p.line([(80, 96), (69, 104)], 6, (190, 36, 48)); p.star(70, 81, 5, 4, GOLD, .4, 1)
    # the page, bearing logs
    p.poly([(128, 148), (131, 112), (140, 102), (150, 112), (155, 148)], (44, 128, 92), 9); p.disc(140, 98, 7.5, (150, 62, 40)); p.disc(138, 99, 5.4, SKIN)
    for i in range(3): p.line([(126, 118 + i * 5), (158, 113 + i * 5)], 4.4, ((150, 92, 46), (118, 70, 38))[i % 2])
    return p.render([(182, 40, 44, .55), (92, 92, 46, .42)], .70)
def godrest():
    p = Pic((58, 34, 46), 11)
    p.arch(120, 142, 178, 142, (150, 104, 70), 12); p.arch(120, 140, 166, 134, (36, 28, 44), 0)
    for i, (cx, c1, c2) in enumerate(((70, (196, 42, 56), (40, 92, 186)), (120, (40, 78, 186), (214, 150, 46)), (170, (32, 130, 96), (188, 44, 62)))):
        w, h, b = 46, (92, 74, 92)[i], 138; p.arch(cx, b, w, h, c1, 10); p.arch(cx, b - 6, w - 13, h - 17, c2, 9)
        yy = b - h * .43; p.disc(cx, yy, 12.5, GOLD, 0, .9); p.disc(cx, yy, 10, ((120, 40, 120), (190, 40, 54), (34, 74, 170))[i])
        p.star(cx, yy, 9, (6, 8, 6)[i], (255, 236, 180), .42, .95)
    p.disc(120, 38, 25, GOLD, 0, .8); p.disc(120, 38, 22.5, (42, 66, 170), 8)
    for k in range(8): a = k * math.pi / 4; p.disc(120 + 14 * math.sin(a), 38 - 14 * math.cos(a), 6.3, ((214, 48, 62), (250, 190, 74))[k % 2])
    p.disc(120, 38, 7.5, (255, 240, 190), 0, 1)
    for s in (-1, 1): p.disc(120 + s * 39, 47, 8, (190, 60, 130)); p.disc(120 + s * 39, 47, 4, (255, 214, 120), 0, .9)
    p.poly([(0, 142), (240, 142), (240, 168), (0, 168)], (112, 66, 52), 13); p.poly([(18, 140), (222, 140), (226, 147), (14, 147)], (168, 116, 80), 11)
    for x, h in ((34, 34), (54, 24), (186, 24), (206, 34), (120, 20)):
        p.poly([(x - 5, 146), (x - 5, 146 - h), (x + 5, 146 - h), (x + 5, 146)], (250, 236, 208), 0, .85); y = 146 - h
        p.disc(x, y - 9, 11, (232, 128, 44), 0, .8); p.poly([(x, y - 20), (x + 5, y - 7), (x, y - 1), (x - 5, y - 7)], (255, 230, 130), 0, 1.1)
    for x in range(8, 240, 28): p.disc(x, 158, 10, (30, 108, 66), 0, 0, 5); p.disc(x + 14, 157, 3.8, (222, 44, 50), 0, .8)
    return p.render([(120, 60, 54, .45), (44, 110, 28, .5), (196, 110, 28, .5)], .72)
def kings():
    p = Pic((40, 28, 104), 14)
    for i, (r, c) in enumerate(((132, (74, 36, 126)), (100, (124, 44, 126)), (70, (184, 64, 104)), (44, (232, 118, 76)))): p.disc(166, 38, r, c, 15)
    for k in range(4): a = k * math.pi / 2; p.poly([(166 + 3 * math.cos(a), 38 + 3 * math.sin(a)), (166 + (100 if k == 2 else 60) * math.sin(a), 38 - (100 if k == 2 else 60) * math.cos(a)), (166 - 3 * math.cos(a), 38 - 3 * math.sin(a))], (255, 226, 140), 0, .9)
    p.star(166, 38, 24, 8, GOLD, .34, 1); p.star(166, 38, 12, 4, (255, 252, 230), .4, 1.1)
    for x, y in ((18, 20), (50, 44), (82, 18), (110, 52), (226, 24), (22, 72), (224, 84)): p.star(x, y, 4.5, 4, PALE, .35, .9)
    for x, w, h in ((190, 9, 14), (201, 12, 9), (214, 8, 18), (224, 12, 11)): p.poly([(x, 112), (x, 112 - h), (x + w, 112 - h), (x + w, 112)], (92, 44, 88)); p.disc(x + w / 2, 112 - h + 5, 1.6, GOLD, 0, 1)
    p.poly([(0, 116)] + [(x, 112 + 8 * math.sin(x / 34 + 1)) for x in range(0, 241, 8)] + [(240, 168), (0, 168)], (214, 118, 58), 15)
    p.poly([(0, 142)] + [(x, 138 + 6 * math.sin(x / 40 + 3)) for x in range(0, 241, 8)] + [(240, 168), (0, 168)], (240, 170, 78), 14)
    p.poly([(0, 162)] + [(x, 158 + 5 * math.sin(x / 30)) for x in range(0, 241, 8)] + [(240, 168), (0, 168)], (168, 74, 62), 13)
    for x, y, robe, sad in ((38, 142, (46, 100, 206), (206, 50, 70)), (94, 144, (190, 40, 74), (40, 140, 120)), (150, 141, (40, 146, 104), (120, 60, 170))):
        c = p.add((172, 104, 58))                 # a camel, walking right
        for dx, k in ((-13, -3), (-8, 2), (8, -2), (13, 4)): p.line([(x + dx, y - 20), (x + dx + k, y - 9), (x + dx + k * .4, y)], 4.6, c)
        p.disc(x, y - 24, 18, c, 0, 0, 9); p.disc(x - 1, y - 32, 8.5, c)
        p.line([(x + 15, y - 24), (x + 21, y - 27), (x + 24, y - 42)], 6.5, c); p.disc(x + 28, y - 43, 7, c, 0, 0, 4.6)
        p.poly([(x - 10, y - 36), (x + 8, y - 36), (x + 11, y - 19), (x - 12, y - 19)], sad, 7); p.poly([(x - 9, y - 32), (x - 6, y - 50), (x, y - 56), (x + 6, y - 50), (x + 9, y - 32)], robe, 7)
        p.disc(x + 1, y - 59, 5.6, (176, 116, 80)); p.poly([(x - 5, y - 62), (x - 6, y - 71), (x - 2, y - 67), (x + 1, y - 73), (x + 4, y - 67), (x + 8, y - 71), (x + 7, y - 62)], GOLD, 0, 1)
        p.line([(x + 4, y - 47), (x + 12, y - 45)], 3.4, robe); p.disc(x + 14, y - 47, 3.6, GOLD, 0, 1)
    return p.render([(166, 38, 48, .55)], .72)
def emmanuel():
    p = Pic((34, 28, 66), 17)
    cols = ((58, 52, 118), (112, 70, 146), (48, 92, 164), (150, 74, 116), (42, 70, 150))
    p.poly([(0, 168), (120, 104), (240, 168)], (150, 76, 70), 12)
    for i in range(5):
        k = .76 ** i; w, h, b = 246 * k, 176 * k, 104 + 66 * k
        p.arch(120, b, w, h, (214, 158, 86), 0, .55 + .06 * i, .62); p.arch(120, b, w - 9 * k, h - 6 * k, cols[i], 13 if i < 2 else 9, 0, .62)
        p.poly([(120 - w / 2 + 10 * k, b), (120 - w / 2 * .78, 104 + 66 * k * .76), (120 + w / 2 * .78, 104 + 66 * k * .76), (120 + w / 2 - 10 * k, b)], ((176, 92, 70), (70, 56, 110))[i % 2], 10)
    p.disc(120, 78, 32, GOLD, 0, 1); p.disc(120, 78, 29, (36, 60, 176), 7, .8)
    for k in range(12): a = k * math.pi / 6; p.disc(120 + 21.5 * math.sin(a), 78 - 21.5 * math.cos(a), 5, ((230, 52, 66), (90, 170, 240))[k % 2], 0, 1)
    for k in range(6): a = (k + .5) * math.pi / 3; p.disc(120 + 11 * math.sin(a), 78 - 11 * math.cos(a), 4.6, (255, 200, 90), 0, 1)
    p.disc(120, 78, 5.6, (255, 250, 226), 0, 1.1)
    for s in (-1, 1):
        for k, (x, h) in enumerate(((102, 40), (80, 30))): X = 120 + s * x * .86; b = 160 - k * 13; p.poly([(X - 3.4, b), (X - 3.4, b - h), (X + 3.4, b - h), (X + 3.4, b)], (250, 236, 208), 0, .8); p.poly([(X, b - h - 15), (X + 4.6, b - h - 5), (X, b - h), (X - 4.6, b - h - 5)], (255, 220, 120), 0, 1.1)
    return p.render([(120, 78, 42, .7)], .64)
def midwinter():
    p = Pic((44, 46, 110), 20)
    p.poly([(0, 60), (80, 44), (170, 66), (240, 50), (240, 168), (0, 168)], (92, 78, 152), 15); p.poly([(0, 88), (90, 78), (180, 92), (240, 82), (240, 168), (0, 168)], (196, 128, 160), 15)
    p.disc(46, 34, 19, (236, 240, 250), 10, .9)
    for x, y in ((92, 22), (118, 44), (188, 20), (216, 42), (14, 66), (176, 50)): p.star(x, y, 4.2, 6, (240, 246, 255), .4, .95)
    p.poly([(0, 118), (60, 104), (130, 112), (200, 102), (240, 110), (240, 168), (0, 168)], (150, 178, 222), 15)
    c = (112, 82, 100)
    p.poly([(112, 128), (112, 92), (182, 92), (182, 128)], c, 10); p.poly([(106, 95), (120, 72), (176, 72), (189, 95)], (232, 240, 250), 12)
    p.poly([(94, 128), (94, 62), (120, 62), (120, 128)], (134, 98, 112), 9); p.poly([(90, 64), (107, 16), (124, 64)], (72, 74, 128), 9); p.poly([(107, 16), (124, 64), (115, 64)], (232, 240, 250))
    p.line([(107, 17), (107, 5)], 2, GOLD, 1); p.line([(103, 9), (111, 9)], 2, GOLD, 1)
    p.arch(107, 128, 14, 22, (255, 190, 84), 0, 1); p.arch(107, 84, 9, 15, (255, 208, 104), 0, 1)
    for x in (132, 149, 166): p.arch(x, 119, 9.5, 19, (255, 200, 92), 0, 1.05)
    def tree(x, y, h, a=0.0, d=0, w=3.4):
        X, Y = x + h * math.sin(a), y - h * math.cos(a); p.line([(x, y), (X, Y)], w, (52, 40, 62))
        if d < 3:
            for s in (-.55, .5, .02): tree(X, Y, h * .62, a + s, d + 1, max(1.1, w * .62))
    tree(32, 134, 24); tree(216, 130, 21)
    p.poly([(0, 134), (70, 124), (150, 130), (240, 124), (240, 168), (0, 168)], (222, 232, 248), 14); p.poly([(96, 168), (104, 128), (111, 128), (136, 168)], (246, 208, 158), 11)
    for x, y in ((20, 146), (52, 138), (182, 140), (206, 150)): p.poly([(x - 3, y + 6), (x - 3, y - 2), (x, y - 5), (x + 3, y - 2), (x + 3, y + 6)], (120, 122, 160))
    return p.render([(140, 112, 40, .45), (46, 34, 30, .4)], .74)


ALL = [("silent", silent), ("hark", hark), ("wenceslas", wenceslas), ("godrest", godrest), ("kings", kings), ("emmanuel", emmanuel), ("midwinter", midwinter)]
out, tot, sheet = ["/* Written by tools/make_art.py: do not edit */", "#pragma once"], 0, Image.new("RGB", (W * 3 + 8, H * 3 + 8))
for i, (n, f) in enumerate(ALL):
    im = f(); rgb = im.convert("RGB"); rgb.save(ROOT / f"art/{i + 1}-{n}.png"); sheet.paste(rgb, ((i % 3) * (W + 4), (i // 3) * (H + 4)))
    pal = np.array((im.getpalette() + [0] * 192)[:192]).reshape(64, 3); order = np.argsort(pal @ [.3, .59, .11]); inv = np.argsort(order)
    a = inv[np.array(im)].astype(np.uint8); z = lz4blk.compress(a.tobytes()); assert lz4blk.decompress(z) == a.tobytes(); tot += len(z)
    out += [f"static const uint8_t PAL{i}[192] = {{{','.join(map(str, pal[order].ravel()))}}};", f"static const uint8_t ART{i}[] = {{{','.join(map(str, z))}}};"]
out += [f"#define ART_W {W}", f"#define ART_H {H}", "static const uint8_t *const ART_PAL[] = {" + ",".join(f"PAL{i}" for i in range(len(ALL))) + "};",
        "static const uint8_t *const ART_LZ[] = {" + ",".join(f"ART{i}" for i in range(len(ALL))) + "};", "static const uint32_t ART_LEN[] = {" + ",".join(f"sizeof ART{i}" for i in range(len(ALL))) + "};", ""]
(ROOT / "app/art.h").write_text("\n".join(out)); sheet.save(ROOT / "art/sheet.png"); print("packed", tot, "bytes")
