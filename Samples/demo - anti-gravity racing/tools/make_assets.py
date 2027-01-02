"""Builds the files of the demo in cd/: the pieces of the track (TNxx.JOM near, TFxx.JOM far) placed by the level
(TRACK.JOL), the path of the track for the game (TRACK.BIN), the ship (SHIP.JOM, from tools/kite/KITE.obj; SHIPF.JOM far
away, faded as the far pieces), its shadow (SHADOW.JOM) and the halo of its engine (FLARE.TGA), the ground and the sky
of the VDP2 (GROUND.TGA, SKY.TGA), the palette of the far pieces (FAR.PAL: the VDP2 fades them, see FarMaterials).

The light of the track is baked in the gouraud colors of its corners (see TrackLight): the low sun of the dusk, the sky,
the neon tubes on the walls (cyan on the left, magenta on the right) on the road and the walls, the glow of the pads,
the lights under the gantries. The ship is lit by the light of the engine (jo_light in its MTL file).
The models are quads only (no triangle, no T-junction: jo_mesh.write() refuses them).

    python3 tools/make_assets.py            (from the folder of the demo; numpy, Pillow)
"""
import glob
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..', '..', 'Compiler', 'COMMON'))
import jo_level  # noqa: E402
import jo_model  # noqa: E402
import jo_mesh  # noqa: E402
import jo_sprite_pack  # noqa: E402
import hud  # noqa: E402
import sounds  # noqa: E402
import textures as T  # noqa: E402
import track_line  # noqa: E402

CD = os.path.join(HERE, '..', 'cd')
PACK = 'TRACK.JOP'                          # The pieces of the track in one file (see jo_3d_scene_load())
PREVIEW = os.path.join(HERE, '..', 'tools', 'preview')

# --- Colors (RGB) ---
CONCRETE = (150, 150, 144)
UNDERSIDE = (120, 124, 134)
PYLON = (72, 74, 84)
SILVER = (166, 172, 188)
NEON_LEFT = (70, 232, 255)
NEON_RIGHT = (255, 70, 206)
BEAM_LIGHT = (240, 240, 244)
# The ramps of the pads (unlit, turned by the game in the tables of their textures): base, then the ramp
SPEED_RAMP = [(16, 28, 86)] + [(40 + 26 * k, 110 + 18 * k, 255) for k in range(T.PAD_RAMP)]

# --- The light of the track (gouraud: 1.0 the texture as it is) ---
SUN = np.array((-0.55, 0.32, -0.77))        # Toward the sun (world: x east, h up, z north): low in the south-west
SUN_COLOR = np.array((0.62, 0.42, 0.26))
SKY_COLOR = np.array((0.42, 0.40, 0.58))    # From above (an up face), half of it on a vertical face
GROUND_BOUNCE = np.array((0.16, 0.11, 0.08))  # From below (the sand lit by the sun)
NEON_REACH = 4.0                            # Meters from the foot of a wall: its neon on the road
NEON_POWER = 0.75
NEON_TINT = (np.array(NEON_LEFT) / 255.0, np.array(NEON_RIGHT) / 255.0)
PAD_REACH = 6.0                             # Meters around a pad: its glow on the road
PAD_POWER = 0.55
PAD_TINT = np.array((0.35, 0.6, 1.0))
GANTRY_REACH = 9.0                          # Meters along the track: the light of a gantry on the road
GANTRY_POWER = 0.6
CORNER_MOST = 1.8
UNDER_LIGHT_LEAST = 0.45                    # The faces outside of the road (walls, bottom, pylons): never black from afar
UNDER_LIT = ('outer', 'under', 'pylon')
FLAT_PARTS_MOST = 8                         # A folded quad without texture: cut in up to this many flat parts
# The light of the far pieces (one color per texel: see FarMaterials)
FAR_LIGHT_ROAD = (0.78, 0.74, 0.92)
FAR_LIGHT_WALL = (0.82, 0.74, 0.86)
FAR_LIGHT_UNDER = (0.5, 0.46, 0.52)
FAR_LIGHT_SHIP = (0.85, 0.8, 0.9)
PALETTE_BANK = 16

# --- The track ---
LANES = (-12.0, -6.0, 0.0, 6.0, 12.0)      # Across the road (meters from the center line)
WALL_HEIGHT = 1.2
WALL_THICKNESS = 0.6
SLAB = 1.0                                  # The road under its surface (meters)
CAMERA_BEHIND, CAMERA_HEIGHT = 7.2, 2.2     # The camera of the game (main.c), meters: see check_views()
CAMERA_LOOK_AHEAD, CAMERA_LOOK_HEIGHT = 6.0, 1.0
CHECK_SIZE = (320, 224)                     # Pixels of its views
CHECK_PIECES = 3                            # Pieces of the track after the one of the camera
CHECK_STEPS = 2                             # Cameras per sample: the bands seen between 2 samples too
CHECK_WRONG = 8                             # Pixels drawn wrong in a view, at most
LOOP_CURVE = 0.05                           # The road curves up at least this much per sample (radians): seen from outside
CHUNK_SAMPLES = 9                           # Samples of a piece of the track (2 models each: near, far)
CHUNK_TWIST_SAMPLES = 4                     # in the corkscrew: the far pieces fade each at its distance, smaller steps
FAR_STEP = 8                                # A far piece: a quad for up to 4 samples (fewer where it would twist)
BACK_STEP = 2                               # The bottom of the near pieces: a quad for 2 samples (the outer faces: 1)
PYLON_EVERY = 6                             # Samples between 2 pylons under the track
PYLON_HALF = 0.8
PYLON_TOP_GAP = 0.02                        # Under the bottom of the road (meters)
PYLON_DEPTH_SAMPLES = 2                     # The pylons drawn behind the road nearer than them by less than this (samples):
                                            # under the camera, a pylon is sorted on its foot, nearer than the road over it
ROAD_PARTS = (2, 4)                         # A half of the road too twisted: cut in this many parts across
HALF_TWIST_MOST = 0.12                      # A half of the road of one sample twisted more: 2 quarters
FAR_SAG_MOST = 1.5                          # A far quad: its chord this near to the curve of the track at most (meters)
FAR_TWIST_MOST = 0.03                       # A far quad of FAR_STEP samples twisted more: one sample
GANTRY_SPACING = 300.0                      # Meters between 2 gantries at least
GANTRY_CLEAR = 8                            # Samples between a gantry and the loop, the top hat or the corkscrew
GANTRY_BANK_MOST = math.radians(8)          # A gantry where the road is this flat at most (its pillars are vertical)
GANTRY_LOW = 6.0                            # The beam over the road (meters)
GANTRY_HIGH = 7.5
GANTRY_DEPTH = 1.0
GANTRY_PILLAR_GAP = 1.4                     # From the outer face of the wall
GANTRY_PILLAR = 1.0
GANTRY_PILLAR_INSET = 0.15                 # The pillar this far inside the ends of the beam (meters)
GANTRY_PANELS = 3                           # Signs side by side along the beam (10 m x 1.5 m: about the proportions of their texture)
HALVES = (LANES[0], LANES[2], LANES[4])   # The road of the near models: 2 halves across
# The pads: (first sample, half of the road: 0 left, 1 right)
SPEED_PADS = [(12, 1), (70, 0), (120, 1), (185, 0), (208, 1), (307, 1), (377, 0)]
PAD_SAMPLES = 2                             # A pad: this many samples long

# --- The VDP2 ---
GROUND_SIZE = 256
SKY_W, SKY_H = 512, 128

UNIT = jo_mesh.UNIT


def fixed(v):
    return int(round(v * 65536.0))


def bank_texture(name, index, colors):
    """A jo_mesh.Texture of 16 colors from its indexes (1 to 15) and the RGB colors of its table (the index 0 first)"""
    t = jo_mesh.Texture.__new__(jo_mesh.Texture)
    h, w = index.shape
    t.name = name
    t.rgb = np.array(colors, np.uint8)[index]
    t.alpha = index > 0
    t.colors16 = True
    t.palette = [0] + [jo_mesh.rgb555(*c) for c in colors[1:16]]
    t.palette += [0x8000] * (16 - len(t.palette))
    t.index = index.astype(np.uint8)
    return t


# ------------------------------------------------------------------------------------------------------------------
# Track
# ------------------------------------------------------------------------------------------------------------------
class Frames:
    def __init__(self, line):
        self.pos = line['pos']
        self.fwd = line['fwd']
        self.right = line['right']
        self.up = line['up']
        self.loop = line['loop']
        self.twist = line['twist']
        self.n = len(self.pos)

    def p(self, i, across, height):
        i %= self.n
        return self.pos[i] + self.right[i] * across + self.up[i] * height


# The light baked in the gouraud colors of the faces built by face() (see TrackLight), None: no light
LIGHT = None


# The light of a corner: computed with the mean of the normals of the faces that share this corner (the faces within
# SMOOTH_CREASE of the face lit), not with the normal of the face alone: 2 faces next to each other get the same color
# at their common corners. With the normal of each face, the road showed a line between 2 of its quads (their normals
# differ a little where the track turns or banks: a gouraud level of difference, seen on a plain texture).
# The normals are collected by the first build (see main())
SMOOTH_NORMALS = {}
SMOOTH_COLLECT = False
SMOOTH_WELD = 1e-3
SMOOTH_CREASE = math.cos(math.radians(30.0))


def smooth_key(p):
    return tuple(int(round(float(v) / SMOOTH_WELD)) for v in p)


def smooth_normal(p, unit):
    """The normal of the light of a corner of a face of a normal (see SMOOTH_NORMALS), the normal of the face when no
    other face was collected there"""
    total = np.zeros(3)
    for other in SMOOTH_NORMALS.get(smooth_key(p), ()):
        if float(np.dot(other, unit)) >= SMOOTH_CREASE:
            total = total + other
    length = float(np.linalg.norm(total))
    return total / length if length > 0.0 else unit


def face(mesh, corners, material, front):
    """A quad whose corners are given in the order of its texture seen from the front (top left, top right, bottom right,
    bottom left): checked against the side it must face (a wrong order is an error of the generator, not fixed)"""
    c = [np.asarray(p, float) for p in corners]
    n = np.cross(c[2] - c[0], c[3] - c[1])
    if np.dot(n, front) <= 0:
        raise ValueError('%s: corners given toward the back' % material.name)
    colors = None
    if LIGHT is not None and material.flags & jo_mesh.GOURAUD:
        unit = n / np.linalg.norm(n)
        if SMOOTH_COLLECT:
            for p in c:
                SMOOTH_NORMALS.setdefault(smooth_key(p), []).append(unit)
        colors = [LIGHT.at(p, smooth_normal(p, unit), material) for p in c]
    mesh.quad(c, material, colors=colors, normal=n)


# The parts of the faces of flat_face() by material: the same count for all the faces of a material (their cut edges are
# shared with their neighbors: no T-junction), the most any of them needs (measured by a first build, see main())
FLAT_PARTS = {}
FLAT_NEEDED = {}


def flat_parts(c, parts):
    pts = [(c[0] + (c[1] - c[0]) * k / parts, c[3] + (c[2] - c[3]) * k / parts) for k in range(parts + 1)]
    return [[pts[k][0], pts[k + 1][0], pts[k + 1][1], pts[k][1]] for k in range(parts)]


def flat_face(mesh, corners, material, front, group=None):
    """A quad without texture given in flat parts: cut along its edges 0-1 and 3-2 (no triangle where it is folded), in
    FLAT_PARTS[group] parts (the first build measures the count each face needs; group: the name of the material, or of a
    part of the track whose faces are folded more)"""
    c = [np.asarray(p, float) for p in corners]
    group = group or material.name
    parts = 1
    while parts < FLAT_PARTS_MOST and any(mesh.folded(q) for q in flat_parts(c, parts)):
        parts *= 2
    FLAT_NEEDED[group] = max(FLAT_NEEDED.get(group, 1), parts)
    for q in flat_parts(c, max(parts, FLAT_PARTS.get(group, 1))):
        face(mesh, q, material, front)


class TrackLight:
    """The light of a point of the track (world, meters) on a face of a normal: the sun, the sky, the sand, the neon
    tubes of the walls, the pads, the gantries. The materials lit by the neon: the road and the inner faces of the walls
    (Materials.neon_lit)"""

    def __init__(self, fr, gantries, neon_lit):
        self.fr = fr
        self.gantries = gantries
        self.neon_lit = neon_lit
        self.sun = SUN / np.linalg.norm(SUN)
        self.pads = [(s + PAD_SAMPLES / 2.0, h) for s, h in SPEED_PADS]

    def frame_at(self, p):
        """The sample nearest to a point, the point across the road and above it, the distance along the track (samples)"""
        fr = self.fr
        d = ((fr.pos - p) ** 2).sum(1)
        i = int(d.argmin())
        q = p - fr.pos[i]
        along = float(np.dot(q, fr.fwd[i])) / max(float(np.linalg.norm(fr.pos[(i + 1) % fr.n] - fr.pos[i])), 1e-9)
        return i, float(np.dot(q, fr.right[i])), float(np.dot(q, fr.up[i])), i + along

    def at(self, p, n, material):
        down = max(-n[1], 0.0)
        c = SKY_COLOR * (0.5 + 0.5 * n[1]) + GROUND_BOUNCE * down + SUN_COLOR * max(float(np.dot(n, self.sun)), 0.0)
        if material.name in UNDER_LIT:
            c = np.maximum(c, UNDER_LIGHT_LEAST)
        if material.name.startswith(self.neon_lit):
            i, across, height, s = self.frame_at(p)
            tu = float(np.dot(n, self.fr.up[i]))
            for side, tint in ((-1, NEON_TINT[0]), (1, NEON_TINT[1])):
                gap = LANES[-1] - across * side
                if tu > 0.7:
                    k = max(0.0, 1.0 - gap / NEON_REACH) ** 2
                else:
                    k = (max(0.0, min(1.0, height / WALL_HEIGHT)) ** 2) * (1.0 if abs(gap) < 0.05 else 0.0)
                c = c + tint * NEON_POWER * k
            if tu > 0.7:
                n_s = self.fr.n
                for ps, half in self.pads:
                    ds = min(abs(s - ps), n_s - abs(s - ps)) * float(np.linalg.norm(self.fr.pos[1] - self.fr.pos[0]))
                    dx = across - (LANES[1] if half == 0 else LANES[3])
                    k = max(0.0, 1.0 - math.hypot(ds, dx) / PAD_REACH) ** 2
                    c = c + PAD_TINT * PAD_POWER * k
                for g in self.gantries:
                    ds = min(abs(s - g), n_s - abs(s - g)) * float(np.linalg.norm(self.fr.pos[1] - self.fr.pos[0]))
                    c = c + np.array((0.9, 0.9, 1.0)) * GANTRY_POWER * max(0.0, 1.0 - ds / GANTRY_REACH) ** 2
        return tuple(np.clip(c, 0.0, CORNER_MOST))


class Materials:
    def quarter(self, m, part, parts=2):
        """The part (from the left) of the texture of a material of the road cut in parts across: a part of a half"""
        key = (m.name, part, parts)
        if key not in self.quarters:
            t = m.texture
            w = t.index.shape[1] // parts
            crop = t.crop(t.name[:5] + 'ABCDEFGH'[part] + str(parts), part * w, 0, w, t.index.shape[0])
            self.quarters[key] = jo_mesh.Material(m.name + 'q%d%d' % (part, parts), texture=crop, flags=m.flags,
                                                  palette=m.palette, slide_ok=True)
        return self.quarters[key]

    def __init__(self):
        self.quarters = {}
        lit = jo_mesh.GOURAUD
        road_imgs = [np.hstack([T.road_edge(1), T.road_middle(2)]), np.hstack([T.road_middle(3, True), T.road_edge(4, True)]),
                     np.hstack([T.start_line(), T.start_line()])]
        far_imgs = [np.hstack([T.road_edge(11), T.road_middle(12)])[::2, :],
                    np.hstack([T.road_middle(13, True), T.road_edge(14, True)])[::2, :]]
        names = ['RDL', 'RDR', 'RDS', 'RDF0', 'RDF1']
        tex = {}
        for name, img in zip(names, road_imgs + far_imgs):
            colors, (idx,) = T.quantize([img], 14)
            tex[name] = bank_texture(name, idx, [(0, 0, 0)] + [tuple(c) for c in colors])
        for name, img in (('WALL', T.wall_panel(5)), ('SIGN', T.sign())):
            colors, (idx,) = T.quantize([img], 14)
            tex[name] = bank_texture(name, idx, [(0, 0, 0)] + [tuple(c) for c in colors])
            if name == 'WALL':
                # (the right wall: its texture runs back along the track, its chevrons mirrored point forward too)
                tex['WALLR'] = bank_texture('WALLR', idx[:, ::-1], [(0, 0, 0)] + [tuple(c) for c in colors])
        # (the road drawn in its tiles near the camera from the start: made by the cache of the engine only once a polygon
        # asked for them, the road changed its look after a few seconds)
        # (and its finer tiles: a part of the road through the near plane gets the texture of its whole tile, a tile of 4 x 4
        # squeezed under the camera, the checks of the start line or the edge of a lane in a band across the screen)
        flags_road = lit | jo_mesh.SORT_MAX | jo_mesh.SUBDIVISION | jo_mesh.SUBDIVISION_FINE
        self.road = [jo_mesh.Material('road%d' % k, texture=tex[names[k]], flags=flags_road, slide_ok=True) for k in range(2)]
        self.start = jo_mesh.Material('roadstart', texture=tex['RDS'], flags=flags_road, slide_ok=True)
        self.road_far = [jo_mesh.Material('roadfar%d' % k, texture=tex['RDF%d' % k], flags=flags_road & ~jo_mesh.SUBDIVISION_FINE,
                                         slide_ok=True)
                         for k in range(2)]
        speed = np.hstack([T.pad_indexes()] * 2)
        self.speed = jo_mesh.Material('speed', texture=bank_texture('PADS', speed, [(0, 0, 0)] + SPEED_RAMP),
                                      flags=jo_mesh.SORT_MAX | jo_mesh.SUBDIVISION | jo_mesh.SUBDIVISION_FINE, slide_ok=True)
        # (the walls drawn in their tiles near the camera, like the road: a ship against a wall, the camera beside it, saw the
        # panel of the wall stretched over the part of its quad left by the near plane)
        flags_wall = lit | jo_mesh.SUBDIVISION | jo_mesh.SUBDIVISION_FINE
        self.wall = [jo_mesh.Material('roadwall', texture=tex['WALL'], flags=flags_wall, slide_ok=True),
                     jo_mesh.Material('roadwallr', texture=tex['WALLR'], flags=flags_wall, slide_ok=True)]
        self.sign = jo_mesh.Material('sign', texture=tex['SIGN'], flags=lit, slide_ok=True)
        self.neon = [jo_mesh.Material('neonl', color=NEON_LEFT, flags=0), jo_mesh.Material('neonr', color=NEON_RIGHT, flags=0)]
        # (the pylons under the road: sorted on their farthest corner as the road, drawn before it; sorted on their center,
        # a pylon under the camera was drawn over the road. Its farthest corner, its foot, is still nearer than the road over
        # it: the pylons in their own models, drawn behind, see PYLON_DEPTH_SAMPLES. The outer faces of the walls and the bottom of the road are
        # seen only from outside of the track, in front of what is behind them: on their nearest corner. Sorted on their
        # farthest one, the ships and the walls inside the loop were seen through it)
        self.outer = jo_mesh.Material('outer', color=CONCRETE, flags=lit | jo_mesh.SORT_MIN)
        self.under = jo_mesh.Material('under', color=UNDERSIDE, flags=lit | jo_mesh.SORT_MIN)
        # (the bottom out of the loop: on its center, see add_underside())
        self.under_crest = jo_mesh.Material('undercrest', color=UNDERSIDE, flags=lit)
        self.pylon = jo_mesh.Material('pylon', color=PYLON, flags=lit | jo_mesh.SORT_MAX)
        self.beam = jo_mesh.Material('beam', color=SILVER, flags=lit)
        self.beam_light = jo_mesh.Material('beamlit', color=BEAM_LIGHT, flags=0)
        # (the materials whose names start with this: lit by the neon tubes)
        self.neon_lit = 'road'
        self.textures = tex


class FarMaterials(Materials):
    """The materials of the far pieces: in the colors of a palette (FAR.PAL, banks of 16 colors), faded into the sky by
    the VDP2 (jo_3d_scene_set_fade()); a palette pixel has no gouraud: their colors lit once (FAR_LIGHT)"""

    def __init__(self, near):
        self.quarters = {}
        self.colors = [(0, 0, 0)] * 256
        self.next_bank = 1
        tex = near.textures
        flags = jo_mesh.SORT_MAX
        self.road_far = [self.textured('roadfar%d' % k, tex['RDF%d' % k], FAR_LIGHT_ROAD, flags) for k in range(2)]
        self.wall = [self.textured('farwall', tex['WALL'], FAR_LIGHT_WALL, 0),
                     self.textured('farwallr', tex['WALLR'], FAR_LIGHT_WALL, 0)]
        self.sign = self.textured('farsign', tex['SIGN'], FAR_LIGHT_WALL, 0)
        flat = self.next_bank * PALETTE_BANK
        self.next_bank += 1
        flats = [('neonl', NEON_LEFT, (1.0, 1.0, 1.0)), ('neonr', NEON_RIGHT, (1.0, 1.0, 1.0)), ('outer', CONCRETE, FAR_LIGHT_WALL),
                 ('under', UNDERSIDE, FAR_LIGHT_UNDER), ('pylon', PYLON, FAR_LIGHT_WALL), ('beam', SILVER, FAR_LIGHT_WALL),
                 ('beamlit', BEAM_LIGHT, (1.0, 1.0, 1.0))]
        made = {}
        for k, (name, color, light) in enumerate(flats):
            self.colors[flat + 1 + k] = lit_color(color, light)
            made[name] = jo_mesh.Material('far' + name, color=color, flags=FAR_SORT.get(name, 0),
                                          palette=flat + 1 + k)
        self.neon = [made['neonl'], made['neonr']]
        self.outer, self.under, self.pylon = made['outer'], made['under'], made['pylon']
        self.under_crest = jo_mesh.Material('farundercrest', color=UNDERSIDE, flags=0, palette=self.under.palette)
        self.beam, self.beam_light = made['beam'], made['beamlit']
        self.neon_lit = None

    def textured(self, name, texture, light, flags):
        bank = self.next_bank * PALETTE_BANK
        self.next_bank += 1
        for i in range(1, PALETTE_BANK):
            c = texture.palette[i]
            if c & 0x8000:
                self.colors[bank + i] = lit_color(((c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3), light)
        return jo_mesh.Material(name, texture=texture, flags=flags, palette=bank, slide_ok=True)

    def flat_colors(self, name, colors, light):
        """Materials of flat colors of the palette (a bank for 15 of them at most)"""
        made = []
        for k, color in enumerate(colors):
            if k % (PALETTE_BANK - 1) == 0:
                bank = self.next_bank * PALETTE_BANK
                self.next_bank += 1
            index = bank + 1 + k % (PALETTE_BANK - 1)
            self.colors[index] = lit_color(color, light)
            made.append(jo_mesh.Material('%s%d' % (name, k), color=tuple(int(v) for v in color), flags=0, palette=index))
        return made

    def write(self, path):
        jo_sprite_pack.write_palette(path, [jo_mesh.rgb555(*c) for c in self.colors[1:]])


# The sort of the far materials outside of the road (see Materials)
FAR_SORT = {'outer': jo_mesh.SORT_MIN, 'under': jo_mesh.SORT_MIN, 'pylon': jo_mesh.SORT_MAX}


def lit_color(color, light):
    return tuple(int(min(255, round(v * l))) for v, l in zip(color, light))


def pad_at(segment):
    """The half of the road (0 left, 1 right) of the pad of a segment, or None"""
    for start, half in SPEED_PADS:
        if start <= segment < start + PAD_SAMPLES:
            return half
    return None


def add_wall_outer(mesh, fr, i, j, side, mat):
    """The outer face of the wall of one side, down to the bottom of the road"""
    out = (LANES[-1] + WALL_THICKNESS) * side
    r = fr.right[i % fr.n] * side
    # (cut in rows where it is folded: the edges 0-1 and 3-2 vertical)
    if side < 0:
        flat_face(mesh, [fr.p(i, out, WALL_HEIGHT), fr.p(i, out, -SLAB), fr.p(j, out, -SLAB), fr.p(j, out, WALL_HEIGHT)], mat.outer, r)
    else:
        flat_face(mesh, [fr.p(j, out, WALL_HEIGHT), fr.p(j, out, -SLAB), fr.p(i, out, -SLAB), fr.p(i, out, WALL_HEIGHT)], mat.outer, r)


def add_wall(mesh, fr, i, j, side, mat, wall_material, outer=True):
    """The wall of one side (-1 left, 1 right) from the sample i to j: its face toward the road, its top (the neon), its
    outer face down to the bottom of the road"""
    foot = LANES[-1] * side
    out = foot + WALL_THICKNESS * side
    r = fr.right[i % fr.n] * side
    u = fr.up[i % fr.n]
    # (the face toward the road: front toward the center, the texture along the track from i to j seen from the road)
    if side < 0:
        face(mesh, [fr.p(i, foot, WALL_HEIGHT), fr.p(j, foot, WALL_HEIGHT), fr.p(j, foot, 0), fr.p(i, foot, 0)], wall_material, -r)
        flat_face(mesh, [fr.p(j, out, WALL_HEIGHT), fr.p(j, foot, WALL_HEIGHT), fr.p(i, foot, WALL_HEIGHT), fr.p(i, out, WALL_HEIGHT)],
                  mat.neon[0], u)
    else:
        face(mesh, [fr.p(j, foot, WALL_HEIGHT), fr.p(i, foot, WALL_HEIGHT), fr.p(i, foot, 0), fr.p(j, foot, 0)], wall_material, -r)
        flat_face(mesh, [fr.p(j, foot, WALL_HEIGHT), fr.p(j, out, WALL_HEIGHT), fr.p(i, out, WALL_HEIGHT), fr.p(i, foot, WALL_HEIGHT)],
                  mat.neon[1], u)
    if outer:
        add_wall_outer(mesh, fr, i, j, side, mat)


def add_underside(mesh, fr, i, j, mat, twisted=False):
    """The bottom of the road from the sample i to j: on its nearest corner inside the loop only (LOOP_CURVE). Elsewhere on
    its center: past a crest, the bottom of the next segments is turned toward the camera on the road before them, right
    behind it. Sorted on its nearest corner, it was drawn over the road (gray bands across it at the top of the top hat)"""
    edge = LANES[-1] + WALL_THICKNESS
    crest = np.dot(fr.fwd[j % fr.n] - fr.fwd[i % fr.n], fr.up[i % fr.n]) < LOOP_CURVE * (j - i)
    # (a piece of the corkscrew: its bottom in more parts than the rest, the same count in all the piece: no T-junction)
    flat_face(mesh, [fr.p(i, -edge, -SLAB), fr.p(i, edge, -SLAB), fr.p(j, edge, -SLAB), fr.p(j, -edge, -SLAB)],
              mat.under_crest if crest else mat.under,
              -fr.up[i % fr.n], mat.under.name + ('twist' if twisted else ''))


def plane_height(a, b, c, x, z):
    """The height of the plane of 3 points over a point of the plan"""
    n = np.cross(b - a, c - a)
    return a[1] - (n[0] * (x - a[0]) + n[2] * (z - a[2])) / n[1]


def underside_height(fr, i, x, z):
    """The height of the bottom of the road over a point of the plan near the sample i (its banked plane)"""
    p0 = fr.p(i, 0, -SLAB)
    u = fr.up[i % fr.n]
    # (u . (q - p0) = 0, q = (x, h, z): h = p0.h - (u.x (x - p0.x) + u.z (z - p0.z)) / u.h)
    return p0[1] - (u[0] * (x - p0[0]) + u[2] * (z - p0[2])) / u[1]


def add_pylon(mesh, fr, i, mat):
    """A column from the ground (h = 0) to the bottom of the road, under the middle of the segment from the sample i to
    the next one: 4 faces, each corner of its top under the bottom of the road at the 2 ends of the segment (the bottom of
    the road is not flat from a sample to the next one: nothing through it)"""
    c = (fr.pos[i] + fr.pos[(i + 1) % fr.n]) / 2
    f = fr.fwd[i] * np.array([1, 0, 1])
    f /= np.linalg.norm(f)
    r = np.array([f[2], 0, -f[0]])
    corners = [c + (-r - f) * PYLON_HALF, c + (r - f) * PYLON_HALF, c + (r + f) * PYLON_HALF, c + (-r + f) * PYLON_HALF]
    edge = LANES[-1] + WALL_THICKNESS
    # (the bottom of the road over it: the segment of the near model, or of the far model (FAR_STEP samples), cut in 2
    # triangles along one diagonal or the other)
    planes = []
    for s0, s1 in [(s0, s0 + n) for n in (1, 2, 4, FAR_STEP) for s0 in range(i - n + 1, i + 1)]:
        quad = [fr.p(s0, -edge, -SLAB), fr.p(s0, edge, -SLAB), fr.p(s1, edge, -SLAB), fr.p(s1, -edge, -SLAB)]
        planes += [(quad[a], quad[b], quad[c]) for a, b, c in ((0, 1, 2), (0, 2, 3), (0, 1, 3), (1, 2, 3))]
    tops = [min(plane_height(a, b, c, q[0], q[2]) for a, b, c in planes) - PYLON_TOP_GAP for q in corners]
    if min(tops) < 1.0:
        return
    for k in range(4):
        a, b = corners[k], corners[(k + 1) % 4]
        ta, tb = tops[k], tops[(k + 1) % 4]
        out = np.cross(b - a, np.array([0.0, 1.0, 0.0]))
        face(mesh, [(a[0], ta, a[2]), (b[0], tb, b[2]), (b[0], 0.0, b[2]), (a[0], 0.0, a[2])], mat.pylon, -out)


def face_rect(mesh, center, normal, up, half_w, half_h, material):
    """A rectangle seen from the side of its normal: its texture upright (up), its left on the left of the viewer"""
    n = np.asarray(normal, float)
    up = np.asarray(up, float)
    rs = np.cross(n, up)
    face(mesh, [center + up * half_h - rs * half_w, center + up * half_h + rs * half_w,
                center - up * half_h + rs * half_w, center - up * half_h - rs * half_w], material, n)


def box(mesh, center, axes, half, material, skip=(), front_material=None, back_material=None):
    """A closed box: center, 3 unit axes (right, up, forward), half sizes; skip: faces not built ('bottom'...)"""
    r, u, f = (np.asarray(a, float) for a in axes)
    hr, hu, hf = half
    faces = {
        'front': (f * hf, f, u, hr, hu, front_material),
        'back': (-f * hf, -f, u, hr, hu, back_material),
        'right': (r * hr, r, u, hf, hu, None),
        'left': (-r * hr, -r, u, hf, hu, None),
        'top': (u * hu, u, f, hr, hf, None),
        'bottom': (-u * hu, -u, f, hr, hf, None),
    }
    for name, (off, n, up, hw, hh, m) in faces.items():
        if name not in skip:
            face_rect(mesh, center + off, n, up, hw, hh, m or material)


def add_gantry(mesh, pylons, fr, i, mat):
    """A beam over the road on 2 pillars beside the walls (vertical, from the ground, under the ends of the beam: their
    corners inside its bottom face, no T-junction), signs on both sides, its underside a band of light. Halfway between
    the samples i and i + 1: each pillar inside the length of a quad of the wall (sorted on its center, the quad of the
    wall after the sample showed the pillar through it). The beam in GANTRY_PANELS parts along it, a sign each (one sign
    on the whole beam: the logo stretched 3 times)"""
    j = (i + 1) % fr.n
    center = (fr.pos[i] + fr.pos[j]) / 2
    f, r, u = ((a[i] + a[j]) / np.linalg.norm(a[i] + a[j]) for a in (fr.fwd, fr.right, fr.up))
    span = LANES[-1] + WALL_THICKNESS + GANTRY_PILLAR_GAP + GANTRY_PILLAR
    half_h = (GANTRY_HIGH - GANTRY_LOW) / 2
    half_d = GANTRY_DEPTH / 2
    half_w = span / GANTRY_PANELS
    beam_center = center + u * ((GANTRY_LOW + GANTRY_HIGH) / 2)
    for k in range(GANTRY_PANELS):
        c = beam_center + r * (-span + (2 * k + 1) * half_w)
        face_rect(mesh, c + f * half_d, f, u, half_w, half_h, mat.sign)
        face_rect(mesh, c - f * half_d, -f, u, half_w, half_h, mat.sign)
        face_rect(mesh, c + u * half_h, u, f, half_w, half_d, mat.beam)
        face_rect(mesh, c - u * half_h, -u, f, half_w, half_d, mat.beam_light)
    for side in (-1, 1):
        face_rect(mesh, beam_center + r * (side * span), r * side, u, half_d, half_h, mat.beam)
    fh = f * np.array([1, 0, 1])
    fh /= np.linalg.norm(fh)
    rh = np.array([fh[2], 0, -fh[0]])
    inset = GANTRY_PILLAR / 2 - GANTRY_PILLAR_INSET
    for side in (-1, 1):
        top = center + r * (side * (span - GANTRY_PILLAR / 2)) + u * GANTRY_LOW
        base = np.array([top[0], top[1] / 2, top[2]])
        box(pylons, base, (rh, np.array([0.0, 1.0, 0.0]), fh), (inset, top[1] / 2, inset), mat.pylon, skip=('bottom', 'top'))


def build_chunk(fr, first, last, mat, near, gantries=()):
    """The piece of the track from the sample first to last (excluded): near (a quad per lane and per sample, the pads)
    or far (a quad across the road per FAR_STEP samples), and its pylons (a model of their own: drawn behind the road,
    see PYLON_DEPTH_SAMPLES)"""
    mesh = jo_mesh.Mesh(near=near)
    pylons = jo_mesh.Mesh(near=near)
    # (pieces of the track, seen from the road with their neighbors: not objects seen from all around)
    mesh.seen_around = pylons.seen_around = False
    step = 1 if near else FAR_STEP
    twisted = any(fr.twist[k % fr.n] for k in range(first, last + 1))
    i = first
    while i < last:
        j = min(i + step, last)
        while not near and j - i > 1 and (far_twist(fr, i, j) > FAR_TWIST_MOST or far_sag(fr, i, j) > FAR_SAG_MOST):
            j = i + (j - i) // 2
        # (the sample of a gantry: its own far quads, its pillars inside their length (see add_gantry()); a wall quad of
        # FAR_STEP samples, sorted on its center far beyond the pillar, showed the pillar through it)
        for g in gantries:
            if i < g < j:
                j = g
            elif g == i and not near:
                j = i + 1
        if near:
            pad = pad_at(i)
            for k in range(2):
                m = mat.road[k]
                if i == 0:
                    m = mat.start
                elif pad == k:
                    m = mat.speed
                a, b = HALVES[k], HALVES[k + 1]
                road_half(mesh, fr, i, j, a, b, m, mat)
        else:
            for k in range(2):
                road_half(mesh, fr, i, j, LANES[2 * k], LANES[2 * k + 2], mat.road_far[k], mat)
        for side in (-1, 1):
            add_wall(mesh, fr, i, j, side, mat, mat.wall[0 if side < 0 else 1], outer=not near)
        if not near:
            add_underside(mesh, fr, i, j, mat, twisted)
        i = j
    if near:
        # (the outer faces and the bottom: seen only from another part of the track, a quad for BACK_STEP samples)
        i = first
        while i < last:
            j = min(i + BACK_STEP, last)
            # (in the loop and the top hat, a quad per sample: the bottom of a straight climb, its edges along the corners
            # of the outer faces of each sample, made T-junctions)
            if j - i > 1 and (far_twist(fr, i, j) > FAR_TWIST_MOST or any(fr.loop[k % fr.n] for k in range(i, j + 1))):
                j = i + 1
            for k in range(i, j):
                for side in (-1, 1):
                    add_wall_outer(mesh, fr, k, k + 1, side, mat)
            add_underside(mesh, fr, i, j, mat, twisted)
            i = j
    for i in range(first, last):
        # (not under the loop: the road is not over its pylon there)
        if i % (PYLON_EVERY if near else 2 * PYLON_EVERY) == 0 and not any(fr.loop[(i + k) % fr.n] for k in (-1, 0, 1, 2)):
            add_pylon(pylons, fr, i, mat)
    return mesh, pylons


def gantry_samples(line):
    """The samples of the gantries: where the road is flat (the pillars are vertical), GANTRY_SPACING apart"""
    flat = (np.abs(line['bank']) < GANTRY_BANK_MOST) & ~line['loop']
    out = []
    spacing = int(GANTRY_SPACING / line['step'])
    n = len(line['bank'])
    for i in range(n):
        if flat[i] and flat[(i - 1) % n] and flat[(i + 1) % n] and \
                not any(line['loop'][(i + k) % n] for k in range(-GANTRY_CLEAR, GANTRY_CLEAR + 1)) and all(min(abs(i - g), n - abs(i - g)) >= spacing for g in out):
            out.append(i)
    return out


def road_half(mesh, fr, i, j, a, b, m, mat):
    """A half of the road from the sample i to j, across from a to b: 2 quarters (each its half of the texture) where the
    half would be twisted"""
    q = [fr.p(j, a, 0), fr.p(j, b, 0), fr.p(i, b, 0), fr.p(i, a, 0)]
    if jo_model.quad_twist([jo_mesh.saturn(p) for p in q]) <= HALF_TWIST_MOST:
        face(mesh, q, m, fr.up[i % fr.n])
        return
    for parts in [n for n in ROAD_PARTS if m.texture.index.shape[1] % (n * 8) == 0]:
        edges = [a + (b - a) * k / parts for k in range(parts + 1)]
        quads = [[fr.p(j, u, 0), fr.p(j, v, 0), fr.p(i, v, 0), fr.p(i, u, 0)] for u, v in zip(edges[:-1], edges[1:])]
        if max(jo_model.quad_twist([jo_mesh.saturn(p) for p in q]) for q in quads) <= HALF_TWIST_MOST:
            break
    for part, q in enumerate(quads):
        face(mesh, q, mat.quarter(m, part, parts), fr.up[i % fr.n])


def far_sag(fr, i, j):
    """How far the samples between i and j are from the straight line from i to j (meters): a far quad is a chord of the
    curve of the track"""
    a, b = fr.pos[i % fr.n], fr.pos[j % fr.n]
    d = (b - a) / max(np.linalg.norm(b - a), 1e-9)
    return max(float(np.linalg.norm((fr.pos[k % fr.n] - a) - np.dot(fr.pos[k % fr.n] - a, d) * d)) for k in range(i, j + 1))


def far_twist(fr, i, j):
    """The twist of the far quads from the sample i to j (the halves of the road)"""
    worst = 0.0
    for k in range(2):
        q = [fr.p(j, LANES[2 * k], 0), fr.p(j, LANES[2 * k + 2], 0), fr.p(i, LANES[2 * k + 2], 0), fr.p(i, LANES[2 * k], 0)]
        worst = max(worst, jo_model.quad_twist([jo_mesh.saturn(p) for p in q]))
    return worst


def chunk_bounds(fr):
    """The pieces of the track (first sample, last excluded): shorter in the corkscrew (the road on its side, seen against the
    sky: a whole piece fades at once)"""
    bounds = []
    a = 0
    while a < fr.n:
        step = CHUNK_TWIST_SAMPLES if any(fr.twist[k % fr.n] for k in range(a, a + CHUNK_SAMPLES)) else CHUNK_SAMPLES
        b = min(a + step, fr.n)
        if fr.n - b < step:
            b = fr.n
        bounds.append((a, b))
        a = b
    return bounds


# ------------------------------------------------------------------------------------------------------------------
# Ships
# ------------------------------------------------------------------------------------------------------------------
SHIP_MODEL = os.path.join(HERE, 'kite', 'KITE.obj')     # The ship: an OBJ, its MTL and its PNG textures
SHIP_SCALE = 6.55                   # Units per meter of the OBJ: the ship 2.3 m wide, 5 m long (the track is 24 m wide)
SHADOW_SIZE = (32, 56)              # Texels of the shadow (across, along)
SHADOW_COLOR = (10, 10, 18)         # One pixel out of 2 (screen doors)
SHADOW_HEIGHT = 0.06                # Over the road (meters)
SHADOW_PARTS = 2                    # Quads along the shadow: see shadow_mesh() (SHIP_OVER_SHADOW of main.c goes with it)


def obj_faces(path):
    """The faces of an OBJ file: their points (x, y, z) each, and the material of each face"""
    points, faces, materials = [], [], []
    material = None
    with open(path) as f:
        for line in f:
            t = line.split()
            if t and t[0] == 'v':
                points.append([float(v) for v in t[1:4]])
            elif t and t[0] == 'usemtl':
                material = t[1]
            elif t and t[0] == 'f':
                faces.append([points[int(v.split('/')[0]) - 1] for v in t[1:]])
                materials.append(material)
    return faces, materials


def mtl_colors(path):
    """The mean color of each material of an MTL file: its texture (the opaque texels) or its Kd"""
    colors, name = {}, None
    with open(path) as f:
        for line in f:
            t = line.split()
            if t and t[0] == 'newmtl':
                name = t[1]
            elif t and t[0] == 'Kd' and name not in colors:
                colors[name] = tuple(float(v) * 255 for v in t[1:4])
            elif t and t[0] == 'map_Kd':
                img = np.asarray(Image.open(os.path.join(os.path.dirname(path), t[1])).convert('RGB'), float)
                colors[name] = tuple(img.reshape(-1, 3).mean(0))
    return colors


def ship_points(face):
    """The points of a face of the OBJ of the ship on the road (meters: x across, h up, z forward), as the converter"""
    scale = SHIP_SCALE * UNIT
    return [(x * scale, y * scale, -z * scale) for x, y, z in face]


def far_ship_mesh(mat_far):
    """The ship far away: its quads in the colors of a palette (the mean color of their material, see FarMaterials), faded
    into the sky by the VDP2 as the far pieces of the track"""
    faces, materials = obj_faces(SHIP_MODEL)
    colors = mtl_colors(os.path.splitext(SHIP_MODEL)[0] + '.mtl')
    made = mat_far.flat_colors('farship', [colors[m] for m in sorted(set(materials))], FAR_LIGHT_SHIP)
    names = sorted(set(materials))
    mesh = jo_mesh.Mesh()
    for face, m in zip(faces, materials):
        c = np.array(ship_points(face))
        n = np.cross(c[1] - c[0], c[2] - c[0])
        # (the OBJ: counterclockwise from the front; its z turned: the front is the other side of the order)
        mesh.quad([tuple(p) for p in c], made[names.index(m)], normal=tuple(-n))
    mesh.choose_sorts()
    return mesh


def shadow_mesh():
    """The shadow of the ship: the shape of the ship seen from above, SHADOW_PARTS quads of a texture (its outside
    transparent), in screen doors, each one sorted on its nearest corner (in front of the road under it). The ship is drawn
    over it by a depth bias (SHIP_OVER_SHADOW of main.c): the shorter the quads, the smaller this bias"""
    scale = SHIP_SCALE * UNIT
    # (the axes of the converter: x, -y, -z; meters on the road: x across, z along, the nose forward)
    shape = [[(x * scale, -z * scale) for x, y, z in face] for face in obj_faces(SHIP_MODEL)[0]]
    xs = [p[0] for f in shape for p in f]
    zs = [p[1] for f in shape for p in f]
    half_x = max(abs(min(xs)), abs(max(xs)))
    front, back = max(zs), min(zs)
    w, h = SHADOW_SIZE
    img = Image.new('L', (w, h), 0)
    draw = ImageDraw.Draw(img)
    for f in shape:
        draw.polygon([((x + half_x) / (2 * half_x) * w, (front - z) / (front - back) * h) for x, z in f], fill=1)
    index = np.asarray(img, np.uint8)
    mesh = jo_mesh.Mesh()
    rows = h // SHADOW_PARTS
    for k in range(SHADOW_PARTS):
        texture = bank_texture('SHADOW%d' % k, index[k * rows:(k + 1) * rows], [(0, 0, 0), SHADOW_COLOR])
        m = jo_mesh.Material('shadow%d' % k, texture=texture, flags=jo_mesh.SCREEN_DOORS | jo_mesh.SORT_MIN, slide_ok=True)
        z0, z1 = (front + (back - front) * (k + e) / SHADOW_PARTS for e in (0, 1))
        mesh.quad([(-half_x, SHADOW_HEIGHT, z0), (half_x, SHADOW_HEIGHT, z0), (half_x, SHADOW_HEIGHT, z1),
                   (-half_x, SHADOW_HEIGHT, z1)], m, normal=(0, 1.0, 0))
    return mesh


# ------------------------------------------------------------------------------------------------------------------
# VDP2: ground and sky (256 colors, their own palette, the planes A and B of RBG0)
# ------------------------------------------------------------------------------------------------------------------
def ground_rgb():
    """Salt flats and sand at dusk: 1 texel = 2 meters (the plane repeats every GROUND_SIZE texels)"""
    s = GROUND_SIZE
    v = T.fbm(s, s, (64, 32, 16, 8, 4), (0.32, 0.26, 0.2, 0.13, 0.09), np.random.default_rng(21))
    w = T.fbm(s, s, (128, 32), (0.7, 0.3), np.random.default_rng(22))
    sand = np.array((150, 104, 74), float)
    salt = np.array((190, 172, 160), float)
    rock = np.array((92, 64, 52), float)
    t = np.clip((w - 0.45) * 3, 0, 1)[..., None]
    img = sand * (1 - t) + salt * t
    img = img * (0.78 + 0.44 * v[..., None])
    cracks = T.fbm(s, s, (6, 3), (0.6, 0.4), np.random.default_rng(23))
    img = np.where((np.abs(cracks - 0.5) < 0.03)[..., None] & (t > 0.5), img * 0.8, img)
    rocks = T.fbm(s, s, (16, 8), (0.6, 0.4), np.random.default_rng(24)) > 0.82
    img[rocks] = img[rocks] * 0.55 + rock * 0.45
    return np.clip(img, 0, 255)


def sky_rgb():
    """Dusk: the gradient, mesas and a far city on the horizon (the bottom rows: the haze over the ground)"""
    w, h = SKY_W, SKY_H
    y = np.arange(h)[:, None] / (h - 1)
    top = np.array((24, 26, 64), float)
    mid = np.array((150, 72, 92), float)
    low = np.array((246, 150, 82), float)
    t1 = np.clip(y / 0.7, 0, 1)[..., None]
    t2 = np.clip((y - 0.7) / 0.3, 0, 1)[..., None]
    img = np.broadcast_to(top * (1 - t1) + mid * t1, (h, w, 3)) * (1 - t2) + low * t2
    img = np.array(img)
    clouds = T.fbm(h, w, (64, 32, 16), (0.5, 0.3, 0.2), np.random.default_rng(31))
    band = np.exp(-((y - 0.55) / 0.12) ** 2)
    img += (clouds[..., None] - 0.5) * 70 * band[..., None] * np.array((1.0, 0.7, 0.8))
    x = np.arange(w)
    ridge = 0.80 - 0.10 * T.fbm(1, w, (64, 16), (0.7, 0.3), np.random.default_rng(32))[0]
    ridge -= 0.06 * (T.fbm(1, w, (8,), (1.0,), np.random.default_rng(33))[0] > 0.7)
    rows = np.arange(h)[:, None] / (h - 1)
    mesa = rows > ridge[None, :]
    img[mesa] = img[mesa] * 0.25 + np.array((70, 40, 60)) * 0.75
    city = (rows > 0.86 - 0.05 * (np.random.default_rng(34).random(w // 4).repeat(4) > 0.5)[None, :]) & (x[None, :] % 128 < 52)
    img[city] = (40, 30, 52)
    lights = city & (np.random.default_rng(35).random((h, w)) > 0.93)
    img[lights] = (255, 214, 140)
    return np.clip(img, 0, 255)


def write_tga8(path, index, colors):
    """A TGA of 256 colors (uncompressed, top-left origin), colors: the palette (RGB, the index 0 first)"""
    h, w = index.shape
    head = struct.pack('<BBBHHBHHHHBB', 0, 1, 1, 0, 256, 24, 0, 0, w, h, 8, 0x20)
    pal = b''.join(struct.pack('BBB', int(c[2]), int(c[1]), int(c[0])) for c in colors)
    pal += b'\0' * (3 * 256 - len(pal))
    with open(path, 'wb') as f:
        f.write(head + pal + index.astype(np.uint8).tobytes())


def vdp2_pictures():
    """The ground and the sky in one palette (the 2 planes of RBG0 share it): 127 colors each, the index 0 transparent"""
    g = ground_rgb()
    s = sky_rgb()
    gc, (gi,) = T.quantize([g], 127, seed=5)
    sc, (si,) = T.quantize([s], 127, seed=6)
    colors = [(0, 0, 0)] + [tuple(c) for c in gc] + [tuple(c) for c in sc]
    si = si + 127
    return gi, si, colors


# ------------------------------------------------------------------------------------------------------------------
# Data of the game: the path of the track (TRACK.BIN)
# ------------------------------------------------------------------------------------------------------------------
def saturn_vector(v):
    return (v[0], -v[1], v[2])


def check_views(fr, mat):
    """The road seen by the camera of the game CHECK_STEPS times per sample (main.c: CAMERA_BEHIND, CAMERA_HEIGHT, CAMERA_LOOK_AHEAD,
    CAMERA_LOOK_HEIGHT), with the painter's sort: no bottom of the track over the road (see add_underside())"""
    bounds = chunk_bounds(fr)
    step = float(np.linalg.norm(fr.pos[1] - fr.pos[0]))
    behind, ahead = (int(round(d / step)) for d in (CAMERA_BEHIND, CAMERA_LOOK_AHEAD))

    def between(i, e, height):
        return fr.p(i, 0, height) * (1 - e) + fr.p(i + 1, 0, height) * e

    for c, (a, b) in enumerate(bounds):
        # (the pieces at the camera and after it)
        meshes = [build_chunk(fr, *bounds[k % len(bounds)], mat, True)[0] for k in range(c - 1, c + CHECK_PIECES)]
        points, quads, materials = [], [], []
        for m in meshes:
            quads += [[len(points) + v for v in q[0]] for q in m.quads]
            materials += [q[1] for q in m.quads]
            points += [jo_mesh.saturn(p) for p in m.points]
        cameras = [(jo_mesh.saturn(between(i - behind, e, CAMERA_HEIGHT)), jo_mesh.saturn(between(i + ahead, e, CAMERA_LOOK_HEIGHT)))
                   for i in range(a, b) for e in np.arange(CHECK_STEPS) / CHECK_STEPS]
        sorts = [m.flags & jo_model.SORT_MAT_SORT for m in materials]
        scene = jo_model.SortScene(points, quads, [m.flags for m in materials], (0, 0, 0), 1, size=CHECK_SIZE, cameras=cameras)
        bottom = np.array([m.name.startswith('under') for m in materials] + [False])
        road = np.array([m.name.startswith('road') for m in materials] + [False])
        for k, view in enumerate(scene.views):
            wrong = int((bottom[scene.draw(view, sorts)] & road[view[3]]).sum())
            if wrong > CHECK_WRONG:
                raise SystemExit('sample %d: the bottom of the track drawn over the road (%d pixels)' % (a + k // CHECK_STEPS, wrong))


def write_track_bin(path, fr):
    """'JTRK', u16 version, u16 samples, u16 pads, u16 reserved, fixed step (units), fixed half width (units), then each
    sample: position, forward, right, up (Saturn axes: Y down; 12 fixed), then each pad: u16 sample, u8 first lane, u8
    last lane, u8 reserved x4"""
    pads = [(s, (2 * h, 2 * h + 1)) for s, h in SPEED_PADS]
    step = float(np.linalg.norm(fr.pos[1] - fr.pos[0])) / UNIT
    out = b'JTRK' + struct.pack('>HHHH', 1, fr.n, len(pads), 0)
    out += struct.pack('>ii', fixed(step), fixed(LANES[-1] / UNIT))
    for i in range(fr.n):
        p = [c / UNIT for c in saturn_vector(fr.pos[i])]
        vals = p + list(saturn_vector(fr.fwd[i])) + list(saturn_vector(fr.right[i])) + list(saturn_vector(fr.up[i]))
        out += struct.pack('>12i', *[fixed(v) for v in vals])
    for s, lanes in sorted(pads):
        out += struct.pack('>HBBBBBB', s, min(lanes), max(lanes), 0, 0, 0, 0)
    with open(path, 'wb') as f:
        f.write(out)


# ------------------------------------------------------------------------------------------------------------------
def collect_smooth_normals(fr, mat, mat_far, gantries):
    """The normals of the faces at each corner (see SMOOTH_NORMALS): a build of the pieces as they are written (their
    faces cut in their final parts), its meshes thrown away"""
    global SMOOTH_COLLECT
    SMOOTH_NORMALS.clear()
    SMOOTH_COLLECT = True
    for a, b in chunk_bounds(fr):
        near, near_pylons = build_chunk(fr, a, b, mat, True)
        far, far_pylons = build_chunk(fr, a, b, mat_far, False, gantries)
        for g in gantries:
            if a <= g < b - 1:
                add_gantry(near, near_pylons, fr, g, mat)
                add_gantry(far, far_pylons, fr, g, mat_far)
    SMOOTH_COLLECT = False


def main():
    os.makedirs(CD, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    line = track_line.build()
    track_line.check(line)
    fr = Frames(line)
    global LIGHT
    mat = Materials()
    mat_far = FarMaterials(mat)
    far_ship = far_ship_mesh(mat_far)
    mat_far.write(os.path.join(CD, 'FAR.PAL'))
    level = jo_level.Level('Anti-gravity track')
    models = []
    instances = []
    embedded = set()
    total = [0, 0]
    gantries = gantry_samples(line)
    LIGHT = TrackLight(fr, gantries, mat.neon_lit)
    # (a first build measures the parts of the folded faces: then all the faces of a material are cut the same way)
    for a, b in chunk_bounds(fr):
        build_chunk(fr, a, b, mat, True)
        build_chunk(fr, a, b, mat_far, False, gantries)
    pylon_bias = int(round(PYLON_DEPTH_SAMPLES * float(np.linalg.norm(fr.pos[1] - fr.pos[0])) / UNIT))
    FLAT_PARTS.update(FLAT_NEEDED)
    collect_smooth_normals(fr, mat, mat_far, gantries)
    print('flat parts: %s' % FLAT_PARTS)
    check_views(fr, mat)
    pack = bytearray()
    for c, (a, b) in enumerate(chunk_bounds(fr)):
        near, near_pylons = build_chunk(fr, a, b, mat, True)
        far, far_pylons = build_chunk(fr, a, b, mat_far, False, gantries)
        for g in gantries:
            if a <= g < b - 1:
                add_gantry(near, near_pylons, fr, g, mat)
                add_gantry(far, far_pylons, fr, g, mat_far)
        pieces = [(near, 'N'), (far, 'F')]
        if near_pylons.quads:
            # (the far pylons: one sample out of 2 PYLON_EVERY, none in some pieces: the near ones from afar too)
            pieces += [(near_pylons, 'N')] + ([(far_pylons, 'F')] if far_pylons.quads else [])
        for mesh, kind in pieces:
            data = jo_mesh.write(mesh, embedded_names=embedded)
            for q in mesh.quads:
                for t in (q[1].texture,):
                    if t is not None:
                        embedded.add(t.name)
            # (the pieces in one file, each on 4 bytes: one read of the CD, see jo_3d_scene_load())
            pack += data + bytes(-len(data) % 4)
            total[0 if kind == 'N' else 1] += len(mesh.quads)
            models.append(dict(pack_size=len(data)))
        first_model = len(models) - len(pieces)
        instances.append(dict(model=first_model + 1, near_model=first_model))
        if len(pieces) == 4:
            instances.append(dict(model=first_model + 3, near_model=first_model + 2, depth_bias=pylon_bias))
        elif len(pieces) == 3:
            instances.append(dict(model=first_model + 2, depth_bias=pylon_bias))
    with open(os.path.join(CD, PACK), 'wb') as f:
        f.write(pack)
    for old in glob.glob(os.path.join(CD, 'T[NF][0-9][0-9].JOM')):
        os.remove(old)
    level.add('MODL', records=models)
    level.add('MPAK', header=dict(file=level.string(PACK), size=len(pack)))
    level.add('INST', records=instances)
    level.write(os.path.join(CD, 'TRACK.JOL'))
    write_track_bin(os.path.join(CD, 'TRACK.BIN'), fr)
    LIGHT = None
    stats = jo_model.convert(SHIP_MODEL, os.path.join(CD, 'SHIP.JOM'), scale=SHIP_SCALE, embed_textures=True, quiet=True)
    if stats['warnings'] or stats['triangles']:
        raise SystemExit('ship: %s, %d triangles' % (stats['warnings'], stats['triangles']))
    print('ship: %d quads' % stats['polygons'])
    with open(os.path.join(CD, 'SHIPF.JOM'), 'wb') as f:
        f.write(jo_mesh.write(far_ship))
    print('ship far: %d quads' % len(far_ship.quads))
    with open(os.path.join(CD, 'SHADOW.JOM'), 'wb') as f:
        f.write(jo_mesh.write(shadow_mesh()))
    Image.fromarray(T.flare()).save(os.path.join(CD, 'FLARE.TGA'))
    Image.fromarray(hud.big_font()).save(os.path.join(CD, 'HUDBIG.TGA'))
    sounds.write_all(CD)
    Image.fromarray(hud.small_font()).save(os.path.join(CD, 'HUDSML.TGA'))
    Image.fromarray(hud.big_font(hud.COUNT_W, hud.COUNT_H)).save(os.path.join(CD, 'HUDCNT.TGA'))
    gi, si, colors = vdp2_pictures()
    # (the images of RBG0 are given turned a quarter clockwise: see jo_vdp2_set_rbg0_plane_a_8bits_image())
    write_tga8(os.path.join(CD, 'GROUND.TGA'), np.rot90(gi, -1), colors)
    write_tga8(os.path.join(CD, 'SKY.TGA'), np.rot90(si, -1), colors)
    Image.fromarray(np.array(colors, np.uint8)[gi]).save(os.path.join(PREVIEW, 'ground.png'))
    Image.fromarray(np.array(colors, np.uint8)[si]).save(os.path.join(PREVIEW, 'sky.png'))
    print('track: %d samples, %.0f m, %d pieces, quads near %d far %d' % (fr.n, line['length'], len(chunk_bounds(fr)), total[0], total[1]))


if __name__ == '__main__':
    main()
