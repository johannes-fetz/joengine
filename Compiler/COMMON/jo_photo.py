"""Textures of the Jo Engine drawn as photos by a Python program: a relief (heights) with its colors, lit by the sky and by a lamp, with
the shadows of the relief and the dirt in its hollows. They repeat without a seam.

  import jo_photo
  stone = jo_photo.pavement()                       # 256 x 512 texels, 4 pixels for a texel (0 to 1, light: encode it for the screen)
  colors = jo_photo.sample(stone, u, v, 4)          # its colors at some texels

A new matter: a height map z (pixels) and its colors c, several pixels for a texel, made with noise(), grain() and cracks(), then
crisp(shade(c, z), size). The mean of each texel is the texture. Seen from near, the big shapes have to be the strongest ones: a detail
of 1 or 2 texels stays soft.
"""
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter


def smooth(a, b, x):
    """From 0 (x at a) to 1 (x at b), softly"""
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(shape, size, seed, stretch=1., mode='wrap'):
    """A soft noise, mean 0, deviation 1. size: pixels, stretch: longer along y, mode: 'wrap' (repeated) or 'reflect'"""
    n = gaussian_filter(np.random.default_rng(seed).standard_normal(shape), (size * stretch, size), mode=mode)
    return (n - n.mean()) / n.std()


def grain(shape, seed, sizes=(1.3, 3, 7, 18, 50), power=.8, mode='wrap'):
    """Noises of several sizes: the skin of a stone, of a metal"""
    o = sum(noise(shape, s, seed + i, mode=mode) * s ** (power - .5) for i, s in enumerate(sizes))
    return o / o.std()


def cracks(shape, seed, count, length=(25, 80), step=(4, 12)):
    """Broken lines (0 to 1). length: steps of a crack, step: pixels"""
    h, w = shape
    im = Image.new('L', (w, h))
    d = ImageDraw.Draw(im)
    r = np.random.default_rng(seed)
    for _ in range(count):
        p = r.random(2) * (w, h)
        a = r.random() * 2 * np.pi
        for _ in range(r.integers(*length)):
            q = p + np.array((np.cos(a), np.sin(a))) * r.integers(*step)
            size = int(r.integers(1, 4))
            for ox in (-w, 0, w):
                for oy in (-h, 0, h):
                    d.line((p[0] + ox, p[1] + oy, q[0] + ox, q[1] + oy), 255, size)
            p = q
            a += r.standard_normal() * .55
    return gaussian_filter(np.array(im) / 255., .9)


def shade(c, z, sun=(-.42, -.52, .74), sky=(.58, .61, .66), warm=(.72, .67, .59), mode='wrap', shadows=40, scale=1., shine=0.):
    """The light on a relief. c: colors, z: heights in pixels, sun: its direction (x right, y down, z toward the eye), sky and warm: the
    colors of the sky and of the sun, shadows: how far they go, scale: the size of the dark hollows, shine: how much each place shows the
    sun (metal)"""
    dy, dx = np.gradient(gaussian_filter(z, .7, mode=mode))
    n = np.stack((-dx, -dy, np.ones_like(z)), -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    direct = np.clip(n @ np.array(sun), 0, 1)
    lit = np.ones_like(z)
    for i in range(1, shadows):
        s = i * 1.2
        way = (-int(round(sun[1] / sun[2] * s)), -int(round(sun[0] / sun[2] * s)))
        lit = np.minimum(lit, np.clip(1.2 - (np.roll(z, way, (0, 1)) - z - s) / (1.5 + .12 * s), 0, 1))
    free = np.ones_like(z)
    for s, k in ((3, .45), (9, .60), (24, .62), (60, .30)):
        free -= k * np.clip((gaussian_filter(z, s * scale, mode=mode) - z) / (s * scale * 1.5), 0, .8)
    half = np.array(sun) + (0, 0, 1)
    half /= np.linalg.norm(half)
    gloss = np.clip(n @ half, 0, 1) ** 40 * lit
    light = np.clip(free, .12, 1.1)[..., None] * np.array(sky) + (direct * lit)[..., None] * np.array(warm)
    return c * light + (shine * gloss)[..., None] * np.array((.50, .48, .44))


def crisp(c, size, k=.35):
    """The details of the size of a texel, stronger: before the mean of the texels"""
    return np.clip(c + k * (c - gaussian_filter(c, (size, size, 0), mode='wrap')), 0, 1)


def sample(image, u, v, scale):
    """The colors of a repeated image at some places (texels). scale: its pixels for a texel"""
    h, w = image.shape[:2]
    return image[np.floor(v * scale).astype(int) % h, np.floor(u * scale).astype(int) % w]


def pavement(tint=(.40, .385, .355), k=4, width=512, height=256, bw=64, bh=32, seed=5):
    """Old slabs of stone, worn by the steps: width x height texels, k pixels for a texel, slabs of bw x bh texels"""
    shape = (height * k, width * k)
    y, x = (np.mgrid[0:shape[0], 0:shape[1]] + .5) / k
    r = np.random.default_rng(seed)
    # Not quite straight joints
    wx = x + .8 * noise(shape, 30, seed + 1) + .22 * noise(shape, 7, seed + 2)
    wy = y + .8 * noise(shape, 30, seed + 3) + .22 * noise(shape, 7, seed + 4)
    rows, cols = height // bh, width // bw
    row = np.floor(wy / bh).astype(int)
    shift = r.uniform(.3, .7, rows)[row % rows] * (row % 2)
    sx = wx / bw + shift
    col = np.floor(sx).astype(int)
    ids = (row % rows) * cols + col % cols
    count = rows * cols
    ex = np.minimum(sx - col, 1 - sx + col) * bw
    ey = np.minimum(wy - row * bh, (row + 1) * bh - wy)
    corner = 3 - np.hypot(np.maximum(3 - ex, 0), np.maximum(3 - ey, 0))
    edge = np.where((ex < 3) & (ey < 3), corner, np.minimum(ex, ey))
    g, fine, mid = grain(shape, seed + 10), noise(shape, 1.2, seed + 11), noise(shape, 4, seed + 12)
    edge = edge + .40 * mid + .15 * fine
    face = smooth(.35, 2.1, edge)
    crack = cracks(shape, seed + 13, 26)
    worn = noise(shape, 70, seed + 14)
    pits = smooth(1.5, 2.2, noise(shape, 2.6, seed + 15))
    # The stones, the sand between them, the stains
    tone = (1 + .13 * r.standard_normal(count))[ids][..., None]
    c = np.array(tint) * tone + (r.standard_normal((count, 3)) * np.array((.008, .003, .008)))[ids]
    c = c * (1 + .12 * g + .07 * fine + .08 * mid + .08 * worn)[..., None]
    sand = np.array((.21, .19, .155)) * (1 + .18 * fine + .10 * g)[..., None]
    c = c * face[..., None] + sand * (1 - face)[..., None]
    stain = smooth(.9, 2.2, noise(shape, 34, seed + 16)) * .25
    c = c * (1 - .5 * crack - .22 * pits - stain)[..., None]
    # Each slab leans a little
    lean = r.uniform(-.8, .8, (count, 2))
    z = face * (1.5 + r.uniform(-.3, .3, count)[ids] + lean[ids][..., 0] * (sx - col - .5) + .10 * g + .05 * fine)
    z = z - .7 * crack * face - .35 * pits * face + (1 - face) * .08 * fine
    return crisp(shade(c, z * k), k * .8)
