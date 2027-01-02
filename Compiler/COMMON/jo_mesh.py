"""Models built by a program in Python (no 3D software, no OBJ file) written as JOM files of the Jo Engine (the format
of jo_engine/jo/model.h, the chunks written by jo_model.py).

    import jo_mesh
    mesh = jo_mesh.Mesh()
    paint = jo_mesh.Material('paint', color=(200, 30, 30))
    mesh.quad([(0, 1, 0), (1, 1, 0), (1, 0, 0), (0, 0, 0)], paint)
    open('cd/MODEL.JOM', 'wb').write(jo_mesh.write(mesh))

World of the program: x east, z north, h up (meters as floats). Saturn: X = x, Y = -h, Z = z, in units of UNIT meters
(jo_fixed 16.16). A front face is clockwise seen from its front (the corners are reordered if needed), the first corner
gets the top left corner of the texture, the second one its top right corner.

A game grades its colors (a look: less vivid colors) with its own Texture and Material: subclasses that change the colors
before they are given here.
"""
import copy
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jo_model  # noqa: E402

UNIT = 0.1                      # 1 unit of the Saturn = 10 cm

# Material flags (model.h)
DUAL_PLANE = jo_model.MAT_DUAL_PLANE
SORT_MIN = jo_model.MAT_SORT_MIN
SORT_MAX = jo_model.MAT_SORT_MAX
SORT_PREVIOUS = SORT_MIN | SORT_MAX
GOURAUD = jo_model.MAT_GOURAUD
HALF_TRANSPARENT = jo_model.MAT_HALF_TRANSPARENT
SCREEN_DOORS = jo_model.MAT_SCREEN_DOORS
LIGHT = jo_model.MAT_LIGHT
FLIP_H = jo_model.MAT_FLIP_H
FLIP_V = jo_model.MAT_FLIP_V
END_CODES = jo_model.MAT_END_CODES
MIPMAPS = jo_model.MAT_MIPMAPS
SUBDIVISION = jo_model.MAT_SUBDIVISION
SUBDIVISION_NEAR = jo_model.MAT_SUBDIVISION_NEAR
SUBDIVISION_FINE = jo_model.MAT_SUBDIVISION_FINE
HIGH_SPEED_SHRINK = jo_model.MAT_HIGH_SPEED_SHRINK


# The colors of a 16 colors texture (the color 0 transparent, the color 15 the end code of the VDP1) and the passes of
# their k-means
QUANTIZE_COLORS = 14
QUANTIZE_PASSES = 20
# The width of a color lookup table alone (Texture.table()): a texture of 8 x 1, the smallest of the VDP1
TABLE_WIDTH = 8
# A texture drawn with the pixels of another one and its own table (Texture.table_over()): the drawings are the same if
# its pixels are this near to their colors in the table (the root mean square, 0 to 255 a channel: about the error of
# its own 16 colors; a different drawing is 3 to 10 times farther)
RECOLOR_MAX_ERROR = 16
# A material without a table of its own in the "MLUT" chunk (-1 as s16)
NO_LUT = 0xFFFF
# A material without a color of the palette in the "MPAL" chunk
NO_PALETTE = 0xFFFF
# The colors of a bank of a palette: a 16 colors texture of a palette material starts at a multiple of it
PALETTE_BANK = 16
# Two quads in the same plane that overlap (check_overlap()): their planes within OVERLAP_DISTANCE meters, their normals
# within OVERLAP_ANGLE, their common part more than OVERLAP_PART of the smaller one. The VDP1 has no z-buffer: the
# painter's sort draws one or the other at each frame (a plate on a wall, a band of ground folded in a turn)
OVERLAP_DISTANCE = 0.05
# Two polygons that go through each other (check_crossing()): each one goes this far (meters) on both sides of the plane of
# the other, along a crossing as long. Touching (a shared edge, a corner on a face, a face on another, a vertex put on the
# ground 2 cm over it beside a fold of the ground) is not a crossing
CROSSING_DEPTH = 0.03
# The writer refuses a model with polygons through each other (write()); a warning only: a model holding several levels
# of detail (or parts never drawn together) is checked as one piece here, the generator checks what is drawn together
# (Mesh.drawn_together)
CROSSING_FATAL = False
# The painter's sort of a model seen from all around (check_sort(), called by write()): the part of its pixels that a polygon
# behind them may cover. The writer refuses over it (a warning only when False, to find the faults of an old model)
SORT_MAX_PART = 0.004
SORT_FATAL = True
# The pixels of a view under which a fault is not seen (a far edge, a sliver)
SORT_MIN_PIXELS = 24
OVERLAP_ANGLE = math.radians(2)
OVERLAP_PART = 0.01
# A decal (a lamp, a plate on a body, sorted on its nearest corner) this far in front of the quad under it at least (m)
DECAL_GAP = 0.003
# The views of the game (Mesh.check_game_views()): the part of the pixels of a view drawn wrong over which it fails
GAME_VIEW_MAX_PART = 0.002
# The part of a view of the game that may be a hole: empty under a drawn pixel of its column (the background seen through
# the ground: the camera beyond the last band of the ground, or behind a wall, its back not drawn)
GAME_VIEW_MAX_HOLES = 0.002
# (meters: a pixel whose ray meets the plane of the ground farther than this is the horizon, where the ground ends and
# the image of the VDP2 takes over)
GAME_VIEW_HOLE_REACH = 30.0
# The commands of the VDP1 in the views of the game (count_commands()): the screen of the game and the projection of the
# engine (its default: 90 degrees across 320 pixels), the plane near the camera (Saturn units). A polygon of less than
# TINY_PIXELS on the screen (a dot, a sliver of a pixel seen on its edge) costs a command, a transform and a sort for
# pixels that its neighbors draw too: far away, a scenery needs a far version
GAME_SCREEN = (320, 224)
GAME_FOCAL = 160.0
GAME_NEAR = 4.0
TINY_PIXELS = 6.0


def user(n):
    """A flag of the game (n from 0 to 15: the bits 16 to 31 of the flags of a material, read by the game)"""
    return 1 << (16 + n)


def fx(v):
    return int(round(v * 65536.0))


def saturn(p):
    """A point of the world (meters, h up) -> Saturn units"""
    return (p[0] / UNIT, -p[1] / UNIT, p[2] / UNIT)


def rgb555(r, g, b):
    """8 bits color -> RGB 555 of the Saturn (MSB set: opaque)"""
    return 0x8000 | ((int(b) >> 3) << 10) | ((int(g) >> 3) << 5) | (int(r) >> 3)


class Texture:
    """A texture: rgb (h x w x 3 uint8), alpha (h x w bool, False: transparent). colors16: 16 colors (with a table)"""

    def __init__(self, name, rgb, alpha=None, colors16=True):
        assert len(name) < 16
        self.name = name
        self.rgb = np.asarray(rgb, dtype=np.uint8)
        h, w = self.rgb.shape[:2]
        assert w % 8 == 0, '%s: width %d not a multiple of 8' % (name, w)
        self.alpha = np.ones((h, w), bool) if alpha is None else np.asarray(alpha, bool)
        self.colors16 = colors16
        self.palette = None
        self.index = None
        if colors16:
            self.quantize()

    def quantize(self):
        """16 colors: k-means in RGB 555 (the color 0 is transparent)"""
        px = self.rgb[self.alpha].reshape(-1, 3).astype(np.float64)
        # (the color 0 of a 16 colors texture is transparent, the color 15 is the end code of the VDP1: 2 of them on a
        # line of the texture stop the line, the background is seen through it; 14 colors for the pixels)
        n = QUANTIZE_COLORS
        rng = np.random.default_rng(len(self.name))
        uniq = np.unique((px // 8).astype(int), axis=0) * 8 + 4
        if len(uniq) <= n:
            centers = uniq.astype(np.float64)
        else:
            centers = px[rng.choice(len(px), n, replace=False)]
            for _ in range(QUANTIZE_PASSES):
                d = ((px[:, None, :] - centers[None]) ** 2).sum(-1)
                lab = d.argmin(1)
                for k in range(n):
                    sel = px[lab == k]
                    centers[k] = sel.mean(0) if len(sel) else px[rng.integers(len(px))]
        centers = np.clip(np.round(centers), 0, 255)
        flat = self.rgb.reshape(-1, 3).astype(np.float64)
        d = ((flat[:, None, :] - centers[None]) ** 2).sum(-1)
        idx = d.argmin(1).reshape(self.alpha.shape)
        index = idx + 1
        index[~self.alpha] = 0
        pal = [0] + [rgb555(*c) for c in centers]
        while len(pal) < 16:
            pal.append(0x8000)
        self.palette = pal
        self.index = index.astype(np.uint8)

    @classmethod
    def table(cls, name, palette):
        """A color lookup table alone (16 RGB 555 colors, the color 0 transparent): a 16 colors texture of 8 x 1, for the
        materials that draw the pixels of another texture in these colors (Material lut)"""
        t = cls.__new__(cls)
        t.name = name
        t.rgb = np.zeros((1, TABLE_WIDTH, 3), np.uint8)
        t.alpha = np.zeros((1, TABLE_WIDTH), bool)
        t.colors16 = True
        t.palette = list(palette)
        t.index = np.zeros((1, TABLE_WIDTH), np.uint8)
        assert len(name) < 16 and len(t.palette) == 16
        return t

    def table_over(self, name, reference, max_error=RECOLOR_MAX_ERROR):
        """A color lookup table (Texture.table()) that draws the pixels of reference (a 16 colors texture of the same size
        and the same drawing) in the colors of this texture: the same drawing in other colors costs a table of 32 bytes in
        the VRAM, not a texture (the paints of a car, the colors of a facade). Each color of the table: the mean of the
        pixels of this texture where reference has it. None if the drawings differ (its pixels farther than max_error from
        their colors: the root mean square, 0 to 255)"""
        if not reference.colors16 or self.rgb.shape != reference.rgb.shape or not np.array_equal(self.alpha, reference.alpha):
            return None
        rgb = self.rgb.astype(np.float64)
        palette = [0] * 16
        colors = np.zeros((16, 3))
        for k in range(1, 16):
            sel = reference.index == k
            if sel.any():
                colors[k] = rgb[sel].mean(0)
                palette[k] = rgb555(*np.clip(np.round(colors[k]), 0, 255))
            else:
                palette[k] = reference.palette[k]
        error = (colors[reference.index] - rgb)[reference.index > 0]
        if error.size and np.sqrt((error ** 2).mean()) > max_error:
            return None
        return Texture.table(name, palette)

    def crop(self, name, x, y, w, h):
        """A part of the texture (x, w: multiples of 8), the same colors (16 colors: the same table, no new quantization)"""
        part = Texture.__new__(type(self))
        part.name = name
        part.rgb = self.rgb[y:y + h, x:x + w].copy()
        part.alpha = self.alpha[y:y + h, x:x + w].copy()
        part.colors16 = self.colors16
        part.palette = self.palette
        part.index = None if self.index is None else self.index[y:y + h, x:x + w].copy()
        assert w % 8 == 0 and len(name) < 16
        return part

    def preview(self):
        """The texture as the Saturn shows it (RGB 555 colors)"""
        if not self.colors16:
            return (self.rgb // 8 * 8 + 4).astype(np.uint8)
        pal = np.array([[(p & 31) << 3, ((p >> 5) & 31) << 3, ((p >> 10) & 31) << 3] for p in self.palette], np.uint8)
        return pal[self.index]

    def data(self):
        """Its record of the "TIMG" chunk"""
        h, w = self.alpha.shape
        if self.colors16:
            ix = self.index.reshape(-1)
            return jo_model.texture_record(self.name, w, h, ((ix[0::2] << 4) | ix[1::2]).astype(np.uint8), self.palette)
        r, g, b = (self.rgb[..., k].astype(np.uint16) >> 3 for k in range(3))
        v = 0x8000 | (b << 10) | (g << 5) | r
        v[~self.alpha] = 0
        return jo_model.texture_record(self.name, w, h, v.astype('>u2').tobytes())


def _kmeans(px, n, rng):
    """The n colors of a set of pixels (rows of channels): the centers of a k-means"""
    uniq = np.unique((px // 8).astype(int), axis=0) * 8 + 4
    if len(uniq) <= n:
        return uniq.astype(np.float64)
    centers = px[rng.choice(len(px), n, replace=False)]
    for _ in range(QUANTIZE_PASSES):
        lab = ((px[:, None, :] - centers[None]) ** 2).sum(-1).argmin(1)
        for k in range(n):
            sel = px[lab == k]
            centers[k] = sel.mean(0) if len(sel) else px[rng.integers(len(px))]
    return centers


def quantize_together(textures, apart=None, apart_colors=0):
    """The same drawing in several colors (16 colors textures of the same size and transparency): one index of colors
    for all of them (k-means on the colors of each pixel in all the textures), each texture its own table (the means of
    its pixels of each index). Texture.table_over() then draws them all with the pixels of the first one and a table each
    (32 bytes of VRAM instead of a texture).
    apart: a mask of texels (h x w, the same in all the textures) quantized on their own in the last apart_colors indices
    (1 + QUANTIZE_COLORS - apart_colors...), from the darkest to the lightest: entries of the tables that a game changes
    alone (windows lit at night, a blinking sign)"""
    first = textures[0]
    mask = first.alpha
    for t in textures:
        assert t.colors16 and t.rgb.shape == first.rgb.shape and np.array_equal(t.alpha, mask)
    rng = np.random.default_rng(len(first.name))
    groups = [(mask, QUANTIZE_COLORS, 1)]
    if apart is not None and apart_colors > 0:
        assert apart.shape == mask.shape and 0 < apart_colors < QUANTIZE_COLORS
        groups = [(mask & ~apart, QUANTIZE_COLORS - apart_colors, 1),
                  (mask & apart, apart_colors, 1 + QUANTIZE_COLORS - apart_colors)]
    index = np.zeros(mask.shape, np.uint8)
    tables = [[0x8000] * 16 for _ in textures]
    for v in range(len(textures)):
        tables[v][0] = 0
    for (m, n, first_index) in groups:
        if not m.any():
            continue
        px = np.concatenate([t.rgb[m].reshape(-1, 3).astype(np.float64) for t in textures], axis=1)
        centers = _kmeans(px, n, rng)
        if first_index > 1:
            centers = centers[np.argsort(centers[:, :3].sum(1))]
        lab = ((px[:, None, :] - centers[None]) ** 2).sum(-1).argmin(1)
        index[m] = lab + first_index
        for v in range(len(textures)):
            for k, c in enumerate(np.clip(np.round(centers[:, 3 * v:3 * v + 3]), 0, 255)):
                tables[v][first_index + k] = rgb555(*c)
    for v, t in enumerate(textures):
        t.index = index.copy()
        t.palette = tables[v]


class Material:
    """A material: color (0 to 255, the polygons without texture), texture (Texture or None), flags (DUAL_PLANE...,
    user()), value (the value of the game), lut (a 16 colors Texture, or Texture.table(): the pixels of the texture drawn
    with its color lookup table, the "MLUT" chunk; None: the table of the texture). slide_ok: no effect (kept
    for the generators that give it: the engine corrects the perspective of all the textures).
    palette: the color of the material in the palette of the game (jo_3d_set_model_palette(), the "MPAL" chunk: the models
    of the 640 and 704 pixels modes, whose VDP1 draws only palette colors): the index of its color (1 to 255) without
    texture, the first color of a bank of 16 colors (a multiple of 16) for a 16 colors texture, whose texel i takes the
    color palette + i; None: the RGB color and the table of the texture"""

    def __init__(self, name, color=(255, 255, 255), texture=None, flags=GOURAUD, value=0, lut=None, slide_ok=False,
                 palette=None):
        assert palette is None or (0 < palette < 256 if texture is None else palette % PALETTE_BANK == 0 and palette < 256), \
            '%s: palette %r' % (name, palette)
        self.palette = palette
        self.name = name
        self.color = tuple(int(round(v)) for v in color) if texture is None else color
        self.texture = texture
        self.flags = flags
        self.value = value
        self.lut = lut
        self.slide_ok = slide_ok


def game_view_rays_down(eye, target, xx, yy, w, h, focal, reach=GAME_VIEW_HOLE_REACH):
    """The pixels of a view of jo_model.SortScene (Saturn axes, Y down, the ground at 0) whose ray meets the plane of
    the ground nearer than reach: the ground must be there"""
    fwd = np.asarray(target, float) - np.asarray(eye, float)
    fwd /= np.linalg.norm(fwd)
    right = np.cross(fwd, np.array([0.0, -1.0, 0.0]))
    right /= np.linalg.norm(right)
    down = np.cross(fwd, right)
    rx = fwd[0] + right[0] * (xx - w / 2) / focal + down[0] * (yy - h / 2) / focal
    ry = fwd[1] + right[1] * (xx - w / 2) / focal + down[1] * (yy - h / 2) / focal
    rz = fwd[2] + right[2] * (xx - w / 2) / focal + down[2] * (yy - h / 2) / focal
    t = np.where(ry > 0, -float(eye[1]) / np.maximum(ry, 1e-9), np.inf)
    return t * np.sqrt(rx * rx + rz * rz) < reach


# A quad without texture that is folded (its 2 triangles more than 8 degrees apart) is refused by Mesh.quad(): the
# generator gives quads that stay flat (a row of points more: see Mesh.flat_quads()). True: such a quad is cut in 2
# triangles as before (the old generators: a triangle only when there is no other choice)
ALLOW_TRIANGLES = False

# The brightest corner color of a quad (1.0: the texture as it is)
CORNER_COLOR_MOST = 1.9


def lights(ambient, sources=()):
    """The light of the points of a grid (see Mesh.grid()): ambient (r, g, b, 1.0 the texture as it is) plus point lights
    [(position, (r, g, b), radius)] (world, meters), each one fading to nothing at its radius (1 - (d / radius)^2), times
    the cosine of its direction on the face (a face turned away gets nothing)"""
    amb = np.asarray(ambient, float)
    src = [(np.asarray(p, float), np.asarray(c, float), float(r)) for p, c, r in sources]

    def light(point, normal):
        total = amb.copy()
        for pos, color, radius in src:
            d = pos - point
            dist = float(np.linalg.norm(d))
            if dist >= radius:
                continue
            facing = float(np.dot(d, normal)) / dist if dist > 1e-9 else 1.0
            if facing <= 0:
                continue
            total += color * (1.0 - (dist / radius) ** 2) * facing
        return tuple(np.minimum(total, CORNER_COLOR_MOST))
    return light


class Mesh:
    """Polygons of a model. A quad: 4 points (world, meters), a material, 4 corner colors (1.0 = the texture as it is,
    up to 1.9), the normal (world: computed if None). ground: see self.ground; near: see self.near"""

    def __init__(self, ground=None, near=True):
        self.points = []
        self.index = {}
        self.quads = []                 # (v0..v3, material, colors, normal)
        # The h of the ground under the model (meters): the camera stays over it, the faces seen only from under it are
        # never seen (the walls of a building without floor turned inward: see check_hidden()). None: no ground
        self.ground = ground
        # The camera can come near its polygons (a level, the near model of a scenery). False: a model seen from far only
        # (a far level of detail)
        self.near = near
        # How near the camera comes to its polygons (meters): a note of the generators, no effect
        self.closest = None
        self.hidden_removed = 0         # The faces never seen removed by write()
        # The polygons that the game draws together: a list of sets of ranges (first, count), as given to
        # jo_3d_mesh_draw_ranges() (a wheel: its face or the blurred face spinning fast, never both); the overlaps and
        # crossings are checked inside each set only. None: the whole mesh, always
        self.drawn_together = None
        # Where its painter's sort is checked from: True: from all around, by write() (an object). False: it is not an object by
        # itself (a part of a scene, a mask), the generator checks the whole scene with check_game_views(), that sets it
        self.seen_around = True

    def point(self, p):
        key = tuple(int(round(c / UNIT * 16)) for c in p)
        k = self.index.get(key)
        if k is None:
            k = len(self.points)
            self.index[key] = k
            self.points.append(np.array(p, float))
        return k

    def quad(self, corners, material, colors=None, normal=None):
        """corners: 4 points (the texture: 0 top left, 1 top right, 2 bottom right, 3 bottom left), or 3 (a triangle)"""
        c = [np.asarray(p, float) for p in corners]
        if len(c) == 3:
            c.append(c[2])
        if colors is None:
            colors = [(1.0, 1.0, 1.0)] * 4
        colors = [tuple(x) for x in colors]
        if len(colors) == 3:
            colors.append(colors[2])
        if normal is None:
            # (the corners in the order of the texture seen from the front: top left, top right, bottom right;
            # in the world frame (h up, a mirror of the Saturn frame) the front is then cross(1 - 0, 2 - 0); across its
            # diagonals, the mean plane of a quad that is not flat: the plane of its first 3 corners only, a strip of
            # 15 cm folded at the end of a blend lay in the plane of the strip beside it, see check_overlap())
            normal = np.cross(c[2] - c[0], c[3] - c[1])
            if np.linalg.norm(normal) < 1e-9:
                normal = np.cross(c[1] - c[0], c[2] - c[0])
            if np.linalg.norm(normal) < 1e-9:
                normal = np.cross(c[2] - c[0], c[3] - c[0])
        n = np.asarray(normal, float)
        ln = np.linalg.norm(n)
        if ln < 1e-12:
            return
        n = n / ln
        idx = [self.point(p) for p in c]
        # (a corner repeated: the quad is a triangle, not dropped: it would be a hole)
        keep = []
        for k in range(4):
            if idx[k] not in [idx[j] for j in keep]:
                keep.append(k)
        if len(keep) < 3:
            return
        if len(keep) == 3:
            tri = [idx[k] for k in keep]
            self.quads.append((tri + [tri[2]], material, [colors[k] for k in keep] + [colors[keep[2]]], n))
            return
        # A quad that is not flat, without texture (the terrain far away): 2 triangles. The VDP1 shows a quad by the
        # winding of its corners on the screen: a folded quad (a crest of a hill) can be skipped while one of its
        # halves faces the camera (a hole). A textured quad is kept whole (a texture is mapped on each polygon)
        if material.texture is None and self.folded(c):
            if not ALLOW_TRIANGLES:
                m = np.mean(c, axis=0)
                raise ValueError('%s: a quad folded by %.0f degrees at (%.2f, %.2f, %.2f) m: give it in flat parts '
                                 '(Mesh.flat_quads()), not 2 triangles' %
                                 (material.name, math.degrees(min(self.fold_angle(c[0], c[1], c[2], c[3]),
                                                                  self.fold_angle(c[1], c[2], c[3], c[0]))), m[0], m[1], m[2]))
            # (the diagonal of the fold: the one whose triangles are the most flat with each other)
            d02 = self.fold_angle(c[0], c[1], c[2], c[3])
            d13 = self.fold_angle(c[1], c[2], c[3], c[0])
            order = (0, 1, 2, 3) if d02 <= d13 else (1, 2, 3, 0)
            a, b, cc, d = order
            for t in ((a, b, cc), (a, cc, d)):
                pts = [c[k] for k in t]
                nn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
                if np.linalg.norm(nn) < 1e-9:
                    continue
                if np.dot(nn, n) < 0:
                    nn = -nn
                self.triangle(pts, material, [colors[k] for k in t], nn / np.linalg.norm(nn))
            return
        self.quads.append((idx, material, colors, n))

    def grid(self, corners, material, cells=(1, 1), colors=None, light=None, normal=None):
        """A big quad as a grid of cells (cells: (along the lines of the texture, across them)), each one with the whole
        texture (it repeats once per cell): the VDP1 maps a texture without perspective, on small cells it doesn't fan
        out, and the engine has nothing to cut at run time. The points of the grid are shared (no crack); their colors:
        the corner colors (bilinear) times light(point, normal) (see lights()): the light computed at each point of the
        grid, smooth across the cells (the gouraud of the VDP1 between the points). Returns the number of cells"""
        c = [np.asarray(p, float) for p in corners]
        nu, nv = max(1, int(cells[0])), max(1, int(cells[1]))
        base = [tuple(x) for x in (colors if colors is not None else [(1.0, 1.0, 1.0)] * 4)]
        if normal is None:
            normal = np.cross(c[1] - c[0], c[2] - c[0])
        n = np.asarray(normal, float)
        n = n / max(np.linalg.norm(n), 1e-12)
        pts = {}
        cols = {}
        for j in range(nv + 1):
            for i in range(nu + 1):
                a, b = i / nu, j / nv
                w = ((1 - a) * (1 - b), a * (1 - b), a * b, (1 - a) * b)
                pts[i, j] = sum(wk * ck for wk, ck in zip(w, c))
                col = np.array([sum(wk * base[k][d] for k, wk in enumerate(w)) for d in range(3)])
                if light is not None:
                    col = col * np.asarray(light(pts[i, j], n), float)
                cols[i, j] = tuple(np.minimum(col, CORNER_COLOR_MOST))
        for j in range(nv):
            for i in range(nu):
                keys = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                self.quad([pts[k] for k in keys], material, [cols[k] for k in keys], n)
        return nu * nv

    def grid_size(self, corners, cell):
        """The cells of a grid (see grid()) of about cell meters: (along the edge 0-1, along the edge 0-3)"""
        c = [np.asarray(p, float) for p in corners]
        return (max(1, int(round(max(np.linalg.norm(c[1] - c[0]), np.linalg.norm(c[2] - c[3])) / cell))),
                max(1, int(round(max(np.linalg.norm(c[3] - c[0]), np.linalg.norm(c[2] - c[1])) / cell))))

    @staticmethod
    def fold_angle(a, b, c, d):
        """The angle between the triangles (a, b, c) and (a, c, d) (radians)"""
        n1 = np.cross(b - a, c - a)
        n2 = np.cross(c - a, d - a)
        l1, l2 = np.linalg.norm(n1), np.linalg.norm(n2)
        if l1 < 1e-9 or l2 < 1e-9:
            return 0.0
        return float(np.arccos(np.clip(np.dot(n1, n2) / (l1 * l2), -1, 1)))

    def folded(self, c, limit=math.radians(8)):
        return min(self.fold_angle(c[0], c[1], c[2], c[3]), self.fold_angle(c[1], c[2], c[3], c[0])) > limit

    def flat_quads(self, corners, material, colors=None, normal=None, most=8):
        """A quad given in parts along its edges 0-1 and 3-2 (its texture or its colors cut the same way: a texture whose
        quad is cut needs its parts, see Texture.crop()) where it is folded: 1, 2, 4... parts up to most, the first count
        whose parts are all flat (a T-junction on the edges 0-3 and 1-2 only if the neighbors are cut differently: cut
        the quads that share these edges the same way)
        @return The number of parts"""
        c = [np.asarray(p, float) for p in corners]
        parts = 1
        while True:
            pts = [(c[0] + (c[1] - c[0]) * k / parts, c[3] + (c[2] - c[3]) * k / parts) for k in range(parts + 1)]
            quads = [[pts[k][0], pts[k + 1][0], pts[k + 1][1], pts[k][1]] for k in range(parts)]
            if parts >= most or not any(self.folded(q) for q in quads):
                break
            parts *= 2
        for q in quads:
            self.quad(q, material, colors=colors, normal=normal)
        return parts

    def triangle(self, pts, material, colors, n):
        """A triangle as a quad (A, B, C, C): its shortest edge first (A-B: the VDP1 draws it in fewer lines), the
        winding kept"""
        e = [np.linalg.norm(pts[(k + 1) % 3] - pts[k]) for k in range(3)]
        k = int(np.argmin(e))
        order = [k, (k + 1) % 3, (k + 2) % 3]
        idx = [self.point(pts[j]) for j in order]
        if len(set(idx)) < 3:
            return
        self.quads.append((idx + [idx[2]], material, [colors[j] for j in order] + [colors[order[2]]], n))

    def merge(self, other):
        for idx, m, col, n in other.quads:
            self.quad([other.points[i] for i in idx], m, col, n)

    def seen_from(self, eyes, margin=0.):
        """A mesh with the quads whose front is seen from one of these places at least (meters, n x 3): the places where the camera of the
        game can be (the road near a piece of a track, behind a car). The others cost their points and their test at each frame for
        nothing. margin: meters, the quads seen from this far behind their plane are kept too"""
        out = Mesh(self.ground, self.near)
        out.closest, out.seen_around = self.closest, self.seen_around
        eyes = np.asarray(eyes, float)
        for idx, m, col, n in self.quads:
            corners = [self.points[i] for i in idx]
            if any(((eyes - c) @ n).max() > -margin for c in corners):
                out.quad(corners, m, col, n)
        return out

    def bounds(self):
        p = np.array([saturn(q) for q in self.points])
        lo, hi = p.min(0), p.max(0)
        c = (lo + hi) / 2
        r = np.sqrt(((p - c) ** 2).sum(1).max())
        return c, r

    def sort_scene(self, elevations=jo_model.SORT_CHECK_ELEVATIONS, azimuths=jo_model.SORT_CHECK_AZIMUTHS, size=None,
                   holes=True, vdp1=True):
        """The views of the model all around it as the VDP1 draws them and with a z-buffer (jo_model.SortScene: the
        polygons drawn over nearer ones, the holes), in the order of the polygons of the file (after check_winding())"""
        center, radius = self.bounds()
        return jo_model.SortScene([saturn(p) for p in self.points], [q[0] for q in self.quads],
                                  [q[1].flags for q in self.quads], center, radius, elevations, azimuths, size, holes, vdp1)

    def choose_sorts(self):
        """The sort of each polygon chosen by the views all around the model, as the converter does (jo_model.auto_sort()): for a small
        object. The sorts already set by its materials are kept. A material used with several sorts becomes as many materials. Returns
        the pixels drawn wrong before and after (None: too many polygons)"""
        check_winding(self)
        center, radius = self.bounds()
        flags = [q[1].flags for q in self.quads]
        fixed = [bool(f & jo_model.SORT_MAT_SORT) for f in flags]
        sorts, pixels = jo_model.auto_sort([saturn(p) for p in self.points], [q[0] for q in self.quads], flags, fixed, center, radius)
        made = {}
        for k, (idx, material, colors, normal) in enumerate(self.quads):
            if sorts[k] == material.flags & jo_model.SORT_MAT_SORT:
                continue
            key = (id(material), sorts[k])
            if key not in made:
                made[key] = copy.copy(material)
                made[key].name = '%s%s' % (material.name, {SORT_MIN: '_n', SORT_MAX: '_f'}.get(sorts[k], '_c'))
                made[key].flags = (material.flags & ~jo_model.SORT_MAT_SORT) | sorts[k]
            self.quads[k] = (idx, made[key], colors, normal)
        return pixels

    def check_game_views(self, cameras, size=None, max_part=GAME_VIEW_MAX_PART, image=None, max_holes=GAME_VIEW_MAX_HOLES):
        """The model seen from the cameras of the game ([(eye, target)] in meters, world), drawn like the VDP1 (the
        painter's sort with the sort of each material) and with a z-buffer: raises ValueError when a view has more than
        max_part of its pixels drawn wrong (a polygon over a nearer one), or more than max_holes of its pixels empty where
        their ray meets the ground nearer than GAME_VIEW_HOLE_REACH (a hole: give the cameras of the game all the places the game can put its camera,
        its limits included). Returns the pixels drawn wrong of each view.
        image: a PNG of the worst view written there before the error (the painter's sort | the z-buffer | the pixels
        drawn wrong in magenta), in the colors of the materials"""
        # (the corners in the order of the file: the faces turned away are not drawn)
        check_winding(self)
        center, radius = self.bounds()
        flags = [q[1].flags for q in self.quads]
        scene = jo_model.SortScene([saturn(p) for p in self.points], [q[0] for q in self.quads], flags, center, radius,
                                   size=size, vdp1=True, cameras=[(saturn(e), saturn(t)) for e, t in cameras])
        sorts = [f & jo_model.SORT_MAT_SORT for f in flags]
        self.seen_around = False
        w, h = scene.size
        holes = []
        masks = []
        yy, xx = scene.grid
        for (eye, target), view in zip(cameras, scene.views):
            masks.append((view[3] < 0) & (game_view_rays_down(saturn(eye), saturn(target), xx, yy, w, h, scene.focal)).reshape(-1))
            holes.append(int(masks[-1].sum()))
        worst = int(np.argmax(holes))
        if holes[worst] > w * h * max_holes:
            if image:
                view = scene.views[worst]
                self.save_view(scene, view, view[3], masks[worst], image)
            raise ValueError('%d views of the game of %d with holes (the worst: camera %d at %s, %d pixels): the ground '
                             'must go farther than the places of the camera, the camera never behind a wall' %
                             (sum(1 for n in holes if n > w * h * max_holes), len(scene.views), worst,
                              tuple(round(float(v), 1) for v in cameras[worst][0]), holes[worst]))
        counts = []
        worst = None
        for k, view in enumerate(scene.views):
            seen = int((view[3] >= 0).sum())
            wrong = scene.wrong(view, scene.draw(view, sorts))
            n = int(wrong.sum())
            counts.append(n)
            if seen and n > seen * max_part and (worst is None or n > counts[worst]):
                worst = k
        if worst is not None:
            failed = sum(1 for k, v in enumerate(scene.views) if counts[k] > int((v[3] >= 0).sum()) * max_part)
            pairs = {}
            view = scene.views[worst]
            painter = scene.draw(view, sorts)
            bad = scene.wrong(view, painter)
            for a, b in zip(painter[bad], view[3][bad]):
                pairs[(int(a), int(b))] = pairs.get((int(a), int(b)), 0) + 1
            (a, b), n = max(pairs.items(), key=lambda p: p[1])
            if image:
                self.save_view(scene, view, painter, bad, image)
            raise ValueError('%d views of the game of %d with polygons drawn over nearer ones (the worst: camera %d, %d '
                             'pixels; the most: quad %d, material %s, over quad %d, material %s): sort the ground on its '
                             'farthest point (SORT_MAX), cut the big quads near smaller faces, nothing hidden under a '
                             'volume' % (failed, len(scene.views), worst, counts[worst], a, self.quads[a][1].name, b,
                                         self.quads[b][1].name))
        return counts

    def save_view(self, scene, view, painter, bad, path):
        """A PNG of a view of SortScene: the painter's sort, the z-buffer, the pixels drawn wrong (magenta)"""
        from PIL import Image
        w, h = scene.size
        colors = np.array([q[1].texture.preview().reshape(-1, 3).mean(0) if q[1].texture is not None else q[1].color
                           for q in self.quads] + [(0, 0, 0)], dtype=np.uint8)
        shade = np.array([0.75 + 0.25 * ((k * 7) % 5) / 4 for k in range(len(self.quads))] + [1.0])
        def picture(ids):
            return (colors[ids] * shade[ids][:, None]).astype(np.uint8).reshape(h, w, 3)
        wrong = picture(painter)
        wrong[bad.reshape(h, w)] = (255, 0, 255)
        Image.fromarray(np.concatenate([picture(painter), picture(view[3]), wrong], 1)).resize((w * 6, h * 2),
                                                                                              Image.NEAREST).save(path)




def count_commands(items, cameras, choose=None, size=GAME_SCREEN, focal=GAME_FOCAL):
    """The VDP1 commands of the views of the game: [(commands, tiny)] for each camera ([(eye, target)] in meters, world).
    A command for each quad in front of the camera, facing it (or seen from both sides) and on the screen, hidden or
    not (the VDP1 draws it anyway); tiny: less than TINY_PIXELS on the screen. items: the meshes drawn, or any objects
    with choose(eye, item) giving the mesh of an item drawn from a camera (a version near or far, None: not drawn)"""
    w, h = size
    cache = {}

    def arrays(mesh):
        if id(mesh) not in cache:
            # (the corners in the order of the file: the faces turned away are not drawn)
            check_winding(mesh)
            pts = np.array([saturn(p) for p in mesh.points], float)
            quads = np.array([list(q[0]) for q in mesh.quads], int).reshape(-1, 4)
            dual = np.array([bool(q[1].flags & jo_model.MAT_DUAL_PLANE) for q in mesh.quads], bool)
            cache[id(mesh)] = (mesh, pts, quads, dual)
        return cache[id(mesh)][1:]
    out = []
    for eye, target in cameras:
        e = np.array(saturn(eye), float)
        fwd = np.array(saturn(target), float) - e
        fwd /= np.linalg.norm(fwd)
        right = np.cross(fwd, np.array([0.0, -1.0, 0.0]))
        right /= np.linalg.norm(right)
        down = np.cross(fwd, right)
        commands = tiny = 0
        for item in items:
            mesh = choose(eye, item) if choose is not None else item
            if mesh is None or not mesh.quads:
                continue
            pts, quads, dual = arrays(mesh)
            v = pts - e
            vx, vy, vz = (v @ right)[quads], (v @ down)[quads], (v @ fwd)[quads]
            ahead = vz.max(1) > GAME_NEAR
            cut = ahead & (vz.min(1) <= GAME_NEAR)
            z = np.where(vz > GAME_NEAR, vz, GAME_NEAR)
            xs = w / 2 + focal * vx / z
            ys = h / 2 + focal * vy / z
            seen = ahead & (xs.max(1) >= 0) & (xs.min(1) < w) & (ys.max(1) >= 0) & (ys.min(1) < h)
            # (the 2 triangles 0 1 2 and 0 2 3: a quad faces the camera when one of them is clockwise, Y down)
            t1 = (xs[:, 1] - xs[:, 0]) * (ys[:, 2] - ys[:, 0]) - (ys[:, 1] - ys[:, 0]) * (xs[:, 2] - xs[:, 0])
            t2 = (xs[:, 2] - xs[:, 0]) * (ys[:, 3] - ys[:, 0]) - (ys[:, 2] - ys[:, 0]) * (xs[:, 3] - xs[:, 0])
            drawn = seen & (cut | dual | (t1 > 0) | (t2 > 0))
            area = np.abs(t1 + t2) / 2
            commands += int(drawn.sum())
            tiny += int((drawn & ~cut & (area < TINY_PIXELS)).sum())
        out.append((commands, tiny))
    return out


def check_light_spacing(mesh, names, spacing):
    """Raises ValueError when a quad of the materials names has a side longer than spacing (meters): the surfaces lit by
    a light that moves (the point lights of the engine, jo/light.h: the headlights of a car, a torch). Their light is in
    the corners of the polygons, linear between them: corners far apart show the light in bands with straight edges.
    About half the radius of the light at most"""
    for k, (idx, m, _, _) in enumerate(mesh.quads):
        if m.name not in names:
            continue
        p = [np.array(mesh.points[i], float) for i in idx]
        longest = max(np.linalg.norm(p[j] - p[(j + 1) % 4]) for j in range(4))
        if longest > spacing:
            raise ValueError('quad %d, material %s: a side of %.1f m, lit by a moving light (%.1f m at most): its light in '
                             'bands; cut it in parts (its corners are where the light is computed)' % (k, m.name, longest,
                                                                                                   spacing))


def check_commands(counts, most, tiny_most, what):
    """Raises ValueError when a view of count_commands() has more than most commands, or more than tiny_most tiny ones
    (a model drawn with all its details far away: a far version with fewer, bigger polygons, sections, draw distances)"""
    worst = max(range(len(counts)), key=lambda k: counts[k][0])
    if counts[worst][0] > most:
        raise ValueError('%s: %d VDP1 commands in the view %d of the game (%d at most): sections, a far version, draw '
                         'distances' % (what, counts[worst][0], worst, most))
    worst = max(range(len(counts)), key=lambda k: counts[k][1])
    if counts[worst][1] > tiny_most:
        raise ValueError('%s: %d of the %d VDP1 commands of the view %d of the game are tiny (less than %g pixels; %d at '
                         'most): far away, a far version with fewer, bigger polygons' %
                         (what, counts[worst][1], counts[worst][0], worst, TINY_PIXELS, tiny_most))


def _clip_convex(subject, clip):
    """The part of a convex polygon inside another one (2D, both counterclockwise)"""
    out = subject
    for k in range(len(clip)):
        a, b = clip[k], clip[(k + 1) % len(clip)]
        inp, out = out, []
        if not inp:
            break
        for j in range(len(inp)):
            p, q = inp[j], inp[(j + 1) % len(inp)]
            sp = (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
            sq = (b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0])
            if sp >= 0:
                out.append(p)
            if (sp >= 0) != (sq >= 0):
                t = sp / (sp - sq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out


def _area2d(poly):
    return 0.5 * sum(poly[k][0] * poly[(k + 1) % len(poly)][1] - poly[(k + 1) % len(poly)][0] * poly[k][1]
                     for k in range(len(poly)))


def _triangles2d(pts):
    """The 2 triangles of a quad (or 1 of a triangle), counterclockwise, without the flat ones"""
    out = []
    for t in ((0, 1, 2), (0, 2, 3)):
        tri = [pts[k] for k in t]
        a = _area2d(tri)
        if abs(a) < 1e-9:
            continue
        out.append(tri if a > 0 else tri[::-1])
    return out


def drawn_together(mesh, a, b):
    """True when the game draws the quads a and b at the same time (see Mesh.drawn_together)"""
    sets = getattr(mesh, 'drawn_together', None)
    if sets is None:
        return True
    return any(any(f <= a < f + n for f, n in ranges) and any(f <= b < f + n for f, n in ranges) for ranges in sets)


def _decal(mesh, a, b):
    """True when the quad a is a decal on the quad b: sorted on its nearest corner (SORT_MIN), all its corners in front of
    b by DECAL_GAP at least (the sort draws it after b, see Material)"""
    idx, m, _, _ = mesh.quads[a]
    if not m.flags & SORT_MIN:
        return False
    ib, _, _, nb = mesh.quads[b]
    origin = np.mean([mesh.points[i] for i in ib], 0)
    return min(float(np.dot(mesh.points[i] - origin, nb)) for i in idx) >= DECAL_GAP


# A point of a quad on an edge of another quad, between its ends (meters): a T-junction
T_JUNCTION_DISTANCE = 0.002
# False: write() warns about the T-junctions of a mesh and writes it (an old generator, until its meshes are cut again)
T_JUNCTIONS_FATAL = True


def check_t_junctions(mesh):
    """The T-junctions of a mesh: a corner of a quad lying on an edge of another quad, between the 2 ends of the edge.
    The VDP1 draws the edge in a straight line of pixels and the 2 smaller edges along it in their own lines: thin cracks
    along the edge, the background seen through them (a quad cut in parts must have its neighbors cut the same way)
    @return [(point index, quad index, edge)]"""
    pts = np.array(mesh.points, float)
    if len(pts) == 0:
        return []
    found = []
    for k, (idx, m, col, n) in enumerate(mesh.quads):
        corners = list(dict.fromkeys(idx))
        if len(corners) < 3:
            continue
        for e in range(len(corners)):
            a, b = corners[e], corners[(e + 1) % len(corners)]
            pa, pb = pts[a], pts[b]
            d = pb - pa
            length2 = float(np.dot(d, d))
            if length2 < 1e-12:
                continue
            t = (pts - pa) @ d / length2
            closest = pa + np.outer(t, d)
            dist = np.linalg.norm(pts - closest, axis=1)
            margin = T_JUNCTION_DISTANCE / math.sqrt(length2)
            on = np.where((dist < T_JUNCTION_DISTANCE) & (t > margin) & (t < 1 - margin))[0]
            for i in on:
                found.append((int(i), k, e))
    return found


def _same_look(mesh, a, b):
    """2 polygons of the same plain color (a mask, a silhouette): their order is not seen"""
    (_, ma, ca, _), (_, mb, cb, _) = mesh.quads[a], mesh.quads[b]
    return (ma.texture is None and mb.texture is None and tuple(ma.color) == tuple(mb.color) and
            getattr(ma, 'palette', None) == getattr(mb, 'palette', None) and len({tuple(x) for x in list(ca) + list(cb)}) == 1)


def check_sort(mesh):
    """The painter's sort of an object, seen from all around it as the VDP1 draws it: one depth per polygon, no z-buffer. A long face sorted
    on its center covers what stands in front of one of its ends. Each set of Mesh.drawn_together by itself. Returns the worst view (None:
    no fault): (part of its pixels drawn wrong, elevation, azimuth, [(polygon drawn, polygon that it hides, pixels)] the worst first).
    The backs of the faces are not drawn and not checked here: a face without thickness is not a fault of the sort"""
    points = [saturn(p) for p in mesh.points]
    center, radius = mesh.bounds()
    worst = None
    for ranges in mesh.drawn_together or [[(0, len(mesh.quads))]]:
        ids = [k for first, count in ranges for k in range(first, first + count)]
        flags = [mesh.quads[k][1].flags for k in ids]
        sorts = [f & jo_model.SORT_MAT_SORT for f in flags]
        scene = jo_model.SortScene(points, [mesh.quads[k][0] for k in ids], flags, center, radius, size=jo_model.AUTO_SORT_SIZE)
        for view in scene.views:
            painter = scene.draw(view, sorts)
            wrong = scene.wrong(view, painter)
            count, seen = int(wrong.sum()), int((view[3] >= 0).sum())
            if count < SORT_MIN_PIXELS or count <= seen * SORT_MAX_PART or (worst is not None and count / seen <= worst[0]):
                continue
            pairs = {}
            for a, b in zip(painter[wrong], view[3][wrong]):
                pairs[(a, b)] = pairs.get((a, b), 0) + 1
            pairs = [(ids[a], ids[b], n) for (a, b), n in sorted(pairs.items(), key=lambda x: -x[1]) if a < 0 or not _same_look(mesh, ids[a], ids[b])]
            count = sum(n for _, _, n in pairs)
            if count < SORT_MIN_PIXELS or count <= seen * SORT_MAX_PART or (worst is not None and count / seen <= worst[0]):
                continue
            worst = (count / seen, view[0], view[1], pairs)
    return worst


def check_overlap(mesh):
    """The pairs of quads in the same plane facing the same way that overlap (a polygon on another one, a folded band of
    ground): [(quad, quad, common area in square meters)]. Two faces back to back (the 2 sides of a thin wall) are not
    an overlap: one of them is always turned away; nor a decal (_decal()), nor 2 quads never drawn together
    (Mesh.drawn_together)"""
    boxes = []
    cell = {}
    size = 4.0
    for k, (idx, m, col, n) in enumerate(mesh.quads):
        p = np.array([mesh.points[i] for i in idx])
        lo, hi = p.min(0) - OVERLAP_DISTANCE, p.max(0) + OVERLAP_DISTANCE
        boxes.append((lo, hi))
        for cx in range(int(math.floor(lo[0] / size)), int(math.floor(hi[0] / size)) + 1):
            for cy in range(int(math.floor(lo[1] / size)), int(math.floor(hi[1] / size)) + 1):
                for cz in range(int(math.floor(lo[2] / size)), int(math.floor(hi[2] / size)) + 1):
                    cell.setdefault((cx, cy, cz), []).append(k)
    pairs = set()
    for ks in cell.values():
        for i in range(len(ks)):
            for j in range(i + 1, len(ks)):
                pairs.add((ks[i], ks[j]))
    cos_limit = math.cos(OVERLAP_ANGLE)
    found = []
    for a, b in sorted(pairs):
        (la, ha), (lb, hb) = boxes[a], boxes[b]
        if (la > hb).any() or (lb > ha).any():
            continue
        ia, _, _, na = mesh.quads[a]
        ib, _, _, nb = mesh.quads[b]
        if np.dot(na, nb) < cos_limit or not drawn_together(mesh, a, b) or _decal(mesh, a, b) or _decal(mesh, b, a):
            continue
        common = overlap_area([mesh.points[i] for i in ia], na, [mesh.points[i] for i in ib], nb)
        if common:
            found.append((a, b, common))
    return found


def overlap_area(pa, na, pb, nb):
    """The common area of 2 polygons (4 corners, a triangle with its last corner twice; their normals) in the same plane
    facing the same way (check_overlap()), 0 when they do not overlap"""
    if np.dot(na, nb) < math.cos(OVERLAP_ANGLE):
        return 0.0
    # (the plane of a: through the middle of its corners (the same plane whatever its first corner: a barrier of 24 m a
    # little twisted had a board in front of it or not as its corners turned))
    origin = np.mean(np.asarray(pa, float), 0)
    if max(abs(np.dot(q - origin, na)) for q in pb) > OVERLAP_DISTANCE:
        return 0.0
    u = np.cross(na, [0.0, 0.0, 1.0] if abs(na[2]) < 0.9 else [1.0, 0.0, 0.0])
    u /= np.linalg.norm(u)
    v = np.cross(na, u)
    ta = _triangles2d([(np.dot(q - origin, u), np.dot(q - origin, v)) for q in pa])
    tb = _triangles2d([(np.dot(q - origin, u), np.dot(q - origin, v)) for q in pb])
    common = sum(abs(_area2d(c)) for x in ta for y in tb for c in [_clip_convex(x, y)] if len(c) >= 3)
    smaller = min(sum(abs(_area2d(x)) for x in ta), sum(abs(_area2d(y)) for y in tb))
    return common if smaller > 0 and common > smaller * OVERLAP_PART else 0.0


def _crossing_triangles(points, quads):
    """The triangles of the quads (2 each, a triangle once): [(quad, 3 x 3 points)]"""
    out = []
    for k, idx in enumerate(quads):
        for tri in ((0, 1, 2), (0, 2, 3)):
            ids = [idx[t] for t in tri]
            if len(set(ids)) < 3:
                continue
            t = np.array([points[i] for i in ids], float)
            if np.linalg.norm(np.cross(t[1] - t[0], t[2] - t[0])) > 1e-9:
                out.append((k, t))
    return out


def _triangle_cuts(t, n, d):
    """The interval of the triangle t on the line where it crosses a plane (normal n, offset d), along the direction of the
    line (n x the normal of the other plane, see _triangles_cross()): None if it does not go CROSSING_DEPTH through the
    plane on both sides"""
    s = t @ n - d
    if s.max() <= CROSSING_DEPTH or s.min() >= -CROSSING_DEPTH:
        return None
    pts = []
    for i in range(3):
        j = (i + 1) % 3
        if (s[i] > 0) != (s[j] > 0):
            pts.append(t[i] + (t[j] - t[i]) * (s[i] / (s[i] - s[j])))
    return pts if len(pts) == 2 else None


def _over(t, other, n):
    """The part of the triangle t over the triangle other (inside the prism of other along its normal n): its corners"""
    poly = list(t)
    for i in range(3):
        e0, e1, e2 = other[i], other[(i + 1) % 3], other[(i + 2) % 3]
        m = np.cross(n, e1 - e0)
        if np.dot(m, e2 - e0) < 0:
            m = -m
        out = []
        for k in range(len(poly)):
            p, q = poly[k], poly[(k + 1) % len(poly)]
            dp, dq = float(np.dot(m, p - e0)), float(np.dot(m, q - e0))
            if dp >= 0:
                out.append(p)
            if (dp >= 0) != (dq >= 0):
                out.append(p + (q - p) * (dp / (dp - dq)))
        poly = out
        if not poly:
            break
    return poly


def _goes_through(t, other, n):
    """The triangle t goes CROSSING_DEPTH through the plane of the triangle other (normal n) on both sides, where it is
    over it (a foot standing on the ground, a little in it, is not through it: the rest of the face is far over it)"""
    part = _over(t, other, n)
    if not part:
        return False
    s = np.array([float(np.dot(p - other[0], n)) for p in part])
    return s.max() > CROSSING_DEPTH and s.min() < -CROSSING_DEPTH


def _triangles_cross(a, b):
    """The 2 triangles go through each other (see CROSSING_DEPTH)"""
    na = np.cross(a[1] - a[0], a[2] - a[0])
    nb = np.cross(b[1] - b[0], b[2] - b[0])
    la, lb = np.linalg.norm(na), np.linalg.norm(nb)
    if la < 1e-12 or lb < 1e-12:
        return False
    na = na / la
    nb = nb / lb
    line = np.cross(na, nb)
    if np.linalg.norm(line) < 1e-6:
        return False
    sb = _triangle_cuts(b, na, float(np.dot(na, a[0])))
    sa = _triangle_cuts(a, nb, float(np.dot(nb, b[0])))
    if sa is None or sb is None:
        return False
    line /= np.linalg.norm(line)
    ia = sorted(float(np.dot(p, line)) for p in sa)
    ib = sorted(float(np.dot(p, line)) for p in sb)
    if min(ia[1], ib[1]) - max(ia[0], ib[0]) <= CROSSING_DEPTH:
        return False
    return _goes_through(a, b, nb) and _goes_through(b, a, na)


def check_crossing(mesh, other=None, cell_size=4.0):
    """The polygons that go through each other (no z-buffer on the Saturn: the order of the painter between them changes
    with the camera, the part of one inside the other is seen, then hidden: a foot of a tree in the verge in front of it,
    a box in another one). Each object stands on, leans on or touches the others; it never goes into them. other: a
    second mesh (the scenery against the ground of a track: the pairs of one in each mesh only).
    Returns [(quad of mesh, quad of mesh or other, point)] (the point: the middle of their crossing, meters)"""
    groups = [(0, mesh)] + ([(1, other)] if other is not None else [])
    tris = []
    for g, m in groups:
        tris += [(g, k, t) for k, t in _crossing_triangles(m.points, [q[0] for q in m.quads])]
    cells = {}
    boxes = []
    for n, (g, k, t) in enumerate(tris):
        lo, hi = t.min(0) - CROSSING_DEPTH, t.max(0) + CROSSING_DEPTH
        boxes.append((lo, hi))
        for cx in range(int(math.floor(lo[0] / cell_size)), int(math.floor(hi[0] / cell_size)) + 1):
            for cy in range(int(math.floor(lo[1] / cell_size)), int(math.floor(hi[1] / cell_size)) + 1):
                for cz in range(int(math.floor(lo[2] / cell_size)), int(math.floor(hi[2] / cell_size)) + 1):
                    cells.setdefault((cx, cy, cz), []).append(n)
    seen = set()
    found = {}
    for ns in cells.values():
        for i in range(len(ns)):
            for j in range(i + 1, len(ns)):
                a, b = ns[i], ns[j]
                ga, ka, ta = tris[a]
                gb, kb, tb = tris[b]
                if (other is not None and ga == gb) or (ga == gb and ka == kb) or (a, b) in seen:
                    continue
                seen.add((a, b))
                (la, ha), (lb, hb) = boxes[a], boxes[b]
                if (la > hb).any() or (lb > ha).any():
                    continue
                key = (ka, kb) if ga == 0 else (kb, ka)
                if key in found:
                    continue
                if _triangles_cross(ta, tb):
                    found[key] = (ta.mean(0) + tb.mean(0)) / 2
    return [(ka, kb, p) for (ka, kb), p in sorted(found.items()) if other is not None or drawn_together(mesh, ka, kb)]


# The foot of a face cut along the ground drawn (trim_to_ground()): the ground sampled along it every so many meters (and
# at each edge of the ground it crosses), the foot this much over it, moving by TRIM_TOLERANCE at most between the points
# kept; a face standing up: the h of its normal at most (by its corners)
TRIM_STEP = 0.25
TRIM_CLEARANCE = 0.03
TRIM_TOLERANCE = 0.02
TRIM_VERTICAL = 0.1
# A textured face cut along the ground: one quad with a straight foot over the ground (the whole texture on each quad);
# in parts where its foot would be more than TRIM_GAP over the ground (a hole under it), each part TRIM_PART_MIN wide at
# least (meters)
TRIM_GAP = 0.15
TRIM_PART_MIN = 0.5
# The ground in front of a face (its side that is seen) this far from it (m); where it is lower than the ground in the
# plane of the face by TRIM_STEP at least (a step: the ground under a house higher than the street), the face goes down to
# it
TRIM_FRONT = 0.1
TRIM_STEP = 0.25
# (capped: the ground this near under the top of a face is the ground it hangs from, not cut along; the ground over its
# top by FACE_TOP to FACE_BURIED covers it: the face removed there; higher, another level (a road over it))
FACE_TOP = 0.02
FACE_BURIED = 2.0


class GroundHeights:
    """The ground as the VDP1 draws it, its exact height at any point: the highest of the 2 ways to cut each quad in 2
    triangles (a quad not flat is drawn between them), the highest quad where several are over each other. The objects
    that stand on it are cut or put on this ground, not on the height field it was made from: a foot under the ground
    drawn goes through the polygons in front of it (see check_crossing()). A subclass picks the polygons drawn with a
    given object (_select())"""
    CELL = 4.0

    def __init__(self, polys=()):
        self.tris = []
        self.cells = {}
        for q in polys:
            self.add(q)

    def add(self, q):
        """Adds the quad (or triangle) q; returns the count of triangles added"""
        added = 0
        for tri in ((0, 1, 2), (0, 2, 3), (0, 1, 3), (1, 2, 3)):
            if max(tri) >= len(q):
                continue
            a, b, c = (np.asarray(q[k], float) for k in tri)
            den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2])
            if abs(den) < 1e-9:
                continue
            k = len(self.tris)
            self.tris.append((a, b, c, den))
            added += 1
            for cx in range(int(min(a[0], b[0], c[0]) // self.CELL), int(max(a[0], b[0], c[0]) // self.CELL) + 1):
                for cz in range(int(min(a[2], b[2], c[2]) // self.CELL), int(max(a[2], b[2], c[2]) // self.CELL) + 1):
                    self.cells.setdefault((cx, cz), []).append(k)
        return added

    def _arrays(self):
        if getattr(self, '_np', None) is None or len(self._np[0]) != len(self.tris):
            self._np = tuple(np.array([t[k] for t in self.tris]) for k in range(4))
        return self._np

    def _select(self, ks, ctx):
        """The triangles ks drawn with the object of the context ctx (all by default)"""
        return np.ones(len(ks), bool)

    def heights(self, xs, zs, lowest=False, below=None, ctx=None, above=None):
        """The heights at many points: an array, nan where no ground is drawn (lowest: the lowest polygon there; below:
        the polygons under these heights only, FACE_TOP lower at least; above: over these heights only, FACE_TOP higher at
        least)"""
        xs = np.asarray(xs, float).ravel()
        zs = np.asarray(zs, float).ravel()
        out = np.full(len(xs), np.nan)
        if not len(xs) or not self.tris:
            return out
        a, b, c, den = self._arrays()
        keys = np.stack([np.floor(xs / self.CELL).astype(np.int64), np.floor(zs / self.CELL).astype(np.int64)], 1)
        uniq, inv = np.unique(keys, axis=0, return_inverse=True)
        pi, ti = [], []
        for u, key in enumerate(map(tuple, uniq)):
            tris = self.cells.get(key)
            if not tris:
                continue
            pts = np.nonzero(inv.ravel() == u)[0]
            pi.append(np.repeat(pts, len(tris)))
            ti.append(np.tile(np.asarray(tris), len(pts)))
        if not pi:
            return out
        pi = np.concatenate(pi)
        ti = np.concatenate(ti)
        keep = self._select(ti, ctx)
        pi, ti = pi[keep], ti[keep]
        x, z = xs[pi], zs[pi]
        A, B, C, D = a[ti], b[ti], c[ti], den[ti]
        w0 = ((B[:, 2] - C[:, 2]) * (x - C[:, 0]) + (C[:, 0] - B[:, 0]) * (z - C[:, 2])) / D
        w1 = ((C[:, 2] - A[:, 2]) * (x - C[:, 0]) + (A[:, 0] - C[:, 0]) * (z - C[:, 2])) / D
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        y = w0 * A[:, 1] + w1 * B[:, 1] + w2 * C[:, 1]
        if below is not None:
            inside &= y <= np.asarray(below, float).ravel()[pi] - FACE_TOP
        if above is not None:
            inside &= y >= np.asarray(above, float).ravel()[pi] + FACE_TOP
        if lowest:
            best = np.full(len(xs), np.inf)
            np.minimum.at(best, pi[inside], y[inside])
        else:
            best = np.full(len(xs), -np.inf)
            np.maximum.at(best, pi[inside], y[inside])
        found = np.isfinite(best)
        out[found] = best[found]
        return out

    def height(self, x, z, ctx=None):
        """The height of the ground drawn at (x, z), None where none"""
        y = self.heights([x], [z], ctx=ctx)[0]
        return None if np.isnan(y) else float(y)

    def breaks(self, a, b, ctx=None):
        """The parts (0 to 1) of the segment a - b (in plan) where it crosses an edge of the ground: between them the
        ground drawn is the highest of planes, under the line between its heights at both ends (the foot of a face cut
        there never goes into it)"""
        if not self.tris:
            return np.zeros(0)
        A, B, C, D = self._arrays()
        lo = np.minimum(a, b)
        hi = np.maximum(a, b)
        ks = set()
        for cx in range(int(lo[0] // self.CELL), int(hi[0] // self.CELL) + 1):
            for cz in range(int(lo[2] // self.CELL), int(hi[2] // self.CELL) + 1):
                ks.update(self.cells.get((cx, cz), ()))
        if not ks:
            return np.zeros(0)
        ks = np.array(sorted(ks))
        ks = ks[self._select(ks, ctx)]
        d = (b - a)[[0, 2]]
        out = []
        for P, Q in ((A, B), (B, C), (C, A)):
            p, q = P[ks][:, [0, 2]], Q[ks][:, [0, 2]]
            e = q - p
            den = d[0] * e[:, 1] - d[1] * e[:, 0]
            ok = np.abs(den) > 1e-12
            w = p - a[[0, 2]]
            t = np.where(ok, (w[:, 0] * e[:, 1] - w[:, 1] * e[:, 0]) / np.where(ok, den, 1.0), -1.0)
            u = np.where(ok, (w[:, 0] * d[1] - w[:, 1] * d[0]) / np.where(ok, den, 1.0), -1.0)
            hit = ok & (t > 0) & (t < 1) & (u >= 0) & (u <= 1)
            out.append(t[hit])
        return np.unique(np.concatenate(out))


def _simplified(x, y, tol):
    """The indexes of the points of the polyline (x, y) kept so that it moves by tol at most (Douglas-Peucker)"""
    keep = {0, len(x) - 1}
    stack = [(0, len(x) - 1)]
    while stack:
        i, j = stack.pop()
        if j <= i + 1:
            continue
        t = (x[i + 1:j] - x[i]) / max(x[j] - x[i], 1e-9)
        d = np.abs(y[i + 1:j] - (y[i] + (y[j] - y[i]) * t))
        k = int(np.argmax(d))
        if d[k] > tol:
            keep.add(i + 1 + k)
            stack += [(i, i + 1 + k), (i + 1 + k, j)]
    return sorted(keep)


def _trim_ground(view, xs, zs, top, capped):
    """The foot of a face cut along the ground (trim_to_ground()) at the points (xs, zs) of its foot, its top there: the
    ground plus TRIM_CLEARANCE, nan where none; capped: the ground under the top (the top where the ground covers it)"""
    if not capped:
        return view.heights(xs, zs) + TRIM_CLEARANCE
    g = view.heights(xs, zs, below=top) + TRIM_CLEARANCE
    buried = view.heights(xs, zs, below=top + FACE_BURIED, above=top)
    return np.where(np.isnan(buried), g, top + TRIM_TOLERANCE)


def _face_span(P, f):
    """The bottom and the top of the face standing up P (its corners, in order) over the parts f (0 to 1) of its line in
    plan (from its first corner to its farthest one): 2 arrays"""
    plan = [p[[0, 2]] for p in P]
    a = plan[0]
    d = plan[int(np.argmax([np.linalg.norm(q - a) for q in plan]))] - a
    s = [float(np.dot(q - a, d) / np.dot(d, d)) for q in plan]
    bot = np.full(len(f), np.inf)
    top = np.full(len(f), -np.inf)
    for k in range(len(P)):
        j = (k + 1) % len(P)
        s0, s1, y0, y1 = s[k], s[j], P[k][1], P[j][1]
        lo, hi = min(s0, s1), max(s0, s1)
        on = (f >= lo - 1e-9) & (f <= hi + 1e-9)
        if hi - lo < 1e-9:
            ys = np.where(on, min(y0, y1), np.inf), np.where(on, max(y0, y1), -np.inf)
        else:
            y = y0 + (y1 - y0) * (f - s0) / (s1 - s0)
            ys = np.where(on, y, np.inf), np.where(on, y, -np.inf)
        bot = np.minimum(bot, ys[0])
        top = np.maximum(top, ys[1])
    return bot, top


def _front_ground(view, xs, zs, top, capped, nrm, mat):
    """The ground a face is cut along (_trim_ground()) at the points (xs, zs) of its foot: where the ground in front of it
    (on its side that is seen, both sides of a face of 2 sides) is lower by TRIM_STEP at least, that one (a step of the
    ground at the face: cut at the higher ground, the step under it was a hole); nan where none is drawn in front; not
    for a face of the ground (capped)"""
    g = _trim_ground(view, xs, zs, top, capped)
    n = np.asarray(nrm, float)[[0, 2]]
    length = float(np.linalg.norm(n))
    # (capped: a face of the ground itself (the skirt of a side, a wall along a ramp): the ground beside it goes on under
    # it, cut at the ground in its plane)
    if capped or length < 1e-9:
        return g
    n /= length
    for side in ((1.0, -1.0) if mat.flags & DUAL_PLANE else (1.0,)):
        near, far = [_trim_ground(view, xs + n[0] * side * k * TRIM_FRONT, zs + n[1] * side * k * TRIM_FRONT, top, capped)
                     for k in (1, 2)]
        # (the ground in front, followed to the plane of the face: a slope in front that goes up to the face, the face
        # down to it, not into it)
        front = np.where(np.isnan(far), near, np.minimum(2 * near - far, g))
        g = np.where(np.isnan(near) | (front < g - TRIM_STEP), front, g)
    return g


def _face_params(P, a, b):
    """The place of the corners P of a face standing up along its line in plan from a to b (0 to 1)"""
    d = (b - a)[[0, 2]]
    return [float(np.dot((q - a)[[0, 2]], d) / np.dot(d, d)) for q in P]


def _face_color(P, cols, s, f, y):
    """The gouraud color of a face standing up (corners P, colors cols, their places s along its line) at the place f
    and the height y: between its corners at each end, then between its ends"""
    ends = []
    for e in (0.0, 1.0):
        near = sorted(range(len(P)), key=lambda k: abs(s[k] - e))[:2]
        lo, hi = sorted(near, key=lambda k: P[k][1])
        if abs(s[lo] - s[hi]) > 0.5 or abs(P[hi][1] - P[lo][1]) < 1e-9:
            ends.append(np.asarray(cols[near[0]], float))
            continue
        t = min(1.0, max(0.0, (y - P[lo][1]) / (P[hi][1] - P[lo][1])))
        ends.append(np.asarray(cols[lo], float) * (1 - t) + np.asarray(cols[hi], float) * t)
    return tuple(ends[0] * (1 - f) + ends[1] * f)


def _support_line(f, req, slope):
    """The straight line over all the points (f, req) that is the lowest at f = 0.5 (on the upper hull of the points),
    its slope the nearest to slope where several lines touch the hull there: its heights at f = 0 and 1"""
    hull = []
    for x, y in sorted(zip(f, req)):
        while len(hull) >= 2 and (hull[-1][0] - hull[-2][0]) * (y - hull[-2][1]) - \
                (hull[-1][1] - hull[-2][1]) * (x - hull[-2][0]) >= 0:
            hull.pop()
        hull.append((x, y))
    slopes = [(y1 - y0) / (x1 - x0) if x1 > x0 else 0.0 for (x0, y0), (x1, y1) in zip(hull[:-1], hull[1:])]
    for k, (x, y) in enumerate(hull):
        steeper = slopes[k - 1] if k > 0 else np.inf
        flatter = slopes[k] if k < len(slopes) else -np.inf
        if k + 1 < len(hull) and x < 0.5 < hull[k + 1][0]:
            return y - slopes[k] * x, y + slopes[k] * (1 - x)
        if abs(x - 0.5) < 1e-9 or (k == 0 and x >= 0.5) or (k == len(hull) - 1 and x <= 0.5):
            t = min(steeper, max(flatter, slope))
            return y - t * x, y + t * (1 - x)
    y = max(req)
    return y, y


def _ground_parts(out, P, corners, s, a, b, f, bot, new_bot, start, end, length, min_height, face):
    """The parts of the textured face P (trim_to_ground()) from start to end along its line (each (f, true where the
    ground covers its top there)), its foot over new_bot at the points f: one quad, or 2 parts split where its foot goes
    the most over the ground when that is more than TRIM_GAP"""
    (fa, cut_a), (fb, cut_b) = start, end
    ends_bot, ends_top = _face_span(corners, np.array([fa, fb]))
    inside = (f > fa + 1e-9) & (f < fb - 1e-9)
    fs = np.concatenate([[fa], f[inside], [fb]])
    req = np.concatenate([[ends_top[0] - min_height if cut_a else float(np.interp(fa, f, new_bot))], new_bot[inside],
                          [ends_top[1] - min_height if cut_b else float(np.interp(fb, f, new_bot))]])
    u = (fs - fa) / (fb - fa)
    y0, y1 = _support_line(u, req, float(bot[-1] - bot[0]) * (fb - fa))
    gap = y0 + (y1 - y0) * u - req
    if len(fs) > 2 and gap.max() > TRIM_GAP:
        # (split where the foot is the most over the ground; over a bump (the foot the most over it at the ends), where it
        # touches the ground)
        inner = gap[1:-1]
        k = int(np.argmax(inner) if inner.max() >= max(gap[0], gap[-1]) else np.argmin(inner)) + 1
        if min(fs[k] - fa, fb - fs[k]) * length >= TRIM_PART_MIN:
            _ground_parts(out, P, corners, s, a, b, f, bot, new_bot, start, (fs[k], False), length, min_height, face)
            _ground_parts(out, P, corners, s, a, b, f, bot, new_bot, (fs[k], False), end, length, min_height, face)
            return
    # (where the foot line goes over the top of the face, minus min_height: the face ends there)
    d0, d1 = ends_top[0] - min_height - y0, ends_top[1] - min_height - y1
    if d0 < 0 and d1 < 0:
        return
    if d0 < 0 or d1 < 0:
        t = d0 / (d0 - d1)
        y = y0 + (y1 - y0) * t
        if d0 < 0:
            fa, y0 = fa + (fb - fa) * t, y
        else:
            fb, y1 = fa + (fb - fa) * t, y
        if fb - fa < 1e-6:
            return
        ends_bot, ends_top = _face_span(corners, np.array([fa, fb]))
    Q = [q.copy() for q in P]
    for e, fe, y, yb, yt in ((0.0, fa, y0, ends_bot[0], ends_top[0]), (1.0, fb, y1, ends_bot[1], ends_top[1])):
        end_corners = sorted(range(4), key=lambda k: abs(s[k] - e))[:2]
        lo, hi = sorted(end_corners, key=lambda k: P[k][1])
        x, z = a[0] + (b[0] - a[0]) * fe, a[2] + (b[2] - a[2]) * fe
        Q[lo] = np.array([x, min(max(y, yb), yt - min_height), z])
        Q[hi] = np.array([x, yt, z])
    out.quad(Q, *face)


def trim_to_ground(pm, view, capped=False, min_height=0.01, keep=None):
    """Each face standing up of the mesh pm (a quad, a triangle) cut along the ground drawn under it (view:
    heights(xs, zs, below=None, above=None), breaks(a, b) if it has it, like GroundHeights), its parts under the ground
    removed: it went through the ground in front of it (see check_crossing()). capped: the ground under the top of the
    face only (the strip it hangs from left out; the ground just over the top covers the face there, a road far over it
    is left out); the parts lower than min_height removed; keep(material): true for the faces left as they are (the walls of
    a tunnel under the hill over it). Returns the mesh cut (its count of faces cut: cut); its other quads as they were"""
    import copy
    out = copy.copy(pm)
    out.points, out.index, out.quads = [], {}, []
    out.cut = 0
    for idx, mat, cols, nrm in pm.quads:
        P = [np.asarray(pm.points[k], float) for k in idx]
        # (the faces standing up only, by their corners (not by the normal of their light: the skirt of a side of a
        # road is lit as the slope of the side); a roof, a deck stay as they are)
        corners = [P[k] for k in range(4) if idx[k] not in idx[:k]]
        across = np.cross(P[2] - P[0], P[3] - P[1])
        if (len(corners) < 3 or abs(float(across[1])) > TRIM_VERTICAL * float(np.linalg.norm(across)) or
                (keep is not None and keep(mat))):
            out.quad(P, mat, cols, nrm)
            continue
        a = np.array(corners[0])
        far = corners[int(np.argmax([np.hypot(*(q - a)[[0, 2]]) for q in corners]))]
        b = np.array(far)
        length = float(np.hypot(*(b - a)[[0, 2]]))
        if length < TRIM_TOLERANCE:
            out.quad(P, mat, cols, nrm)
            continue
        n = max(2, int(math.ceil(length / TRIM_STEP)) + 1)
        f = np.linspace(0.0, 1.0, n)
        if hasattr(view, 'breaks'):
            f = np.union1d(f, view.breaks(a, b))
        xs, zs = a[0] + (b[0] - a[0]) * f, a[2] + (b[2] - a[2]) * f
        bot, top = _face_span(corners, f)
        g = _front_ground(view, xs, zs, top, capped, nrm, mat)
        # (the ground up to the depth of a crossing over its foot: left as it is, see CROSSING_DEPTH)
        if not np.any(g > bot + TRIM_TOLERANCE + TRIM_CLEARANCE):
            out.quad(P, mat, cols, nrm)
            continue
        new_bot = np.where(np.isnan(g), bot, np.maximum(bot, g + TRIM_TOLERANCE))
        # (where the foot reaches the top of the face: the face ends there, never raised over its top (into the face
        # over it: 2 faces in the same plane, see check_overlap()))
        over = new_bot - top
        cross = [f[k] + (f[k + 1] - f[k]) * over[k] / (over[k] - over[k + 1])
                 for k in range(len(f) - 1) if (over[k] > 0) != (over[k + 1] > 0)]
        if cross:
            f = np.union1d(f, cross)
            xs, zs = a[0] + (b[0] - a[0]) * f, a[2] + (b[2] - a[2]) * f
            bot, top = _face_span(corners, f)
            g = _front_ground(view, xs, zs, top, capped, nrm, mat)
            new_bot = np.where(np.isnan(g), bot, np.maximum(bot, g + TRIM_TOLERANCE))
        new_bot = np.minimum(new_bot, top)
        out.cut += 1
        s = _face_params(P, a, b)
        if mat.texture is not None:
            # (a texture: the face in as few quads as it can (the VDP1 draws the whole texture on each quad: in parts, the
            # texture of a facade was drawn again on each one), each with its foot raised along the straight line over the
            # ground that is the lowest in its middle, a part more where that line goes more than TRIM_GAP over the ground
            # (the sky seen under it); its ends brought in where the ground covers it; all under the ground: removed)
            room = top - new_bot - min_height
            runs, start = [], None
            for k, ok in enumerate(list(room >= 0) + [False]):
                if ok and start is None:
                    start = k
                elif not ok and start is not None:
                    runs.append((start, k - 1))
                    start = None
            for i0, i1 in runs:
                fa = f[i0] if i0 == 0 else f[i0 - 1] + (f[i0] - f[i0 - 1]) * room[i0 - 1] / (room[i0 - 1] - room[i0])
                fb = f[i1] if i1 == len(f) - 1 else f[i1] + (f[i1 + 1] - f[i1]) * room[i1] / (room[i1] - room[i1 + 1])
                if fb - fa > 1e-6:
                    _ground_parts(out, P, corners, s, a, b, f, bot, new_bot, (fa, i0 > 0), (fb, i1 < len(f) - 1), length,
                                  min_height, (mat, cols, nrm))
            continue
        # (the parts between the points where the foot bends more than TRIM_TOLERANCE (raised by it: the straight foot
        # between them never under the ground), a quad each, their gouraud colors those of the face at their corners;
        # the parts under the ground removed; a part ending in a point where the cut meets the top: a triangle)
        ends = {int(np.argmin(np.abs(f - c))) for c in cross}
        kept = sorted(set(_simplified(f * length, new_bot, TRIM_TOLERANCE)) | set(_simplified(f * length, top, 1e-6))
                      | ends)
        upward = np.dot(np.cross(P[2] - P[0], P[3] - P[1]), nrm) > 0
        for k0, k1 in zip(kept[:-1], kept[1:]):
            h0, h1 = top[k0] - new_bot[k0], top[k1] - new_bot[k1]
            if h0 <= min_height and h1 <= min_height:
                continue
            q0 = np.array([xs[k0], new_bot[k0], zs[k0]])
            q1 = np.array([xs[k1], new_bot[k1], zs[k1]])
            t0 = np.array([xs[k0], top[k0], zs[k0]])
            t1 = np.array([xs[k1], top[k1], zs[k1]])
            fs = [f[k0], f[k1], f[k1], f[k0]]
            quad = [t0, t1, q1, q0]
            if (np.dot(np.cross(quad[2] - quad[0], quad[3] - quad[1]), nrm) > 0) != upward:
                quad = [t1, t0, q0, q1]
                fs = [f[k1], f[k0], f[k0], f[k1]]
            colors = [_face_color(P, cols, s, fq, q[1]) for fq, q in zip(fs, quad)] if cols else None
            out.quad(quad, mat, colors, nrm)
    return out


# Lights (emitters()): a face that emits light is a point light (a halo facing the camera) when it is about as wide as
# long, a strip (a neon, a lamp of a tunnel: a card of light in its plane, as long as it) beyond this ratio
LIGHT_STRIP_RATIO = 2.0
# The halo of a light: in front of its face by this much (meters: not in it, not hidden by it), its card larger than the
# face by its bloom on each side (glow_card())
LIGHT_OFFSET = 0.05


def emitters(mesh, names):
    """The lights of a model: one per face of the materials that emit light (names), where the face is and as it is.
    The halos are made from them (never placed by hand: a halo placed by hand was beside its lamp, round on a long neon).
    Returns [dict(center, normal, u, half_u, v, half_v, strip, material)] (meters, world; u the long axis of the face)"""
    out = []
    for idx, m, col, n in mesh.quads:
        if m.name not in names:
            continue
        p = np.array([mesh.points[i] for i in idx], float)
        center = p.mean(0)
        e1 = (p[1] - p[0] + p[2] - p[3]) / 2
        e2 = (p[3] - p[0] + p[2] - p[1]) / 2
        if np.linalg.norm(e2) > np.linalg.norm(e1):
            e1, e2 = e2, e1
        half_u, half_v = np.linalg.norm(e1) / 2, np.linalg.norm(e2) / 2
        normal = np.asarray(n, float) / np.linalg.norm(n)
        out.append(dict(center=center + normal * LIGHT_OFFSET, normal=normal, u=e1 / np.linalg.norm(e1), half_u=half_u,
                        v=e2 / np.linalg.norm(e2), half_v=half_v, strip=half_u > LIGHT_STRIP_RATIO * half_v,
                        material=m.name))
    return out


def glow_texture(name, color, core_u, core_v, size=(64, 32), gain=1.8, bloom=0.35):
    """The light of a strip seen in its plane: its core (core_u x core_v: the part of the card that is the face, 0 to 1)
    and its bloom to the edge of the card, nothing at the edge (a card of glow_card())"""
    w, h = size
    y, x = np.mgrid[0:h, 0:w]
    du = np.maximum(np.abs((x + 0.5) / w * 2 - 1) - core_u, 0) / max(1e-6, 1 - core_u)
    dv = np.maximum(np.abs((y + 0.5) / h * 2 - 1) - core_v, 0) / max(1e-6, 1 - core_v)
    r = np.sqrt(du * du + dv * dv)
    light = (0.5 * np.exp(-(r / 0.25) ** 2) + 0.5 * np.exp(-r / bloom)) * np.clip(1 - r, 0, 1) ** 3
    rgb = np.clip(light[..., None] * np.array(color, float) * gain, 0, 255).astype(np.uint8)
    return Texture(name, rgb, alpha=rgb.max(-1) > 0, colors16=False)


def glow_card(mesh, light, bloom, material):
    """A card of light on a strip light (emitters()): in the plane of the face, in front of it, larger by bloom (meters) on
    each side, its texture along the strip (glow_texture() with the core of light['half_u'] / (half_u + bloom))"""
    c, u, v = light['center'], light['u'] * (light['half_u'] + bloom), light['v'] * (light['half_v'] + bloom)
    mesh.quad([c - u - v, c + u - v, c + u + v, c - u + v], material, normal=light['normal'])


def check_strip(rows, name='strip'):
    """A strip of quads between cross-sections (a road and its sides, a river, a wall): rows[i][k] is the point k of the
    section i (meters, from one edge to the other), the quads between the sections i and i + 1 seen from above. Raises
    ValueError when a quad is folded or turned the other way than the first one (in the inside of a turn its sections
    cross: its polygons overlap, the painter's sort shows one or the other) or when 2 points of a section cross"""
    sign = 0
    bad = []
    for i in range(len(rows) - 1):
        a, b = rows[i], rows[i + 1]
        for k in range(len(a) - 1):
            quad = [(a[k][0], a[k][2]), (a[k + 1][0], a[k + 1][2]), (b[k + 1][0], b[k + 1][2]), (b[k][0], b[k][2])]
            areas = [_area2d([quad[t] for t in tri]) for tri in ((0, 1, 2), (0, 2, 3))]
            for ar in areas:
                if abs(ar) < 1e-6:
                    continue
                if sign == 0:
                    sign = 1 if ar > 0 else -1
                elif ar * sign < 0:
                    bad.append((i, k))
    if bad:
        raise ValueError('%s: %d quads folded or turned over (the first: section %d, band %d): the sections cross there '
                         '(a turn too tight for the width: its radius under the width of the inside, or bound the width of '
                         'the inside of the turns)' % (name, len(bad), bad[0][0], bad[0][1]))


# False: write() warns about the materials drawn in parts whose texture has no tiles and writes the mesh
TILES_FATAL = True


def check_tiles(mesh):
    """The materials drawn in parts near the camera (SUBDIVISION, SUBDIVISION_NEAR) whose texture can't be cut in tiles
    by the engine (jo_model.texture_has_tiles()): drawn whole, their texture stretched next to the camera"""
    rows = []
    for _, m, _, _ in mesh.quads:
        if m in rows or m.texture is None or not (m.flags & (SUBDIVISION | SUBDIVISION_NEAR)):
            continue
        h, w = m.texture.rgb.shape[:2]
        if not jo_model.texture_has_tiles(w, h, jo_model.BITS_16_COLORS if m.texture.colors16 else jo_model.BITS_RGB):
            rows.append(m)
    return rows


def check_hidden(mesh):
    """The faces never seen from outside of the model (jo_model.hidden_faces(): every ray from them stopped by the opaque
    faces of the model, or by its ground: mesh.ground). Returns (inward, hidden): the indexes of the faces turned toward
    the inside of a volume (a wall given in the wrong order: its back outside, a hole), and of all the faces never seen"""
    if not mesh.quads:
        return [], []
    points = [saturn(p) for p in mesh.points]
    quads = [q[0] for q in mesh.quads]
    normals = [(n[0], -n[1], n[2]) for _, _, _, n in mesh.quads]
    opaque = [not m.flags & (HALF_TRANSPARENT | SCREEN_DOORS) and (m.texture is None or bool(m.texture.alpha.all()))
              for _, m, _, _ in mesh.quads]
    both = [bool(m.flags & DUAL_PLANE) for _, m, _, _ in mesh.quads]
    ground = None if mesh.ground is None else -mesh.ground / UNIT
    return jo_model.hidden_faces(points, quads, normals, opaque, both, ground)


def check_volume(mesh, what='model'):
    """A whole object (a building, a car, a prop: not a part of it cut by a chunk) checked by its generator before it is
    added to a model: ValueError if a face is turned toward the inside of its volume (its back outside: a hole, see
    check_hidden()). Give its ground (mesh.ground) if it stands on it without a floor"""
    inward = check_hidden(mesh)[0]
    if inward:
        idx, m, _, n = mesh.quads[inward[0]]
        c = np.mean([mesh.points[i] for i in idx], axis=0)
        raise ValueError('%s: %d faces turned toward the inside of its volume (the first: material %s at (%.1f, %.1f, %.1f), '
                         'normal (%.2f, %.2f, %.2f)): their back is outside, give their corners in the other order' %
                         (what, len(inward), m.name, c[0], c[1], c[2], n[0], n[1], n[2]))


def fix_pairs(mesh, names):
    """The textured quads of these materials given counterclockwise: their corners swapped by pairs (0-1, 2-3: the
    texture mirrored, not transposed as check_winding() would do)"""
    for k, (idx, m, col, n) in enumerate(mesh.quads):
        if m.name not in names:
            continue
        a, b, c = (np.array(saturn(mesh.points[i])) for i in idx[:3])
        ns = np.array([n[0], -n[1], n[2]])
        if np.dot(np.cross(b - a, c - a), ns) > 0:
            mesh.quads[k] = ([idx[1], idx[0], idx[3], idx[2]], m, [col[1], col[0], col[3], col[2]], n)


def check_winding(mesh):
    """Each quad: clockwise seen from its front (Saturn frame): reordered if not (the texture is then mirrored: the
    generators give the right order)"""
    bad = 0
    for k, (idx, m, col, n) in enumerate(mesh.quads):
        a, b, c = (np.array(saturn(mesh.points[i])) for i in idx[:3])
        ns = np.array([n[0], -n[1], n[2]])
        if np.dot(np.cross(b - a, c - a), ns) > 0:
            bad += 1
            # (the corners swapped by pairs: the texture mirrored; swapping 1 and 3 transposed it, its rows seen as
            # columns: the tail lights were streaks, the lamps of the tunnel dark)
            idx = [idx[1], idx[0], idx[3], idx[2]]
            col = [col[1], col[0], col[3], col[2]]
            mesh.quads[k] = (idx, m, col, n)
    return bad


def gour(c):
    v = [max(0, min(31, int(round(16 * x)))) for x in c]
    return 0x8000 | (v[2] << 10) | (v[1] << 5) | v[0]


def write(mesh, embed=True, embedded_names=(), in_place=False, keep_hidden=False):
    """The JOM file of a mesh (ValueError: a quad twisted more than jo_model.MAX_TWIST, a T-junction (check_t_junctions()),
    2 quads over each other in the same plane (check_overlap()) or through each other (check_crossing()), a polygon that hides
    another one in front of it from somewhere around the model (check_sort(), see Mesh.seen_around), a material drawn
    in parts whose texture has no tiles (check_tiles())). The faces never seen are removed
    (see check_hidden(); keep_hidden: kept, the game finds a polygon by its index). embed: the textures are embedded (TIMG chunk), except the ones in embedded_names
    (already embedded in another model: shared by name). in_place: a model created in place
    (jo_3d_create_model_in_place()): the chunks used only while the model is created (the embedded textures, the names
    of the textures, the gouraud colors) last, the game can read the next model over them; a file loaded by
    jo_3d_load_model() has its embedded textures first"""
    check_winding(mesh)
    # (the faces never seen cost CPU and VDP1 time for nothing: removed, unless keep_hidden. Their blockers are in the
    # same model: drawn with it)
    hidden = [] if keep_hidden else check_hidden(mesh)[1]
    if hidden:
        gone = set(hidden)
        mesh.quads = [q for k, q in enumerate(mesh.quads) if k not in gone]
        mesh.hidden_removed += len(hidden)
        # (their points too: the engine transforms every point at each frame)
        used = sorted({i for q in mesh.quads for i in q[0]})
        remap = {old: new for new, old in enumerate(used)}
        mesh.points = [mesh.points[i] for i in used]
        mesh.index = {key: remap[i] for key, i in mesh.index.items() if i in remap}
        mesh.quads = [([remap[i] for i in idx], m, col, n) for idx, m, col, n in mesh.quads]
    # (a twisted quad is a hole from some angles: the generator adds a row of points there, see jo_model.quad_twist())
    twisted = jo_model.twisted_quads([saturn(p) for p in mesh.points], [q[0] for q in mesh.quads])
    if twisted:
        raise ValueError('%d quads twisted more than %.2f (the first: %d, material %s, %.2f): a row of points more in the '
                         'model there' % (len(twisted), jo_model.MAX_TWIST, twisted[0][0], mesh.quads[twisted[0][0]][1].name,
                                          twisted[0][1]))
    for m in check_tiles(mesh):
        h, w = m.texture.rgb.shape[:2]
        text = jo_model.no_tiles_text(m.name, m.texture.name, w, h)
        if TILES_FATAL:
            raise ValueError(text)
        sys.stderr.write('warning: %s\n' % text)
    junctions = check_t_junctions(mesh)
    if junctions:
        i, k, e = junctions[0]
        p = mesh.points[i]
        text = ('%d T-junctions (the first: a corner at (%.2f, %.2f, %.2f) m on the edge %d of the quad %d, material %s): '
                'cracks along the edge, cut its quad and its neighbors the same way' %
                (len(junctions), p[0], p[1], p[2], e, k, mesh.quads[k][1].name))
        if T_JUNCTIONS_FATAL:
            raise ValueError(text)
        sys.stderr.write('warning: %s\n' % text)
    overlaps = check_overlap(mesh)
    if overlaps:
        a, b, area = overlaps[0]
        raise ValueError('%d pairs of quads overlap in the same plane (the first: %d, material %s and %d, material %s, %.2f '
                         'square meters): no polygon on another one, the VDP1 shows one or the other' %
                         (len(overlaps), a, mesh.quads[a][1].name, b, mesh.quads[b][1].name, area))
    crossing = check_crossing(mesh)
    if crossing:
        a, b, p = crossing[0]
        text = ('%d pairs of quads go through each other (the first: %d, material %s and %d, material %s, at %.2f %.2f %.2f m): '
                'no polygon in another one, the VDP1 shows one then the other as the camera moves' %
                ((len(crossing), a, mesh.quads[a][1].name, b, mesh.quads[b][1].name) + tuple(p)))
        if CROSSING_FATAL:
            raise ValueError(text)
        sys.stderr.write('warning: %s\n' % text)
    fault = check_sort(mesh) if mesh.seen_around else None
    if fault:
        part, elevation, azimuth, pairs = fault
        a, b, pixels = pairs[0]
        text = ('%.1f %% of the model is drawn in the wrong order, seen from the elevation %d, azimuth %d (the first: the quad %d, '
                'material %s, hides %d pixels of the quad %d, material %s, that is in front of it): Mesh.choose_sorts(), or '
                'SORT_MAX for the long one behind, SORT_MIN for the small one in front, or cut the long one. A part of a scene: see Mesh.seen_around' %
                (part * 100, elevation, azimuth, a, mesh.quads[a][1].name, pixels, b, mesh.quads[b][1].name))
        if SORT_FATAL:
            raise ValueError(text)
        sys.stderr.write('warning: %s\n' % text)
    mats = []
    for _, m, _, _ in mesh.quads:
        if m not in mats:
            mats.append(m)
    texs = []
    for m in mats:
        for t in (m.texture, getattr(m, 'lut', None)):
            if t is not None and t not in texs:
                texs.append(t)
    center, radius = mesh.bounds()
    out = jo_model.jom_header([fx(v) for v in center], fx(radius))
    timg = [t for t in texs if embed and t.name not in embedded_names]
    timg_chunk = jo_model.records_chunk('TIMG', [t.data() for t in timg]) if timg else b''
    if not in_place:
        out += timg_chunk
    out += jo_model.vectors_chunk('PNTS', [[fx(v) for v in saturn(p)] for p in mesh.points])
    out += jo_model.quads_chunk([((fx(n[0]), fx(-n[1]), fx(n[2])), idx) for idx, m, col, n in mesh.quads])
    out += jo_model.values_chunk('QMAT', [mats.index(m) for _, m, _, _ in mesh.quads])
    out += jo_model.records_chunk('MATL', [jo_model.material_record(m.name, m.color, texs.index(m.texture) if m.texture else -1,
                                                                    m.flags, m.value) for m in mats])
    # (the color lookup tables of the materials: before the chunks given back after the model is made, see in_place)
    if any(getattr(m, 'lut', None) is not None and m.texture is not None for m in mats):
        out += jo_model.values_chunk('MLUT', [texs.index(m.lut) if getattr(m, 'lut', None) is not None and m.texture is not None
                                              else NO_LUT for m in mats])
    if in_place:
        out += timg_chunk
    if texs:
        out += jo_model.records_chunk('TEXT', [jo_model.name16(t.name) for t in texs])
    # The VDP1 adds the gouraud to the texels without saturation (a channel over 31 or under 0 wraps around): the
    # colors of the corners are limited by the darkest and the brightest texels of the material
    limits = {}
    for m in mats:
        if m.texture is not None:
            # (a family of textures can share the limits of one of them: its attribute gouraud_ref)
            ref = getattr(m.texture, 'gouraud_ref', m.texture)
            pv = ref.preview().reshape(-1, 3).astype(int) >> 3
            pv = pv[ref.alpha.reshape(-1)] if ref.alpha.any() else pv
            lo, hi = pv.min(0), pv.max(0)
        else:
            lo = hi = np.array(m.color, int) >> 3
        limits[id(m)] = (16 - lo, 16 + 31 - hi)
    g = []
    for _, m, col, _ in mesh.quads:
        lo, hi = limits[id(m)]
        for c in col:
            v = [max(0, min(31, int(round(16 * x)))) for x in c]
            # (a channel out of its limits moves the 3 channels: the hue of the light is kept, a little brighter or
            # darker)
            under = max(int(lo[k]) - v[k] for k in range(3))
            if under > 0:
                v = [x + under for x in v]
            over = max(v[k] - int(hi[k]) for k in range(3))
            if over > 0:
                v = [x - over for x in v]
            v = [max(int(lo[k]), min(int(hi[k]), max(0, min(31, v[k])))) for k in range(3)]
            g.append(0x8000 | (v[2] << 10) | (v[1] << 5) | v[0])
    if any(getattr(m, 'palette', None) is not None for m in mats):
        out += jo_model.values_chunk('MPAL', [NO_PALETTE if getattr(m, 'palette', None) is None else m.palette for m in mats])
    out += jo_model.values_chunk('GOUR', g)
    out += jo_model.chunk('END ', b'')
    return out
