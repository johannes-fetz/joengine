#!/usr/bin/env python3
"""The hall of the 3D lights demo as models of the Jo Engine (JOM files, see jo_engine/jo/model.h), one for each piece the
demo draws on its own (a CPU or the other, hidden when it is out of the view): the 4 walls, the ceiling, the 4 pillars, the
floor, and the boxes of the pillars that hide the halos behind them, and as a level (HALL.JOL, see
Documentation/level_format.md) that the engine loads and draws (jo/scene.h):

    - MODL: the models
    - MBOX: the collision boxes of the walls and of the pillars, the shafts of the pillars that cast the shadows of the lamps
    - INST: each model once, at the origin: the walls and the pillars are seen in the floor (reflected), the floor reflects
      (mirror), the boxes of the pillars hide the halos (mask)
    - LGHT: the lamps, none baked: the point lights of the engine

    python3 tools/make_hall.py          writes the JOM files and HALL.JOL in cd/

The hall: 10 x 10 m, 6 m high, the floor at 0 (Y goes down: the ceiling at -6 m). Its walls, its floor and its ceiling are
cells of 1 m, each with the whole texture: the lamps light the corners of the polygons (a lamp between 4 corners 2 m apart
lit nothing). The colors of the corners are the light without the lamps (16 keeps the texel), darker where 2 faces meet.
The textures are the TGA files of textures/ (tools/make_textures.py), reduced to 16 colors and embedded in the first model
that uses them.

HALL.JPX: the tables of the light by pixel (Compiler/COMMON/jo_pixel_light.py), from the 4 textures. The lamps are warm,
white or cold: the green of a pixel is made from its red and its blue."""

import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "Compiler", "COMMON"))
import jo_level  # noqa: E402
import jo_mesh  # noqa: E402
import jo_model  # noqa: E402
import jo_pixel_light  # noqa: E402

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
WALL_THICKNESS = cm(100)
# (the values of LGHT.effect)
STEADY, FLICKER, PULSE, HUE = range(4)
# The lamps: x, y, z (centimeters), color, radius (centimeters: half of its strength there), strength (LGHT.strength), effect,
# radius (centimeters) and intensity of its halo, radius of the lamp itself (centimeters), seen in the floor, moved by the demo.
# Their order is the order of lamp_id in main.c
LAMPS = [
    (-460, -280, 0, (255, 140, 50), 220, 384, FLICKER, 60, 220, 12, True, False),
    (460, -280, 0, (255, 140, 50), 220, 384, FLICKER, 60, 220, 12, True, False),
    (380, -180, 0, (255, 115, 40), 180, 640, STEADY, 70, 230, 14, True, True),
    (-70, -200, -200, (40, 90, 255), 170, 640, PULSE, 70, 230, 14, True, True),
    (0, -60, 0, (255, 205, 140), 160, 640, STEADY, 60, 220, 12, True, True),
    (0, -520, -460, (130, 175, 255), 300, 448, STEADY, 50, 180, 10, False, False),
    (-380, -440, 380, (255, 235, 215), 250, 384, STEADY, 70, 220, 16, True, False),
]
AMBIENT = (8, 8, 10)
CORNER_SHADE = 2
PLINTH_SHADE = 1
SORT_MAX = jo_model.MAT_SORT_MAX
SORT_CENTER = 0
WALL, FLOOR, PILLAR, STONE = "WALL", "FLOOR", "PILLAR", "STONE"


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
    r, g, b = (c - shade for c in AMBIENT)
    return 0x8000 | (b << 10) | (g << 5) | r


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


def pillar(cx, cz, piece=None):
    """A pillar: its plinth, its shaft in PILLAR_ROWS parts, its capital against the ceiling"""
    piece = piece or Piece()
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
        piece.box_sides(cx, cz, PLINTH_HALF, -PLINTH_HEIGHT, 0, STONE)
        piece.box_sides(cx, cz, PILLAR_HALF, -ROOM_HEIGHT + PLINTH_HEIGHT, -PLINTH_HEIGHT, PILLAR)
        piece.box_sides(cx, cz, PLINTH_HALF, -ROOM_HEIGHT, -ROOM_HEIGHT + PLINTH_HEIGHT, STONE)
    return piece


def pillar_places():
    return [(sx * PILLAR_DISTANCE, sz * PILLAR_DISTANCE) for sz in (-1, 1) for sx in (-1, 1)]


def write(name, piece, images, embedded, lit=True):
    """The JOM file of a piece. lit: with the colors of its corners (a model lit by the lamps)"""
    lo = [min(p[k] for p in piece.points) for k in range(3)]
    hi = [max(p[k] for p in piece.points) for k in range(3)]
    center = [(lo[k] + hi[k]) / 2 for k in range(3)]
    radius = max(sum((p[k] - center[k]) ** 2 for k in range(3)) for p in piece.points) ** 0.5
    materials = []
    for _, _, texture, sort in piece.quads:
        if (texture, sort) not in materials:
            materials.append((texture, sort))
    textures = []
    for texture, _ in materials:
        if texture not in textures:
            textures.append(texture)
    flags = jo_model.MAT_SUBDIVISION | (jo_model.MAT_GOURAUD | jo_model.MAT_MIPMAPS if lit else 0)
    out = jo_model.jom_header([int(round(c * FIXED)) for c in center], int(radius * FIXED) + FIXED)
    new = [t for t in textures if t not in embedded]
    embedded.update(new)
    if new:
        out += jo_model.records_chunk("TIMG", [images[t].data() for t in new])
    out += jo_model.vectors_chunk("PNTS", [[c * FIXED for c in p] for p in piece.points])
    out += jo_model.quads_chunk([([c * FIXED for c in normal], corners) for corners, normal, _, _ in piece.quads])
    out += jo_model.values_chunk("QMAT", [materials.index((texture, sort)) for _, _, texture, sort in piece.quads])
    out += jo_model.records_chunk("MATL", [jo_model.material_record("%s%d" % (texture, sort), (255, 255, 255),
                                                                    textures.index(texture), flags | sort,
                                                                    subdivision_error=PILLAR_SUBDIVISION_ERROR if texture == PILLAR else 0)
                                           for texture, sort in materials])
    out += jo_model.records_chunk("TEXT", [jo_model.name16(t) for t in textures])
    if lit:
        out += jo_model.values_chunk("GOUR", [ambient(piece.points[k]) for corners, _, _, _ in piece.quads for k in corners])
    out += jo_model.chunk("END ", b"")
    with open(os.path.join(OUT, name), "wb") as f:
        f.write(out)
    print("%-12s %4d points %4d quads %6d bytes" % (name, len(piece.points), len(piece.quads), len(out)))


def wall_box(n):
    """The collision box of a wall (behind it), as wall(n)"""
    middle = ROOM_HALF + WALL_THICKNESS // 2
    long, thin = ROOM_HALF + WALL_THICKNESS, WALL_THICKNESS // 2
    return [dict(x=0, z=middle, half_x=long, half_z=thin), dict(x=0, z=-middle, half_x=long, half_z=thin),
            dict(x=middle, z=0, half_x=thin, half_z=long), dict(x=-middle, z=0, half_x=thin, half_z=long)][n]


def lamp_record(x, y, z, color, radius, strength, effect, glow_radius, glow_intensity, core_radius, reflected, moving):
    return dict(x=cm(x), y=cm(y), z=cm(z), radius=cm(radius), strength=strength, effect=effect, glow_radius=cm(glow_radius),
                glow_intensity=glow_intensity, core_radius=cm(core_radius), r=color[0], g=color[1], b=color[2],
                reflected=1 if reflected else 0, moving=1 if moving else 0)


def write_level(names):
    """HALL.JOL: the models, their boxes, their instances, the lamps"""
    level = jo_level.Level("HALL")
    boxes = {"WALL%d.JOM" % n: [wall_box(n)] for n in range(4)}
    boxes.update({"PILLAR%d.JOM" % n: [dict(x=cx, z=cz, half_x=PLINTH_HALF, half_z=PLINTH_HALF),
                                       dict(x=cx, z=cz, half_x=PILLAR_HALF, half_z=PILLAR_HALF, occluder=1)]
                  for n, (cx, cz) in enumerate(pillar_places())})
    models, model_boxes = [], []
    for name in names:
        models.append(dict(file=level.string(name), first_box=len(model_boxes), box_count=len(boxes.get(name, []))))
        model_boxes += boxes.get(name, [])
    level.add("MODL", records=models)
    level.add("MBOX", records=model_boxes)
    level.add("INST", records=[dict(model=n, reflected=1 if name.startswith(("WALL", "PILLAR")) else 0,
                                    mirror=1 if name == "FLOOR.JOM" else 0, mask=1 if name == "MASKS.JOM" else 0)
                               for n, name in enumerate(names)])
    level.add("LGHT", records=[lamp_record(*lamp) for lamp in LAMPS])
    path = os.path.join(OUT, "HALL.JOL")
    level.write(path)
    with open(path, "rb") as f:
        jo_level.validate(f.read())
    print("%-12s %4d models %4d boxes %4d lamps" % ("HALL.JOL", len(models), len(model_boxes), len(LAMPS)))


def load_texture(name):
    with open(os.path.join(TEXTURES, name + ".TGA"), "rb") as f:
        data = f.read()
    width, height = struct.unpack("<HH", data[12:16])
    bgr = np.frombuffer(data, np.uint8, width * height * 3, 18 + data[0]).reshape(height, width, 3)
    return jo_mesh.Texture(name, bgr[..., ::-1])


def main():
    images = {name: load_texture(name) for name in (WALL, FLOOR, PILLAR, STONE)}
    embedded = set()
    pieces = ([("WALL%d.JOM" % n, wall(n)) for n in range(4)] + [("CEILING.JOM", flat(-ROOM_HEIGHT, 1, STONE))] +
              [("PILLAR%d.JOM" % n, pillar(cx, cz)) for n, (cx, cz) in enumerate(pillar_places())] +
              [("FLOOR.JOM", flat(0, -1, FLOOR)), ("MASKS.JOM", masks())])
    for name, piece in pieces:
        write(name, piece, images, embedded, lit=name != "MASKS.JOM")
    write_level([name for name, _ in pieces])
    jo_pixel_light.write(os.path.join(OUT, "HALL.JPX"), list(images.values()))
    no_tiles = jo_model.folder_no_tiles(OUT)
    if no_tiles:
        raise SystemExit("\n".join(no_tiles))


if __name__ == "__main__":
    main()
