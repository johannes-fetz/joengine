"""Jo Engine: convert an image of the colors and an image of the heights (or a normal map) into a bump material (.JBM),
lit each frame by jo_bump_mesh_light() (jo/bump.h).

Command line:
  python3 jo_bump.py COLORS.png HEIGHTS.png OUT.JBM [--strength S] [--entries N] [--preview OUT.png]
      HEIGHTS: grey levels, white is high; --strength: the slopes of the relief (4 by default)
  python3 jo_bump.py COLORS.png --normals NORMALS.png OUT.JBM [--y-up] [--entries N] [--preview OUT.png]
      a normal map (red: to the right, green: down, blue: out of the surface; --y-up: green up, as most 3D tools)
  python3 jo_bump.py info FILE.JBM
      the content of a .JBM file

Rules:
  - the width and the height are multiples of 8 (a texture of the VDP1), the images are the same size
  - the texture is tiled: the slopes of its edges are computed with the other side
  - each pixel becomes one of N entries (127 by default and at most: a bank of 128 colors for each polygon, 2 polygons
    in a palette; 63 at most: a bank of 64 colors, 4 polygons in a palette): a color and a normal, the closest ones
    (k-means on both); --preview draws the material lit from the top left, as the console shows it

Format (big endian):
   0  "JBM1"
   4  u16 width, u16 height
   8  u8 entry count, 3 bytes reserved
  12  entries: count x 12 bytes: u8 red, green, blue, reserved, s16 normal x (to the right), y (down), z (out of the
      surface), 16384 = 1, 2 bytes reserved
      then width x height pixels (u8: the entry 1 to count), row by row
"""

import os
import struct
import sys

MAGIC = b'JBM1'
MAX_ENTRIES = 127
CELL = 8
NORMAL_ONE = 16384
DEFAULT_STRENGTH = 4.0
COLOR_WEIGHT = 1.0
NORMAL_WEIGHT = 1.5
ITERATIONS = 24
PREVIEW_LIGHT = (-0.5, -0.5, 0.707)
AMBIENT = 64 / 255.0
DIFFUSE = 224 / 255.0


def fail(message):
    print('jo_bump: ' + message)
    sys.exit(1)


def load_rgb(path):
    import numpy as np
    from PIL import Image
    return np.asarray(Image.open(path).convert('RGB')).astype(np.float64)


def normals_from_heights(path, strength):
    import numpy as np
    from PIL import Image
    h = np.asarray(Image.open(path).convert('L')).astype(np.float64) / 255.0
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5 * strength
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5 * strength
    n = np.stack([-dx, -dy, np.ones_like(h)], axis=-1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


def normals_from_map(path, y_up):
    import numpy as np
    n = load_rgb(path) / 127.5 - 1.0
    if y_up:
        n[..., 1] = -n[..., 1]
    length = np.linalg.norm(n, axis=-1, keepdims=True)
    length[length == 0] = 1
    return n / length


def kmeans(points, k):
    """Lloyd's algorithm from a k-means++ start (deterministic)"""
    import numpy as np
    rng = np.random.default_rng(0)
    centers = [points[rng.integers(len(points))]]
    d = np.full(len(points), np.inf)
    for _ in range(1, k):
        d = np.minimum(d, ((points - centers[-1]) ** 2).sum(1))
        if d.sum() == 0:
            break
        centers.append(points[rng.choice(len(points), p=d / d.sum())])
    centers = np.array(centers)
    for _ in range(ITERATIONS):
        labels = ((points[:, None, :] - centers[None, :, :]) ** 2).sum(2).argmin(1)
        for c in range(len(centers)):
            members = points[labels == c]
            if len(members):
                centers[c] = members.mean(0)
    labels = ((points[:, None, :] - centers[None, :, :]) ** 2).sum(2).argmin(1)
    return centers, labels


def build(colors, normals, entries):
    import numpy as np
    h, w = colors.shape[:2]
    if w % CELL or h % CELL:
        fail('the width and the height must be multiples of 8 (%d x %d)' % (w, h))
    if normals.shape[:2] != (h, w):
        fail('the images are not the same size')
    flat_colors = colors.reshape(-1, 3) / 255.0
    flat_normals = normals.reshape(-1, 3)
    points = np.concatenate([flat_colors * COLOR_WEIGHT, flat_normals * NORMAL_WEIGHT], axis=1)
    unique = np.unique(points, axis=0)
    k = min(entries, len(unique))
    _, labels = kmeans(points, k)
    table = []
    pixels = np.zeros(len(points), dtype=np.uint8)
    for c in range(k):
        members = labels == c
        if not members.any():
            continue
        color = np.clip(np.rint(flat_colors[members].mean(0) * 255), 0, 255).astype(int)
        n = flat_normals[members].mean(0)
        n = n / max(np.linalg.norm(n), 1e-9)
        table.append((tuple(int(v) for v in color), tuple(int(np.rint(v * NORMAL_ONE)) for v in n)))
        pixels[members] = len(table)
    return w, h, table, pixels


def write(path, w, h, table, pixels):
    out = bytearray(MAGIC + struct.pack('>HHB3x', w, h, len(table)))
    for color, normal in table:
        out += struct.pack('>BBBxhhh2x', color[0], color[1], color[2], normal[0], normal[1], normal[2])
    out += bytes(pixels)
    with open(path, 'wb') as f:
        f.write(out)
    return len(out)


def read(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] != MAGIC:
        fail('%s is not a .JBM file' % path)
    w, h, count = struct.unpack_from('>HHB', data, 4)
    table = []
    for i in range(count):
        r, g, b, nx, ny, nz = struct.unpack_from('>BBBxhhh', data, 12 + 12 * i)
        table.append(((r, g, b), (nx, ny, nz)))
    pixels = data[12 + 12 * count:12 + 12 * count + w * h]
    return w, h, table, pixels


def preview(path, w, h, table, pixels, light=PREVIEW_LIGHT):
    """The material lit as jo_bump_mesh_light() lights it (without the highlights)"""
    import numpy as np
    from PIL import Image
    l = np.array(light) / np.linalg.norm(light)
    lut = np.zeros((len(table) + 1, 3))
    for i, (color, normal) in enumerate(table):
        d = max(0.0, float(np.dot(np.array(normal) / NORMAL_ONE, l)))
        lut[i + 1] = np.minimum(np.array(color) * (AMBIENT + DIFFUSE * d), 255)
    img = lut[np.frombuffer(bytes(pixels), dtype=np.uint8)].reshape(h, w, 3)
    Image.fromarray(img.astype(np.uint8)).save(path)


def main(argv):
    if len(argv) >= 2 and argv[0] == 'info':
        w, h, table, _ = read(argv[1])
        print('%s: %d x %d pixels, %d entries, %d bytes' % (os.path.basename(argv[1]), w, h, len(table),
                                                            os.path.getsize(argv[1])))
        return
    rest = list(argv)
    options = {}
    for name in ('--strength', '--entries', '--preview', '--normals'):
        if name in rest:
            i = rest.index(name)
            if i + 1 >= len(rest):
                fail(name + ' needs a value')
            options[name] = rest[i + 1]
            del rest[i:i + 2]
    y_up = '--y-up' in rest
    if y_up:
        rest.remove('--y-up')
    needed = 2 if '--normals' in options else 3
    if len(rest) != needed:
        print(__doc__)
        sys.exit(1)
    entries = int(options.get('--entries', MAX_ENTRIES))
    if not 1 <= entries <= MAX_ENTRIES:
        fail('--entries: 1 to %d' % MAX_ENTRIES)
    colors = load_rgb(rest[0])
    if '--normals' in options:
        normals = normals_from_map(options['--normals'], y_up)
    else:
        normals = normals_from_heights(rest[1], float(options.get('--strength', DEFAULT_STRENGTH)))
    w, h, table, pixels = build(colors, normals, entries)
    size = write(rest[-1], w, h, table, pixels)
    print('%s: %d x %d pixels, %d entries, %d bytes' % (os.path.basename(rest[-1]), w, h, len(table), size))
    if '--preview' in options:
        preview(options['--preview'], w, h, table, pixels)


if __name__ == '__main__':
    main(sys.argv[1:])
