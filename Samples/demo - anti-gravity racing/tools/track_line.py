"""The center line of the track: a closed spline through control points, resampled every SAMPLE_STEP meters, with its
frames (forward, right, up: banked in the turns). World of jo_mesh.py: (x east, h up, z north), meters."""
import math

import numpy as np

# Control points (x, h, z), meters: the loop is driven in this order
CONTROL = [
    (0, 9, -170), (0, 9, 30), (10, 12, 130), (60, 16, 200), (125, 20, 222), (175, 23, 262), (240, 26, 285),
    (318, 26, 245), (318, 22, 160), (262, 17, 108), (218, 14, 55), (232, 13, 25), (246, 13, -5), (260, 13, -35),
    (274, 13, -65), (330, 15, -100), (370, 19, -160),
    (350, 24, -260), (270, 28, -320), (170, 26, -350), (90, 18, -330), (35, 11, -270),
]
SAMPLE_STEP = 5.0               # Meters between two samples of the track
BANK_MOST = math.radians(18)    # The bank of the sharpest turn
BANK_RATE_MOST = math.radians(1.5)  # The bank changes this much at most from a sample to the next one
BANK_PER_CURVATURE = 900.0      # Bank (radians) per curvature (1 / meters)
MIN_RADIUS = 40.0               # A turn sharper than this folds the road and its walls (checked)
SMOOTH_PASSES = 6               # Passes of a moving average on the banks and the heights
LOOP_RADIUS = 22.0              # The loop on the straight of the start (meters)
LOOP_SHIFT = 17.0               # Its entry this far left of the line, its exit right: 9 m between the walls of the 2 roads
LOOP_FROM = (-155.0, 15.0)      # The straight replaced (z of its ends, its x near 0)
LOOP_STEP = 0.25                # Meters between the points of the loop before the samples
LOOP_STEEP = 0.9                # A sample whose up is less vertical than this: in the loop (no bank, no pylon)
RELAX_PASSES = 400              # Passes that ease the turns sharper than RELAX_RADIUS (the plan only)
RELAX_RADIUS = 46.0
HAT_FROM = (232.0, 22.0)        # The top hat: the straight from the sample nearest to this point (x, z)
HAT_SAMPLES = 14                # replaced by a climb to the vertical, a vertical rise, a crest over the top, a vertical dive
HAT_FOOT_RADIUS = 16.0          # and a bend back to the ground (meters)
HAT_RISE = 120.0
HAT_TOP_RADIUS = 15.0
TWIST_FROM = (370.0, -160.0)    # The corkscrew: the road turns once around its center line from the sample nearest to
                                # this point (x, z)
TWIST_SAMPLES = 90              # over this many samples (6 degrees per sample at most: its quads under the fold and
                                # the twist allowed, see jo_mesh.Mesh.folded() and jo_model.MAX_TWIST)


def catmull(points, n_per):
    p = np.array(points, float)
    out = []
    k = len(p)
    for i in range(k):
        p0, p1, p2, p3 = p[(i - 1) % k], p[i], p[(i + 1) % k], p[(i + 2) % k]
        for t in np.linspace(0, 1, n_per, endpoint=False):
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    return np.array(out)


def plan_radius(pos):
    """The radius of the turn at each point of a loop (the plan: x, z)"""
    a, b, c = np.roll(pos, 1, 0)[:, [0, 2]], pos[:, [0, 2]], np.roll(pos, -1, 0)[:, [0, 2]]
    ab, bc, ca = (np.linalg.norm(b - a, axis=1), np.linalg.norm(c - b, axis=1), np.linalg.norm(a - c, axis=1))
    cross = np.abs((b - a)[:, 0] * (c - a)[:, 1] - (b - a)[:, 1] * (c - a)[:, 0])
    return ab * bc * ca / np.maximum(2 * cross, 1e-9)


def resample(pos, step):
    """A loop resampled every step meters (about: a whole number of samples)"""
    closed = np.vstack([pos, pos[:1]])
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(closed, axis=0), axis=1))])
    count = int(round(s[-1] / step))
    at = np.arange(count) * s[-1] / count
    return np.stack([np.interp(at, s, closed[:, k]) for k in range(3)], 1)


def smoothstep(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def insert_loop(pos):
    """The straight of the start replaced by a S to the left, a loop that ends on the right, a S back to the line"""
    on = (pos[:, 2] > LOOP_FROM[0]) & (pos[:, 2] < LOOP_FROM[1]) & (np.abs(pos[:, 0]) < 6)
    idx = np.where(on)[0]
    a, b = idx.min(), idx.max()
    assert len(idx) == b - a + 1, 'the straight of the loop is not in one piece'
    A, B = pos[a], pos[b]
    d = (B - A) * np.array([1, 0, 1])
    length = np.linalg.norm(d)
    d /= length
    right = np.cross(np.array([0.0, 1.0, 0.0]), d)
    half = length / 2
    pts = []
    # (the first half: a S from the line to the left; the loop at the middle; the second half: a S back to the line)
    for u in np.arange(0, half, LOOP_STEP):
        h = A[1] + (B[1] - A[1]) * u / length
        pts.append(A + d * u + right * (-LOOP_SHIFT * smoothstep(u / half)) + np.array([0, h - A[1], 0]))
    mid = A + d * half
    hm = A[1] + (B[1] - A[1]) / 2
    for th in np.arange(0, 2 * math.pi, LOOP_STEP / LOOP_RADIUS):
        side = -LOOP_SHIFT + 2 * LOOP_SHIFT * (1 - math.cos(th / 2)) / 2
        p = mid + d * (LOOP_RADIUS * math.sin(th)) + right * side
        p[1] = hm + LOOP_RADIUS * (1 - math.cos(th))
        pts.append(p)
    for u in np.arange(half, length, LOOP_STEP):
        h = A[1] + (B[1] - A[1]) * u / length
        pts.append(A + d * u + right * (LOOP_SHIFT * (1 - smoothstep((u - half) / half))) + np.array([0, h - A[1], 0]))
    return np.vstack([pos[:a], np.array(pts), pos[b:]])


def nearest(pos, at):
    return int(np.argmin((pos[:, 0] - at[0]) ** 2 + (pos[:, 2] - at[1]) ** 2))


def insert_top_hat(pos):
    """A straight replaced by a top hat in its vertical plane: a quarter of a circle up to the vertical, a vertical rise, a
    half circle over the top, a vertical dive, a quarter of a circle back to the straight"""
    a = nearest(pos, HAT_FROM)
    b = a + HAT_SAMPLES
    A, B = pos[a], pos[b]
    d = (B - A) * np.array([1, 0, 1])
    length = np.linalg.norm(d)
    d /= length
    foot, top = HAT_FOOT_RADIUS, HAT_TOP_RADIUS
    lead = (length - 2 * foot - 2 * top) / 2
    assert lead > 0, 'the straight of the top hat is too short'
    # (the profile in the vertical plane: u along the straight, v up)
    prof = [(u, 0.0) for u in np.arange(0, lead, LOOP_STEP)]
    for th in np.arange(0, math.pi / 2, LOOP_STEP / foot):
        prof.append((lead + foot * math.sin(th), foot * (1 - math.cos(th))))
    for v in np.arange(0, HAT_RISE, LOOP_STEP):
        prof.append((lead + foot, foot + v))
    for th in np.arange(0, math.pi, LOOP_STEP / top):
        prof.append((lead + foot + top * (1 - math.cos(th)), foot + HAT_RISE + top * math.sin(th)))
    for v in np.arange(HAT_RISE, 0, -LOOP_STEP):
        prof.append((lead + foot + 2 * top, foot + v))
    for th in np.arange(math.pi / 2, 0, -LOOP_STEP / foot):
        prof.append((lead + 2 * foot + 2 * top - foot * math.sin(th), foot * (1 - math.cos(th))))
    prof += [(u, 0.0) for u in np.arange(lead + 2 * foot + 2 * top, length, LOOP_STEP)]
    pts = [A + d * u + np.array([0.0, (B[1] - A[1]) * u / length + v, 0.0]) for u, v in prof]
    return np.vstack([pos[:a], np.array(pts), pos[b:]])


def runs(mask):
    """The first and last + 1 indexes of the runs of a mask (none across its end)"""
    edges = np.diff(np.concatenate([[0], mask.astype(int), [0]]))
    return list(zip(np.where(edges == 1)[0], np.where(edges == -1)[0]))


def transported_right(fwd, right0):
    """The right of each sample carried along the curve without turning around it (parallel transport)"""
    out = [right0]
    for k in range(1, len(fwd)):
        r = out[-1] - np.dot(out[-1], fwd[k]) * fwd[k]
        out.append(r / np.linalg.norm(r))
    return np.array(out)


def smooth_loop(v, passes):
    for _ in range(passes):
        v = (np.roll(v, 1, 0) + 2 * v + np.roll(v, -1, 0)) / 4
    return v


def limit_rate(values, fixed, most):
    """The values (a closed loop) changed by most at most from a sample to the next one, the fixed ones kept: lowered
    toward their neighbors (passes both ways)"""
    v = values.copy()
    n = len(v)
    for _ in range(n):
        before = v.copy()
        for i in list(range(n)) + list(range(n - 1, -1, -1)):
            if fixed[i]:
                continue
            for j in ((i - 1) % n, (i + 1) % n):
                v[i] = min(max(v[i], v[j] - most), v[j] + most) if abs(v[i]) > abs(v[j]) else v[i]
        if np.allclose(before, v):
            break
    return v


def build():
    dense = catmull(CONTROL, 200)
    seg = np.linalg.norm(np.roll(dense, -1, 0) - dense, axis=1)
    s = np.concatenate([[0], np.cumsum(seg)])
    length = s[-1]
    count = int(round(length / SAMPLE_STEP))
    step = length / count
    closed = np.vstack([dense, dense[:1]])
    pos = np.stack([np.interp(np.arange(count) * step, s, closed[:, k]) for k in range(3)], 1)
    pos[:, 1] = smooth_loop(pos[:, 1], SMOOTH_PASSES)
    # (the turns too sharp eased: their points moved toward the middle of their neighbors, the rest of the plan kept)
    for _ in range(RELAX_PASSES):
        r = plan_radius(pos)
        tight = r < RELAX_RADIUS
        if not tight.any():
            break
        tight = tight | np.roll(tight, 1) | np.roll(tight, -1)
        mid = (np.roll(pos, 1, 0) + np.roll(pos, -1, 0)) / 2
        pos[tight, 0] += (mid[tight, 0] - pos[tight, 0]) * 0.5
        pos[tight, 2] += (mid[tight, 2] - pos[tight, 2]) * 0.5
    pos = resample(insert_loop(insert_top_hat(pos)), SAMPLE_STEP)
    count = len(pos)
    step = np.linalg.norm(np.roll(pos, -1, 0) - pos, axis=1).mean()
    fwd = np.roll(pos, -1, 0) - np.roll(pos, 1, 0)
    fwd /= np.linalg.norm(fwd, axis=1)[:, None]
    # (the curvature in the plane: the turn of the heading per meter, its sign: a turn to the right banks the road right)
    heading = np.unwrap(np.arctan2(fwd[:, 0], fwd[:, 2]))
    dh = np.roll(heading, -1) - np.roll(heading, 1)
    dh = (dh + math.pi) % (2 * math.pi) - math.pi
    curvature = dh / (2 * step)
    # (the loop: the samples whose forward is steep, and a few around them)
    steep = np.abs(fwd[:, 1]) > math.sqrt(1 - LOOP_STEEP ** 2)
    loop = steep.copy()
    for k in range(1, 4):
        loop |= np.roll(steep, k) | np.roll(steep, -k)
    curvature[loop] = 0
    radius = 1.0 / np.maximum(np.abs(curvature), 1e-9)
    radius[loop] = np.inf
    bank = smooth_loop(np.clip(curvature * BANK_PER_CURVATURE, -BANK_MOST, BANK_MOST), SMOOTH_PASSES)
    bank[loop] = 0
    bank = limit_rate(bank, loop, BANK_RATE_MOST)
    # (the corkscrew: a turn around the forward axis added to the bank, eased at both ends; no pylon, no gantry there)
    twist = np.zeros(count, bool)
    k = np.arange(TWIST_SAMPLES + 1)
    twist_from = nearest(pos, TWIST_FROM)
    twist[(twist_from + k) % count] = True
    bank[(twist_from + k) % count] += 2 * math.pi * smoothstep(k / TWIST_SAMPLES)
    world_up = np.array([0.0, 1.0, 0.0])
    right = np.cross(world_up, fwd)
    right /= np.maximum(np.linalg.norm(right, axis=1), 1e-9)[:, None]
    # (in the loop and the top hat the right is carried along the curve from its first sample, its roll left at the last
    # one spread over it: the frame turns with the road, upside down at the top of the loop)
    for la, lb in runs(loop):
        tr = transported_right(fwd[la:lb + 1], right[la])
        miss = math.atan2(np.dot(np.cross(tr[-1], right[lb]), fwd[lb]), np.dot(tr[-1], right[lb]))
        for k in range(lb - la + 1):
            a = miss * k / (lb - la)
            f = fwd[la + k]
            r = tr[k]
            right[la + k] = r * math.cos(a) + np.cross(f, r) * math.sin(a) + f * np.dot(f, r) * (1 - math.cos(a))
    up = np.cross(fwd, right)
    # (banked: the frame turned around the forward axis, the right side down in a turn to the right)
    c, sn = np.cos(bank)[:, None], np.sin(bank)[:, None]
    up_b = up * c + right * sn
    right_b = np.cross(up_b, fwd)
    return dict(pos=pos, fwd=fwd, right=right_b, up=up_b, bank=bank, radius=radius, step=step, length=count * step, loop=loop | twist, twist=twist)


def check(line):
    r = line['radius'].min()
    if r < MIN_RADIUS:
        raise ValueError('turn of %.1f m (%.1f at least): the road folds' % (r, MIN_RADIUS))
    return r


if __name__ == '__main__':
    t = build()
    print('samples %d, length %.0f m, min radius %.1f m, bank max %.1f deg, h %.1f..%.1f' % (
        len(t['pos']), t['length'], t['radius'].min(), math.degrees(np.abs(t['bank'][~t['twist']]).max()), t['pos'][:, 1].min(), t['pos'][:, 1].max()))
    check(t)
