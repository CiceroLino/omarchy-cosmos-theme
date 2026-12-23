#!/usr/bin/env python3
"""Derives the wallpaper's star catalog from the reference image.

Usage: extract_stars.py REFERENCE.png ../engine/src/stars.bin

1. Detects the real stars in the reference (position, flux and color).
2. Keeps those stars at the same position relative to the magnetar, already "pulled back".
3. Extends the sky around them by sampling the same range of colors and brightnesses, with
   irregular density (clusters and empty regions).

The reference is only read, never modified.
Format: float32 x, y (screen-height units, origin at the magnetar, y pointing
up), flux, r, g, b, phase, class (1 = twinkles).
"""
import sys
import cv2
import numpy as np

REF, OUT = sys.argv[1], sys.argv[2]
CX, CY, R = 2989.0, 1752.0, 461.0     # magnetar in the reference, in pixels
STAR_RADIUS = 0.205 / 2               # target apparent radius, in screen heights
rng = np.random.default_rng(1415)

img = cv2.imread(REF, cv2.IMREAD_COLOR)
assert img is not None, f"could not read {REF}"
f = img[:, :, ::-1].astype(np.float32) / 255.0
lum = f.max(axis=2)

# Local background removed: what remains is point-like.
small = cv2.resize(lum, None, fx=0.25, fy=0.25, interpolation=cv2.INTER_AREA)
bg = cv2.resize(cv2.medianBlur((small * 255).astype(np.uint8), 31), lum.shape[::-1]).astype(np.float32) / 255
detail = cv2.GaussianBlur(np.clip(lum - bg, 0, None), (0, 0), 1.6)
soft = cv2.GaussianBlur(np.clip(lum - bg, 0, None), (0, 0), 2.5)
ANG = np.linspace(0, np.pi, 24, endpoint=False)


def on_filament(x, y):
    """Is there light on two opposite sides of the point? Then it is an arc knot, not a star."""
    hits = 0
    for r in (17, 23, 30):
        dx, dy = np.rint(np.cos(ANG) * r).astype(int), np.rint(np.sin(ANG) * r).astype(int)
        x0, x1, y0, y1 = (np.clip(v, 0, m) for v, m in ((x + dx, 4999), (x - dx, 4999), (y + dy, 3124), (y - dy, 3124)))
        both = np.minimum(soft[y0, x0], soft[y1, x1])
        hits += both.max() > 0.045 and both.max() > 4 * np.median(both)
    return hits >= 2


peak = (detail == cv2.dilate(detail, np.ones((15, 15)))) & (detail > 0.10)
ys, xs = np.nonzero(peak)

# Big stars first: their diffraction spikes would create false neighbors.
wide = cv2.GaussianBlur(np.clip(lum - bg, 0, None), (0, 0), 7)
wy, wx = np.nonzero((wide == cv2.dilate(wide, np.ones((61, 61)))) & (wide > 0.30))
big = [(x, y) for x, y in zip(wx, wy) if np.hypot(x - CX, y - CY) > 1.45 * R]
reach = {b: 30 + 210 * max(0.0, float(wide[b[1], b[0]]) - 0.35) for b in big}
pts = [(x, y) for x, y in zip(xs, ys) if all(np.hypot(x - bx, y - by) > reach[bx, by] for bx, by in big)] + big

# Trace of the reference's thick arcs (px of the 2419-wide preview).
ARCS = [
    [(1640, 1500), (1800, 1350), (2000, 1080), (2130, 860), (2190, 730), (2235, 590), (2262, 470), (2278, 340),
     (2262, 265), (2225, 215), (2185, 183), (2100, 175), (2000, 210), (1900, 275), (1800, 350)],
    [(2419, 690), (2330, 635), (2270, 600), (2180, 572), (2060, 545), (1930, 522), (1800, 525)],
    [(1700, 712), (1850, 705), (1960, 740), (2060, 800), (2130, 865), (2190, 950), (2215, 1060), (2205, 1140),
     (2150, 1250), (2060, 1320), (1950, 1358), (1800, 1350)],
    [(1900, 780), (2000, 880), (2060, 980), (2080, 1080), (2050, 1190), (1980, 1265), (1880, 1305)],
]
arc_mask = np.zeros(lum.shape, np.uint8)
for a in ARCS:
    cv2.polylines(arc_mask, [np.rint(np.array(a) * 5000 / 2419).astype(np.int32)], False, 255, 80)

stars = []
for x, y in pts:
    if not (24 <= x < 5000 - 24 and 24 <= y < 3125 - 24):
        continue
    rr = np.hypot(x - CX, y - CY) / R
    if rr < 1.45:                      # disc, poles and corona: not sky
        continue
    if arc_mask[y, x]:
        continue
    p = detail[y - 12:y + 13, x - 12:x + 13]
    gy, gx = np.mgrid[-12:13, -12:13]
    w = p / p.sum()
    cxx, cyy, cxy = (w * gx * gx).sum(), (w * gy * gy).sum(), (w * gx * gy).sum()
    tr, det = cxx + cyy, cxx * cyy - cxy * cxy
    d = np.sqrt(max(tr * tr / 4 - det, 0))
    ratio = np.sqrt(max(tr / 2 - d, 1e-6) / (tr / 2 + d))
    if ratio < 0.72 and (x, y) not in reach:                   # elongated: magnetic arc knot
        continue
    if on_filament(x, y) and lum[y, x] < 0.999:
        continue
    r = 22
    spot = np.clip(lum[y - r:y + r + 1, x - r:x + r + 1] - bg[y, x], 0, None)
    flux = float(spot[spot > 0.06].sum())
    ring = f[y - 9:y + 10, x - 9:x + 10].reshape(-1, 3)
    sat = np.clip(ring - bg[y, x] * 0.6, 0, None)
    col = sat.sum(axis=0) + 1e-3
    col = col / col.max()
    stars.append((x, y, flux, *col))
s = np.array(stars, np.float32)
print(f"detected in the reference: {len(s)}")

def noise(x, y, freq, seed):
    g = np.random.default_rng(seed).random((96, 96)).astype(np.float32)
    u, v = (x * freq + 40) % 95, (y * freq + 40) % 95
    return cv2.remap(g, u.astype(np.float32).reshape(-1, 1), v.astype(np.float32).reshape(-1, 1),
                     cv2.INTER_CUBIC, borderMode=cv2.BORDER_WRAP).ravel()


def density(x, y):
    n = 0.55 * noise(x, y, 2.3, 7) + 0.30 * noise(x, y, 5.1, 8) + 0.15 * noise(x, y, 11.0, 9)
    return 0.16 + 0.84 * np.clip((n - 0.30) * 2.3, 0.0, 1.0) ** 1.4


scale = STAR_RADIUS / R
px, py = (s[:, 0] - CX) * scale, -(s[:, 1] - CY) * scale
flux = np.minimum(s[:, 2] / np.percentile(s[:, 2], 99), 1.5)
col = s[:, 3:6]
# The reference is a dense cluster. Seen from afar and at rest, the drawing of the
# main stars is kept and the small ones are thinned out.
keep = rng.random(len(s)) < np.clip(0.22 + flux * 5.0, 0, 1) * np.where(flux > 0.35, 1, np.clip(density(px, py) * 1.5 + 0.25, 0, 1))
px, py, flux, col = px[keep], py[keep], flux[keep], col[keep]
inside = (px.min(), px.max(), py.min(), py.max())
print("area rebuilt from", [round(float(v), 3) for v in inside], "kept", len(px))


W, H = 1.80, 0.56
area_ref = (inside[1] - inside[0]) * (inside[3] - inside[2])
per_area = len(px) / area_ref
n_try = int(per_area * (4 * W * H) * 1.7)
gx, gy = rng.uniform(-W, W, n_try), rng.uniform(-H, H, n_try)
out = ~((gx > inside[0]) & (gx < inside[1]) & (gy > inside[2]) & (gy < inside[3]))
ok = out & (rng.random(n_try) < density(gx, gy) * 0.95)
gx, gy = gx[ok], gy[ok]
idx = rng.integers(0, len(px), len(gx))
gf, gc = flux[idx] * rng.uniform(0.55, 1.05, len(gx)), col[idx]

# Star dust: thousands of points at the edge of visibility give the depth.
n_faint = 26000
fx, fy = rng.uniform(-W, W, n_faint), rng.uniform(-H, H, n_faint)
ok = rng.random(n_faint) < density(fx, fy)
fx, fy = fx[ok], fy[ok]
ff = 0.0009 * rng.pareto(1.7, len(fx)) + 0.0006
ff = np.clip(ff, 0, 0.012)
fc = col[rng.integers(0, len(px), len(fx))]

X, Y = np.concatenate([px, gx, fx]), np.concatenate([py, gy, fy])
F, C = np.concatenate([flux, gf, ff]), np.concatenate([col, gc, fc])
C = np.clip(C, 0.25, 1) ** 1.9
mask = np.hypot(X, Y) > STAR_RADIUS * 1.03
X, Y, F, C = X[mask], Y[mask], F[mask], C[mask]
phase = rng.random(len(X))
tw = np.zeros(len(X))
cand = np.nonzero((F > 0.02) & (F < 0.6))[0]
tw[rng.choice(cand, min(150, len(cand)), replace=False)] = 1
order = np.argsort(-tw, kind="stable")    # the twinkling ones come first
data = np.column_stack([X, Y, F, C, phase, tw])[order].astype("<f4")
data.tofile(OUT)
print(f"catalog: {len(data)} stars, {int(tw.sum())} twinkle, {data.nbytes // 1024} KiB")
print("flux p50/p90/p99/max", np.percentile(F, [50, 90, 99, 100]).round(4))
