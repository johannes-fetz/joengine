"""The line of a race track for the generators of a game: a closed curve through a few points, sampled every step with its frames (see
jo_rail in jo/path.h), the line of the drivers and how fast each place of it is passed.

World of jo_mesh.py: (x east, h up, z north), meters. A curvature is in 1 / meters, > 0: a turn to the right."""
import math

import numpy as np

DENSE = 200                     # points of the curve between 2 given points
RELAX_SHARE = .5
GRAVITY = 9.81
SPEED_LAPS = 2                  # the laps of the speeds: the end of one is the start of the next one


def spline(points, each=DENSE):
    """A closed curve through the points (Catmull-Rom)"""
    p = np.array(points, float)
    t = np.linspace(0, 1, each, endpoint=False)[None, :, None]
    a, b, c, d = (np.roll(p, k, 0)[:, None] for k in (1, 0, -1, -2))
    return (.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3)).reshape(-1, p.shape[1])


def resample(pos, step):
    """A closed curve in equal steps (about step meters: a whole number of them)"""
    closed = np.vstack([pos, pos[:1]])
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(closed, axis=0), axis=1))])
    count = int(round(s[-1] / step))
    at = np.arange(count) * s[-1] / count
    return np.stack([np.interp(at, s, closed[:, k]) for k in range(pos.shape[1])], 1)


def soften(values, passes):
    """The values of a closed line, each one mixed with its neighbors"""
    for _ in range(passes):
        values = (np.roll(values, 1, 0) + 2 * values + np.roll(values, -1, 0)) / 4
    return values


def curvature(pos):
    """The turns seen from above, 1 / meters, to the right > 0"""
    a, b, c = (np.roll(pos, k, 0)[:, [0, 2]] for k in (1, 0, -1))
    ab, bc, ca = b - a, c - b, a - c
    cross = ab[:, 1] * bc[:, 0] - ab[:, 0] * bc[:, 1]
    return 2 * cross / np.maximum(np.linalg.norm(ab, axis=1) * np.linalg.norm(bc, axis=1) * np.linalg.norm(ca, axis=1), 1e-9)


def relax_turns(pos, radius, passes=2000):
    """The turns under the radius opened, the rest of the plan kept"""
    for _ in range(passes):
        tight = np.abs(curvature(pos)) > 1 / radius
        if not tight.any():
            return pos
        tight |= np.roll(tight, 1) | np.roll(tight, -1)
        middle = (np.roll(pos, 1, 0) + np.roll(pos, -1, 0)) / 2
        pos[np.ix_(tight, [0, 2])] += ((middle - pos) * RELAX_SHARE)[np.ix_(tight, [0, 2])]
    raise ValueError('a turn stays under %.0f m' % radius)


def frames(pos, bank):
    """The forward, right and up of each sample. bank: radians, > 0: the right side down"""
    fwd = np.roll(pos, -1, 0) - np.roll(pos, 1, 0)
    fwd /= np.linalg.norm(fwd, axis=1)[:, None]
    right = np.cross((0., 1., 0.), fwd)
    right /= np.linalg.norm(right, axis=1)[:, None]
    up = np.cross(fwd, right) * np.cos(bank)[:, None] + right * np.sin(bank)[:, None]
    return fwd, np.cross(up, fwd), up


def racing_line(pos, right, room_left, room_right):
    """How far from the center the line of a driver is (meters, right > 0): the one that turns the least in the room given to it"""
    from scipy.optimize import lsq_linear
    from scipy.sparse import lil_matrix
    n = len(pos)
    plan, side = pos[:, [0, 2]], right[:, [0, 2]]
    a, b = lil_matrix((2 * n, n)), np.zeros(2 * n)
    for i in range(n):
        for k, w in ((-1, 1.), (0, -2.), (1, 1.)):
            j = (i + k) % n
            for axis in (0, 1):
                a[2 * i + axis, j] += w * side[j, axis]
                b[2 * i + axis] -= w * plan[j, axis]
    return lsq_linear(a.tocsr(), b, (-np.asarray(room_left, float), np.asarray(room_right, float)), lsmr_tol='auto').x


def speeds(pos, grip, power, brake, top):
    """How fast (m/s) a car can be on each sample of a closed line. grip and brake: accelerations over the gravity, power: the
    acceleration of the engine times the speed (m2/s3), top: m/s"""
    step = np.linalg.norm(np.roll(pos, -1, 0) - pos, axis=1)
    v = np.minimum(np.sqrt(grip * GRAVITY / np.maximum(np.abs(soften(curvature(pos), 2)), 1e-6)), top)
    n = len(v)
    for i in range(SPEED_LAPS * n):
        k, j = i % n, (i + 1) % n
        gain = min(power / max(v[k], 5.), .6 * grip * GRAVITY) * (1 - (v[k] / top) ** 2)
        v[j] = min(v[j], math.sqrt(v[k] ** 2 + 2 * gain * step[k]))
    for i in range(SPEED_LAPS * n, 0, -1):
        k, j = (i - 1) % n, i % n
        v[k] = min(v[k], math.sqrt(v[j] ** 2 + 2 * brake * GRAVITY * step[k]))
    return v


def reach(pos, right, turn, most, share=.7, apart=30):
    """How far the ground of each side can go (meters; 2 rows: left, right): not beyond the middle of a turn, nor over the half of the
    way to another part of the track. share: of the radius, apart: samples between 2 parts"""
    n = len(pos)
    out = np.full((2, n), float(most))
    index = np.arange(n)
    for i in range(n):
        for row, side in ((0, -1), (1, 1)):
            if turn[i] * side > 0:
                out[row, i] = min(out[row, i], share / abs(turn[i]))
            d = (pos - pos[i])[:, [0, 2]]
            across = d @ right[i, [0, 2]] * side
            far = np.minimum(np.abs(index - i), n - np.abs(index - i)) > apart
            near = far & (across > 0)
            if near.any():
                out[row, i] = min(out[row, i], ((d[near] ** 2).sum(1) / (2 * across[near])).min())
    return out
