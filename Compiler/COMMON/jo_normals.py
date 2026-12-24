"""An object seen from many sides, lit by pixel in the game: the files of jo_lit_sprite_load().

A pixel is not a color: it is one of 2045 directions of the surface, with how much light goes in its hollows. The game lights the directions.
A program renders the sides of its object (any renderer: a normal, a hollow and a cover for each pixel), then calls write().

The file (32 bits big endian): width, height, sides, turn (65536: a whole one), sectors of this start, materials, 0, 0; for each side its first
sector and its bytes; 2048 directions (x, y, z, hollow: signed bytes, 127 is 1); the materials (name: 8 bytes; what a light adds on what faces it, in
its shine: 6 numbers of 16 bits; 4 bytes; 64 powers of the shine; 2048 colors of 4 bytes). A side: for each line its first pixel and its pixels
(16 bits), then the pixels of the lines: 0x4000 | transparency (0 to 7) << 11 | direction.
"""
import struct
import numpy as np
import jo_relight

SECTOR, POWERS = 2048, 64
# The directions are the colors 1 to 2045: 2046 is the shadow of the VDP2, 2047 can be the end code of the VDP1
DIRECTIONS, COLORS = 2045, 2048
# (how much a hollow counts for a direction)
HOLLOW = .55


class Material:
    """diffuse: its color where the light comes from everywhere. front, edge: how it reflects what is in front of it, and on its edges. power: a mirror
    has a high one. low: its color in its hollows (dust, patina). through: 0 to 1, the light that goes through it (jade, wax)"""
    def __init__(self, name, diffuse, front, edge, power, low, through=0.): self.name, self.diffuse, self.front, self.edge, self.power, self.low, self.through = name, np.array(diffuse, float), np.array(front, float), np.array(edge, float), power, np.array(low, float), through


GOLD = Material('GOLD', (.10, .06, .015), (1., .72, .30), (1, .95, .8), 60, (.25, .12, .03))
BRONZE = Material('BRONZE', (.06, .035, .02), (.55, .32, .17), (.9, .8, .6), 22, (.10, .22, .17))
MARBLE = Material('MARBLE', (.80, .77, .72), (.045, .045, .045), (.6, .6, .6), 45, (.55, .47, .38))
JADE = Material('JADE', (.11, .35, .23), (.06, .06, .06), (.7, .8, .75), 90, (.04, .22, .10), .45)
CHROME = Material('CHROME', (0, 0, 0), (.93, .95, .98), (1, 1, 1), 400, (.05, .05, .06))
OBSIDIAN = Material('OBSIDIAN', (.012, .011, .016), (.10, .10, .12), (1, 1, 1), 250, (0, 0, 0))
MATERIALS = (GOLD, BRONZE, MARBLE, JADE, CHROME, OBSIDIAN)


def show(c, exposure=2.6): return (1 - np.exp(-np.clip(c, 0, None) * exposure)) ** (1 / 2.2)


def around(n, power, place):
    """The light that comes around the directions n. place: directions (x to the right, y up, z to the eye), colors, weights"""
    d, c, w = place; out = np.zeros((len(n), 3))
    for i in range(0, len(n), 256): k = np.clip(n[i:i + 256] @ d.T, 0, 1) ** power * w; out[i:i + 256] = k @ c / k.sum(1, keepdims=True)
    return out


def light(m, n, hollow, place):
    """The colors of a material in the light of its place, that does not move"""
    seen = np.stack((2 * n[:, 2] * n[:, 0], 2 * n[:, 2] * n[:, 1], 2 * n[:, 2] ** 2 - 1), -1); edge = np.clip(1 - n[:, 2], 0, 1)[:, None] ** 4; f = m.front * (1 - edge) + m.edge * edge
    deep = (1 - hollow)[:, None] ** 1.2; color = m.diffuse * (1 - deep) + m.low * deep; d = around(n, 1, place); d = (1 - m.through) * d + m.through * d.mean(0) * (1.2 - .5 * n[:, 2:3])
    return show(1.35 * (hollow[:, None] ** 1.3 * color * d * 1.5 + np.clip(hollow * 1.35 - .25, 0, 1)[:, None] * f * around(seen, m.power, place)))


def write(path, sides, place, materials=MATERIALS, turn=1.):
    """sides: count x lines x columns x 5 (x, y, z of the surface: to the right, up, to the eye; hollow: 1 is none; cover: 0 to 1, the edges), one after the
    other for a turn (turn=.5: the object is the same after half a turn). place: see around(). Returns the pixels, the colors of the materials"""
    count, height, width = sides.shape[:3]; on = sides[..., 4] > .06; x = sides[..., :4][on].astype(np.float32); x[:, 3] *= HOLLOW; r = np.random.default_rng(1); s = x[r.choice(len(x), min(len(x), 160000), False)]; c = s[r.choice(len(s), DIRECTIONS, False)].copy()
    for _ in range(22): c = jo_relight.centers(s, np.ones(len(s)), jo_relight.nearest(s, c)[1], c)
    n = c[:, :3] / np.linalg.norm(c[:, :3], axis=1, keepdims=True); hollow = np.clip(c[:, 3] / HOLLOW, .25, 1); cover = sides[..., 4][on]; level = np.clip(np.round((1 - cover) * 8), 0, 7).astype(int); level[cover > .93] = 0
    pixels = np.zeros(on.shape, int); pixels[on] = 0x4000 | level << 11 | (jo_relight.nearest(x, c)[1] + 1); parts = []; full = lambda a: np.concatenate((np.zeros((1, 4)), a, np.zeros((COLORS - 1 - DIRECTIONS, 4))))
    for p in pixels:
        lines = data = b''
        for l in p: q = np.flatnonzero(l); a, b = (q[0] & ~1, q[-1] + 2 & ~1) if len(q) else (0, 0); lines += struct.pack('>2h', a, b - a); data += l[a:b].astype('>u2').tobytes()
        parts.append(lines + data)
    body = full(np.concatenate((n, hollow[:, None]), 1) * 127).round().astype(np.int8).tobytes(); colors = []
    for m in materials:
        moving = np.concatenate((m.diffuse * 150, m.front * 255 * (4 * min(1., .25 + m.power / 90.) if m.front.max() < .2 else 1.1 * min(1., .25 + m.power / 90.)))); powers = np.linspace(0, 1, POWERS) ** min(m.power, 300); a = full(np.concatenate((light(m, n, hollow, place) * 255, np.zeros((DIRECTIONS, 1))), 1)).round().astype(np.uint8); colors.append(a[:, :3])
        body += struct.pack('>8s', m.name.encode()) + np.clip(moving, 0, 255).round().astype('>i2').tobytes() + bytes(4) + (powers * 255).round().astype(np.uint8).tobytes() + a.tobytes()
    at = (32 + 8 * count + len(body) + SECTOR - 1) // SECTOR; start = struct.pack('>8i', width, height, count, round(turn * 65536), at, len(materials), 0, 0); size = at
    for p in parts: start += struct.pack('>2i', at, len(p)); at += (len(p) + SECTOR - 1) // SECTOR
    open(path, 'wb').write((start + body).ljust(size * SECTOR, b'\0') + b''.join(p.ljust((len(p) + SECTOR - 1) // SECTOR * SECTOR, b'\0') for p in parts)); print('%s: %d sides, %d KB' % (path, count, at * SECTOR // 1024)); return pixels, colors
