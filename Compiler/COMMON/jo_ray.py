#!/usr/bin/env python3
"""Ray tracing for the VDP2: a text that says what is in the picture becomes a file for jo_ray_tracing_load() (jo/ray_tracing.h).

    python3 jo_ray.py PICTURES.TXT OUT.RAY [--draft]        --draft: fast, for a first look

It writes OUT.PNG too: what will be on the screen. Two kinds of texts:

SCENES: any objects over a floor, with their reflections in each other and their shadows. They can move in a loop. The floor slides under them.

    scene GOLD MOON                     its name on the screen
    poses 48                            how many pictures for a loop (without this line: nothing moves; 128 at most)
    frames 2                            each one stays 2 images of the screen (slower)
    ball  chrome   0    floor  0.5  1       what, its matter, its place (right, up, forward), its size
    ball  gold     0    floor  0.5  0.46  orbit=1.8
    ball  red     -1.8  floor -1.6  0.36  bounce=1

  what: ball, box, ring, knot, cone, letter-j, letter-o, picture FILE.PNG (black on white, cut in the metal: a logo)
  matter: chrome, gold, copper, glass, or a paint: red, green, blue, orange, yellow, white, black, or 3 numbers as .8,.2,.1
  place: floor in the place of a number puts it on the floor. The camera sees from -3 to 3 to the right, from -2 to 2 forward
  then, if needed: thick=.2  high=1.5 (a box)  yaw=30  tilt=10  roll=45 (degrees)
  moves: turn=1 (around itself, turns for a loop; 1/4 is enough for a cube)  spin=1/3 (like a wheel)  orbit=1.8 (around its place: the distance)
         swing=30 (degrees)  bounce=1 (how high)  float=.1 (how high)  times=2 (how many times in a loop)  phase=.5 (starts at the half)

SHAPES: one object, seen from any side: the camera turns. It is round around the line from the eye to its middle.

    shape MIRROR IN GLASS
    ball glass 1                        parts in each other, their matter: mirror or glass, their size (1 at most)
    ball mirror .52

  parts: ball SIZE, ring SIZE THICK, bubble SIZE THICK, cylinder SIZE HALF_LENGTH, lens, dish, waves, cone, tube

For both, in the first lines: floor FILE.PNG (256 x 256 pixels, repeated) in the place of the marble. # starts a remark.

How it works: RBG0 shows the texel at the place start + coefficient x way, with a coefficient for each pixel and a color to add, one of 128 (see
ray_tracing.c). The rays are traced here once; when the floor slides, the mirrors stay right without computing anything.
"""
import hashlib
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from fractions import Fraction

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import jo_lz

# The file (see jo_ray_file in ray_tracing.c)
MAGIC, SHAPES, SCENES = b'JRY2', 0, 1
MOST, NAME, WIDTH, HEIGHT, MIDDLE_X, FOCAL, BAND = 16, 20, 320, 256, 160, 260, 8
PITCH, TEXELS, FARTHEST, COLORS = np.radians(17.), 48., 33., 128
SKY = 0x80000000
GAMMA = 1 / 1.9
# The light comes from the left, over the camera (y goes down)
LAMP = np.array((-.46, -.80, -.38))
LAMP /= np.linalg.norm(LAMP)


class RayError(Exception):
    """Something wrong in the text"""


def dot(a, b): return (a * b).sum(-1, keepdims=True)
def unit(v): return v / np.linalg.norm(v, axis=-1, keepdims=True)
def encode(c): return (np.clip(c, 0, 1) ** GAMMA * 255).astype(np.uint8)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def words(rgb):
    """Colors (0 to 1) of 15 bits"""
    q = np.clip(np.round(np.asarray(rgb, float) * 31), 0, 31).astype(int)
    return (0x8000 | q[..., 2] << 10 | q[..., 1] << 5 | q[..., 0]).astype('>u2').tobytes()


def reduced(rgb, count):
    """An image in a number of colors: its indexes, the colors (0 to 255)"""
    from PIL import Image
    q = Image.fromarray(rgb.reshape(1, -1, 3)).quantize(count, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
    return np.array(q)[0], np.array((q.getpalette() + [0] * count * 3)[:count * 3]).reshape(-1, 3)


def sky(d):
    """The color of the sky in a direction (y goes down), with a soft light over the scene"""
    up = np.clip(-d[..., 1:2], 0, 1)
    low, mid, high = np.array((1., 1., 1.)), np.array((.38, .60, .88)), np.array((.035, .12, .42))
    c = np.where(up < .10, low + (mid - low) * smooth(-.01, .10, up), mid + (high - mid) * smooth(.10, .42, up))
    s = dot(d, LAMP)
    return c * .97 + .03 * low + smooth(.955, .975, s) * np.array((1.3, 1.25, 1.1)) + smooth(.6, 1, s) ** 3 * np.array((.32, .28, .22))


# ---- The floor: slabs of marble -------------------------------------------------------------------------------------

def noise(size, octaves, seed):
    r = np.random.default_rng(seed)
    out, amp, total = np.zeros((size, size)), 1., 0.
    for o in octaves:
        g = r.random((o, o))
        t = np.arange(size) * o / size
        i = t.astype(int)
        f = t - i
        f = f * f * (3 - 2 * f)
        j = (i + 1) % o
        a = g[np.ix_(i, i)] * (1 - f) + g[np.ix_(i, j)] * f
        b = g[np.ix_(j, i)] * (1 - f) + g[np.ix_(j, j)] * f
        out += amp * (a * (1 - f[:, None]) + b * f[:, None])
        total += amp
        amp *= .62
    return out / total


class Marble:
    """White and black tiles of marble, each one from another place of the slab"""

    def __init__(self):
        self.noises = [noise(512, (8, 16, 32, 64, 128, 256), s) for s in range(4)]

    def grain(self, k, u, v, scale=1.):
        return self.noises[k][np.floor(v * scale * 2).astype(int) % 512, np.floor(u * scale * 2).astype(int) % 512]

    def slab(self, u, v, seed, base, vein, strength):
        """Veins along bent lines (u, v: texels, repeated each 512)"""
        a, b = (self.grain(seed % 4, u, v, .5) - .5) * 90, (self.grain((seed + 1) % 4, u, v, 1.) - .5) * 34
        w = np.pi / 128
        lines, fine = np.abs(np.sin((u * 1 + v * 2 + a + b) * w + seed)), np.abs(np.sin((u * 3 - v * 2 + a * 1.4 - b) * w + seed * 2))
        k = np.clip(1 - lines / .16, 0, 1) ** 1.5 * strength + np.clip(1 - fine / .10, 0, 1) * strength * .45
        cloud = self.grain((seed + 2) % 4, u, v, .5) - .5
        return (np.array(base) * (1 + .5 * cloud)[..., None]) * (1 - k[..., None]) + np.array(vein) * k[..., None]

    def colors(self, u, v, size=64., joint=.9):
        i, j = np.floor(u / size).astype(int), np.floor(v / size).astype(int)
        x, y = u - i * size, v - j * size
        s = (i * 7 + j * 13) % 32
        uu, vv = u + s * 37, v + s * 91
        white = self.slab(uu, vv, 1, (.80, .78, .74), (.30, .30, .33), .75)
        black = self.slab(vv, uu, 2, (.035, .037, .045), (.42, .38, .32), .8)
        edge = np.minimum(np.minimum(x, size - x), np.minimum(y, size - y))
        c = np.where(((i + j) % 2 == 0)[..., None], white, black) * (.93 + .14 * ((s * 11) % 7) / 6)[..., None]
        return np.clip(np.where((edge < joint)[..., None], np.array((.16, .15, .14)), c), .003, 1)


def floor_image(path, width, light):
    """The floor (256 lines of width texels, 0 to 255), a little darker: the light is added to it"""
    if path is None:
        marble, total, n = Marble(), 0., 4
        for i in range(n):
            for j in range(n):
                v, u = np.mgrid[0:256, 0:width].astype(float)
                total = total + marble.colors(u + (i + .5) / n, v + (j + .5) / n)
        return (encode(total / n / n) * light).astype(np.uint8)
    from PIL import Image
    with Image.open(path) as image:
        rgb = np.asarray(image.convert('RGB').resize((256, 256), Image.LANCZOS))
    return (np.tile(rgb, (1, width // 256, 1)) * light).astype(np.uint8)


# ---- The text -------------------------------------------------------------------------------------------------------

MIRROR, GLASS, MATTE = range(3)
MATTERS = {'chrome': (MIRROR, (.93, .94, .96)), 'mirror': (MIRROR, (.93, .94, .96)), 'gold': (MIRROR, (1., .71, .29)), 'copper': (MIRROR, (.95, .58, .40)),
           'glass': (GLASS, (.985, .995, .99)), 'red': (MATTE, (.62, .025, .02)), 'green': (MATTE, (.03, .34, .09)), 'blue': (MATTE, (.02, .11, .50)),
           'orange': (MATTE, (.80, .22, .02)), 'yellow': (MATTE, (.80, .52, .03)), 'white': (MATTE, (.72, .70, .66)), 'black': (MATTE, (.02, .02, .025))}
# What: its number for JoEngineRayTracer, its thickness by default, how high its middle is over the floor, its reach (for a size of 1)
THINGS = {'ball': (0, 0, 1.02, 1.), 'box': (1, .09, 1.03, 1.95), 'ring': (2, .43, 1.45, 1.45), 'knot': (3, .15, 1.2, 1.32), 'letter-j': (4, .24, 1.06, 1.55),
          'letter-o': (5, .24, .90, 1.55), 'cone': (6, .03, .04, 1.35), 'picture': (7, .20, 1.03, 1.60)}
STROKES = {'letter-j': .20, 'letter-o': .16}
CONE_ANGLE = .42
OPTIONS = ('thick', 'high', 'yaw', 'tilt', 'roll', 'turn', 'spin', 'orbit', 'swing', 'bounce', 'float', 'times', 'phase')
PARTS = {'ball': 1, 'ring': 2, 'bubble': 2, 'cylinder': 2, 'lens': 0, 'dish': 0, 'waves': 0, 'cone': 0, 'tube': 0}


def number(text):
    try:
        return float(Fraction(text)) if '/' in text else float(text)
    except (ValueError, ZeroDivisionError):
        raise RayError('"%s" is not a number' % text)


def matter_of(text):
    if text.lower() in MATTERS:
        return MATTERS[text.lower()]
    if text.count(',') == 2:
        return MATTE, tuple(number(t) for t in text.split(','))
    raise RayError('the matter "%s" is not known: %s' % (text, ', '.join(MATTERS)))


def read_thing(w, folder):
    """A thing of a scene: a dictionary"""
    t = {'what': w[0].lower(), 'file': ''}
    w = w[1:]
    if t['what'] == 'picture':
        if not w or not os.path.isfile(os.path.join(folder, w[0])):
            raise RayError('the file %s is not found: put it next to the text' % (w[0] if w else 'of the picture'))
        t['file'], w = os.path.join(folder, w[0]), w[1:]
    if len(w) < 5:
        raise RayError('%s: then its matter, its place (3 numbers) and its size, for example: ball gold 0 floor 0 1' % t['what'])
    t['matter'], t['color'] = matter_of(w[0])
    t['size'] = number(w[4])
    if not .02 <= t['size'] <= 3:
        raise RayError('the size %s: from .02 to 3' % w[4])
    for o in w[5:]:
        name, _, value = o.partition('=')
        if name.lower() not in OPTIONS or not value:
            raise RayError('"%s" is not known: %s' % (o, '= '.join(OPTIONS) + '='))
        t[name.lower()] = number(value)
    _, thick, high, reach = THINGS[t['what']]
    t.setdefault('thick', thick)
    up = {'box': t.get('high', 1.), 'ring': 1 + t['thick']}.get(t['what'], high)
    t['place'] = [number(w[1]), t['size'] * up + (0 if t['what'] == 'cone' else .005) if w[2].lower() == 'floor' else number(w[2]), number(w[3])]
    t['reach'] = t['size'] * {'box': math.hypot(1.42, t.get('high', 1.)), 'ring': 1 + t['thick']}.get(t['what'], reach)
    return t


def read_text(path):
    """What the text asks: (SHAPES or SCENES, the floor or None, [pictures])"""
    folder, floor, pictures, kind = os.path.dirname(os.path.abspath(path)), None, [], None
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    for k, line in enumerate(lines, 1):
        w = line.split('#')[0].split()
        if not w:
            continue
        key = w[0].lower()
        try:
            if key == 'floor':
                if len(w) > 1 and w[1].lower() != 'marble':
                    floor = os.path.join(folder, ' '.join(w[1:]))
                    if not os.path.isfile(floor):
                        raise RayError('the file %s is not found: put it next to the text' % ' '.join(w[1:]))
            elif key in ('scene', 'shape'):
                new = SCENES if key == 'scene' else SHAPES
                if kind not in (None, new):
                    raise RayError('shapes and scenes go in 2 different files')
                kind = new
                pictures.append({'name': (' '.join(w[1:]) or '%s %d' % (key, len(pictures) + 1)).upper(), 'poses': 1, 'frames': 1, 'things': []})
            elif not pictures:
                raise RayError('a line "scene NAME" or "shape NAME" comes first')
            elif key in ('poses', 'frames') and kind == SCENES:
                pictures[-1][key] = int(number(w[1])) if len(w) > 1 else 1
                if not 1 <= pictures[-1][key] <= 128:
                    raise RayError('%s: from 1 to 128' % key)
            elif kind == SCENES and key in THINGS:
                pictures[-1]['things'].append(read_thing(w, folder))
            elif kind == SHAPES and key in PARTS:
                if len(w) != 2 + PARTS[key]:
                    raise RayError('%s: then mirror or glass, then %d numbers' % (key, PARTS[key]))
                matter = matter_of(w[1])[0]
                if matter == MATTE:
                    raise RayError('a shape is made of mirror or glass')
                sizes = [number(n) for n in w[2:]]
                if min(sizes, default=1) <= 0 or (math.hypot(*sizes) if key == 'cylinder' else sum(sizes)) > 1.0001:
                    raise RayError('too big: a shape goes to 1 from its middle at most')
                pictures[-1]['things'].append((key, matter, sizes))
            else:
                raise RayError('"%s" is not known: %s' % (w[0], ', '.join(THINGS if kind == SCENES else PARTS)))
        except RayError as e:
            raise RayError('line %d: %s\n  %s' % (k, e, line.strip()))
    if not pictures:
        raise RayError('there is no line "scene NAME" or "shape NAME"')
    if len(pictures) > MOST:
        raise RayError('%d pictures, %d at most in a file' % (len(pictures), MOST))
    for p in pictures:
        if not p['things']:
            raise RayError('%s is empty' % p['name'])
        moves = kind == SCENES and any(o in t for t in p['things'] for o in ('turn', 'spin', 'orbit', 'swing', 'bounce', 'float'))
        if moves and p['poses'] == 1:
            raise RayError('%s moves: add a line "poses 48" (the pictures of a loop)' % p['name'])
        if not moves:
            p['poses'] = 1
    return kind, floor, pictures


# ---- The shapes -----------------------------------------------------------------------------------------------------
#
# A ray that meets a shape round around the axis from the eye to its middle stays in the plane of this axis and of its first direction. This plane
# cuts the floor along a line that goes through a fixed point, and the direction of this line is linear on the screen:
#   place on the floor = fixed point + coefficient x (matrix . pixel)

SHAPE_MIDDLE_Y, BALL, HOVER, INDEX = 110, 76, .16, 1.5
# The units of the coefficients (the matrix goes from -8 to 8), the largest one, how far the shape goes from the middle of the screen
SCALE, LARGEST, ASIDE_MOST, CELLS_MOST = 21.8, 1.5, 72, 450
SHAPE, LIGHT_X, LIGHT_WIDTH, FIRST_BAND, SHAPE_BANDS, FLOOR_DEPTH = 2 * BALL + 2, 76, 216, 4, 27, -32768
NEAR, MOST_HITS = 2e-4, 12
LAMP_LIGHT, SHAPE_FLOOR = .095, .80
DISTANCE = np.hypot(1, FOCAL / BALL)
EYE = np.array((0, -np.sin(PITCH), -np.cos(PITCH))) * DISTANCE
RIGHT, DOWN, FORWARD = np.array((1., 0, 0)), np.array((0, np.cos(PITCH), -np.sin(PITCH))), np.array((0, np.sin(PITCH), np.cos(PITCH)))
FLOOR = 1 + HOVER
FIXED = EYE - EYE * ((FLOOR - EYE[1]) / -EYE[1])
AXIS = EYE / DISTANCE
SPAN, GRID = 4., 400


def profile(name, sizes):
    """A distance (negative inside) for a place along the axis (s, toward the eye) and a distance from the axis (r), in the ball of radius 1"""
    ball = lambda s, r, radius, middle=0.: np.hypot(s - middle, r) - radius
    if name == 'ball':
        return lambda s, r: ball(s, r, sizes[0])
    if name == 'ring':
        return lambda s, r: np.hypot(s, r - sizes[0]) - sizes[1]
    if name == 'bubble':
        return lambda s, r: np.abs(ball(s, r, sizes[0])) - sizes[1]
    if name == 'cylinder':
        return lambda s, r: np.maximum(np.abs(s) - sizes[1], r - sizes[0])
    if name == 'lens':
        back = np.sqrt(1.55 ** 2 - .82 ** 2)
        return lambda s, r: np.maximum(ball(s, r, 1.55, -back), ball(s, r, 1.55, back))
    if name == 'dish':
        return lambda s, r: np.maximum(np.abs(np.hypot(s - .80, r) - 1.15) - .04, s - .08)
    if name == 'waves':
        # (its distance is shorter than the true one: the slope of the waves)
        return lambda s, r: np.maximum(np.abs(s - .045 * np.cos(r * 2 * np.pi / .32) * np.clip((1 - r) / .2, 0, 1) * (s > 0)) - .07, r - .95) * .72
    if name == 'cone':
        a = np.radians(52.)
        return lambda s, r: np.maximum(np.maximum((s - .60) * np.sin(a) + r * np.cos(a), -.18 - s), r - .97)
    return lambda s, r: np.maximum(np.abs(s) - .60, np.abs(r - .72) - .05)


def pixels(dx, dy):
    y, x = np.mgrid[0:HEIGHT, 0:WIDTH].astype(float)
    return (x + dx - MIDDLE_X)[..., None] * RIGHT + (y + dy - SHAPE_MIDDLE_Y)[..., None] * DOWN + FOCAL * FORWARD


def fresnel(c, f0=.04): return f0 + (1 - f0) * (1 - np.clip(c, 0, 1)) ** 5


def profile_place(p):
    s = p @ AXIS
    return s, np.linalg.norm(p - s[:, None] * AXIS, axis=1)


def normals(shape, p):
    """From the slope of the profile: exactly in the plane of the axis"""
    s, r = profile_place(p)
    e = 1e-5
    a, b = shape(s + e, r) - shape(s - e, r), shape(s, r + e) - shape(s, np.abs(r - e))
    out = (p - s[:, None] * AXIS) / np.maximum(r, 1e-9)[:, None]
    return unit(a[:, None] * AXIS + b[:, None] * out)


def march(parts, p, d):
    """The next surface along each ray: hit, place, part"""
    count = len(p)
    hit, part, p, live = np.zeros(count, bool), np.zeros(count, int), p.copy(), np.arange(count)
    for _ in range(400):
        if not len(live):
            break
        s, r = profile_place(p[live])
        far = np.stack([np.abs(f(s, r)) for f, m in parts])
        best, k = far.argmin(0), far.min(0)
        done = k < NEAR * .5
        hit[live[done]] = True
        part[live[done]] = best[done]
        live, k = live[~done], k[~done]
        p[live] += d[live] * k[:, None]
        # (out of the ball of radius 1, and away from it)
        live = live[~(((p[live] ** 2).sum(1) > 1.05) & ((p[live] * d[live]).sum(1) > 0))]
    return hit, p, part


def trace(parts, start, d):
    """The rays after the shape (unit directions): hit, start, direction, normal of the first surface, glass there, light kept"""
    # (from the ball of radius 1: the rays that miss it do not meet the shape)
    b = (start * d).sum(1)
    delta = b * b - (start * start).sum(1) + 1.0201
    go = np.nonzero(delta > 0)[0]
    p, e, n = start.copy(), d.copy(), np.zeros_like(d)
    hits, glass, keep, inside = np.zeros(len(d), int), np.zeros(len(d), bool), np.ones(len(d)), np.zeros(len(d), bool)
    p[go] += e[go] * np.maximum(-b[go] - np.sqrt(delta[go]), 0)[:, None]
    for _ in range(MOST_HITS):
        hit, q, part = march(parts, p[go], e[go])
        go, q, part = go[hit], q[hit], part[hit]
        if not len(go):
            break
        w, mirror = np.zeros((len(go), 3)), np.zeros(len(go), bool)
        for k, (f, matter) in enumerate(parts):
            if (part == k).any():
                w[part == k] = normals(f, q[part == k])
            mirror |= (part == k) & (matter == MIRROR)
        first = hits[go] == 0
        n[go[first]] = w[first]
        glass[go[first]] = ~mirror[first]
        hits[go] += 1
        v = e[go]
        w = w * np.where((v * w).sum(1) > 0, -1., 1.)[:, None]
        c, ratio = -(v * w).sum(1), np.where(inside[go], INDEX, 1 / INDEX)
        k = 1 - ratio ** 2 * (1 - c * c)
        back = mirror | (k < 0)
        through = ratio[:, None] * v + (ratio * c - np.sqrt(np.maximum(k, 0)))[:, None] * w
        keep[go] *= np.where(mirror, .97, np.where(k < 0, 1, 1 - fresnel(np.where(inside[go], np.sqrt(np.maximum(k, 0)), c))))
        e[go] = unit(np.where(back[:, None], v + 2 * c[:, None] * w, through))
        inside[go] ^= ~back
        # (on the good side of the surface: the march starts again from there)
        p[go] = q + w * np.where(back, NEAR * 2, -NEAR * 2)[:, None]
    return hits > 0, p, e, n, glass, keep


def shape_light(parts, photons):
    """The light on the floor (a grid around the shape): a soft shadow, and the light that the shape sends there"""
    v, u = (np.mgrid[0:GRID, 0:GRID] + .5) / GRID * 2 * SPAN - SPAN
    p = np.stack((u, np.full_like(u, FLOOR), v), -1).reshape(-1, 3)
    out = np.zeros(len(p))
    a = unit(np.cross(LAMP, (0, 0, 1.)))
    b = np.cross(LAMP, a)
    for i in range(12):
        t, r = i * 2.39996, .13 * np.sqrt((i + .5) / 12)
        l = unit(LAMP + r * np.cos(t) * a + r * np.sin(t) * b)
        h = p @ l
        go = np.nonzero((p * p).sum(1) - h * h < 1.02)[0]
        q = p[go] - l * (h[go] + 1.02)[:, None]
        free = np.ones(len(p), bool)
        free[go] = ~march(parts, q, np.broadcast_to(l, q.shape))[0]
        out += free / 12.
    r = np.random.default_rng(1)
    radius, t = 1.01 * np.sqrt(r.random(photons)), r.random(photons) * 2 * np.pi
    o = (radius * np.cos(t))[:, None] * a + (radius * np.sin(t))[:, None] * b + LAMP * 1.6
    hit, q, e, n, glass, keep = trace(parts, o, unit(r.normal(size=o.shape) * .035 - LAMP))
    good = hit & (e[:, 1] > .05)
    q, e, keep = q[good], e[good], keep[good]
    k = (FLOOR - q[:, 1]) / e[:, 1]
    g = np.histogram2d(q[:, 2] + e[:, 2] * k, q[:, 0] + e[:, 0] * k, bins=GRID, range=((-SPAN, SPAN), (-SPAN, SPAN)), weights=keep)[0]
    g /= photons / (np.pi * 1.01 ** 2) * -LAMP[1] * (2 * SPAN / GRID) ** 2
    # (few photons: a small blur)
    for _ in range(2):
        g = (np.roll(g, 1, 0) + 2 * g + np.roll(g, -1, 0)) / 4
        g = (np.roll(g, 1, 1) + 2 * g + np.roll(g, -1, 1)) / 4
    hidden = 1 - (.25 if parts[0][1] == GLASS else .6) * np.exp(-(np.hypot(u, v) / .55) ** 4)
    return np.minimum((.50 + .50 * (out.reshape(GRID, GRID) + g * 1.1)) * hidden, 2.4)


def light_at(p, grid):
    x = np.clip((p[..., 0] + SPAN) / SPAN / 2 * GRID - .5, 0, GRID - 1.001)
    y = np.clip((p[..., 2] + SPAN) / SPAN / 2 * GRID - .5, 0, GRID - 1.001)
    i, j = y.astype(int), x.astype(int)
    y, x = y - i, x - j
    return ((grid[i, j] * (1 - x) + grid[i, j + 1] * x) * (1 - y) + (grid[i + 1, j] * (1 - x) + grid[i + 1, j + 1] * x) * y)[..., None]


def haze(p, start): return 1 - np.exp(-(np.linalg.norm(p - start, axis=-1, keepdims=True) / 17.) ** 2)


def shade(d, parts, grid):
    """For each ray: the floor seen (0 or 1), the light added to it (0 to 1, as it is on the screen), the color of the sky"""
    d = unit(d)
    form = d.shape
    d = d.reshape(-1, 3)
    hit, p, e, n, glass, keep = trace(parts, np.broadcast_to(EYE, d.shape).copy(), d)
    keep = keep[:, None]
    k = (FLOOR - p[:, 1:2]) / np.where(np.abs(e[:, 1:2]) < 1e-6, 1e-6, e[:, 1:2])
    q, down = p + k * e, e[:, 1:2] > 1e-6
    far, l = np.where(down, haze(q, p), 1), light_at(np.where(down, q, 0), grid)
    mirror, f = d - 2 * dot(d, n) * n, fresnel(-dot(d, n))
    s = np.where(mirror[:, 1:2] < 0, sky(mirror), .28)
    shine = np.where((hit & glass)[:, None], f * s + 1.6 * smooth(.985, .995, dot(mirror, LAMP)), 0)
    added = np.maximum(l - .5, 0) * 2 * LAMP_LIGHT * keep * (1 - far) + far ** .95 * keep + shine.mean(1, keepdims=True) ** .7 * .9
    return (down.astype(float).reshape(form[:-1]), np.where(down, np.minimum(added, 1), 0).reshape(form[:-1]),
            np.where(down, 0, sky(e) * keep + shine).reshape(form))


def shape_rays(parts):
    """The coefficient of each pixel, where it is good, the pixels that meet the shape"""
    d = pixels(0, 0)
    hit, p, e, n, glass, keep = trace(parts, np.broadcast_to(EYE, d.shape).reshape(-1, 3).copy(), unit(d).reshape(-1, 3))
    hit, p, e = hit.reshape(d.shape[:2]), p.reshape(d.shape), e.reshape(d.shape)
    k = (FLOOR - p[..., 1]) / np.where(np.abs(e[..., 1]) < 1e-9, 1e-9, e[..., 1])
    q = p + k[..., None] * e - FIXED
    # The direction on the floor: what is left of the ray without the axis from the eye to the middle
    way = d - EYE * (d[..., 1:2] / EYE[1])
    c = (q * way).sum(-1) / np.maximum((way * way).sum(-1), 1e-9)
    # On the axis, the ray does not move sideways: any coefficient is right except 0 (the sky). Take the one of the next pixel
    c = np.where(np.linalg.norm(way, axis=-1) > 1e-3, c, np.roll(c, 1, 1))
    return c, (e[..., 1] > 1e-3) & (np.linalg.norm(q, axis=-1) < FARTHEST), hit


def shape_picture(parts, samples, photons):
    """The pixels of the sky, their colors, the light added to the other ones"""
    floor = added = color = 0.
    grid = shape_light(parts, photons)
    for i in range(samples):
        for j in range(samples):
            u, v, w = shade(pixels((i + .5) / samples, (j + .5) / samples), parts, grid)
            floor, added, color = floor + u, added + v, color + w
    # (the floor too far for a coefficient is white, as the mist)
    n = samples ** 2
    return floor < n / 2, np.where((floor == n)[..., None], 1, color / np.maximum(n - floor, 1)[..., None]), added / np.maximum(floor, 1)


def make_shape(picture, floor_depths, floor_lights, draft):
    """A shape of the file: its colors, then its bands (each one compressed: it is decompressed and shown in a frame), what is seen"""
    parts = [(profile(name, sizes), matter) for name, matter, sizes in picture['things']]
    c, good, hit = shape_rays(parts)
    y, x = np.mgrid[0:HEIGHT, 0:WIDTH]
    disc = np.hypot(x - MIDDLE_X, y - SHAPE_MIDDLE_Y) < BALL + .5
    if (hit & ~disc).any():
        raise RayError('%s: a shape goes to 1 from its middle at most' % picture['name'])
    opaque, rgb, added = shape_picture(parts, 1 if draft else 4, 100000 if draft else 1500000)
    opaque |= disc & ~good
    levels = np.round(added * (COLORS - 1)).astype(int)
    around = np.clip(np.minimum(np.minimum(x - LIGHT_X, LIGHT_X + LIGHT_WIDTH - 1 - x), SHAPE_BANDS * BAND - 1 - y) / 20, 0, 1)
    # (the shadow ends softly before the end of the table)
    levels = np.where(disc, levels, np.round(floor_lights[:, None] + (levels - floor_lights[:, None]) * around)).astype(int)
    levels[opaque] = 0
    c = np.clip(c, -LARGEST, LARGEST) * SCALE * 65536
    shift = 0
    while (disc & ~opaque).any() and np.abs(c[disc & ~opaque]).max() / 2 ** shift > 32766:
        shift += 1
    depths = np.where(disc & hit, np.where(opaque, 0, np.round(c / 2 ** shift)), FLOOR_DEPTH).astype(int)
    index = np.zeros(opaque.shape, int)
    q, p = reduced(encode(rgb)[opaque], 255)
    index[opaque] = q + 1
    cells, data, left = {bytes(64): 0}, [], MIDDLE_X - SHAPE // 2
    for band in range(SHAPE_BANDS):
        lines, numbers, new = slice(band * BAND, (band + 1) * BAND), [], b''
        for cell in index[lines].astype(np.uint8).reshape(BAND, WIDTH // 8, 8).swapaxes(0, 1).reshape(-1, 64):
            b = cell.tobytes()
            if b not in cells:
                cells[b] = len(cells)
                new += b
            numbers.append(cells[b])
        part = np.array(numbers).astype('>u2').tobytes() + struct.pack('>HH', len(cells) - len(new) // 64, len(new) // 64)
        if band >= FIRST_BAND:
            part += depths[lines, left:left + SHAPE].astype('>i2').tobytes() + levels[lines, LIGHT_X:LIGHT_X + LIGHT_WIDTH].astype(np.uint8).tobytes()
        part = jo_lz.compress(part + new)
        data.append(part + b'\0' * (-len(part) % 4))
    if len(cells) > CELLS_MOST:
        raise RayError('%s: too much sky in its reflections (%d cells, %d at most)' % (picture['name'], len(cells), CELLS_MOST))
    places = [0]
    for part in data:
        places.append(places[-1] + len(part))
    out = struct.pack('>i', shift) + words(p / 255.) + b'\0\0' + struct.pack('>%di' % len(places), *places) + b''.join(data)
    around = np.ones(opaque.shape, bool)
    around[FIRST_BAND * BAND:SHAPE_BANDS * BAND, LIGHT_X:LIGHT_X + LIGHT_WIDTH] = False
    seen = np.where(depths == FLOOR_DEPTH, floor_depths[:, None] / 65536, depths * 2. ** shift / 65536)
    return out, (opaque, np.vstack((np.zeros((1, 3), int), p))[index], seen, np.where(around, floor_lights[:, None], levels))


def make_shapes(floor, pictures, draft, say):
    """The file of the shapes: (what is common, [(name, data)], [pictures of what is seen])"""
    rgb = floor_image(floor, 512, SHAPE_FLOOR)
    ground, floor_colors = reduced(rgb, 255)
    ground = (ground + 1).astype(np.uint8).reshape(256, 512)
    # The floor around the shape: a coefficient and a light per line
    middle, height = pixels(0, 0)[:, WIDTH // 2], FLOOR - EYE[1]
    seen = middle[:, 1] > height * FOCAL / FARTHEST
    c = np.where(seen, height / np.maximum(middle[:, 1], 1e-9), 0)
    far = haze(unit(middle) * (c * np.linalg.norm(middle, axis=1))[:, None], 0)[:, 0]
    floor_depths = np.round(c * SCALE * 65536).astype(int)
    floor_lights = np.where(seen, np.round(np.minimum(LAMP_LIGHT * (1 - far) + far ** .95, 1) * (COLORS - 1)), 0).astype(int)
    # The colors to add: a warm light, then white
    t = np.arange(COLORS) / (COLORS - 1)
    ramp = np.stack((t ** .90, t ** .96, t ** 1.04), -1)
    back = encode(sky(unit(pixels(0, 0)[:, 0])))
    made, shown = [], []
    w = pixels(0, 0)
    w = w - EYE * (w[..., 1:2] / EYE[1])
    for k, p in enumerate(pictures):
        say('%d/%d %s' % (k + 1, len(pictures), p['name']))
        data, (opaque, colors, depths, levels) = make_shape(p, floor_depths, floor_lights, draft)
        made.append((p['name'], data))
        q = (FIXED + depths[..., None] / SCALE * w) * TEXELS
        texel = ground[np.floor(q[..., 2]).astype(int) % 256, np.floor(q[..., 0]).astype(int) % 512].astype(int) - 1
        image = np.where(opaque[..., None], colors, np.minimum(floor_colors[texel] + ramp[levels] * 255, 255))
        shown.append(np.where((~opaque & ~seen[:, None] & (depths == 0))[..., None], back[:, None], image).astype(np.uint8)[:240])
    way = lambda v: v - EYE * (v[1] / EYE[1])
    fixed = lambda v: int(round(v * 65536))
    axes = [v * TEXELS / SCALE for v in (RIGHT[0], way(DOWN)[2], way(FORWARD)[2])]
    # The shape beside the middle of the screen, for a pixel: the way changes with the lines, the fixed point moves
    aside = (-RIGHT[0] * FORWARD[2] / FORWARD[1] / FOCAL * TEXELS / SCALE, (FLOOR - EYE[1]) / (FOCAL * FORWARD[1]) * TEXELS)
    around = np.where(seen, floor_lights << 24 | floor_depths, SKY).astype('>u4').tobytes()
    common = words(ramp) + words(back / 255.) + around + words(np.vstack((floor_colors / 255., np.zeros((1, 3)))))
    own = struct.pack('>6i', *[fixed(v) for v in axes], fixed(FIXED[2] * TEXELS), *[fixed(v) for v in aside]) + ground.tobytes()
    return common, own, made, shown, 0, 0


# ---- The scenes -----------------------------------------------------------------------------------------------------
#
# place on the floor = move + coefficient x way, with the same way for all the pixels. The texture repeats (256 x 256 texels in planes of 2048 x 2048),
# so the line of all the coefficients goes round it and passes near each of its texels: a coefficient is the address of any texel. The planes are the
# floor in 7 matters: in the light, darker (3 of them), in gold, in dark gold, black. A color is added to each pixel: the light, the mist, and over the
# black all what does not move.

SCENE_MIDDLE_Y, EYE_Y, EYE_Z = 112, 2.60, -5.70
# The part of the screen with a coefficient for each pixel, its bands
LEFT, AREA, SCENE_BANDS = 16, 288, 28
VX, VY, AROUND_SCALE, PERIOD, PLANE, ROWS = 4000, 8, 4, 256, 512, 4
SCENE_FLOOR = .84
LEVELS = np.array(((1, 1, 1), (.76, .765, .78), (.54, .55, .57), (.30, .31, .33), (.98, .83, .52), (.56, .46, .28), (0, 0, 0)))
GREYS, GOLD, DARK_GOLD, BLACK = 4, 4, 5, 6
# The colors to add: the greys, then the ones that are needed the most, then the ones seen in a metal (jo_ray_tracing_set_metal() changes them)
WHITES, METALS_LEAST, METALS_MOST, TRACED = 32, 16, 56, 11
LINES = SCENE_BANDS * BAND
PICTURE_SIDE, PICTURE_SPAN = 160, 1.25
# A pose keeps the pixels of the one before when they are this close: the color, the place (texels)
COLOR_KEPT, TEXEL_KEPT, JOIN = .035, .6, 3
POSES_MOST, POSE_PARTS, SKY_CODE = 128, 8, 128
# The memory of the console for the poses, the pixels that its slave CPU writes in a frame
POSES_BYTES_MOST, FRAME_PIXELS = 1200 * 1024, 5000


def coefficients(u, v, matter):
    """For each place (texels of the floor), the coefficient (16 bits after the point) whose texel is the nearest"""
    v = np.mod(v, PERIOD) + matter % ROWS * PLANE
    v = np.where(v >= 1024, v - 2048, v)
    u = np.mod(u, PERIOD) + matter // ROWS * PLANE
    wide = 2 * PLANE
    k = np.round(v * 65536 / VY)
    turn = wide * 65536 / VX
    miss = np.mod(u - k * VX / 65536 + wide / 2, wide) - wide / 2
    best = last = None
    # (the last ones go out of the numbers: the turn before)
    for t in (0, -1, 1):
        c = np.round(k + (miss / wide + t) * turn).astype(int)
        e = np.abs(c - k) + np.where((c < -(1 << 23)) | (c >= 1 << 23), 1e9, 0)
        best, last = (c, e) if best is None else (np.where(e < last, c, best), np.minimum(e, last))
    return best


BLACK_K = int(coefficients(np.array([8.]), np.array([8.]), np.array([BLACK]))[0]) & 0xFFFFFF


def edge_distances(path):
    """A picture (black on white, or its transparency) as distances to its edge, for JoEngineRayTracer"""
    from PIL import Image
    n = PICTURE_SIDE * 2
    with Image.open(path) as image:
        image = image.convert('RGBA')
    white = Image.new('RGBA', image.size, (255, 255, 255, 255))
    white.alpha_composite(image)
    grey = np.asarray(white.convert('L')) < 128
    ys, xs = np.nonzero(grey)
    if not len(ys):
        raise RayError('%s is all white: the picture is what is black' % os.path.basename(path))
    grey = grey[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    k = n / PICTURE_SPAN / max(grey.shape)
    size = max(int(grey.shape[1] * k), 1), max(int(grey.shape[0] * k), 1)
    small = np.asarray(Image.fromarray(grey.astype(np.uint8) * 255).resize(size, Image.LANCZOS)) > 127
    ink = np.zeros((n, n), bool)
    top, left = (n - size[1]) // 2, (n - size[0]) // 2
    ink[top:top + size[1], left:left + size[0]] = small

    def far(solid):
        """The distance to the nearest solid point: along the lines, then along the columns"""
        x = np.arange(n, dtype=float)
        square = (x[:, None] - x[None]) ** 2
        rows = np.stack([np.where(line, 0, 1e9) for line in solid])
        rows = np.stack([(square + r[None]).min(1) for r in rows])
        return np.sqrt(np.stack([(square + c[None]).min(1) for c in rows.T], 1))
    d = (far(ink) - far(~ink)) * 2 * PICTURE_SPAN / n
    return d.reshape(PICTURE_SIDE, 2, PICTURE_SIDE, 2).mean((1, 3)).astype('<f4')


def pose_lines(scene, part, folder):
    """The things at a moment of the loop (0 to 1), as JoEngineRayTracer reads them"""
    out = []
    for k, t in enumerate(scene['things']):
        shape = THINGS[t['what']][0]
        time = (part * t.get('times', 1) + t.get('phase', 0)) % 1
        wave, one = math.sin(2 * math.pi * time), 2 * math.pi * ((part + t.get('phase', 0)) % 1)
        x, y, z = t['place']
        if 'orbit' in t:
            x, z = x + t['orbit'] * math.sin(2 * math.pi * time), z - t['orbit'] * math.cos(2 * math.pi * time)
        y += 4 * time * (1 - time) * t.get('bounce', 0) + wave * t.get('float', 0)
        yaw = math.radians(t.get('yaw', 0) + t.get('swing', 0) * wave) + t.get('turn', 0) * one
        a, b = {'box': (t['thick'] * t['size'], t.get('high', 1.)), 'ring': (t['thick'] * t['size'], 0), 'knot': (t['thick'], 0),
                'cone': (t['thick'], CONE_ANGLE), 'ball': (0, 0)}.get(t['what'], (STROKES.get(t['what'], 0), t['thick']))
        values = [x, y, z, t['size'], a, b, yaw, math.radians(t.get('tilt', 0)), math.radians(t.get('roll', 0)) + t.get('spin', 0) * one, *t['color'], t['reach'] + .02]
        name = os.path.join(folder, 'picture%d.bin' % k) if t['file'] else '-'
        out.append('%d %d %s %s' % (shape, t['matter'], ' '.join('%.5f' % (v + 0.) for v in values), name))
    return '\n'.join(out) + '\n'


def tracer(folder):
    """The program that traces: with the engine on Windows, compiled here on Linux and macOS"""
    if os.name == 'nt':
        path = os.path.join(HERE, '..', 'WINDOWS', 'Other Utilities', 'JoEngineRayTracer.exe')
        if not os.path.isfile(path):
            raise RayError('JoEngineRayTracer.exe is missing in Compiler\\WINDOWS\\Other Utilities')
        return os.path.normpath(path)
    source = os.path.join(HERE, 'JoEngineRayTracer.c')
    with open(source, 'rb') as f:
        path = os.path.join(folder, 'tracer_' + hashlib.sha1(f.read()).hexdigest()[:12])
    if not os.path.isfile(path):
        cc = next((c for c in ('cc', 'gcc', 'clang') if shutil.which(c)), None)
        if cc is None:
            raise RayError('a C compiler is needed: sudo apt install gcc (macOS: xcode-select --install)')
        subprocess.check_call([cc, '-O3', '-ffast-math', '-o', path + '.new', source, '-lm'])
        os.replace(path + '.new', path)
    return path


def trace_poses(scene, folder, draft, say):
    """All the poses of a scene, traced by several programs at the same time. They are kept: a text changed a little is made faster"""
    program = tracer(folder)
    samples, photons = ('1', '100000') if draft else ('4', '2000000')
    for k, t in enumerate(scene['things']):
        if t['file']:
            with open(t['file'], 'rb') as f:
                name = os.path.join(folder, 'picture_%s.bin' % hashlib.sha1(f.read()).hexdigest()[:12])
            if not os.path.isfile(name):
                edge_distances(t['file']).tofile(name)
            t['distances'] = name
    names, wanted = [], {}
    for i in range(scene['poses']):
        text = pose_lines(scene, i / scene['poses'], folder)
        for k, t in enumerate(scene['things']):
            if t['file']:
                text = text.replace(os.path.join(folder, 'picture%d.bin' % k), t['distances'])
        name = os.path.join(folder, 'pose_%s.npy' % hashlib.sha1((program + samples + photons + text).encode()).hexdigest()[:20])
        names.append(name)
        if not os.path.isfile(name):
            wanted[name] = text
    running, left, done = [], list(wanted.items()), 0
    while left or running:
        while left and len(running) < max(os.cpu_count() or 1, 1):
            name, text = left.pop(0)
            with open(name + '.txt', 'w') as f:
                f.write(text)
            running.append((name, subprocess.Popen([program, name + '.txt', name + '.bin', samples, photons])))
        name, p = running.pop(0)
        if p.wait():
            raise RayError('JoEngineRayTracer failed on %s' % scene['name'])
        data = np.fromfile(name + '.bin', '<f4').reshape(HEIGHT, WIDTH, TRACED)[:LINES, LEFT:LEFT + AREA]
        with open(name + '.new', 'wb') as f:
            np.save(f, data)
        os.replace(name + '.new', name)
        os.remove(name + '.txt')
        os.remove(name + '.bin')
        done += 1
        if done % 8 == 0 or done == len(wanted):
            say('   pose %d/%d' % (done, len(wanted)))
    return names


class SceneMaker:
    """What the scenes of a file share: the floor, the view of the floor around, the 128 colors to add"""

    def __init__(self, floor):
        rgb = floor_image(floor, PERIOD, SCENE_FLOOR)
        index, colors = reduced(rgb, 254)
        self.index, self.colors = (index.reshape(PERIOD, PERIOD) + 1).astype(np.uint8), colors / 255.
        # (the mean colors of its light part and of its dark part)
        grey = rgb.astype(float).mean(-1)
        light = grey > grey.mean()
        self.tiles = (rgb[light].mean(0) / 255, rgb[~light].mean(0) / 255) if light.any() and not light.all() else (rgb.mean((0, 1)) / 255,) * 2
        y, x = np.mgrid[0:HEIGHT, 0:WIDTH]
        self.noise = np.mod(52.9829189 * np.mod(.06711056 * x + .00583715 * y, 1), 1)[:LINES, LEFT:LEFT + AREA]
        down, way = np.array((0, -np.cos(PITCH), -np.sin(PITCH))), np.array((0, -np.sin(PITCH), np.cos(PITCH)))
        line = (np.arange(HEIGHT) - SCENE_MIDDLE_Y)[:, None] * down + FOCAL * way
        fall = np.maximum(-line[:, 1], 1e-6)
        far = np.linalg.norm(line, axis=1) * EYE_Y / fall
        self.seen = (line[:, 1] < 0) & (far < FARTHEST)
        self.mist = np.where(self.seen, (1 - np.exp(-(far / 9.5) ** 3)) ** (1.7 * GAMMA), 0)
        self.around = np.where(self.seen, np.round(EYE_Y * TEXELS / fall / AROUND_SCALE * 65536), 0).astype(int)
        self.sky = encode(sky(unit(np.stack((0 * line[:, 0], -line[:, 1], line[:, 2]), -1)))) / 255.
        ax, ay = np.meshgrid(np.arange(AREA) + LEFT, np.arange(LINES))
        self.side = np.clip(np.minimum(np.minimum(ax - LEFT, LEFT + AREA - 1 - ax), LINES - 1 - ay) / 24, 0, 1)[..., None]
        self.straight = (ax - MIDDLE_X) * EYE_Y / fall[ay], EYE_Z + line[ay, 2] * EYE_Y / fall[ay]
        self.ramp, self.metals = None, 0

    def pose(self, name):
        """What is seen: kind, matter, color added, place on the floor, how wide a pixel is there, is it seen in a metal"""
        s = np.load(name).astype(float)
        kind, keep, more, wide, metal = s[..., 0], s[..., 3:6], s[..., 6:9], s[..., 9], (s[..., 10] >= .5) & (s[..., 0] > 0)
        # Less contrast where a pixel covers several tiles: their mean color takes the place of a part of the floor
        left = np.where(kind == 1, np.exp(-2 * (np.pi * wide / 1.45) ** 2), 1)[..., None]
        keep, more = keep * left, more + (self.tiles[0] + self.tiles[1]) / 2 * keep * (1 - left)
        # (the floor seen directly is the one of the parameters A near the sides of the area)
        direct = (kind == 1) & (np.abs(s[..., 1] - self.straight[0]) < 2e-2) & (np.abs(s[..., 2] - self.straight[1]) < 2e-2)
        part, lines = np.where(direct[..., None], self.side, 1), self.mist[:LINES, None, None]
        keep, more = 1 + (keep - 1) * part, lines + (more - lines) * part
        matter, add = self.choose(kind, keep, more, metal)
        kind = kind.astype(int)
        return tuple(a.astype(t) for a, t in zip((kind, np.where(kind == 1, matter, BLACK), add.clip(0, 1), s[..., 1] * TEXELS, s[..., 2] * TEXELS, wide, metal),
                                                 ('i4', 'i4', 'f4', 'f4', 'f4', 'f4', bool)))

    def choose(self, kind, keep, more, metal):
        """The matter of each pixel and the color to add, the nearest to what is seen on the light and on the dark part of the floor"""
        matter, add, floor, mean = np.full(kind.shape, BLACK), more.copy(), kind == 1, keep.mean(-1)
        grey = (keep.max(-1) - keep.min(-1) < .12 * np.maximum(mean, .3)) & ~metal
        # Without color: one of the 2 nearest levels, more often the nearest one
        steps = np.append(LEVELS.mean(-1)[:GREYS], 0)
        low = np.clip(sum((mean < s).astype(int) for s in steps[:-1]), 1, GREYS)
        up = (mean - steps[low]) / (steps[low - 1] - steps[low]) > self.noise
        m, w = np.where(up, low - 1, np.where(low == GREYS, BLACK, low)), floor & grey
        matter[w] = m[w]
        best = np.full(kind.shape, 1e9)
        for m in range(len(LEVELS)):
            a = np.clip(sum(t * (keep - LEVELS[m]) + more for t in self.tiles) / 2, 0, 1)
            e = sum((((t * keep + more).clip(0, 1) - (t * LEVELS[m] + a).clip(0, 1)) ** 2).sum(-1) for t in self.tiles)
            if m in (GOLD, DARK_GOLD):
                e = e * (.7 + .6 * self.noise)
            # (only what is seen in a metal changes with it)
            w = floor & ~grey & (e < best) & ((metal == (m in (GOLD, DARK_GOLD))) | (m == BLACK))
            matter[w], add[w], best[w] = m, a[w], e[w]
        return matter, add

    def make_ramp(self, names):
        """The 128 colors to add, for all the scenes: 32 greys, then the ones that are needed the most, then the ones of the metals"""
        poses = [(p[2][p[0] > 0], p[6][p[0] > 0]) for p in map(self.pose, names)]
        pool, metal = np.concatenate([p[0] for p in poses]).astype(float), np.concatenate([p[1] for p in poses])
        white = np.linspace(0, 1, WHITES)[:, None] * np.ones(3)
        r = np.random.default_rng(1)
        in_metal = pool[metal & (pool.max(-1) >= .02)]
        pool = pool[~metal & (np.abs(pool - pool.mean(-1, keepdims=True)).max(-1) >= .02)]
        if len(in_metal) >= COLORS:
            self.metals = int(np.clip((COLORS - WHITES) * len(in_metal) / (len(in_metal) + len(pool)), METALS_LEAST, METALS_MOST))
        colors = [self.needed(pool, COLORS - WHITES - self.metals, r)] + ([self.needed(self.balanced(in_metal, r), self.metals, r)] if self.metals else [])
        self.ramp = np.round(np.concatenate([white] + colors) * 31) / 31

    @staticmethod
    def balanced(pool, r):
        """The same colors, but the rare ones (a small thing seen in the metal) count more"""
        _, kinds, counts = np.unique(np.round(pool * 15).astype(int), axis=0, return_inverse=True, return_counts=True)
        weights = counts[kinds.ravel()] ** -.5
        return pool[r.choice(len(pool), min(len(pool), 40000), p=weights / weights.sum())]

    @staticmethod
    def needed(pool, count, r):
        """The colors that are the nearest to all the ones of the pool, the darkest first"""
        if len(pool) < COLORS:
            pool = np.concatenate((pool, r.random((COLORS, 3))))
        pool = pool[r.choice(len(pool), min(len(pool), 40000), replace=False)]
        c = pool[r.choice(len(pool), count, replace=False)]
        for _ in range(40):
            d = ((pool[:, None] - c) ** 2).sum(-1)
            n = d.argmin(1)
            for i in range(len(c)):
                c[i] = pool[n == i].mean(0) if (n == i).any() else pool[d.min(1).argmax()]
        return c[np.argsort(c.sum(1))]

    def codes(self, add, metal):
        first = COLORS - self.metals
        # (the black is for all of them)
        far = np.zeros((2, COLORS))
        far[0, first:] = far[1, 1:first] = 9 if self.metals else 0
        code = np.concatenate([(((p[:, None] - self.ramp) ** 2).sum(-1) + far[m.astype(int)]).argmin(1)
                               for p, m in zip(np.array_split(add.reshape(-1, 3), 64), np.array_split(metal.ravel(), 64))]).reshape(add.shape[:-1])
        grey = np.abs(add - add.mean(-1, keepdims=True)).max(-1) < .02
        return np.where(grey & ~(metal & (self.metals > 0)), np.round(add.mean(-1) * (WHITES - 1)).astype(int), code)

    def keeps(self, old, new):
        """Where the old pixel is still right for the new pose"""
        (k0, m0, c0, u0, v0), (kind, matter, add, u, v, wide, metal) = old, new
        bad = 0
        for t in self.tiles:
            bad = np.maximum(bad, np.abs((t * LEVELS[m0] + self.ramp[c0]).clip(0, 1) - (t * LEVELS[matter] + add).clip(0, 1)).max(-1))
        same = ((c0 >= COLORS - self.metals) | (m0 == GOLD) | (m0 == DARK_GOLD)) == metal if self.metals else True
        d = np.where((matter == BLACK) & (m0 == BLACK), 0, np.hypot(u - u0, v - v0))
        return (k0 == 0) & (kind == 0) | (k0 > 0) & (kind > 0) & same & (bad <= COLOR_KEPT) & (d <= np.maximum(TEXEL_KEPT, wide * TEXELS * .5))

    def seen_colors(self, state):
        """What RBG0 shows"""
        kind, matter, code, _, _ = state
        value = values(state)[0] & 0xFFFFFF
        k = np.where(value & 0x800000, value - 0x1000000, value)
        texel = self.index[np.floor(k * VY / 65536).astype(int) % PERIOD, np.floor(k * VX / 65536).astype(int) % PERIOD].astype(int) - 1
        image = np.where((matter == BLACK)[..., None], 0, self.colors[texel] * LEVELS[matter]) + self.ramp[code]
        return (np.where((kind == 0)[..., None], self.sky[:LINES, None], image).clip(0, 1) * 255).astype(np.uint8)


def values(state):
    """The coefficients, and the first byte of the ones that are black (-1: the other ones)"""
    kind, matter, code, u, v = state
    k = np.where(matter == BLACK, BLACK_K, coefficients(u.astype(float), v.astype(float), matter))
    return (np.where(kind == 0, SKY | BLACK_K, (code.astype(np.int64) << 24) | (k & 0xFFFFFF)).astype(np.int64),
            np.where(kind == 0, SKY_CODE, np.where(matter == BLACK, code, -1)))


def encode_pose(change, value, small):
    """The spans of a pose: (place, count) then 4 bytes per pixel, or a byte (black matter: only its color). Returns the data and the pixels"""
    longs, blacks, width = [], [], change.shape[1]
    for y in range(change.shape[0]):
        w = np.flatnonzero(change[y])
        if not len(w):
            continue
        for run in np.split(w, np.flatnonzero(np.diff(w) > JOIN + 1) + 1):
            a, b = run[0], run[-1] + 1
            kinds, parts = small[y, a:b] >= 0, []
            edges = np.concatenate(([0], np.flatnonzero(np.diff(kinds)) + 1, [b - a]))
            for s, e in zip(edges, edges[1:]):
                black = bool(kinds[s]) and e - s >= 6
                if parts and not black and not parts[-1][2]:
                    parts[-1][1] = e
                else:
                    parts.append([s, e, black])
            for s, e, black in parts:
                at = y * width + a + s
                (blacks if black else longs).append((at, (small if black else value)[y, a + s:a + e]))
    # (the parts start at a line, with the same number of pixels to write in each one)
    lines = np.zeros(change.shape[0])
    for at, p in longs + blacks:
        lines[at // width] += len(p)
    total = np.cumsum(lines)
    limits = [(int(np.argmin(abs(total - total[-1] * k / POSE_PARTS))) + 1) * width for k in range(1, POSE_PARTS)] + [0xFFFF]
    out = struct.pack('>4H8H', len(longs), len(blacks), sum(1 + len(p) for at, p in longs), 0, *limits)
    for at, p in longs:
        out += struct.pack('>HH', at, len(p)) + p.astype('>u4').tobytes()
    for at, p in blacks:
        out += struct.pack('>HH', at, len(p)) + p.astype(np.uint8).tobytes() + b'\0' * (-len(p) % 4)
    return out, int(total[-1])


def play(shown, data):
    """Does what the game does with a pose"""
    spans, blacks = struct.unpack_from('>2H', data)
    at = 24
    for _ in range(spans):
        place, n = struct.unpack_from('>HH', data, at)
        shown[place:place + n] = np.frombuffer(data, '>u4', n, at + 4)
        at += 4 + 4 * n
    for _ in range(blacks):
        place, n = struct.unpack_from('>HH', data, at)
        shown[place:place + n] = np.frombuffer(data, 'u1', n, at + 4).astype(np.int64) << 24 | BLACK_K
        at += 4 + (n + 3) // 4 * 4
    assert at == len(data)


def make_scene(maker, scene, names, say):
    """A scene of the file, what is seen, its biggest pose"""
    poses = []
    for name in names:
        p = maker.pose(name)
        poses.append(p + (maker.codes(p[2], p[6]).astype('i4'),))
    state, data, most = tuple(poses[0][k] for k in (0, 1, 7, 3, 4)), [], 0
    n = len(poses)
    start = state
    # The loop again and again, until its start is the one of the time before
    for turn in range(5 if n > 1 else 0):
        data, most, start = [], 0, state
        for i in range(1, n + 1):
            p, last = poses[i % n], state
            keep = maker.keeps(state, p[:7])
            state = start if turn == 4 and i == n else tuple(np.where(keep, a, b) for a, b in zip(state, (p[0], p[1], p[7], p[3], p[4])))
            value, small = values(state)
            pose, count = encode_pose(values(last)[0] != value, value, small)
            data.append(pose + b'\0' * (-len(pose) % 4))
            most = max(most, count)
        if turn and (values(state)[0] == values(start)[0]).all():
            break
    first = values(start)[0]
    now = first.ravel().copy()
    for pose in data:
        play(now, pose)
    assert (now == first.ravel()).all(), 'the loop does not close'
    total = sum(map(len, data))
    if total > POSES_BYTES_MOST:
        raise RayError('%s: its moves take %d KB, %d KB at most. Fewer poses (%d now), smaller things or fewer things that move'
                       % (scene['name'], total // 1024, POSES_BYTES_MOST // 1024, n))
    bands = [jo_lz.compress(first[b * BAND:(b + 1) * BAND].astype('>u4').tobytes()) for b in range(SCENE_BANDS)]
    bands = [b + b'\0' * (-len(b) % 4) for b in bands]
    if data:
        frames = max(scene['frames'], 1 if most <= FRAME_PIXELS else 2 if most <= 2 * FRAME_PIXELS else 4)
        say('   %d poses, %d KB, %d pixels at most in one, %d frame%s for each' % (n, total // 1024, most, frames, 's' if frames > 1 else ''))
    head = struct.pack('>i2hI', len(data), scene['frames'], min(most, 32767), BLACK_K) + struct.pack('>%di' % SCENE_BANDS, *map(len, bands))
    head += struct.pack('>%di' % POSES_MOST, *(list(map(len, data)) + [0] * (POSES_MOST - len(data))))
    return head + b''.join(bands) + b''.join(data), maker.seen_colors(start), max(map(len, data), default=0)


def make_scenes(floor, pictures, draft, say):
    """The file of the scenes: (what is common, what only the scenes have, [(name, data)], [pictures of what is seen], the biggest pose, the colors to add of the metals)"""
    maker, traced, made, shown, biggest = SceneMaker(floor), [], [], [], 16
    folder = os.path.join(tempfile.gettempdir(), 'jo_ray')
    os.makedirs(folder, exist_ok=True)
    for k, p in enumerate(pictures):
        say('%d/%d %s: %d picture%s to trace' % (k + 1, len(pictures), p['name'], p['poses'], 's' if p['poses'] > 1 else ''))
        traced.append(trace_poses(p, folder, draft, say))
    maker.make_ramp([names[i] for names in traced for i in range(0, len(names), max(len(names) // 8, 1))])
    for p, names in zip(pictures, traced):
        say('%s: the colors and the moves' % p['name'])
        data, image, pose = make_scene(maker, p, names, say)
        made.append((p['name'], data))
        shown.append(image)
        biggest = max(biggest, pose)
    grey = np.round(maker.mist * 31).astype(int)
    around = np.where(maker.seen, grey << 24 | maker.around, SKY).astype('>u4').tobytes()
    black = np.zeros((1, 3))
    common = words(maker.ramp) + words(maker.sky) + around + words(np.concatenate((maker.colors, black, black)))
    own = b''.join(words(np.concatenate((maker.colors * m, black))) + b'\0\0' for m in LEVELS[:BLACK])
    own += maker.index.reshape(32, 8, 32, 8).swapaxes(1, 2).tobytes()
    return common, own, made, shown, (biggest + 15) // 16 * 16, maker.metals


def make(path, out, draft=False, say=print):
    """The file OUT.RAY from a text. Returns the names of the pictures"""
    from PIL import Image
    kind, floor, pictures = read_text(path)
    common, own, made, shown, biggest, metals = (make_scenes if kind == SCENES else make_shapes)(floor, pictures, draft, say)
    place = 16 + MOST * (NAME + 8) + len(common) + len(own)
    entries = b''
    for name, data in made:
        entries += name.encode('ascii', 'replace')[:NAME - 1].ljust(NAME, b'\0') + struct.pack('>2I', place, len(data))
        place += len(data)
    entries = entries.ljust(MOST * (NAME + 8), b'\0')
    with open(out, 'wb') as f:
        f.write(MAGIC + struct.pack('>2h2I', kind, len(made), biggest, metals) + entries + common + own + b''.join(d for _, d in made))
    side = 1 if len(shown) == 1 else 2 if len(shown) < 5 else 4
    height, width = shown[0].shape[:2]
    sheet = Image.new('RGB', (width * side, height * ((len(shown) + side - 1) // side)))
    for k, image in enumerate(shown):
        sheet.paste(Image.fromarray(image), (k % side * width, k // side * height))
    sheet.save(os.path.splitext(out)[0] + '.PNG')
    say('%s: %d KB' % (os.path.basename(out), os.path.getsize(out) // 1024))
    return [name for name, _ in made]


def main(argv):
    draft = '--draft' in argv
    argv = [a for a in argv if a != '--draft']
    if len(argv) != 2:
        print(__doc__)
        return 1
    try:
        make(argv[0], argv[1], draft)
    except (RayError, OSError, subprocess.CalledProcessError) as e:
        print('error: %s' % e, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
