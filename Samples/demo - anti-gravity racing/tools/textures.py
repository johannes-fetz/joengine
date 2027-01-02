"""The pictures of the demo, drawn by program: the textures of the track (16 colors, in the banks of the palette of the
screen), the ground and the sky of the VDP2 (256 colors). Noise in layers (fbm) for the grain of the materials."""
import math
import os

import numpy as np
from PIL import Image, ImageDraw

RNG = np.random.default_rng(7)


def value_noise(h, w, cell, rng=RNG):
    """Smooth noise (0..1) repeated on the edges (tiles)"""
    gh, gw = max(1, h // cell), max(1, w // cell)
    g = rng.random((gh, gw))
    y = np.arange(h) / cell
    x = np.arange(w) / cell
    y0 = np.floor(y).astype(int) % gh
    x0 = np.floor(x).astype(int) % gw
    y1 = (y0 + 1) % gh
    x1 = (x0 + 1) % gw
    fy = y - np.floor(y)
    fx = x - np.floor(x)
    fy = fy * fy * (3 - 2 * fy)
    fx = fx * fx * (3 - 2 * fx)
    a = g[y0][:, x0] * (1 - fx) + g[y0][:, x1] * fx
    b = g[y1][:, x0] * (1 - fx) + g[y1][:, x1] * fx
    return a * (1 - fy)[:, None] + b * fy[:, None]


def fbm(h, w, cells, weights, rng=RNG):
    v = sum(wt * value_noise(h, w, c, rng) for c, wt in zip(cells, weights))
    return (v - v.min()) / max(1e-9, v.max() - v.min())


def shade(base, v, amount):
    """A color varied by a noise (0..1) by +-amount"""
    return np.clip(np.array(base, float)[None, None, :] * (1 + (v[..., None] - 0.5) * 2 * amount), 0, 255)


# --- the road (4 m across a lane: 32 texels; 5 m along: 40 texels) ---
LANE_W, LANE_H = 48, 40
# The checks at the foot of a wall. Along the road, an even count in LANE_H: an odd one or a part of a check
# left a line of one texel, or 2 checks of the same color, where a piece of the road meets the next one
CHECK_W, CHECK_H = 3, 4
CHECK_COLUMNS = 3
assert LANE_H % (2 * CHECK_H) == 0


def asphalt(seed):
    rng = np.random.default_rng(seed)
    v = 0.55 * fbm(LANE_H, LANE_W, (20, 8, 4), (0.5, 0.3, 0.2), rng) + 0.45 * rng.random((LANE_H, LANE_W))
    img = shade((58, 61, 70), v, 0.16)
    return img


def road_edge(seed, mirrored=False):
    """The lane along a wall: a band of checks at the foot of the wall, then a white line"""
    img = asphalt(seed)
    y = np.arange(LANE_H)[:, None]
    x = np.arange(LANE_W)[None, :]
    band = x < CHECK_COLUMNS * CHECK_W
    checks = ((x // CHECK_W + y // CHECK_H) % 2 == 0)
    light = band & checks
    dark = band & ~checks
    grain = 0.9 + 0.1 * fbm(LANE_H, LANE_W, (4, 2), (0.6, 0.4), np.random.default_rng(seed + 50))
    img[np.broadcast_to(light, img.shape[:2])] = (np.array((214, 214, 218)) * grain[..., None])[np.broadcast_to(light, img.shape[:2])]
    img[np.broadcast_to(dark, img.shape[:2])] = (np.array((40, 40, 46)) * grain[..., None])[np.broadcast_to(dark, img.shape[:2])]
    img[:, 10:13] = (206, 210, 216)
    return img[:, ::-1] if mirrored else img


def road_middle(seed, mirrored=False):
    """A middle lane: a dashed line on its side of the center of the road"""
    img = asphalt(seed)
    img[0:LANE_H // 2, LANE_W - 2:] = (196, 200, 206)
    return img[:, ::-1] if mirrored else img


def start_line():
    y = np.arange(LANE_H)[:, None]
    x = np.arange(LANE_W)[None, :]
    c = ((x // 8 + y // 10) % 2 == 0)
    img = np.where(c[..., None], np.array([226, 228, 232], float), np.array([22, 22, 26], float))
    return np.broadcast_to(img, (LANE_H, LANE_W, 3)).copy()


# --- the wall along the road (5 m along: 64 texels; 1.2 m high: 16 texels). Its width a multiple of 32 texels: the engine
# draws it in its tiles near the camera (a width of 40 texels had none: the chevrons stretched along the camera) ---
WALL_W, WALL_H = 64, 16
WALL_CHEVRONS = 2                           # Along a panel
WALL_CHEVRON_BANDS = 4                      # A chevron: one band out of 4 of its period
WALL_CHEVRON_SLOPE = 2                      # Texels along the panel for each line away from the middle line


def wall_panel(seed):
    """A panel of the wall: brushed metal, dark chevrons pointing toward x max (forward on the left wall), a band at the foot"""
    rng = np.random.default_rng(seed)
    v = 0.6 * fbm(WALL_H, WALL_W, (8, 4), (0.6, 0.4), rng) + 0.4 * rng.random((WALL_H, WALL_W))
    img = shade((150, 156, 172), v, 0.1)
    y = np.arange(WALL_H)[:, None]
    x = np.arange(WALL_W)[None, :]
    band_width = WALL_W // (WALL_CHEVRONS * WALL_CHEVRON_BANDS)
    chevron = ((x + np.abs(y - (WALL_H - 1) / 2) * WALL_CHEVRON_SLOPE) // band_width) % WALL_CHEVRON_BANDS == 0
    band = (y >= 3) & (y < WALL_H - 3)
    sel = np.broadcast_to(chevron & band, img.shape[:2])
    img[sel] = img[sel] * 0.42
    img[:2, :] *= 1.12
    img[WALL_H - 3:, :] *= 0.68
    return np.clip(img, 0, 255)


SIGN_W, SIGN_H = 208, 32
SIGN_LOGO = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'Logos', 'logo.png')
SIGN_LOGO_WIDTH = 0.92                      # Of the width of the panel at most
SIGN_LOGO_HEIGHT = 0.7                      # Of its height at most
SIGN_RIM = 3                                # Texels of the gold rims


def sign():
    """A panel of the gantries (a beam carries several side by side): the logo of the engine (Logos/logo.png, its light
    text for a dark background) on a band of brushed dark blue metal between 2 gold rims"""
    rng = np.random.default_rng(21)
    y = np.linspace(0.0, 1.0, SIGN_H)[:, None]
    grain = fbm(SIGN_H, SIGN_W, (1, 2, 32), (0.5, 0.3, 0.2), rng)
    img = shade((22, 26, 64), 0.5 + 0.3 * (0.5 - y) + 0.15 * grain, 0.4)
    img[:SIGN_RIM] = shade((222, 182, 52), 0.65 - 0.2 * np.arange(SIGN_RIM)[:, None] + 0.1 * grain[:SIGN_RIM], 0.4)
    img[-SIGN_RIM:] = shade((196, 152, 38), 0.45 - 0.1 * np.arange(SIGN_RIM)[:, None] + 0.1 * grain[-SIGN_RIM:], 0.4)
    logo = Image.open(SIGN_LOGO).convert('RGBA')
    scale = min(SIGN_W * SIGN_LOGO_WIDTH / logo.width, SIGN_H * SIGN_LOGO_HEIGHT / logo.height)
    w, h = max(1, round(logo.width * scale)), max(1, round(logo.height * scale))
    small = np.asarray(logo.resize((w, h), Image.LANCZOS), float)
    x0, y0 = (SIGN_W - w) // 2, (SIGN_H - h) // 2
    alpha = small[..., 3:] / 255.0
    img[y0:y0 + h, x0:x0 + w] = img[y0:y0 + h, x0:x0 + w] * (1.0 - alpha) + small[..., :3] * alpha
    return np.clip(img, 0, 255)


# --- the pads (unlit, their colors turn in the palette: index 1 the base, 2 to 9 the ramp) ---
PAD_RAMP = 8
PAD_CHEVRON_SLOPE = -0.7                    # Rows per column from the middle: the edges behind (< 0)
PAD_CHEVRON_FILL = 0.45                     # Of the length of the quad


def pad_indexes():
    """Indexes (not colors): the game turns the colors of the ramp, the chevrons move"""
    y = np.arange(LANE_H)[:, None]
    x = np.arange(LANE_W)[None, :]
    cx = np.abs(x - (LANE_W - 1) / 2)
    # (y = 0 is ahead: the edges of a chevron behind its middle, it points forward; one chevron per quad of the pad)
    along = (y + cx * PAD_CHEVRON_SLOPE) % LANE_H
    phase = along * PAD_RAMP // LANE_H
    on = (along < LANE_H * PAD_CHEVRON_FILL) & (cx < LANE_W / 2 - 2)
    idx = np.where(on, 2 + (phase.astype(int) % PAD_RAMP), 1)
    idx[:, :1] = idx[:, -1:] = 1
    return np.broadcast_to(idx, (LANE_H, LANE_W)).astype(np.uint8)


def quantize(images, n, seed=3):
    """The n colors of several images together (k-means), and the index of each pixel (1..n) per image"""
    px = np.concatenate([im.reshape(-1, 3) for im in images]).astype(np.float64)
    rng = np.random.default_rng(seed)
    uniq = np.unique((px // 8).astype(int), axis=0) * 8 + 4
    if len(uniq) <= n:
        centers = uniq.astype(np.float64)
    else:
        centers = px[rng.choice(len(px), n, replace=False)]
        for _ in range(30):
            lab = ((px[:, None, :] - centers[None]) ** 2).sum(-1).argmin(1)
            for k in range(n):
                sel = px[lab == k]
                centers[k] = sel.mean(0) if len(sel) else px[rng.integers(len(px))]
    centers = np.clip(np.round(centers), 0, 255)
    out = []
    for im in images:
        flat = im.reshape(-1, 3).astype(np.float64)
        out.append((((flat[:, None, :] - centers[None]) ** 2).sum(-1).argmin(1) + 1).reshape(im.shape[:2]).astype(np.uint8))
    return centers, out



# --- the halo of the engine of a ship (a half transparent billboard: black is transparent) ---
FLARE_SIZE = 64
FLARE_RAY_ANGLE = math.radians(60)      # The 2 rays of the cross from the horizontal
FLARE_RAY_WIDTH = 1.6                   # Pixels
FLARE_DISC = 7.0                        # Pixels: the soft disc in the middle
FLARE_CUT = 0.06                        # Weaker: transparent
FLARE_EDGE = np.array((52, 50, 66))     # About the road behind it (the half transparency mixes them)
FLARE_GLOW = np.array((18, 172, 178))  # Mermaid blue
FLARE_HOT = np.array((190, 250, 246))


def flare():
    """A cross of 2 thin rays of light and a soft disc, cyan, white in the middle (a halo seen through a lens)"""
    c = (FLARE_SIZE - 1) / 2.0
    y, x = np.mgrid[0:FLARE_SIZE, 0:FLARE_SIZE].astype(float) - c
    r = np.hypot(x, y)
    light = np.exp(-(r / FLARE_DISC) ** 2)
    for a in (FLARE_RAY_ANGLE, math.pi - FLARE_RAY_ANGLE):
        across = np.abs(x * math.sin(a) - y * math.cos(a))
        light = np.maximum(light, np.exp(-(across / FLARE_RAY_WIDTH) ** 2) * np.clip(1.0 - r / c, 0.0, 1.0) ** 1.5)
    t = np.clip(light, 0.0, 1.0)[..., None]
    rgb = np.where(t < 0.5, FLARE_EDGE + (FLARE_GLOW - FLARE_EDGE) * (t / 0.5),
                   FLARE_GLOW + (FLARE_HOT - FLARE_GLOW) * ((t - 0.5) / 0.5))
    rgb = np.clip(np.round(rgb), 8, 255).astype(np.uint8)
    rgb[light < FLARE_CUT] = 0
    return rgb
