#!/usr/bin/env python3
"""The hall of the 3D baked lights demo: a level of the Jo Engine (HALL.JOL, see Documentation/level_format.md) and its
models (JOM files, see jo_engine/jo/model.h), with its light computed here: nothing is computed for the lamps while the
demo runs.

    python3 tools/make_hall.py          writes HALL.JOL and the JOM files in cd/

The hall: 10 x 10 m, 6 m high, the floor at 0 (Y goes down: the ceiling at -6 m), 4 pillars, in cells of 1 m.

The level:
    - MODL: one model for each piece the engine draws on its own (in the view or not, on a CPU or the other): the 4 walls,
      the ceiling, the 4 pillars, the floor, then the boxes of the pillars that hide the halos behind them
    - MBOX: the collision boxes of the walls and of the pillars
    - INST: each model once, at the origin: the walls and the pillars are seen in the floor (reflected), the floor
      reflects (mirror), the boxes of the pillars are a mask
    - LGHT: the lamps, all baked

The demo has nothing of the hall in its code: the engine loads and draws the level (jo/scene.h).

The light:
    - the colors of the corners of the polygons (gouraud, 16 keeps the texel) are the light of the hall without the lamps,
      darker where 2 faces meet, plus the light of every lamp at its place, with the shadows of the pillars: the lamps that
      never change at their strength, the others at their lowest
    - a lamp that flickers, pulses or changes color: the polygons it lights the most draw their texture (16 colors) with a
      color lookup table of their own, one for each texture and each of TABLE_LEVELS levels of its light. The demo adds
      the color of the lamp to the colors of these tables at each frame (jo_lut_add_light()): a few hundred words
      written, whatever the number of polygons. The light of such a table is the same on a whole polygon (the corners keep
      the rest)

The textures are the TGA files of textures/ (tools/make_textures.py), reduced to 16 colors and embedded in the first model
that uses them (the engine loads the models in the order of the level)."""

import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "Compiler", "COMMON"))
import jo_level  # noqa: E402
import jo_mesh  # noqa: E402
import jo_model  # noqa: E402

OUT = os.path.join(os.path.dirname(HERE), "cd")
TEXTURES = os.path.join(os.path.dirname(HERE), "textures")
UNITS_PER_METER = 40
FIXED = 1 << 16


def cm(x):
    return x * UNITS_PER_METER // 100


ROOM_HALF = cm(500)
ROOM_HEIGHT = cm(600)
TILE = cm(200)
ROOM_TILES = 5
TILE_CELLS = 2
WALL_ROWS = 3
PILLAR_DISTANCE = cm(200)
PILLAR_HALF = cm(50)
PILLAR_ROWS = 5
# Distortion of the texture of the pillars (pixels on the screen) over which their quads are drawn in parts: its flutes
# are straight lines, they bend with the default of the engine when the camera stands against a pillar
PILLAR_SUBDIVISION_ERROR = 4
PLINTH_HALF = cm(70)
PLINTH_HEIGHT = cm(40)
WALL_THICKNESS = cm(200)
AMBIENT = (8, 8, 10)
CORNER_SHADE = 2
PLINTH_SHADE = 1
SORT_MAX = jo_model.MAT_SORT_MAX
SORT_CENTER = 0
WALL, FLOOR, PILLAR, STONE = "WALL", "FLOOR", "PILLAR", "STONE"

# The light of a lamp on a corner (gouraud levels): LIGHT_LEVELS x strength / (1 + (distance / radius)^2), less on a
# face turned aside (LIGHT_GRAZING of it on a face along the ray), nothing on a face turned away or behind a pillar
LIGHT_LEVELS = 13.0
LIGHT_GRAZING = 0.25
SHADOW_MARGIN = 2
COLOR_LEVELS = 31
GOURAUD_NEUTRAL = 16
# The tables: a level is TABLE_STEP gouraud levels of the light of the lamp on the polygon
TABLE_LEVELS = 6
TABLE_STEP = 2.0
TABLE_GAIN_ONE = 256
# (the values of LGHT.effect)
STEADY, FLICKER, PULSE, HUE = range(4)
STRENGTH_ONE = 256
# What a lamp keeps at its lowest (the rest is in the tables)
LOWEST = {STEADY: 1.0, FLICKER: 0.5, PULSE: 0.25, HUE: 0.3}


class Lamp:
    """A lamp: its place (centimeters), its color, its radius (centimeters: half of its strength there), its strength, its
    effect, then its halo and its globe for the demo"""

    def __init__(self, x, y, z, color, radius, strength, effect, glow_radius, glow_intensity, orb_radius, reflected=True):
        self.place = (cm(x), cm(y), cm(z))
        self.color = color
        self.radius = cm(radius)
        self.strength = strength
        self.effect = effect
        self.glow_radius = cm(glow_radius)
        self.glow_intensity = glow_intensity
        self.orb_radius = cm(orb_radius)
        self.reflected = reflected

    def table_gain(self):
        """The light a level of a table adds at the most (color levels x TABLE_GAIN_ONE)"""
        return int(round(TABLE_STEP * (1.0 - LOWEST[self.effect]) * TABLE_GAIN_ONE))

    def record(self):
        """Its record of the level (LGHT)"""
        return dict(x=self.place[0], y=self.place[1], z=self.place[2], radius=self.radius,
                    strength=int(round(self.strength * STRENGTH_ONE)), effect=self.effect, glow_radius=self.glow_radius,
                    glow_intensity=self.glow_intensity, core_radius=self.orb_radius, table_light=self.table_gain(),
                    r=self.color[0], g=self.color[1], b=self.color[2], baked=1, reflected=1 if self.reflected else 0)


LAMPS = [
    Lamp(-460, -280, 0, (255, 140, 50), 220, 1.0, FLICKER, 60, 220, 12),
    Lamp(460, -280, 0, (255, 140, 50), 220, 1.0, FLICKER, 60, 220, 12),
    Lamp(0, -200, 420, (255, 40, 30), 180, 1.6, STEADY, 70, 230, 14),
    Lamp(-70, -200, -200, (40, 90, 255), 170, 1.6, PULSE, 70, 230, 14),
    Lamp(0, -60, 0, (190, 60, 255), 160, 1.6, STEADY, 60, 220, 12),
    Lamp(0, -520, -460, (60, 255, 90), 300, 1.2, STEADY, 50, 180, 10, reflected=False),
    Lamp(-380, -440, 380, (255, 255, 255), 250, 1.0, HUE, 70, 220, 16),
]


def pillar_places():
    return [(sx * PILLAR_DISTANCE, sz * PILLAR_DISTANCE) for sz in (-1, 1) for sx in (-1, 1)]


def shadowed(p, lamp):
    """A pillar between a point and a lamp (the shaft, from the floor to the ceiling)"""
    half = PILLAR_HALF - SHADOW_MARGIN
    for cx, cz in pillar_places():
        t0, t1 = 0.0, 1.0
        for start, end, lo, hi in ((p[0], lamp[0], cx - half, cx + half), (p[2], lamp[2], cz - half, cz + half)):
            delta = end - start
            if delta == 0:
                if not lo < start < hi:
                    t0, t1 = 1.0, 0.0
                continue
            a, b = sorted(((lo - start) / delta, (hi - start) / delta))
            t0, t1 = max(t0, a), min(t1, b)
        if t0 < t1:
            return True
    return False


def light(p, normal, lamp):
    """The light of a lamp at its full strength on a corner (gouraud levels, without its color)"""
    to_lamp = [lamp.place[k] - p[k] for k in range(3)]
    distance = sum(c * c for c in to_lamp) ** 0.5
    if distance == 0:
        return 0.0
    facing = sum(to_lamp[k] * normal[k] for k in range(3)) / distance
    if facing <= 0 or shadowed(p, lamp.place):
        return 0.0
    return (LIGHT_LEVELS * lamp.strength / (1.0 + (distance / lamp.radius) ** 2) *
            (LIGHT_GRAZING + (1.0 - LIGHT_GRAZING) * facing))


def ambient(p):
    """The light without the lamps at a corner: darker where 2 faces meet (the floor or the ceiling and a wall, 2 walls,
    the foot of a pillar)"""
    on_wall_x = abs(p[0]) == ROOM_HALF
    on_wall_z = abs(p[2]) == ROOM_HALF
    on_floor = p[1] == 0 or p[1] == -ROOM_HEIGHT
    shade = 0
    if (on_wall_x or on_wall_z) and on_floor:
        shade += CORNER_SHADE
    if on_wall_x and on_wall_z:
        shade += CORNER_SHADE
    if (p[1] == 0 and not on_wall_x and not on_wall_z and abs(abs(p[0]) - PILLAR_DISTANCE) <= PLINTH_HALF and
            abs(abs(p[2]) - PILLAR_DISTANCE) <= PLINTH_HALF):
        shade += PLINTH_SHADE
    return [c - shade for c in AMBIENT]


class Piece:
    """The quads of a model: points shared (whole units), each quad its 4 points, its normal, its texture and its sort"""

    def __init__(self):
        self.points = []
        self.index = {}
        self.quads = []

    def point(self, p):
        if p not in self.index:
            self.index[p] = len(self.points)
            self.points.append(p)
        return self.index[p]

    def quad(self, a, b, c, d, normal, texture, sort):
        """A top left of the texture, B top right, C bottom right, D bottom left, seen from the side of the normal (the
        front face of the engine: (B - A) x (D - A) turned away from it, the texture mirrored left to right else)"""
        u = [b[k] - a[k] for k in range(3)]
        v = [d[k] - a[k] for k in range(3)]
        cross = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        if sum(cross[k] * normal[k] for k in range(3)) > 0:
            a, b, c, d = b, a, d, c
        self.quads.append(([self.point(p) for p in (a, b, c, d)], normal, texture, sort))

    def rect(self, origin, u, v, normal, texture, sort):
        """A rectangle from origin along u (the lines of its texture) and v (its columns)"""
        a = origin
        b = tuple(a[k] + u[k] for k in range(3))
        c = tuple(b[k] + v[k] for k in range(3))
        d = tuple(a[k] + v[k] for k in range(3))
        self.quad(a, b, c, d, normal, texture, sort)

    def cells(self, origin, u, v, normal, texture, sort, count=TILE_CELLS):
        """The same rectangle in count x count cells, each one with the whole texture"""
        for j in range(count):
            for i in range(count):
                self.rect(tuple(origin[k] + u[k] * i // count + v[k] * j // count for k in range(3)),
                          tuple(x // count for x in u), tuple(x // count for x in v), normal, texture, sort)

    def box_sides(self, cx, cz, half, top, bottom, texture):
        """The sides of a square box seen from outside, from top to bottom"""
        h = bottom - top
        self.rect((cx - half, top, cz - half), (2 * half, 0, 0), (0, h, 0), (0, 0, -1), texture, SORT_CENTER)
        self.rect((cx + half, top, cz + half), (-2 * half, 0, 0), (0, h, 0), (0, 0, 1), texture, SORT_CENTER)
        self.rect((cx + half, top, cz - half), (0, 0, 2 * half), (0, h, 0), (1, 0, 0), texture, SORT_CENTER)
        self.rect((cx - half, top, cz + half), (0, 0, -2 * half), (0, h, 0), (-1, 0, 0), texture, SORT_CENTER)

    def ring(self, cx, cz, inner, outer, y, ny):
        """The ring between a box of half width inner and one of half width outer, at the height y, seen from ny"""
        signs = ((-1, -1), (1, -1), (1, 1), (-1, 1), (-1, -1))
        for k in range(4):
            (ax, az), (bx, bz) = signs[k], signs[k + 1]
            self.quad((cx + ax * outer, y, cz + az * outer), (cx + bx * outer, y, cz + bz * outer),
                      (cx + bx * inner, y, cz + bz * inner), (cx + ax * inner, y, cz + az * inner), (0, ny, 0), STONE, SORT_CENTER)


def wall(n):
    """A wall, facing the inside of the hall (0: north, then south, east, west)"""
    piece = Piece()
    for row in range(WALL_ROWS):
        for column in range(ROOM_TILES):
            along = -ROOM_HALF + column * TILE
            top = -ROOM_HEIGHT + row * TILE
            if n == 0:
                piece.cells((along, top, ROOM_HALF), (TILE, 0, 0), (0, TILE, 0), (0, 0, -1), WALL, SORT_MAX)
            elif n == 1:
                piece.cells((along, top, -ROOM_HALF), (TILE, 0, 0), (0, TILE, 0), (0, 0, 1), WALL, SORT_MAX)
            elif n == 2:
                piece.cells((ROOM_HALF, top, along), (0, 0, TILE), (0, TILE, 0), (-1, 0, 0), WALL, SORT_MAX)
            else:
                piece.cells((-ROOM_HALF, top, along), (0, 0, TILE), (0, TILE, 0), (1, 0, 0), WALL, SORT_MAX)
    return piece


def flat(y, ny, texture):
    """The ceiling or the floor"""
    piece = Piece()
    for j in range(ROOM_TILES):
        for i in range(ROOM_TILES):
            piece.cells((-ROOM_HALF + i * TILE, y, -ROOM_HALF + j * TILE), (TILE, 0, 0), (0, 0, TILE), (0, ny, 0), texture, SORT_MAX)
    return piece


def pillar(cx, cz):
    """A pillar: its plinth, its shaft in PILLAR_ROWS parts, its capital against the ceiling"""
    piece = Piece()
    piece.box_sides(cx, cz, PLINTH_HALF, -PLINTH_HEIGHT, 0, STONE)
    piece.ring(cx, cz, PILLAR_HALF, PLINTH_HALF, -PLINTH_HEIGHT, -1)
    piece.box_sides(cx, cz, PLINTH_HALF, -ROOM_HEIGHT, -ROOM_HEIGHT + PLINTH_HEIGHT, STONE)
    piece.ring(cx, cz, PILLAR_HALF, PLINTH_HALF, -ROOM_HEIGHT + PLINTH_HEIGHT, 1)
    # (the rows from the whole height: with the height of a row rounded down, the last one stopped above the plinth)
    shaft = ROOM_HEIGHT - 2 * PLINTH_HEIGHT
    for row in range(PILLAR_ROWS):
        piece.box_sides(cx, cz, PILLAR_HALF, -ROOM_HEIGHT + PLINTH_HEIGHT + row * shaft // PILLAR_ROWS,
                        -ROOM_HEIGHT + PLINTH_HEIGHT + (row + 1) * shaft // PILLAR_ROWS, PILLAR)
    return piece


def masks():
    """Each pillar in 3 boxes: what hides the halos behind it"""
    piece = Piece()
    for cx, cz in pillar_places():
        piece.box_sides(cx, cz, PLINTH_HALF, -PLINTH_HEIGHT, 0, None)
        piece.box_sides(cx, cz, PILLAR_HALF, -ROOM_HEIGHT + PLINTH_HEIGHT, -PLINTH_HEIGHT, None)
        piece.box_sides(cx, cz, PLINTH_HALF, -ROOM_HEIGHT, -ROOM_HEIGHT + PLINTH_HEIGHT, None)
    return piece


def load_texture(name):
    """A TGA file of textures/ (24 bits, not compressed, its first line at the top) in 16 colors"""
    with open(os.path.join(TEXTURES, name + ".TGA"), "rb") as f:
        data = f.read()
    width, height = struct.unpack("<HH", data[12:16])
    bgr = np.frombuffer(data, np.uint8, width * height * 3, 18 + data[0]).reshape(height, width, 3)
    return jo_mesh.Texture(name, bgr[..., ::-1])


def channels(color):
    return [color & COLOR_LEVELS, (color >> 5) & COLOR_LEVELS, (color >> 10) & COLOR_LEVELS]


def lit(piece):
    """The light of a piece: for each quad the gouraud colors of its 4 corners and its table (lamp, level), None: the
    table of its texture"""
    out = []
    for corners, normal, texture, _ in piece.quads:
        points = [piece.points[k] for k in corners]
        lights = [[light(p, normal, lamp) for p in points] for lamp in LAMPS]
        best, level = None, 0
        for n, lamp in enumerate(LAMPS):
            mean = sum(lights[n]) / len(points)
            q = min(TABLE_LEVELS, int(round(mean / TABLE_STEP)))
            if LOWEST[lamp.effect] < 1.0 and q > level:
                best, level = n, q
        colors = []
        for k, p in enumerate(points):
            c = [float(v) for v in ambient(p)]
            for n, lamp in enumerate(LAMPS):
                # (a lamp that changes, on a polygon without its table: its mean light)
                share = LOWEST[lamp.effect] if n == best else (1.0 + LOWEST[lamp.effect]) / 2
                for ch in range(3):
                    c[ch] += lights[n][k] * share * lamp.color[ch] / 255.0
            colors.append(c)
        out.append((colors, None if best is None else (best, level)))
    return out


def table_name(texture, table):
    return "%s-%d-%d" % (texture[:4], table[0], table[1])


def write(name, piece, textures, embedded):
    """The JOM file of a piece. textures: the 16 colors textures by name; embedded: the names of the textures already in
    a model written before (updated)"""
    lo = [min(p[k] for p in piece.points) for k in range(3)]
    hi = [max(p[k] for p in piece.points) for k in range(3)]
    center = [(lo[k] + hi[k]) / 2 for k in range(3)]
    radius = max(sum((p[k] - center[k]) ** 2 for k in range(3)) for p in piece.points) ** 0.5
    out = jo_model.jom_header([int(round(c * FIXED)) for c in center], int(radius * FIXED) + FIXED)
    points = jo_model.vectors_chunk("PNTS", [[c * FIXED for c in p] for p in piece.points])
    quads = jo_model.quads_chunk([([c * FIXED for c in normal], corners) for corners, normal, _, _ in piece.quads])
    if piece.quads[0][2] is None:
        out += points + quads + jo_model.values_chunk("QMAT", [0] * len(piece.quads))
        out += jo_model.records_chunk("MATL", [jo_model.material_record("mask", (0, 0, 0))])
        out += jo_model.chunk("END ", b"")
        return save(name, piece, out, 0)
    shades = lit(piece)
    materials = []
    for (_, _, texture, sort), (_, table) in zip(piece.quads, shades):
        if (texture, sort, table) not in materials:
            materials.append((texture, sort, table))
    used = []
    new = []
    for texture, _, table in materials:
        names = [texture]
        if table is not None:
            # (the table of a lamp: the colors of the texture, the demo adds the light)
            names.append(table_name(texture, table))
            textures.setdefault(names[1], jo_mesh.Texture.table(names[1], textures[texture].palette))
        for t in names:
            if t not in used:
                used.append(t)
            if t not in embedded:
                embedded.add(t)
                new.append(textures[t])
    if new:
        out += jo_model.records_chunk("TIMG", [t.data() for t in new])
    out += points + quads
    out += jo_model.values_chunk("QMAT", [materials.index((texture, sort, table))
                                          for (_, _, texture, sort), (_, table) in zip(piece.quads, shades)])
    flags = jo_model.MAT_SUBDIVISION | jo_model.MAT_GOURAUD
    out += jo_model.records_chunk("MATL", [
        jo_model.material_record("%s%d" % (texture[:8], n), (255, 255, 255), used.index(texture), flags | sort,
                                 0 if table is None else ((table[0] + 1) << 8) | table[1],
                                 subdivision_error=PILLAR_SUBDIVISION_ERROR if texture == PILLAR else 0)
        for n, (texture, sort, table) in enumerate(materials)])
    out += jo_model.values_chunk("MLUT", [jo_mesh.NO_LUT if table is None else used.index(table_name(texture, table))
                                          for texture, _, table in materials])
    out += jo_model.records_chunk("TEXT", [jo_model.name16(t) for t in used])
    gouraud = []
    for (_, _, texture, _), (colors, table) in zip(piece.quads, shades):
        palette = [channels(c) for c in textures[texture].palette[1:jo_mesh.QUANTIZE_COLORS + 1]]
        added = 0.0 if table is None else table[1] * LAMPS[table[0]].table_gain() / TABLE_GAIN_ONE
        for c in colors:
            v = []
            for ch in range(3):
                # (a texel with its light never over 31: the brightest color of the texture, the light of its table)
                highest = GOURAUD_NEUTRAL + COLOR_LEVELS - max(p[ch] for p in palette) - int(np.ceil(added))
                v.append(max(0, min(highest, int(round(c[ch])))))
            gouraud.append(0x8000 | (v[2] << 10) | (v[1] << 5) | v[0])
    out += jo_model.values_chunk("GOUR", gouraud)
    out += jo_model.chunk("END ", b"")
    save(name, piece, out, sum(1 for _, _, table in materials if table is not None))


def save(name, piece, out, tables):
    with open(os.path.join(OUT, name), "wb") as f:
        f.write(out)
    print("%-12s %4d points %4d quads %3d materials with a table %6d bytes" % (name, len(piece.points), len(piece.quads), tables,
                                                                             len(out)))


def wall_box(n):
    """The collision box of a wall (behind it), as wall(n)"""
    middle = ROOM_HALF + WALL_THICKNESS // 2
    long, thin = ROOM_HALF + WALL_THICKNESS, WALL_THICKNESS // 2
    return [dict(x=0, z=middle, half_x=long, half_z=thin), dict(x=0, z=-middle, half_x=long, half_z=thin),
            dict(x=middle, z=0, half_x=thin, half_z=long), dict(x=-middle, z=0, half_x=thin, half_z=long)][n]


def write_level():
    """HALL.JOL: the models, their collision boxes, their instances, the lamps"""
    level = jo_level.Level("HALL")
    boxes = {"WALL%d.JOM" % n: wall_box(n) for n in range(4)}
    boxes.update({"PILLAR%d.JOM" % n: dict(x=cx, z=cz, half_x=PLINTH_HALF, half_z=PLINTH_HALF)
                  for n, (cx, cz) in enumerate(pillar_places())})
    models, model_boxes = [], []
    for name, _ in PIECES:
        models.append(dict(file=level.string(name), first_box=len(model_boxes), box_count=1 if name in boxes else 0))
        if name in boxes:
            model_boxes.append(boxes[name])
    level.add("MODL", records=models)
    level.add("MBOX", records=model_boxes)
    level.add("INST", records=[dict(model=n, reflected=1 if name.startswith(("WALL", "PILLAR")) else 0,
                                    mirror=1 if name == "FLOOR.JOM" else 0, mask=1 if name == "MASKS.JOM" else 0)
                               for n, (name, _) in enumerate(PIECES)])
    level.add("LGHT", records=[lamp.record() for lamp in LAMPS])
    path = os.path.join(OUT, "HALL.JOL")
    level.write(path)
    with open(path, "rb") as f:
        jo_level.validate(f.read())
    print("%-12s %4d models %4d boxes %4d lamps" % ("HALL.JOL", len(models), len(model_boxes), len(LAMPS)))


PIECES = ([("WALL%d.JOM" % n, lambda n=n: wall(n)) for n in range(4)] + [("CEILING.JOM", lambda: flat(-ROOM_HEIGHT, 1, STONE))] +
          [("PILLAR%d.JOM" % n, lambda c=c: pillar(*c)) for n, c in enumerate(pillar_places())] +
          [("FLOOR.JOM", lambda: flat(0, -1, FLOOR)), ("MASKS.JOM", masks)])


def main():
    textures = {name: load_texture(name) for name in (WALL, FLOOR, PILLAR, STONE)}
    embedded = set()
    for name, make in PIECES:
        write(name, make(), textures, embedded)
    write_level()
    print("%d textures and tables" % len(embedded))
    no_tiles = jo_model.folder_no_tiles(OUT)
    if no_tiles:
        raise SystemExit("\n".join(no_tiles))


if __name__ == "__main__":
    main()
