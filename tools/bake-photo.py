#!/usr/bin/env python3
"""Prepares a Hubble photo for the engine: separates gas and stars, extends the sky to 16:9 and computes
where the matter moves at each point. Everything heavy happens here, not on your GPU.

Usage: bake-photo.py helix|sombrero PHOTO.png scenes/     (the photo is only read)
Output: <scene>-gas.webp, <scene>-stars.webp, <scene>-flow.webp, <scene>-detail.webp
"""
import sys
import cv2
import numpy as np

name, src, out = sys.argv[1:4]
W, H = 2560, 1440
rng = np.random.default_rng(7293)
img = cv2.imread(src, cv2.IMREAD_COLOR)
assert img is not None, src
PH, PW = img.shape[:2]
if name == "helix":
    cx, cy, scale = 1962 / 3711 * PW, 2010 / 4000 * PH, 0.437 * 3711 / PW
else:
    cx, cy, scale = 630 / 1280 * PW, 394 / 758 * PH, 1.385 * 1280 / PW

# Photo in its final position; "inside" marks where there is real photo.
M = np.float32([[scale, 0, W / 2 - cx * scale], [0, scale, H / 2 - cy * scale]])
if scale < 0.7:   # downscale without aliasing
    img = cv2.resize(img, None, fx=scale, fy=scale, interpolation=cv2.INTER_AREA)
    M = np.float32([[1, 0, M[0, 2]], [0, 1, M[1, 2]]])
photo = cv2.warpAffine(img, M, (W, H), flags=cv2.INTER_LANCZOS4, borderMode=cv2.BORDER_REPLICATE)
inside = cv2.warpAffine(np.full(img.shape[:2], 255, np.uint8), M, (W, H))
inside = cv2.erode(inside, np.ones((9, 9)), borderValue=255)
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
dx, dy = xx - W / 2, yy - H / 2

if name == "sombrero":
    TILT, A, B = np.deg2rad(5.6), 462 * 1.385, 47 * 1.385     # disc: tilt and semi-axes
    u = (dx * np.cos(TILT) + dy * np.sin(TILT)) / A
    v = (-dx * np.sin(TILT) + dy * np.cos(TILT)) / B
    rho = np.sqrt(u * u + v * v)
    keep = rho < 1.12                                         # dust and arms are not stars
else:
    rho = np.hypot(dx, dy) / (H / 2)
    keep = (rho < 0.50) & (rho > 0.03)       # gas knots in the inner ring are not stars

# ---------- stars ----------
lum = photo.min(axis=2) if name == "helix" else photo.max(axis=2)
bg = cv2.medianBlur(lum, 25)
d = cv2.GaussianBlur(cv2.subtract(lum, bg), (0, 0), 0.9)
thr = np.where((name == "helix") & (rho < 0.62), 46, 13 if name == "helix" else 11)
peak = (d == cv2.dilate(d, np.ones((7, 7)))) & (d > thr) & ~keep & (inside > 0)
ys, xs = np.nonzero(peak)
mask = np.zeros((H, W), np.uint8)
stars = []
for x, y in zip(xs, ys):
    f = float(d[y, x])
    r = 3
    while r < 34 and lum[max(0, y - r):y + r + 1, max(0, x - r):x + r + 1][[0, -1]].mean() > bg[y, x] + 7:
        r += 1
    r = int(r + 2 + f / 90)
    cv2.circle(mask, (int(x), int(y)), r, 255, -1)
    stars.append((x, y, r, f))
if name == "sombrero":   # diffraction spikes of the big star
    sx, sy = int(W / 2 + (1084 - 630) * 1.385), int(H / 2 + (625 - 394) * 1.385)
    cv2.circle(mask, (sx, sy), 40, 255, -1)
    cv2.line(mask, (sx - 190, sy), (sx + 215, sy), 255, 7)
    cv2.line(mask, (sx, sy - 170), (sx, min(H - 1, sy + 185)), 255, 7)
gas = cv2.inpaint(photo, mask, 5, cv2.INPAINT_TELEA)
soft = cv2.GaussianBlur(mask, (0, 0), 1.2)
star = cv2.subtract(photo, gas)
star = cv2.multiply(star, cv2.merge([soft] * 3), scale=1 / 255)

# ---------- sky beyond the photo: the same stars, drawn at random ----------
border = [s for s in stars if inside[s[1], s[0]] and s[2] < 10]
if name == "helix":
    border = [s for s in border if rho[s[1], s[0]] > 0.9]
gone = inside == 0
density = len(border) / max(1, int(((inside > 0) & (rho > (0.9 if name == "helix" else 0))).sum()))
n = int(density * gone.sum() * 0.9)
gy, gx = np.nonzero(gone)
star[gone] = 0
sky = star.copy()
for i in rng.integers(0, len(gx), n):
    x, y, r, _ = border[rng.integers(len(border))]
    tx, ty = int(gx[i]), int(gy[i])
    if min(x, y, tx, ty) < r or max(x, tx) >= W - r - 1 or max(y, ty) >= H - r - 1:
        continue
    a = star[ty - r:ty + r + 1, tx - r:tx + r + 1]
    p = np.where(np.hypot(*np.mgrid[-r:r + 1, -r:r + 1])[..., None] <= r, sky[y - r:y + r + 1, x - r:x + r + 1], 0)
    cv2.add(a, p.astype(np.uint8), dst=a)

g = gas.astype(np.float32)
if name == "helix":
    # Hide the seam: outside the photo the gas fades into black.
    edge = cv2.GaussianBlur(inside, (0, 0), 60).astype(np.float32) / 255
    e = np.hypot(dx / 930, dy / 800)                        # and no straight edge: fades out as an ellipse
    fall = np.clip((edge - 0.5) * 2, 0, 1) * np.clip((1 - e) / 0.42, 0, 1)
    fall = np.maximum(fall * fall * (3 - 2 * fall), 0)
    g = np.clip(g - 5 * (1 - fall[..., None]), 0, 255) * fall[..., None]
    g = np.clip(g - 4, 0, 255) * 1.02
else:
    # The photo's gray halo is real, but it dominates the screen: keep the brightness near the disc and let the rest go.
    smooth = cv2.GaussianBlur(gas, (0, 0), 9).astype(np.float32)
    m = np.clip((1.14 - rho) / 0.10, 0, 1)[..., None]
    g = smooth * (1 - m) + g * m
    e = np.sqrt((dx / 1000) ** 2 + (dy / 590) ** 2)
    vig = np.clip(1.04 - e, 0, 1) ** 1.35
    t = g / 255
    dark = 255 * t ** 1.9 * 1.30
    mix = np.clip((t - 0.35) / 0.4, 0, 1)
    halo = dark * (1 - mix) + g * mix
    core = np.clip((1.32 - rho) / 0.62, 0, 1)
    core = core * core * (3 - 2 * core) * np.clip((1.10 - np.abs(u)) / 0.25, 0, 1)
    g = halo * vig[..., None] * (1 - core[..., None]) + (g * 0.96) * core[..., None]
    g[..., 2] *= 1.03
    star = cv2.convertScaleAbs(star, alpha=1.15)
# ---------- moving texture ----------
# The photo's detail (clumps, filaments) is divided by the soft light around it and stored in polar coordinates.
# The engine rotates or pushes only that detail; light and colors stay in place, so nothing smears.
def polar(im, r0, r1, rows, cols, inv=False):
    a = (np.arange(cols) + 0.5) / cols * 2 * np.pi
    r = r0 + (np.arange(rows) + 0.5) / rows * (r1 - r0)
    a, r = np.meshgrid(a, r)
    if name == "sombrero":
        px, py = np.cos(a) * r * A, np.sin(a) * r * B
        px, py = px * np.cos(TILT) - py * np.sin(TILT), px * np.sin(TILT) + py * np.cos(TILT)
    else:
        px, py = np.cos(a) * r, np.sin(a) * r
    return cv2.remap(im, np.float32(px + W / 2), np.float32(py + H / 2), cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)

def wrapblur(im, sx, sy):
    k = im.shape[1] // 4
    return cv2.GaussianBlur(cv2.copyMakeBorder(im, 0, 0, k, k, cv2.BORDER_WRAP), (0, 0), sigmaX=sx, sigmaY=sy)[:, k:-k]

def tile(d, start, size, over, axis):
    """Crop a stretch and blend the overlap with the start, so it repeats without a seam."""
    d = np.take(d, np.arange(start, start + size + over), axis=axis)
    d = np.moveaxis(d, axis, 0)
    t = (np.arange(over) / over)[:, None]
    head = (d[:over] * t + d[size:] * (1 - t)) / np.sqrt(t * t + (1 - t) ** 2)     # keeps contrast in the blend
    return np.moveaxis(np.concatenate([head, d[over:size]]), 0, axis)

contrast = arms = None
if name == "sombrero":
    # Dust lane: a ring with thickness seen almost edge-on. Column = angle in the orbit, row = height.
    COLS, ROWS, RIM, Z = 2048, 128, 0.97, 0.50
    ang = (np.arange(COLS) + 0.5) / COLS * np.pi
    ang, z = np.meshgrid(ang, ((np.arange(ROWS) + 0.5) / ROWS * 2 - 1) * Z)
    px, py = np.cos(ang) * RIM * A, (np.sin(ang) * RIM + z) * B
    P = cv2.remap(g, np.float32(px * np.cos(TILT) - py * np.sin(TILT) + W / 2), np.float32(px * np.sin(TILT) + py * np.cos(TILT) + H / 2), cv2.INTER_CUBIC)
    S = cv2.GaussianBlur(P, (0, 0), sigmaX=90, sigmaY=0.5, borderType=cv2.BORDER_REPLICATE)
    L = np.log((P.mean(axis=2) + 6) / (S.mean(axis=2) + 6))
    C = np.sqrt(cv2.GaussianBlur(L * L, (0, 0), sigmaX=140, sigmaY=5)) + 0.012
    lane = tile(np.clip(L / C, -3, 3), COLS // 4 - 64, COLS // 2, 128, 1)            # a quarter turn, the front one
    root = np.sqrt(np.clip(RIM * RIM - u * u, 0, None))
    height = v - root
    ax = np.arccos(np.clip(u / RIM, -1, 1)) / np.pi * COLS - 0.5
    ry = (height / Z + 1) / 2 * ROWS - 0.5
    back = lambda im: cv2.remap(im.astype(np.float32), np.float32(ax), np.float32(ry), cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
    ease = lambda t: np.clip(t, 0, 1) ** 2 * (3 - 2 * np.clip(t, 0, 1))
    m = ease((Z - np.abs(height)) / 0.14) * ease((0.93 - np.abs(u)) / 0.16) * (v > 0)
    g = g + (back(S) - g) * (0.92 * m)[..., None]
    contrast = np.clip(back(C) * 1.15, 0, 0.5) * m
    # Inside the lane: faint arms, stretched along the orbit.
    tex = np.random.default_rng(11).standard_normal((128, 1024)).astype(np.float32)
    tex = cv2.GaussianBlur(np.tile(tex, (1, 3)), (0, 0), sigmaX=16, sigmaY=1.6)[:, 1024:2048]
    tex = np.stack([np.roll(row, int(k * 5)) for k, row in enumerate(tex)])                 # spiral arms
    tex /= tex.std()
    arms = 0.050 * ease((rho - 0.22) / 0.2) * ease((1.02 - rho) / 0.2) * (1 - m)
    detail = np.dstack([np.zeros((128, 1024), np.float32), cv2.resize(lane.astype(np.float32), (1024, 128), interpolation=cv2.INTER_AREA), np.clip(tex, -3, 3)])
else:
    P = polar(g, 180, 180 + 512, 512, 2048).mean(axis=2)
    S = wrapblur(P, 22, 22)
    L = np.log((P + 8) / (S + 8))
    C = np.sqrt(wrapblur(L * L, 40, 40)) + 0.01
    detail = tile(np.clip(L / C, -3, 3), 0, 384, 128, 0)
if name == "helix":
    detail = cv2.resize(detail.astype(np.float32), (2048, 512), interpolation=cv2.INTER_LINEAR)
detail8 = np.clip(np.rint(detail * 42 + 128), 0, 255).astype(np.uint8)

g += rng.random((H, W, 1), np.float32) - 0.5                 # dither
gas8 = np.clip(np.rint(g), 0, 255).astype(np.uint8)

# ---------- motion (RG), undulating brightness (B), phase (A) ----------
fw, fh = (W // 2, H // 2) if name == "sombrero" else (W // 4, H // 4)
def low(a): return cv2.resize(a.astype(np.float32), (fw, fh), interpolation=cv2.INTER_AREA)
def noise(cell, seed):
    q = np.random.default_rng(seed).random((fh // cell + 3, fw // cell + 3)).astype(np.float32)
    return cv2.resize(q, (fw, fh), interpolation=cv2.INTER_CUBIC)
bright = low(cv2.GaussianBlur(gas8, (0, 0), 6).max(axis=2)) / 255
if name == "helix":
    r = low(np.hypot(dx, dy)) + 1e-3
    vx, vy = low(dx) / r, low(dy) / r
    speed = np.clip(bright * 2.2, 0, 1) * np.clip(r / 170, 0, 1) * (0.55 + 0.6 * noise(14, 1))
    swirl = (noise(22, 2) - 0.5) * 0.7
    vx, vy = (vx - vy * swirl) * speed, (vy + vx * swirl) * speed
    glow = np.clip(bright * 1.8, 0, 1)
else:
    vx = low(contrast) * 2                                    # R: dust contrast; G: arms contrast
    vy = low(arms) * 2
    glow = np.clip(1.1 - low(rho), 0, 1) * 0.8
phase = np.clip(noise(26, 3), 0, 1)
enc = lambda a: np.clip(np.rint(a * 127 + 128), 0, 255).astype(np.uint8)
flow = cv2.merge([np.clip(glow * 255, 0, 255).astype(np.uint8), enc(vy), enc(vx), np.clip(phase * 254 + 1, 1, 255).astype(np.uint8)])

cv2.imwrite(f"{out}/{name}-gas.webp", gas8, [cv2.IMWRITE_WEBP_QUALITY, 96])
cv2.imwrite(f"{out}/{name}-stars.webp", star, [cv2.IMWRITE_WEBP_QUALITY, 90])
cv2.imwrite(f"{out}/{name}-flow.webp", flow, [cv2.IMWRITE_WEBP_QUALITY, 101])
cv2.imwrite(f"{out}/{name}-detail.webp", detail8, [cv2.IMWRITE_WEBP_QUALITY, 101 if name == "sombrero" else 95])
print(name, len(stars), "stars; edges with", n)
