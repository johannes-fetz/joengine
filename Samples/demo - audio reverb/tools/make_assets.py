"""The assets of the reverb demo (procedural, nothing taken elsewhere): cd/BG.TGA, cd/CLAP.WAV, cd/PLUCK.WAV,
cd/DRUM.WAV.

BG.TGA: a wall of cut stone (the blocks, their joints of mortar, the pits and the grain of the stone, the grime under the
joints), lit by a lamp above and grazing from the left (the relief), with the dark panels of the text and of the curve.
The panel of the curve is one plain color: the demo fills it again before drawing the curve (PANEL_COLOR in main.c).

The sounds are dry (no echo: the DSP of the SCSP makes the echo of the room), 16 bits mono at 22050 Hz.

Usage: python3 make_assets.py  (writes into ../cd)
"""
import os
import numpy as np
import cv2

WIDTH, HEIGHT = 320, 240
SCALE = 2
RATE = 22050
HERE = os.path.dirname(os.path.abspath(__file__))
CD = os.path.join(HERE, "..", "cd")

# The panels (screen pixels): the text, the keys, the curve (filled by the demo: its color must stay exact in 15 bits)
TEXT_PANEL = (8, 2, 224, 110)
KEYS_PANEL = (240, 2, 72, 110)
CURVE_PANEL = (8, 122, 304, 102)
PANEL_COLOR = (16, 24, 32)
PANEL_BORDER = (120, 112, 96)
PANEL_ALPHA = 0.78


def fbm(h, w, rng, octaves=6, base=4, persistence=0.55):
    out = np.zeros((h, w), np.float32)
    amp, total = 1.0, 0.0
    for o in range(octaves):
        cells = base * (2 ** o)
        small = rng.standard_normal((cells + 1, int(cells * w / h) + 1)).astype(np.float32)
        out += amp * cv2.resize(small, (w, h), interpolation=cv2.INTER_CUBIC)
        total += amp
        amp *= persistence
    return out / total


def blocks(h, w, rng):
    """The id of the block of each pixel and the distance to its edge (pixels), courses of random lengths"""
    ids = np.zeros((h, w), np.int32)
    edge = np.zeros((h, w), np.float32)
    y, block = 0, 0
    while y < h:
        course = int(rng.uniform(58, 78))
        x = -int(rng.uniform(0, 90))
        while x < w:
            length = int(rng.uniform(90, 170))
            y0, y1, x0, x1 = max(y, 0), min(y + course, h), max(x, 0), min(x + length, w)
            if x1 > x0 and y1 > y0:
                yy, xx = np.mgrid[y0:y1, x0:x1]
                d = np.minimum.reduce([yy - y, y + course - 1 - yy, xx - x, x + length - 1 - xx]).astype(np.float32)
                ids[y0:y1, x0:x1] = block
                edge[y0:y1, x0:x1] = d
            block += 1
            x += length
        y += course
    return ids, edge, block


def wall(rng):
    h, w = HEIGHT * SCALE, WIDTH * SCALE
    ids, edge, count = blocks(h, w, rng)
    # Each block: its own stone (a mix of 3 sandstones), a slight tilt of its face
    stones = np.array([[0.72, 0.63, 0.50], [0.64, 0.61, 0.56], [0.74, 0.59, 0.42]], np.float32)
    mix = rng.dirichlet((1.2, 1.0, 0.8), count).astype(np.float32)
    block_color = mix @ stones * rng.uniform(0.9, 1.08, (count, 1)).astype(np.float32)
    tilt_x = rng.normal(0, 0.5, count).astype(np.float32)
    tilt_y = rng.normal(0, 0.5, count).astype(np.float32)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    # The edges worn away and chipped: the joint wavers
    wobble = fbm(h, w, rng, octaves=5, base=10) * 4.0
    chips = np.clip(fbm(h, w, rng, octaves=4, base=40) - 0.3, 0, None) * 9.0
    d = edge + wobble - chips * np.clip(1 - edge / 14.0, 0, 1)
    joint = 3.2
    bevel = np.clip((d - joint) / 7.0, 0, 1)
    bevel = bevel * bevel * (3 - 2 * bevel)
    mortar = d < joint
    grain = fbm(h, w, rng, octaves=7, base=24, persistence=0.6)
    sand = rng.standard_normal((h, w)).astype(np.float32)
    sand = cv2.GaussianBlur(sand, (0, 0), 0.7)
    pores = np.clip(fbm(h, w, rng, octaves=3, base=110, persistence=0.5) - 0.9, 0, None) * 4.0
    erosion = np.clip(fbm(h, w, rng, octaves=4, base=14) - 0.2, 0, None)
    face = (tilt_x[ids] * (xx % 160) / 160.0 + tilt_y[ids] * (yy % 70) / 70.0) * 1.5
    height = bevel * 8.0 + grain * 2.0 + sand * 0.3 - pores * 1.2 - erosion * 1.5 + face
    height[mortar] = -2.6 + grain[mortar] * 0.6 + sand[mortar] * 0.5
    height = cv2.GaussianBlur(height, (0, 0), 0.6)
    # The normals, a light grazing from the upper left and a lamp above the middle
    gy, gx = np.gradient(height)
    n = np.dstack([-gx, -gy, np.full_like(gx, 1.4)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    light = np.array([-0.55, -0.5, 0.67], np.float32)
    light /= np.linalg.norm(light)
    diffuse = np.clip((n * light).sum(axis=2), 0, 1)
    lamp = np.exp(-(((xx - w * 0.55) / (w * 0.75)) ** 2 + ((yy + h * 0.1) / (h * 1.1)) ** 2))
    # The hollows darker (the joints, the pores)
    ao = np.clip(1.0 - cv2.GaussianBlur(np.clip(-height, 0, None), (0, 0), 2.5) * 0.1, 0.45, 1)
    # Albedo: the stone of each block, mottled, the pores and the eroded parts darker, grime running down from the joints
    mottle = np.dstack([fbm(h, w, rng, octaves=4, base=8)] * 3) * 0.04 + np.dstack([fbm(h, w, rng, octaves=3, base=6) for _ in range(3)]) * 0.015
    albedo = block_color[ids] * (1.0 + grain * 0.07 + sand * 0.03)[:, :, None] + mottle
    albedo *= (1.0 - np.clip(pores, 0, 1) * 0.25 - erosion * 0.1)[:, :, None]
    grime = cv2.GaussianBlur(mortar.astype(np.float32), (0, 0), 1.5)
    grime = cv2.filter2D(grime, -1, np.ones((31, 1), np.float32) / 31.0, anchor=(0, 0))
    soot = np.clip(fbm(h, w, rng, octaves=3, base=5), 0, None) * 0.3
    albedo *= (1.0 - np.clip(grime * 0.5 + soot, 0, 0.4))[:, :, None]
    mortar_color = np.array([0.58, 0.55, 0.50], np.float32)
    albedo[mortar] = mortar_color * (1 + grain[mortar, None] * 0.12 + sand[mortar, None] * 0.06)
    # Lichen in a few places
    lichen = np.clip(fbm(h, w, rng, octaves=5, base=5) - 0.6, 0, None) * 1.2
    albedo = albedo * (1 - lichen[:, :, None] * 0.3) + np.array([0.33, 0.37, 0.24]) * lichen[:, :, None] * 0.3
    warm = np.array([1.0, 0.9, 0.74], np.float32)
    color = albedo * ((0.22 + 0.95 * diffuse * (0.45 + 0.7 * lamp)) * ao)[:, :, None] * warm[None, None, :]
    vignette = 1.0 - 0.35 * (((xx - w / 2) / (w / 2)) ** 2 + ((yy - h / 2) / (h / 2)) ** 2) ** 1.3
    color *= np.clip(vignette, 0.4, 1)[:, :, None]
    color = np.clip(color, 0, 1) ** (1 / 1.15)
    img = cv2.resize((color * 255).astype(np.float32), (WIDTH, HEIGHT), interpolation=cv2.INTER_AREA)
    img += rng.normal(0, 1.2, img.shape)
    return np.clip(img, 0, 255)


def rounded_mask(rect, radius=5):
    x, y, w, h = rect
    m = np.zeros((HEIGHT, WIDTH), np.uint8)
    cv2.rectangle(m, (x + radius, y), (x + w - 1 - radius, y + h - 1), 255, -1)
    cv2.rectangle(m, (x, y + radius), (x + w - 1, y + h - 1 - radius), 255, -1)
    for cx, cy in ((x + radius, y + radius), (x + w - 1 - radius, y + radius), (x + radius, y + h - 1 - radius),
                   (x + w - 1 - radius, y + h - 1 - radius)):
        cv2.circle(m, (cx, cy), radius, 255, -1)
    return m > 0


def panel(img, rect, solid):
    inside = rounded_mask(rect)
    border = inside & ~rounded_mask((rect[0] + 1, rect[1] + 1, rect[2] - 2, rect[3] - 2), 4)
    # (a shadow under the panel)
    shadow = cv2.GaussianBlur(rounded_mask((rect[0] + 2, rect[1] + 3, rect[2], rect[3])).astype(np.float32), (0, 0), 3)
    img *= (1 - shadow * 0.45)[:, :, None]
    color = np.array(PANEL_COLOR, np.float32)
    if solid:
        img[inside] = color
    else:
        img[inside] = img[inside] * (1 - PANEL_ALPHA) + color * PANEL_ALPHA
    img[border] = np.array(PANEL_BORDER, np.float32)


def save_tga(path, rgb):
    h, w, _ = rgb.shape
    header = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, w & 255, w >> 8, h & 255, h >> 8, 24, 0x20])
    with open(path, "wb") as f:
        f.write(header)
        f.write(np.ascontiguousarray(rgb[:, :, ::-1]).astype(np.uint8).tobytes())


def to_15_bits(rgb):
    """The colors of the Saturn (5 bits per component): the plain panel keeps its exact color"""
    return (np.round(rgb / 255.0 * 31) * 255.0 / 31).astype(np.uint8)


def save_wav(name, x):
    import wave
    x = x / (np.abs(x).max() + 1e-9) * 0.9
    data = (x * 32767).astype("<i2").tobytes()
    with wave.open(os.path.join(CD, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data)


def band(x, lo, hi):
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1.0 / RATE)
    spec *= np.exp(-((np.log(np.maximum(f, 1) / np.sqrt(lo * hi)) / np.log(hi / lo) * 2) ** 2))
    return np.fft.irfft(spec, len(x))


def clap(rng):
    """A hand clap: 3 quick bursts of noise (the palms meet a little apart), then a short body"""
    n = int(0.25 * RATE)
    t = np.arange(n) / RATE
    x = np.zeros(n)
    for start, level in ((0.0, 0.7), (0.009, 0.8), (0.017, 1.0)):
        k = int(start * RATE)
        burst = rng.standard_normal(n - k) * np.exp(-np.arange(n - k) / RATE / (0.004 if level < 1 else 0.03))
        x[k:] += burst * level
    x = band(x, 900, 2600) + band(x, 2600, 6000) * 0.35
    return x * np.clip(t / 0.0005, 0, 1)


def pluck(rng):
    """A plucked string (Karplus-Strong, an A at 220 Hz): its harmonics die out from the top"""
    n = int(1.6 * RATE)
    period = RATE / 220.0
    p = int(period)
    frac = period - p
    buf = band(rng.standard_normal(p * 8), 80, 4000)[:p]
    out = np.zeros(n)
    line = list(buf)
    prev = 0.0
    for i in range(n):
        a = line[i % p]
        b = line[(i + 1) % p]
        v = 0.4985 * (a + b)
        v = v * (1 - frac) + prev * frac
        prev = v
        out[i] = a
        line[i % p] = v
    body = band(out, 90, 3000) + out * 0.3
    fade = np.ones(n)
    fade[-int(0.1 * RATE):] = np.linspace(1, 0, int(0.1 * RATE))
    return body * fade


def drum(rng):
    """A snare drum: the skin (2 falling tones) and the wires (noise)"""
    n = int(0.35 * RATE)
    t = np.arange(n) / RATE
    skin = (np.sin(2 * np.pi * (185 * t - 30 * t * t)) * 0.8 + np.sin(2 * np.pi * 330 * t) * 0.4) * np.exp(-t / 0.05)
    wires = band(rng.standard_normal(n), 1500, 9000) * np.exp(-t / 0.09)
    return (skin + wires * 0.9) * np.clip(t / 0.0004, 0, 1)


def main():
    rng = np.random.default_rng(1977)
    img = wall(rng)
    panel(img, TEXT_PANEL, False)
    panel(img, KEYS_PANEL, False)
    panel(img, CURVE_PANEL, True)
    save_tga(os.path.join(CD, "BG.TGA"), to_15_bits(img))
    save_wav("CLAP.WAV", clap(rng))
    save_wav("PLUCK.WAV", pluck(rng))
    save_wav("DRUM.WAV", drum(rng))


if __name__ == "__main__":
    main()
