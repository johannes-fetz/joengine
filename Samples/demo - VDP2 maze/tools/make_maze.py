"""Makes cd/MAZE.BIN (python3 make_maze.py ../cd/MAZE.BIN): a maze by chance, its torches, its textures. The light and the file: jo_maze.py.

The picture of the walls has 4 slabs: a wall shows the slab number (cell x + cell z) of its place.
"""
import os, sys
import numpy as np
import walls
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'Compiler', 'COMMON'))
import jo_maze

CELL, SIZE, SLABS = 128, 16, 4
# (no view longer than 9 cells: see jo_vdp2_maze_draw())
SEED = 17
# From the middle of its cell to a torch, on its wall (texels)
TORCH = CELL // 2 - 8


def noise(w, h, scales, seed):
    r = np.random.default_rng(seed); out = np.zeros((h, w)); total = 0
    for s in scales:
        g = r.random((max(h // s, 1), max(w // s, 1))); y, x = np.mgrid[0:h, 0:w]; fy, fx = y / s, x / s; i, j = fy.astype(int), fx.astype(int); fy, fx = fy - i, fx - j
        fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx); p, q = (i + 1) % g.shape[0], (j + 1) % g.shape[1]; i, j = i % g.shape[0], j % g.shape[1]
        out += s * ((g[i, j] * (1 - fx) + g[i, q] * fx) * (1 - fy) + (g[p, j] * (1 - fx) + g[p, q] * fx) * fy); total += s
    return out / total


def maze():
    """Corridors on the odd cells, some rooms: 1 is a wall. It is repeated: the sides are walls"""
    r = np.random.default_rng(SEED); m = np.ones((SIZE, SIZE), int); n = SIZE // 2; seen = {(0, 0)}; stack = [(0, 0)]; m[1, 1] = 0
    while stack:
        i, j = stack[-1]; ways = [(a, b) for a, b in ((0, 1), (1, 0), (0, -1), (-1, 0)) if 0 <= i + a < n - 0 and 0 <= j + b < n - 0 and (i + a, j + b) not in seen]
        if not ways: stack.pop(); continue
        a, b = ways[r.integers(len(ways))]; m[2 * i + 1 + a, 2 * j + 1 + b] = 0; m[2 * (i + a) + 1, 2 * (j + b) + 1] = 0; seen.add((i + a, j + b)); stack.append((i + a, j + b))
    # Loops, and 2 rooms
    for _ in range(9):
        i, j = r.integers(1, SIZE - 1, 2)
        if (i + j) % 2 and i % 2 + j % 2 == 1: m[i, j] = 0
    m[5:8, 5:8] = 0; m[9:12, 11:14] = 0; m[:, 0] = m[0, :] = 1; return m


def lamps(m):
    """The torches: on a wall, one here and there"""
    r = np.random.default_rng(3); out = []
    for i in range(SIZE):
        for j in range(SIZE):
            if m[i, j]: continue
            for a, b in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                k, l = (i + a) % SIZE, (j + b) % SIZE
                # (not on a banner nor on a door)
                slab = (i + j + (a + b > 0)) % SLABS
                if m[k, l] and slab not in (1, 3) and all(np.hypot(i - p, j - q) > 3.1 for p, q, *_ in out) and r.random() < .6: out.append((i, j, a, b)); break
    return out


def torches():
    """4 images of a flame on a stick, 24 x 64 pixels, drawn 4 times larger"""
    w, h, k = 24, 64, 4; out = []
    for f in range(4):
        y, x = (np.mgrid[0:h * k, 0:w * k] + .5) / k; r = np.random.default_rng(90 + f); n = noise(w * k, h * k, (32, 16, 8), 40 + f); c = np.zeros((h * k, w * k, 3)); a = np.zeros((h * k, w * k))
        u = x - 12; stick = (np.abs(u) < 2.1 - (y - 36) * .02) & (y > 34) & (y < 62); c[stick] = (np.array((.30, .17, .08)) * (1.25 - .30 * np.abs(u + .8))[..., None])[stick]; a[stick] = 1
        cup = (y > 31) & (y < 38) & (np.abs(u) < 5.6 - (y - 31) * .42); c[cup] = (np.array((.33, .31, .32)) * (1.5 - .22 * np.abs(u + 2))[..., None])[cup]; a[cup] = 1; ring = (np.abs(y - 48) < 1.6) & (np.abs(u) < 3.4); c[ring] = (np.array((.36, .34, .35)) * (1.4 - .3 * np.abs(u + 1))[..., None])[ring]; a[ring] = 1
        t = np.clip((33 - y) / 30, 0, 1); sway = (n - .5) * 9 * t + np.sin(f * 1.57 + y * .22) * 1.6 * t; width = 6.6 * np.sin(np.clip(t * 1.05 + .16, 0, 1) * np.pi) ** .8 * (1.05 - .45 * t) + .01; d = np.abs(u - sway) / width; fire = (d < 1) & (y < 33) & (y > 3 + 3 * r.random()); heat = np.clip((1 - d ** 1.7) * (1.25 - .85 * t) + (n - .5) * .5, 0, 1)
        color = np.stack((np.clip(.75 + heat, 0, 1), np.clip(heat * 1.25 + .10, 0, 1) ** 1.2, np.clip(heat * 1.6 - .75, 0, 1)), -1); c[fire] = color[fire]; a[fire] = 1
        a = a.reshape(h, k, w, k).mean((1, 3)); c = c.reshape(h, k, w, k, 3).sum((1, 3)) / k ** 2 / np.maximum(a, 1e-6)[..., None]; out.append(np.where(a < .5, 0, jo_maze.words(encode(c))))
    return out


def encode(c): return (np.clip(c, 0, 1) ** (1 / 1.9) * 255)


def main(out):
    m = maze(); places = lamps(m); print('\n'.join(''.join('#' if v else '.' for v in r) for r in m))
    light = jo_maze.light(m, [(j + .5 + b * .38, i + .5 + a * .38) for i, j, a, b in places], CELL); objects = [(j * CELL + CELL // 2 + b * TORCH, i * CELL + CELL // 2 + a * TORCH, 0, j) for i, j, a, b in places]
    jo_maze.write(out, m, encode(np.concatenate(walls.slabs(), 1) * .80), encode(walls.ground()), light, objects, torches(), CELL)


if __name__ == '__main__':
    main(*sys.argv[1:])
