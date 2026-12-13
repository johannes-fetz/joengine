"""The scenery of the demo: a square of asphalt at night in the middle of a field of grass, its lamps, the loop the car
drives on (a figure of eight) and the cameras of the replay that film it, made by a program and checked before it is
written (Compiler/COMMON/jo_mesh.py): no polygon on another one, no polygon drawn over a nearer one and no hole from the
cameras, the corners of the asphalt close enough for the point lights of main.c (the lamps, the headlights: their light
is in the gouraud of the corners), the VDP1 commands it costs. Writes cd/SCENE.JOM, cd/CARMASK.JOM (the car as a mask of
the halos) and
track_path.h (the points of the loop, the cameras, the camera of each point, the lamps: read by main.c). Needs numpy.

    python3 make_scene.py

Units of the Saturn (10 per meter) here, as in main.c; jo_mesh takes meters (x east, z north, h up).
"""

import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'Compiler', 'COMMON'))
import jo_mesh  # noqa: E402

M = 0.1                         # Meters per unit
FIXED = 65536

# The colors and the textures are the ones seen at night plus NIGHT_DARK, the corners of the polygons darker: their
# gouraud the night color / this color (night_shade()). The point lights of main.c add to the gouraud: a lamp lights
# the ground up to these colors. Nothing darkens the image after it (a color offset of the VDP2 capped the lights, the
# trails and the halos at 255 - NIGHT_DARK)
NIGHT_DARK = 52
ASPHALT = 44
LAMP_METAL = (60, 62, 70)
ASPHALT_BLUE = 8
ROAD_TEXTURE_SIZE = 32
GRASS_DARK = (14, 34, 20)
GRASS_LIGHT = (18, 42, 24)
# The ground: the lines of its grid across x and z (units from the middle). The square of asphalt in cells of about
# PLAZA_CELL units, the grass beyond it in cells that grow with the distance up to GROUND_REACH: the same lines across
# the whole ground, no T junction (the columns of the asphalt go on across the grass: few GRASS_LINES).
# The point lights of main.c (the lamps, the headlights) light the corners of the polygons, the light between them is
# linear (the edges of the quads show in a light that changes fast): the corners of the asphalt LIGHT_SPACING apart at
# most, half the radius of the smallest light (main.c: HEADLIGHT_RADIUS, LAMP_LIGHT_RADIUS), checked by
# jo_mesh.check_light_spacing(). Cells of 4 m: the most that the VDP1 commands of the frame allow (3.3 m: 590 commands
# for the scenery, the frame over 993), small enough that the engine needs not draw them in parts (no
# jo_mesh.SUBDIVISION: a command each)
PLAZA_HALF_X = 400
PLAZA_HALF_Z = 300
PLAZA_CELL = 40
GRASS_LINES = (350, 450, 700, 1400, 2200)
LIGHT_SPACING = 60
LIT_MATERIALS = ('asphalt',)
GROUND_REACH = GRASS_LINES[-1]

# The loop of the car: a figure of eight (a lemniscate of Gerono: x = R sin t, z = R sin t cos t), LOOP_POINTS points
# along it (main.c draws a smooth curve through them); its turns have a radius of LOOP_RADIUS, the car crosses its own
# trails in the middle
LOOP_RADIUS = 260
LOOP_POINTS = 24

# The cameras of the replay: fixed places around the square (x, z, height: units), each one turned toward the car; the
# camera of a point of the loop is the nearest one (camera_of_points()), a shot lasts SHOT_POINTS points at least (a cut
# every second was restless). Each one 8 m at least from the loop (CAMERA_NEAREST) and from the lamps
REPLAY_CAMERAS = (
    (390, -90, 45),         # beside the tip of the right turn: the car sweeps around it
    (-380, 120, 100),       # high above the left turn
    (-200, -260, 110),      # high near the lower left loop: most of the figure of eight
    (200, 260, 45),         # near the upper right loop: the car crosses its trails toward it
)
SHOT_POINTS = 4
CAMERA_NEAREST = 80
CAMERA_LOOK_HEIGHT = 8
# The lamps: a post on the grass at each corner of the square and in the middle of its short sides, its head toward
# the middle of the square, its glass under it (jo_mesh.emitters(): the halos of main.c)
LAMP_FEET = ((-420, -320), (420, -320), (-420, 320), (420, 320), (-440, 0), (440, 0))
LAMP_HEIGHT = 70
LAMP_POST_HALF = 2
LAMP_HEAD_HALF = 5
LAMP_HEAD_DEPTH = 3
LAMP_ARM = 18
LAMP_ARM_HALF = 1
LIGHT_MATERIALS = ('lamp glass',)
# The car as a mask of the halos (cd/CARMASK.JOM: a halo behind the car is hidden by it): its body and its cabin, a
# little inside of the model (main.c: the car of the rally game)
CAR_MASK_HALF_WIDTH = 9
CAR_MASK_HALF_LENGTH = 21
CAR_MASK_BODY_HEIGHT = 6
CAR_MASK_CABIN_HALF_WIDTH = 6
CAR_MASK_CABIN_FRONT = 4
CAR_MASK_CABIN_BACK = -10
CAR_MASK_CABIN_HEIGHT = 10
CHECK_SIZE = (256, 192)
# The VDP1 commands of the scenery from the camera (jo_mesh.count_commands()): at most, and at most tiny ones (dots and
# slivers of a pixel). Measured 13/12/2026, from the 4 cameras: 453 at most (the asphalt in cells of 4 m for the point
# lights; 409 in cells of 5 m drawn in parts near the camera, 135 in cells of 10 m), 100 tiny (189 with a camera 1.8 m
# high in cells of 5 m: the far cells were slivers, the low cameras are 4.5 m high). The frame has 993 commands for
# all: about 880 in the game with this scenery (the car about 235, the trails, the halos)
COMMANDS_MAX = 480
TINY_MAX = 110


def lit(*rgb):
    return tuple(min(255, v + NIGHT_DARK) for v in rgb)


def night_shade(*rgb):
    """The gouraud of a color lit by lit() seen at night: the color rgb"""
    return tuple(v / float(w) for v, w in zip(rgb, lit(*rgb)))


def shade_night(mesh, shades):
    """The corners of the polygons of each material at their night gouraud (shades: material name -> night_shade())"""
    for k, (idx, material, colors, normal) in enumerate(mesh.quads):
        mesh.quads[k] = (idx, material, [shades.get(material.name, colors[0])] * 4, normal)


def road_texture():
    """Asphalt seen from a few meters: grains of gravel in the bitumen, darker patches worn by the tires"""
    rng = np.random.default_rng(7)
    s = ROAD_TEXTURE_SIZE
    base = np.full((s, s), float(ASPHALT))
    coarse = rng.normal(0, 1, (s // 4, s // 4))
    coarse = np.kron(coarse, np.ones((4, 4)))
    blur = (coarse + np.roll(coarse, 2, 0) + np.roll(coarse, 2, 1) + np.roll(np.roll(coarse, 2, 0), 2, 1)) / 4
    grain = rng.normal(0, 1, (s, s))
    stones = rng.random((s, s)) > 0.93
    v = base + 2.5 * blur + 2.0 * grain + 7.0 * stones
    rgb = np.stack([v, v, v + ASPHALT_BLUE], -1)
    rgb = np.clip(rgb + NIGHT_DARK, 0, 255).astype(np.uint8)
    return jo_mesh.Texture('RACEROAD', rgb)


def grid_lines(half):
    """The lines of the grid along an axis: the asphalt in cells of about PLAZA_CELL up to half, then GRASS_LINES"""
    inner = list(np.linspace(-half, half, int(round(2 * half / PLAZA_CELL)) + 1))
    outer = [g for g in GRASS_LINES if g > half]
    return [-g for g in reversed(outer)] + inner + outer


def build():
    """The ground: the square of asphalt and the grass around it, one grid (cells of a checkerboard of 2 greens: the
    distance reads on it)"""
    g = jo_mesh.GOURAUD
    asphalt = jo_mesh.Material('asphalt', texture=road_texture(), flags=g | jo_mesh.SORT_MAX | jo_mesh.MIPMAPS)
    grass = [jo_mesh.Material('grass dark', lit(*GRASS_DARK), flags=g | jo_mesh.SORT_MAX),
             jo_mesh.Material('grass light', lit(*GRASS_LIGHT), flags=g | jo_mesh.SORT_MAX)]
    mesh = jo_mesh.Mesh()
    xs, zs = grid_lines(PLAZA_HALF_X), grid_lines(PLAZA_HALF_Z)
    up = (0, 1, 0)
    for i in range(len(xs) - 1):
        for j in range(len(zs) - 1):
            x0, x1, z0, z1 = xs[i], xs[i + 1], zs[j], zs[j + 1]
            inside = -PLAZA_HALF_X <= x0 and x1 <= PLAZA_HALF_X and -PLAZA_HALF_Z <= z0 and z1 <= PLAZA_HALF_Z
            material = asphalt if inside else grass[(i + j) & 1]
            mesh.quad([(x0 * M, 0.0, z1 * M), (x1 * M, 0.0, z1 * M), (x1 * M, 0.0, z0 * M), (x0 * M, 0.0, z0 * M)],
                      material, normal=up)
    post = jo_mesh.Material('lamp post', lit(*LAMP_METAL), flags=g)
    head = jo_mesh.Material('lamp head', lit(*LAMP_METAL), flags=g)
    glass = jo_mesh.Material('lamp glass', (255, 230, 170), flags=g)

    def w(p):
        return (p[0] * M, p[1] * M, p[2] * M)
    for fx, fz in LAMP_FEET:
        foot = np.array([fx, 0.0, fz])
        toward = -np.array([fx, fz], float) / math.hypot(fx, fz)
        box(mesh, w, foot, LAMP_POST_HALF, LAMP_POST_HALF, 0, LAMP_HEIGHT, post, axis=toward, bottom=False, top=False)
        # (the arm from the side of the post to the side of the head: no face on another one)
        arm_half = (LAMP_ARM - LAMP_POST_HALF - LAMP_HEAD_HALF) / 2
        arm_mid = foot[[0, 2]] + toward * (LAMP_POST_HALF + arm_half)
        box(mesh, w, (arm_mid[0], 0, arm_mid[1]), arm_half, LAMP_ARM_HALF, LAMP_HEIGHT - 2 * LAMP_ARM_HALF, LAMP_HEIGHT,
            post, axis=toward, ends=False)
        hx, hz = foot[0] + toward[0] * LAMP_ARM, foot[2] + toward[1] * LAMP_ARM
        box(mesh, w, (hx, 0, hz), LAMP_HEAD_HALF, LAMP_HEAD_HALF, LAMP_HEIGHT - LAMP_HEAD_DEPTH, LAMP_HEIGHT, head, axis=toward,
            bottom_material=glass)
    shade_night(mesh, {'asphalt': night_shade(ASPHALT, ASPHALT, ASPHALT + ASPHALT_BLUE),
                       'grass dark': night_shade(*GRASS_DARK), 'grass light': night_shade(*GRASS_LIGHT),
                       'lamp post': night_shade(*LAMP_METAL), 'lamp head': night_shade(*LAMP_METAL)})
    return mesh


def box(mesh, w, center, half_long, half_wide, h0, h1, material, axis=(1.0, 0.0), bottom=True, ends=True, top=True,
        bottom_material=None):
    """A box standing on the ground (its sides, its top, its bottom), its long side along axis (x, z)"""
    ax = np.array(axis, float) / np.linalg.norm(axis)
    side = np.array([ax[1], -ax[0]])
    cx, cz = center[0], center[2]
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]

    def p(k, h):
        a, b = corners[k % 4]
        return w((cx + ax[0] * a * half_long + side[0] * b * half_wide, h, cz + ax[1] * a * half_long + side[1] * b * half_wide))
    for k in range(4):
        if not ends and k in (1, 3):
            continue
        mid = np.array([(corners[k][0] + corners[(k + 1) % 4][0]) / 2, (corners[k][1] + corners[(k + 1) % 4][1]) / 2])
        out = ax * mid[0] + side * mid[1]
        mesh.quad([p(k, h1), p(k + 1, h1), p(k + 1, h0), p(k, h0)], material, normal=(out[0], 0, out[1]))
    if top:
        mesh.quad([p(0, h1), p(1, h1), p(2, h1), p(3, h1)], material, normal=(0, 1, 0))
    if bottom:
        mesh.quad([p(0, h0), p(1, h0), p(2, h0), p(3, h0)], bottom_material or material, normal=(0, -1, 0))


def car_mask():
    """The mask of the car: its body and its cabin, closed boxes without bottom (local: x right, z forward)"""
    mesh = jo_mesh.Mesh()
    m = jo_mesh.Material('car mask', (0, 0, 0))

    def w(p):
        return (p[0] * M, p[1] * M, p[2] * M)
    box(mesh, w, (0, 0, 0), CAR_MASK_HALF_LENGTH, CAR_MASK_HALF_WIDTH, 0, CAR_MASK_BODY_HEIGHT, m, axis=(0.0, 1.0), bottom=False)
    middle = (CAR_MASK_CABIN_FRONT + CAR_MASK_CABIN_BACK) / 2.0
    box(mesh, w, (0, 0, middle), (CAR_MASK_CABIN_FRONT - CAR_MASK_CABIN_BACK) / 2.0, CAR_MASK_CABIN_HALF_WIDTH,
        CAR_MASK_BODY_HEIGHT, CAR_MASK_CABIN_HEIGHT, m, axis=(0.0, 1.0), bottom=False)
    return mesh


def lamp_heads(mesh):
    """The middles of the glasses of the lamps (units, h up): their halos"""
    lights = jo_mesh.emitters(mesh, LIGHT_MATERIALS)
    if len(lights) != len(LAMP_FEET) or any(l['strip'] for l in lights):
        raise ValueError('lamps: %d faces that emit light for %d lamps' % (len(lights), len(LAMP_FEET)))
    return [(l['center'][0] / M, l['center'][1] / M, l['center'][2] / M) for l in lights]


def loop(count=LOOP_POINTS):
    """The points of the loop of the car (units)"""
    t = np.arange(count) * 2 * math.pi / count
    return np.stack([LOOP_RADIUS * np.sin(t), LOOP_RADIUS * np.sin(t) * np.cos(t)], 1)


def camera_of_points(points):
    """The camera of each point of the loop: the nearest one, then the shots shorter than SHOT_POINTS given to the shot
    before them"""
    eyes = np.array([(x, z) for x, z, _ in REPLAY_CAMERAS], float)
    near = [int(np.argmin(np.linalg.norm(eyes - p, axis=1))) for p in points]
    n = len(near)
    changed = True
    while changed:
        changed = False
        for start in range(n):
            if near[start] == near[start - 1]:
                continue
            length = 1
            while length < n and near[(start + length) % n] == near[start]:
                length += 1
            if length < SHOT_POINTS:
                for k in range(length):
                    near[(start + k) % n] = near[start - 1]
                changed = True
                break
    return near


def game_cameras(points, cameras):
    """The views of the game: from the camera of each point toward the car there, and its neighbors (a shot starts a
    little before its first point)"""
    out = []
    n = len(points)
    for i, p in enumerate(points):
        for k in {cameras[i], cameras[(i + 1) % n]}:
            x, z, h = REPLAY_CAMERAS[k]
            out.append(((x * M, h * M, z * M), (p[0] * M, CAMERA_LOOK_HEIGHT * M, p[1] * M)))
    return out


def check_cameras(points):
    """Each camera far enough from the loop (the car never in it) and from the lamps; the loop on the asphalt"""
    for x, z in points:
        if abs(x) > PLAZA_HALF_X or abs(z) > PLAZA_HALF_Z:
            raise ValueError('the loop goes out of the square of asphalt at (%d, %d)' % (x, z))
    dense = loop(LOOP_POINTS * 8)
    for k, (x, z, _) in enumerate(REPLAY_CAMERAS):
        d = np.linalg.norm(dense - np.array([x, z]), axis=1).min()
        lamp = min(math.hypot(x - fx, z - fz) for fx, fz in LAMP_FEET)
        if d < CAMERA_NEAREST or lamp < CAMERA_NEAREST:
            raise ValueError('camera %d: %d units from the loop, %d from a lamp (%d at least)' % (k, d, lamp, CAMERA_NEAREST))


def write_header(path, points, cameras, heads):
    lines = ['/* Made by make_scene.py: do not edit (the loop of the car, the cameras of the replay, the lamps) */', '',
             '#define TRACK_POINTS            (%d)' % len(points),
             '#define REPLAY_CAMERAS          (%d)' % len(REPLAY_CAMERAS),
             '#define CAMERA_LOOK_HEIGHT      (%d)' % CAMERA_LOOK_HEIGHT,
             '#define SCENE_LAMPS             (%d)' % len(heads), '',
             '/** @brief The points of the loop of the car (x, z: jo_fixed) */',
             'static const int           track_points[TRACK_POINTS][2] =', '{']
    lines += ['    {%d, %d},' % (int(round(x * FIXED)), int(round(z * FIXED))) for x, z in points]
    lines += ['};', '', '/** @brief The places of the cameras of the replay (x, z, height: units) */',
              'static const short          replay_cameras[REPLAY_CAMERAS][3] =', '{']
    lines += ['    {%d, %d, %d},' % c for c in REPLAY_CAMERAS]
    lines += ['};', '', '/** @brief The camera that films the car at each point of the loop */',
              'static const unsigned char  track_cameras[TRACK_POINTS] =', '{',
              '    ' + ', '.join(str(k) for k in cameras), '};', '',
              '/** @brief The middles of the glasses of the lamps (x, y, z: units): their halos (jo_mesh.emitters()) */',
              'static const short          lamp_places[SCENE_LAMPS][3] =', '{']
    lines += ['    {%d, %d, %d},' % (int(round(x)), -int(round(h)), int(round(z))) for x, h, z in heads]
    lines += ['};', '']
    open(path, 'wb').write('\r\n'.join(lines).encode())


def main():
    points = loop()
    mesh = build()
    jo_mesh.check_light_spacing(mesh, LIT_MATERIALS, LIGHT_SPACING * M)
    heads = lamp_heads(mesh)
    check_cameras(points)
    cameras = camera_of_points(points)
    views = game_cameras(points, cameras)
    counts = mesh.check_game_views(views, size=CHECK_SIZE, image=os.path.join(HERE, 'scene_check.png'))
    commands = jo_mesh.count_commands([mesh], views)
    jo_mesh.check_commands(commands, COMMANDS_MAX, TINY_MAX, 'the scenery')
    data = jo_mesh.write(mesh)
    open(os.path.join(HERE, 'cd', 'SCENE.JOM'), 'wb').write(data)
    open(os.path.join(HERE, 'cd', 'CARMASK.JOM'), 'wb').write(jo_mesh.write(car_mask()))
    write_header(os.path.join(HERE, 'track_path.h'), points, cameras, heads)
    print('the scenery: %d quads, %d bytes, %d lamps; the cameras of the points: %s; %d views checked (most pixels drawn '
          'wrong: %d); VDP1 commands %d at most (%d tiny)' % (len(mesh.quads), len(data), len(heads), cameras, len(counts),
                                                             max(counts), max(n for n, _ in commands),
                                                             max(t for _, t in commands)))


if __name__ == '__main__':
    main()
