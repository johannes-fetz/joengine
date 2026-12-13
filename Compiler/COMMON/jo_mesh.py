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


# The width of a color lookup table alone (Texture.table()): a texture of 8 x 1, the smallest of the VDP1
TABLE_WIDTH = 8
# A material without a table of its own in the "MLUT" chunk (-1 as s16)
NO_LUT = 0xFFFF
# Two quads in the same plane that overlap (check_overlap()): their planes within OVERLAP_DISTANCE meters, their normals
# within OVERLAP_ANGLE, their common part more than OVERLAP_PART of the smaller one. The VDP1 has no z-buffer: the
# painter's sort draws one or the other at each frame (a plate on a wall, a band of ground folded in a turn)
OVERLAP_DISTANCE = 0.05
OVERLAP_ANGLE = math.radians(2)
OVERLAP_PART = 0.01
# A thin line of contrast in the texture of a polygon drawn in parts near the camera (check_fine_lines()): the texels
# brighter or darker than their neighborhood (FINE_LINE_AREA x FINE_LINE_AREA) by FINE_LINE_CONTRAST in a row or a column
# of FINE_LINE_PART of the texture at least. The part of a polygon through the near plane is drawn with its whole tile
# (the VDP1 can't start a texture at any column): squeezed by up to a tile (16 texels of a 32 x 32 texture in 2 x 2 parts,
# when the VDP1 commands of the frame are many): the line becomes a diagonal across the ground (the middle line of a
# road, 13/12/2026). A marking is a band of its own (geometry, without texture)
FINE_LINE_CONTRAST = 48
FINE_LINE_AREA = 5
FINE_LINE_PART = 0.25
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
# pixels that its neighbors draw too: far away, a scenery needs a far version (13/12/2026: 60 % of the commands of the
# racing effects demo were tiny, its circuit drawn whole and near everywhere)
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
        n = 14
        rng = np.random.default_rng(len(self.name))
        uniq = np.unique((px // 8).astype(int), axis=0) * 8 + 4
        if len(uniq) <= n:
            centers = uniq.astype(np.float64)
        else:
            centers = px[rng.choice(len(px), n, replace=False)]
            for _ in range(20):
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


class Material:
    """A material: color (0 to 255, the polygons without texture), texture (Texture or None), flags (DUAL_PLANE...,
    user()), value (the value of the game), lut (a 16 colors Texture, or Texture.table(): the pixels of the texture drawn
    with its color lookup table, the "MLUT" chunk; None: the table of the texture)"""

    def __init__(self, name, color=(255, 255, 255), texture=None, flags=GOURAUD, value=0, lut=None):
        self.name = name
        self.color = tuple(int(round(v)) for v in color) if texture is None else color
        self.texture = texture
        self.flags = flags
        self.value = value
        self.lut = lut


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


class Mesh:
    """Polygons of a model. A quad: 4 points (world, meters), a material, 4 corner colors (1.0 = the texture as it is,
    up to 1.9), the normal (world: computed if None)"""

    def __init__(self):
        self.points = []
        self.index = {}
        self.quads = []                 # (v0..v3, material, colors, normal)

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
            # in the world frame (h up, a mirror of the Saturn frame) the front is then cross(1 - 0, 2 - 0))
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
    the corners of the polygons, linear between them: corners far apart show the light in bands with straight edges (a
    tunnel wall in quads of 8.6 m lit by headlights, 13/12/2026). About half the radius of the light at most"""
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


def check_overlap(mesh):
    """The pairs of quads in the same plane facing the same way that overlap (a polygon on another one, a folded band of
    ground): [(quad, quad, common area in square meters)]. Two faces back to back (the 2 sides of a thin wall) are not
    an overlap: one of them is always turned away"""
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
        if np.dot(na, nb) < cos_limit:
            continue
        pa = [mesh.points[i] for i in ia]
        pb = [mesh.points[i] for i in ib]
        origin = pa[0]
        if max(abs(np.dot(q - origin, na)) for q in pb) > OVERLAP_DISTANCE:
            continue
        u = np.cross(na, [0.0, 0.0, 1.0] if abs(na[2]) < 0.9 else [1.0, 0.0, 0.0])
        u /= np.linalg.norm(u)
        v = np.cross(na, u)
        ta = _triangles2d([(np.dot(q - origin, u), np.dot(q - origin, v)) for q in pa])
        tb = _triangles2d([(np.dot(q - origin, u), np.dot(q - origin, v)) for q in pb])
        common = sum(abs(_area2d(c)) for x in ta for y in tb for c in [_clip_convex(x, y)] if len(c) >= 3)
        smaller = min(sum(abs(_area2d(x)) for x in ta), sum(abs(_area2d(y)) for y in tb))
        if smaller > 0 and common > smaller * OVERLAP_PART:
            found.append((a, b, common))
    return found


def check_fine_lines(texture):
    """The longest line of contrast of a texture, as a part of its size (0: none; see FINE_LINE_CONTRAST)"""
    rgb = texture.preview().astype(float)
    lum = rgb @ np.array([0.299, 0.587, 0.114])
    half = FINE_LINE_AREA // 2
    mean = sum(np.roll(np.roll(lum, dy, 0), dx, 1) for dy in range(-half, half + 1) for dx in range(-half, half + 1))
    mask = np.abs(lum - mean / FINE_LINE_AREA ** 2) > FINE_LINE_CONTRAST
    h, w = mask.shape
    longest = 0.0
    for lines, size in ((mask, w), (mask.T, h)):
        for line in lines:
            run = best = 0
            for v in line:
                run = run + 1 if v else 0
                best = max(best, run)
            longest = max(longest, best / float(size))
    return longest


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


def write(mesh, embed=True, embedded_names=(), in_place=False):
    """The JOM file of a mesh (ValueError: a quad twisted more than jo_model.MAX_TWIST). embed: the textures are embedded (TIMG chunk), except the ones in embedded_names
    (already embedded in another model: shared by name). in_place: a model created in place
    (jo_3d_create_model_in_place()): the chunks used only while the model is created (the embedded textures, the names
    of the textures, the gouraud colors) last, the game can read the next model over them; a file loaded by
    jo_3d_load_model() has its embedded textures first"""
    check_winding(mesh)
    # (a twisted quad is a hole from some angles: the generator adds a row of points there, see jo_model.quad_twist())
    twisted = jo_model.twisted_quads([saturn(p) for p in mesh.points], [q[0] for q in mesh.quads])
    if twisted:
        raise ValueError('%d quads twisted more than %.2f (the first: %d, material %s, %.2f): a row of points more in the '
                         'model there' % (len(twisted), jo_model.MAX_TWIST, twisted[0][0], mesh.quads[twisted[0][0]][1].name,
                                          twisted[0][1]))
    for m in {id(q[1]): q[1] for q in mesh.quads}.values():
        if m.texture is not None and m.flags & (SUBDIVISION | SUBDIVISION_NEAR):
            part = check_fine_lines(m.texture)
            if part >= FINE_LINE_PART:
                raise ValueError('material %s: a thin line of contrast across %d %% of its texture %s, drawn in parts near the '
                                 'camera: squeezed into a diagonal where the ground crosses the near plane; make the marking '
                                 'a band of its own (geometry)' % (m.name, int(part * 100), m.texture.name))
    overlaps = check_overlap(mesh)
    if overlaps:
        a, b, area = overlaps[0]
        raise ValueError('%d pairs of quads overlap in the same plane (the first: %d, material %s and %d, material %s, %.2f '
                         'square meters): no polygon on another one, the VDP1 shows one or the other' %
                         (len(overlaps), a, mesh.quads[a][1].name, b, mesh.quads[b][1].name, area))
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
    out += jo_model.values_chunk('GOUR', g)
    out += jo_model.chunk('END ', b'')
    return out
