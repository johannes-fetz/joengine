#!/usr/bin/env python3
"""The textures of the 3D lights demo, made from noise (no image to draw by hand): the stone blocks of the walls, the
polished marble of the floor, the fluted stone of the pillars, the cut stone of their bases, the planks of the ceiling,
the iron grate of the skylight and of the windows (its holes transparent: magenta) and the fire of the sky (256 colors:
an index per pixel, the colors of its palette turned by the demo).

    python3 tools/make_textures.py          writes the TGA files in cd/

The textures repeat without a seam (the noise is periodic) and are dark: the lights of the demo add up to 15 levels of
light to their texels (a texel never goes over 31, see jo/light.h)."""

import os
import struct

import numpy as np

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "cd")
RNG = np.random.default_rng(1975)
TRANSPARENT = (255, 0, 255)
FIRE_SIZE = 256
FIRE_COLORS = 254


def noise(h, w, scale, octaves=4, persistence=0.55):
    """Periodic fractal noise in -1..1: white noise filtered in the frequency domain (it repeats on h x w)"""
    out = np.zeros((h, w))
    amp = 1.0
    total = 0.0
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    f = np.sqrt(fx * fx + fy * fy)
    for o in range(octaves):
        cut = (2 ** o) / scale
        spec = np.fft.fft2(RNG.standard_normal((h, w)))
        layer = np.real(np.fft.ifft2(spec * np.exp(-(f / cut) ** 2)))
        layer /= np.abs(layer).max() + 1e-9
        out += amp * layer
        total += amp
        amp *= persistence
    return out / total


def to_rgb(img):
    return np.clip(np.rint(img), 0, 255).astype(np.uint8)


def write_tga(path, rgb):
    """24 bits TGA, top row first"""
    h, w, _ = rgb.shape
    with open(path, "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 24, 0x20))
        f.write(rgb[:, :, ::-1].tobytes())


def write_tga_8bits(path, index, palette):
    """8 bits TGA with its palette, top row first"""
    h, w = index.shape
    with open(path, "wb") as f:
        f.write(struct.pack("<BBBHHBHHHHBB", 0, 1, 1, 0, len(palette), 24, 0, 0, w, h, 8, 0x20))
        f.write(np.asarray(palette, dtype=np.uint8)[:, ::-1].tobytes())
        f.write(index.astype(np.uint8).tobytes())


def stone_blocks(w=64, h=64, columns=4, rows=8):
    """Stone blocks laid in rows, each row shifted by half a block: grain, stains, chipped edges, the joints recessed"""
    bw = w // columns
    bh = h // rows
    y, x = np.mgrid[0:h, 0:w]
    row = y // bh
    shift = (row % 2) * (bw // 2)
    col = ((x + shift) % w) // bw
    block = row * columns + col
    lx = (x + shift) % bw
    ly = y % bh
    tint = RNG.uniform(-1, 1, (rows * columns, 3))
    base = np.array([92, 78, 66], dtype=float)
    warm = np.array([18, 6, -6], dtype=float)
    color = base[None, None, :] + (tint[block][:, :, 0:1] * 14) + tint[block][:, :, 1:2] * warm[None, None, :]
    grain = noise(h, w, 1.5, 3)
    blotch = noise(h, w, 10, 3)
    color += (grain * 9 + blotch * 14)[:, :, None]
    # The face of a block bulges a little: lit in its upper half
    color += (np.cos((ly + 0.5) / bh * np.pi) * 6)[:, :, None]
    edge = np.minimum(np.minimum(lx, bw - 1 - lx), np.minimum(ly, bh - 1 - ly)).astype(float)
    chip = np.maximum(noise(h, w, 4.0, 2), 0) * 1.6
    joint = (edge - chip) < 0.5
    # The light from above: the top edge of a block catches it, its bottom edge in the shade
    color += np.where(ly[:, :, None] == 1, 12, 0) + np.where(ly[:, :, None] == bh - 2, -14, 0)
    color = np.where(joint[:, :, None], np.array([38, 34, 31])[None, None, :] + (grain * 8)[:, :, None], color)
    crack = (np.abs(noise(h, w, 6, 2)) < 0.03) & (blotch > 0.2)
    color = np.where(crack[:, :, None], color * 0.55, color)
    return to_rgb(color)


def marble(w=64, h=64, tiles=2):
    """Polished marble tiles, black and deep red in a checker, white veins, thin dark joints"""
    t = w // tiles
    y, x = np.mgrid[0:h, 0:w]
    checker = ((x // t) + (y // t)) % 2
    turb = noise(h, w, 14, 5, 0.6)
    second = noise(h, w, 7, 4, 0.6)
    # The veins: the contour lines of the noise (they wander as in a real marble)
    veins = sum(np.clip(1 - np.abs(turb - c) / 0.035, 0, 1) for c in (-0.35, 0.0, 0.3))
    fine = np.clip(1 - np.abs(second - 0.1) / 0.03, 0, 1) * 0.6
    cloud = noise(h, w, 6, 3)
    dark = np.array([22, 22, 26], dtype=float)
    red = np.array([58, 20, 18], dtype=float)
    base = np.where(checker[:, :, None] == 1, red[None, None, :], dark[None, None, :])
    color = base + (cloud * 12)[:, :, None] + (veins * 75 + fine * 45)[:, :, None] * np.array([1.0, 0.95, 0.9])
    joint = ((x % t) == 0) | ((y % t) == 0)
    color = np.where(joint[:, :, None], np.array([10, 9, 9])[None, None, :], color)
    return to_rgb(color)


def fluted(w=32, h=64, flutes=4):
    """A face of a pillar: vertical flutes (their hollow in the shade, their ridges lit), grain, grime running down"""
    y, x = np.mgrid[0:h, 0:w]
    fw = w // flutes
    u = (x % fw + 0.5) / fw
    relief = np.cos((u - 0.5) * np.pi) * 0.9 - 0.25
    ridge = (x % fw) == 0
    grain = noise(h, w, 1.5, 3)
    streak = noise(h * 2, w, 10, 2)[::2, :]
    streak = np.clip(streak * 2 + (y / h) * 0.6 - 0.5, 0, 1)
    base = np.array([96, 90, 80], dtype=float)
    color = base[None, None, :] + (relief * 38 + grain * 7)[:, :, None] - (streak * 18)[:, :, None]
    color = np.where(ridge[:, :, None], color + 18, color)
    return to_rgb(color)


def cut_stone(w=32, h=32):
    """Cut stone: fine grain, a chamfer along its border"""
    y, x = np.mgrid[0:h, 0:w]
    grain = noise(h, w, 1.2, 3)
    blotch = noise(h, w, 6, 2)
    base = np.array([100, 92, 82], dtype=float)
    color = base[None, None, :] + (grain * 14 + blotch * 10)[:, :, None]
    color = np.where((y == 0)[:, :, None], color + 22, color)
    color = np.where((y == h - 1)[:, :, None], color - 30, color)
    color = np.where(((x == 0) | (x == w - 1))[:, :, None], color - 12, color)
    return to_rgb(color)


def planks(w=64, h=64, boards=4):
    """Dark planks along the texture lines: wood grain stretched along them, the gaps between the boards, nails"""
    y, x = np.mgrid[0:h, 0:w]
    bw = w // boards
    board = x // bw
    tone = RNG.uniform(-1, 1, boards)
    stretched = noise(h, w * 8, 2.0, 4)[:, ::8]
    rings = np.sin((x + noise(h, w, 12, 2) * 18) * 1.7) * 0.5 + 0.5
    base = np.array([70, 44, 28], dtype=float)
    color = base[None, None, :] + (tone[board] * 10)[:, :, None] + (stretched * 14 + rings * 10)[:, :, None]
    gap = (x % bw) == 0
    color = np.where(gap[:, :, None], np.array([14, 9, 7])[None, None, :], color)
    nail = ((x % bw) == bw // 2) & ((y % (h // 2)) == 3)
    color = np.where(nail[:, :, None], np.array([120, 118, 112])[None, None, :], color)
    return to_rgb(color)


def grate(w=64, h=64, cells=4, bar=4):
    """An iron grate: bars rusted, rivets where they cross; the holes transparent"""
    y, x = np.mgrid[0:h, 0:w]
    cw = w // cells
    on_x = (x % cw) < bar
    on_y = (y % cw) < bar
    rust = noise(h, w, 3, 3)
    base = np.array([58, 48, 42], dtype=float)
    color = base[None, None, :] + (rust * 22)[:, :, None] * np.array([1.2, 0.7, 0.4])
    across = np.where(on_x, (x % cw) - (bar - 1) / 2.0, (y % cw) - (bar - 1) / 2.0)
    color += (-np.abs(across) * 10 + 8)[:, :, None]
    rivet = on_x & on_y
    color = np.where(rivet[:, :, None], color + 26, color)
    rgb = to_rgb(color)
    rgb[~(on_x | on_y)] = TRANSPARENT
    return rgb


def fire():
    """The fire of the sky: an index per pixel from a turbulence (the palette turned along it makes it flow)"""
    n = FIRE_SIZE
    turb = noise(n, n, 40, 5, 0.6) + 0.5 * np.abs(noise(n, n, 14, 3))
    turb = (turb - turb.min()) / (turb.max() - turb.min())
    index = np.floor(turb * FIRE_COLORS * 3) % FIRE_COLORS
    palette = [(int(255 * k / FIRE_COLORS), int(120 * k / FIRE_COLORS), 0) for k in range(FIRE_COLORS)]
    return index.astype(np.uint8), palette


def main():
    os.makedirs(OUT, exist_ok=True)
    write_tga(os.path.join(OUT, "WALL.TGA"), stone_blocks())
    write_tga(os.path.join(OUT, "FLOOR.TGA"), marble())
    write_tga(os.path.join(OUT, "PILLAR.TGA"), fluted())
    write_tga(os.path.join(OUT, "STONE.TGA"), cut_stone())
    write_tga(os.path.join(OUT, "CEIL.TGA"), planks())
    write_tga(os.path.join(OUT, "GRATE.TGA"), grate())
    index, palette = fire()
    write_tga_8bits(os.path.join(OUT, "FIRE.TGA"), index, palette)


if __name__ == "__main__":
    main()
