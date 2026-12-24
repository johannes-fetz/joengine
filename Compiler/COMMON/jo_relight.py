#!/usr/bin/env python3
"""A picture whose light changes at 60 images per second on the VDP2: the same picture lit in N ways (a lamp at N places, N hours of the
day, a lamp that goes out...) becomes one picture of 256 colors, that never changes, and N tables of 2048 colors.

A color of the picture is not a color: it stands for the pixels that look alike in ALL the pictures. The game mixes the tables
(jo_color_grid_get()) and writes them (jo_vdp2_set_all_colors()): each pixel has its own shadow, its own shine.

    python3 jo_relight.py CELLS.BIN LIGHTS.BIN PICTURE1.PNG PICTURE2.PNG...      (the order of the tables: a grid is given line by line)

The width and the height: multiples of 16, up to 1024 cells of 16 x 16 pixels (512 x 512), 1536 for a screen of 640 or 704 pixels.
CELLS.BIN: for each cell (line by line) the number of its palette (16 bits), then the cells (256 bytes: 4 cells of 8 x 8 pixels, top left, top right, bottom left, bottom right).
LIGHTS.BIN: for each picture, 8 palettes of 256 colors of 15 bits. The first one of each palette is free (0): no pixel uses it.

As a module: make(pictures, zones, weights) for the pictures as arrays, groups(...) for the numbers.
"""
import sys
import numpy as np

CELL, PALETTES, COLORS = 16, 8, 255
# The colors of a table: with less palettes, its end is for the game
TABLE = 2048
# The directions kept (most of the pictures of a set are nearly the sum of a few ones)
DIRECTIONS = 48
# The last colors of the last palette kept for the game (a sprite in 640 x 448 pixels): no pixel of the picture uses them
FREE = 0


def to_cells(a):
    """An array of lines and columns, cell by cell"""
    h, w = a.shape[:2]; return a.reshape(h // CELL, CELL, w // CELL, CELL, -1).swapaxes(1, 2).reshape(h * w, -1)


def nearest(x, colors):
    """The nearest color of each pixel, the square of its distance"""
    best, which = np.empty(len(x), np.float32), np.empty(len(x), np.int64); norm = (colors ** 2).sum(1)
    for i in range(0, len(x), 65536): d = norm - 2 * (x[i:i + 65536] @ colors.T); k = d.argmin(1); which[i:i + 65536] = k; best[i:i + 65536] = d[np.arange(len(k)), k] + (x[i:i + 65536] ** 2).sum(1)
    return best, which


def centers(x, w, which, colors):
    """The middle of the pixels of each color (an empty one: a pixel by chance)"""
    total = np.bincount(which, w, len(colors)); out = np.stack([np.bincount(which, w * x[:, d], len(colors)) for d in range(x.shape[1])], 1); full = total > 0; out[full] /= total[full][:, None]
    out[~full] = x[np.random.default_rng(len(x)).integers(0, len(x), (~full).sum())]; return out.astype(np.float32)


def groups(x, w, cell_zones, palette_zones, turns=60, change=6):
    """The colors of the palettes, the palette of each cell, the color of each pixel. x: pixels (cell by cell) x directions, w: how much each
    one counts, cell_zones: a number for each cell, palette_zones: the one of the cells each palette is for"""
    r = np.random.default_rng(2); count = len(cell_zones); size = CELL * CELL; by_cell = x.reshape(count, size, -1); look = np.concatenate((by_cell.mean(1), by_cell.std(1)), 1); palette = np.zeros(count, int)
    # The first palettes: the cells that look alike
    for z in np.unique(cell_zones):
        mine, ps = np.flatnonzero(cell_zones == z), np.flatnonzero(palette_zones == z); assert len(ps), 'a zone without palette'; c = look[r.choice(mine, len(ps), len(mine) < len(ps))]
        for _ in range(30): k = nearest(look[mine], c)[1]; c = centers(look[mine], np.ones(len(mine)), k, c)
        palette[mine] = ps[k]
    pixels = lambda p: np.repeat(palette == p, size); colors = []
    for p in range(len(palette_zones)): j = np.flatnonzero(pixels(p)); j = j if len(j) else np.arange(len(x)); count_ = COLORS - FREE * (p == len(palette_zones) - 1); colors.append(x[r.choice(j, count_, len(j) < count_, w[j] / w[j].sum())].copy())
    for t in range(turns):
        if t and t % change == 0:
            worst = np.full((count, len(palette_zones)), np.inf)
            for p, z in enumerate(palette_zones): mine = np.repeat(cell_zones == z, size); e = nearest(x[mine], colors[p])[0] * w[mine]; worst[cell_zones == z, p] = e.reshape(-1, size).sum(1)
            palette = worst.argmin(1)
        for p in range(len(palette_zones)):
            m = pixels(p)
            if m.any(): colors[p] = centers(x[m], w[m], nearest(x[m], colors[p])[1], colors[p])
    which = np.zeros(len(x), int); error = 0.
    for p in range(len(palette_zones)):
        m = pixels(p)
        if m.any(): e, which[m] = nearest(x[m], colors[p]); error += float(e.sum())
    return colors, palette, which, error / len(x)


def words(c): v = np.clip(np.round(np.clip(c, 0, 1) * 31), 0, 31).astype(int); return (0x8000 | v[..., 2] << 10 | v[..., 1] << 5 | v[..., 0]).astype('>u2')


def make(pictures, zones=None, palette_zones=None, weights=None):
    """pictures: N x lines x columns x 3, 0 to 1, as they are displayed. zones: a number for each cell (its lines x its columns), the cells of a zone
    have the palettes of palette_zones for them alone (a face, what must be smooth). weights: lines x columns, what counts more.
    Returns the palette of each cell, the cells, the tables (N x 2048)"""
    n, h, w = pictures.shape[:3]; assert h % CELL == 0 and w % CELL == 0 and h * w <= 1536 * CELL * CELL, 'the size of the pictures'
    x = np.concatenate([to_cells(np.asarray(p, np.float32)) for p in pictures], 1); middle = x.mean(0); x -= middle; sample = x[np.random.default_rng(1).choice(len(x), min(40000, len(x)), False)]; turn = np.linalg.eigh(sample.T @ sample)[1][:, ::-1][:, :DIRECTIONS].astype(np.float32); x = x @ turn
    cells = h * w // CELL // CELL; cell_zones = np.zeros(cells, int) if zones is None else np.asarray(zones).reshape(-1); palette_zones = np.zeros(PALETTES, int) if palette_zones is None else np.asarray(palette_zones); weight = np.ones(len(x)) if weights is None else to_cells(np.asarray(weights, float))[:, 0]
    colors, palette, which, error = groups(x, weight, cell_zones, palette_zones); print('%d pictures, %d cells: %.1f of 255 from the pictures' % (n, cells, (error / (n * 3)) ** .5 * 255))
    tables = np.zeros((n, TABLE), '>u2')
    for p, c in enumerate(colors): tables[:, p * (COLORS + 1) + 1:p * (COLORS + 1) + 1 + len(c)] = words((c @ turn.T + middle).reshape(len(c), n, 3)).T
    # (a cell of 16 x 16 pixels: 4 ones of 8 x 8)
    half = CELL // 2; data = (which.reshape(cells, 2, half, 2, half).swapaxes(2, 3).reshape(cells, -1) + 1).astype(np.uint8); return palette.astype('>u2'), data, tables


def main(cells, lights, *names):
    from PIL import Image
    palette, data, tables = make(np.stack([np.asarray(Image.open(n).convert('RGB'), np.float32) / 255 for n in names])); open(cells, 'wb').write(palette.tobytes() + data.tobytes()); open(lights, 'wb').write(tables.tobytes())


if __name__ == '__main__':
    if len(sys.argv) < 4: sys.exit(__doc__)
    main(*sys.argv[1:])
