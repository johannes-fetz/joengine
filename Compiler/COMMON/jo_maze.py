#!/usr/bin/env python3
"""The file of a maze drawn by the VDP2: the walls, the floor and the ceiling with their light, for jo_vdp2_load_maze().

    python3 jo_maze.py MAZE.TXT WALLS.PNG FLOOR.PNG OUT.BIN

MAZE.TXT: 4, 8 or 16 lines of as many characters (the maze is repeated: walls on its sides). # is a wall, a space or a point is free, * is
free with a lamp in its middle. Any other character is free with an object: its kind is the code of the character (jo_vdp2_maze.objects, in
texels). A lamp is an object too (the kind 42).
WALLS.PNG: 512 pixels, as high as the walls (128: as wide as a cell). The column of a point of a wall is x + z: 4 slabs of a cell, a wall shows the
slab number (cell x + cell z) of its place. 255 colors.
FLOOR.PNG: 16, 32, 64 or 128 pixels of a side, repeated, seen on the ceiling too. 15 colors, in 16 lights.

As a module, for a program that draws its textures: light(cells, lamps), then write(...).

The file (big endian, 16 bits): map shift, cell shift, height of the walls, cells of a side of the floor, objects, sprites, 0, 0; 256 colors for the
walls, 256 for the floor (16 lights of 16 colors); the cells (bytes); the light of each square of 16 x 16 texels (bytes); the objects (x, z, kind,
value); the floor (cells of 16 x 16 pixels, 16 colors); the walls (bytes); the sprites (width, height, pixels of 15 bits).
"""
import struct
import sys
import numpy as np

WIDTH, SQUARE, LEVELS, WALL_COLORS, FLOOR_COLORS = 512, 16, 16, 255, 15
# (the 16 lights of the floor: its color in the light, in the dark)
LIT, DARK = (1.06, .92, .72), (.2838, .2904, .33)


def words(rgb):
    """Colors of 15 bits from colors of 0 to 255"""
    c = np.minimum(np.clip(np.asarray(rgb, float), 0, 255).astype(int) + 4 >> 3, 31); return (0x8000 | c[..., 2] << 10 | c[..., 1] << 5 | c[..., 0]).astype('>u2')


def colors(rgb, count):
    from PIL import Image
    q = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).quantize(count, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE); return np.array(q), np.array((q.getpalette() + [0] * count * 3)[:count * 3]).reshape(-1, 3)


def smooth(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def clear(cells, x0, z0, x1, z1, steps=24):
    """Nothing between 2 places (in cells)"""
    n = len(cells); t = (np.arange(steps) + .5) / steps; return not cells[np.floor(z0 + (z1 - z0) * t).astype(int) % n, np.floor(x0 + (x1 - x0) * t).astype(int) % n].any()


def light(cells, lamps, cell=128, power=1.05, reach=5., dark=.10, bounces=10):
    """The light of each square of 16 x 16 texels (0 to 1), stopped by the walls. lamps: (x, z) in cells, power: the light of one, reach: how far it
    goes (cells), dark: the light without lamp"""
    k = cell // SQUARE; n = len(cells) * k; out = np.full((n, n), dark); walls = cells != 0
    for lx, lz in lamps:
        for z in range(int((lz - reach) * k), int((lz + reach) * k)):
            for x in range(int((lx - reach) * k), int((lx + reach) * k)):
                px, pz = (x + .5) / k, (z + .5) / k; d = np.hypot(px - lx, pz - lz)
                if d < reach and not walls[int(np.floor(pz)) % len(cells), int(np.floor(px)) % len(cells)] and clear(walls, lx, lz, px, pz): out[z % n, x % n] += power / (1 + 1.6 * d * d) * smooth(reach, reach * .6, d)
    spread = lambda a: a + np.roll(a, 1, 0) + np.roll(a, -1, 0); mix = lambda a: spread(spread(a).T).T
    # (the light bounces: mixed with the squares around, never through a wall)
    free = 1. - np.repeat(np.repeat(walls, k, 0), k, 1); out *= free
    for _ in range(bounces): out = np.where(free > 0, mix(out) / np.maximum(mix(free), 1), 0)
    # (the squares in the walls take the light next to them: it is mixed along the walls)
    for _ in range(3): c, d = mix(out), mix(free); out, free = np.where(free > 0, out, c / np.maximum(d, 1)), (d > 0) * 1.
    return np.clip(out, dark, 1.)


def write(path, cells, walls, floor, lights, objects=(), sprites=(), cell=128):
    """cells: N x N, 0 is free. walls: height x 512 x 3, floor: S x S x 3 (0 to 255, as they are displayed in full light). lights: see light().
    objects: (x, z, kind, value), in texels. sprites: pictures of 15 bits (0: transparent), height x width (a multiple of 8)"""
    cells = np.asarray(cells); n, s = len(cells), len(floor); height = len(walls); shift = lambda v: int(v).bit_length() - 1
    assert cells.shape == (n, n) and n == 1 << shift(n) and cell == 1 << shift(cell) and cell % SQUARE == 0 and n * cell <= 2048, 'a maze of 2048 texels of a side at most, powers of 2'
    assert walls.shape[1] == WIDTH and height <= 224 and floor.shape[1] == s and s in (16, 32, 64, 128), 'the sizes of the textures'
    assert lights.shape == (n * cell // SQUARE,) * 2 and all(p.shape[1] % 8 == 0 for p in sprites)
    index, wall = colors(walls, WALL_COLORS); f, base = colors(floor, FLOOR_COLORS); f = (f + 1).astype(np.uint8); side = s // SQUARE; half = SQUARE // 2
    groups = np.zeros((LEVELS, FLOOR_COLORS + 1), '>u2')
    for k in range(LEVELS): v = (k + .6) / (LEVELS - .4); groups[k, 1:] = words(base * (np.array(LIT) * v + np.array(DARK) * (1 - v)))
    # (a cell of 16 x 16 pixels: 4 ones of 8 x 8, 2 pixels in a byte)
    tiles = f.reshape(side, 2, half, side, 2, half).transpose(0, 3, 1, 4, 2, 5).reshape(-1, 2)
    data = struct.pack('>8h', shift(n), shift(cell), height, side, len(objects), len(sprites), 0, 0) + b'\0\0' + words(wall).tobytes() + groups.tobytes() + (cells != 0).astype(np.uint8).tobytes()
    data += np.round(lights ** .75 * 255).astype(np.uint8).tobytes() + b''.join(struct.pack('>4h', *o) for o in objects) + (tiles[:, 0] << 4 | tiles[:, 1]).astype(np.uint8).tobytes() + (index + 1).astype(np.uint8).tobytes()
    data += b''.join(struct.pack('>2H', p.shape[1], p.shape[0]) + np.asarray(p).astype('>u2').tobytes() for p in sprites); open(path, 'wb').write(data); print('%s: %d bytes, %d objects, %d sprites' % (path, len(data), len(objects), len(sprites)))


def main(maze, walls, floor, out):
    from PIL import Image
    lines = [l for l in open(maze).read().split('\n') if l]; assert all(len(l) == len(lines) for l in lines), 'as many characters as lines'
    picture = lambda name: np.asarray(Image.open(name).convert('RGB'), float); cells = np.array([[c == '#' for c in l] for l in lines]).astype(int); cell = WIDTH // 4
    things = [(x, z, c) for z, l in enumerate(lines) for x, c in enumerate(l) if c not in '#. ']
    write(out, cells, picture(walls), picture(floor), light(cells, [(x + .5, z + .5) for x, z, c in things if c == '*'], cell), [(x * cell + cell // 2, z * cell + cell // 2, ord(c), 0) for x, z, c in things], (), cell)


if __name__ == '__main__':
    if len(sys.argv) != 5: sys.exit(__doc__)
    main(*sys.argv[1:])
