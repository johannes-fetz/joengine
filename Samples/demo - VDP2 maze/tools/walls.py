"""The walls and the floor of the maze, drawn as photos: a relief (heights, in texels) with its colors, lit by a soft light that comes from
the top left, with the shadows of the relief, the damp and the moss. A texel is 2 cm."""
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt, gaussian_filter
from scipy.spatial import cKDTree

CELL, K = 128, 8
N = CELL * K
Y, X = (np.mgrid[0:N, 0:N] + .5) / K


def smooth(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def noise(size, seed, stretch=1.): n = gaussian_filter(np.random.default_rng(seed).standard_normal((N, N)), (size * stretch, size), mode='wrap'); return (n - n.mean()) / n.std()
def grain(seed, sizes=(1.3, 3, 7, 18, 50), power=.8): o = sum(noise(s, seed + i) * s ** (power - .5) for i, s in enumerate(sizes)); return o / o.std()


def cracks(seed, count, length=(20, 60)):
    im = Image.new('L', (N, N)); d = ImageDraw.Draw(im); r = np.random.default_rng(seed)
    for _ in range(count):
        p = r.random(2) * N; a = r.random() * 2 * np.pi
        for _ in range(r.integers(*length)): q = p + np.array((np.cos(a), np.sin(a))) * r.integers(4, 12); d.line((*p, *q), 255, int(r.integers(1, 4))); p = q; a += r.standard_normal() * .55
    return gaussian_filter(np.array(im) / 255., .9)


def shade(c, z, sun=(-.50, -.62, .60), sky=(.60, .62, .66), warm=(.80, .74, .64)):
    z = z * K; dy, dx = np.gradient(gaussian_filter(z, .7, mode='wrap')); n = np.stack((-dx, -dy, np.ones_like(z)), -1); n /= np.linalg.norm(n, axis=-1, keepdims=True); direct = np.clip(n @ np.array(sun), 0, 1); lit = np.ones_like(z)
    for i in range(1, 50): s = i * 1.2; lit = np.minimum(lit, np.clip(1.2 - (np.roll(z, (-int(round(sun[1] / sun[2] * s)), -int(round(sun[0] / sun[2] * s))), (0, 1)) - z - s) / (1.5 + .12 * s), 0, 1))
    open_ = np.ones_like(z)
    for s, k in ((3, .45), (9, .60), (24, .62), (60, .30)): open_ -= k * np.clip((gaussian_filter(z, s, mode='wrap') - z) / (s * 1.5), 0, .8)
    return c * (np.clip(open_, .12, 1.1)[..., None] * np.array(sky) + (direct * lit)[..., None] * np.array(warm))


def small(c, sharp=.45): c = np.clip(c, 0, None).reshape(CELL, K, CELL, K, 3).mean((1, 3)); return np.clip(c + sharp * (c - gaussian_filter(c, (.8, .8, 0), mode='wrap')), 0, 1)


def courses(seed, rows, widths, uneven=.18):
    """Cut stones in rows of different heights: the number of the stone of each place, the distance to its side (texels), the place in it"""
    r = np.random.default_rng(seed); wy = Y + .55 * noise(26, seed + 1) + .16 * noise(6, seed + 2); wx = X + .55 * noise(26, seed + 3) + .16 * noise(6, seed + 4); h = np.array(rows, float); h *= CELL / h.sum(); y0 = np.concatenate(((0,), np.cumsum(h))); row = np.clip(np.searchsorted(y0, wy % CELL, 'right') - 1, 0, len(h) - 1); ids = np.zeros((N, N), int); edge = np.zeros((N, N)); u = np.zeros((N, N)); k = 0
    for i in range(len(h)):
        w = r.uniform(1 - uneven, 1 + uneven, widths[i % len(widths)]); w *= CELL / w.sum(); x0 = np.concatenate(((0,), np.cumsum(w))); shift = r.random() * CELL; m = row == i; sx = (wx[m] + shift) % CELL; c = np.clip(np.searchsorted(x0, sx, 'right') - 1, 0, len(w) - 1); ids[m] = k + c; ey = np.minimum((wy[m] % CELL) - y0[i], y0[i + 1] - wy[m] % CELL); ex = np.minimum(sx - x0[c], x0[c + 1] - sx)
        q = np.maximum(2.6 - np.minimum(ex, 2.6), 0), np.maximum(2.6 - np.minimum(ey, 2.6), 0); edge[m] = np.where((ex < 2.6) & (ey < 2.6), 2.6 - np.hypot(*q), np.minimum(ex, ey)); u[m] = (sx - x0[c]) / w[c]; k += len(w)
    return ids, edge, u, k


def stones(seed, rows, widths, tint, moss=0., damp=.5, joint=1.1):
    ids, edge, u, count = courses(seed, rows, widths); r = np.random.default_rng(seed + 9); tone = 1 + .15 * r.standard_normal(count); hue = r.standard_normal((count, 3)) * np.array((.013, .003, .013)); out = r.uniform(-.5, .5, count); lean = r.uniform(-.7, .7, (count, 2)); g = grain(seed); fine = noise(1.6, seed + 20); mid = noise(5, seed + 21); big = noise(60, seed + 22); edge = edge + .35 * mid + .18 * fine
    face = smooth(joint * .4, joint * 1.9, edge); chisel = np.sin((X * .5 + Y * .86) * 3.2 + 2.2 * mid + r.uniform(0, 6, count)[ids]) * (r.random(count)[ids] < .45); chips = smooth(1.35, 2.0, noise(9, seed + 23) - .35 * np.clip(edge - 2.5, 0, 4)); crack = cracks(seed + 24, 7)
    z = face * (1.9 + out[ids] + lean[ids][..., 0] * (u - .5) + .10 * g + .05 * fine + .045 * chisel) - .8 * chips * face - .7 * crack + (1 - face) * (.10 * g)
    c = (np.array(tint) + hue[ids]) * tone[ids][..., None] * (1 + .13 * g + .06 * fine + .10 * mid + .05 * big)[..., None]; pale = smooth(.9, 2.2, noise(14, seed + 25)); c = c * (1 - .28 * pale)[..., None] + np.array((.52, .50, .45)) * (.28 * pale)[..., None]; mortar = np.array((.30, .275, .235)) * (1 + .12 * g + .10 * fine)[..., None]; c = c * face[..., None] + mortar * (1 - face)[..., None]; c = c * (1 - .45 * crack - .18 * chips * 0)[..., None]
    wet = np.clip(noise(12, seed + 26, 5.) * .6 + noise(40, seed + 27) * .5 - .1, 0, 1.6) * damp; c = c * (1 - .30 * np.clip(wet, 0, 1))[..., None]; soot = smooth(.75, 1., 1 - Y / CELL) * .18 + smooth(.86, 1., Y / CELL) * .32; c = c * (1 - soot)[..., None]
    if moss:
        m = smooth(.15, 1.15, noise(30, seed + 30) * .8 + noise(8, seed + 31) * .45 + 1.15 * (Y / CELL - .45) + .75 * (1 - face) + moss - 1.1); tuft = noise(2.2, seed + 32); green = np.array((.098, .125, .042)) * (1 + .34 * tuft + .18 * noise(6, seed + 33))[..., None] + np.array((.05, .045, 0)) * np.clip(tuft, 0, 2)[..., None] * .5; c = c * (1 - m)[..., None] + green * m[..., None]; z = z + m * (.35 + .28 * tuft)
    return c, z


def door(seed):
    """Old oak, iron bands with their nails, a ring, in a frame of stone"""
    n = 6; frame = 11.; w = (CELL - 2 * frame) / n; u = X - frame; plank = np.clip(np.floor(u / w).astype(int), 0, n - 1); r = np.random.default_rng(seed); e = np.minimum(u - plank * w, (plank + 1) * w - u) + .12 * noise(5, seed + 1); long = noise(1.5, seed + 2, 34.); wide = noise(4., seed + 3, 30.); knots = np.zeros((N, N)); ring = np.zeros((N, N))
    for _ in range(9): kx, ky = r.random(2) * CELL; d = np.hypot((X - kx) * 1.0, (Y - ky) * .42); knots += np.exp(-(d / 1.9) ** 2); ring += np.sin(d * 5) * np.exp(-(d / 5) ** 2)
    split = smooth(1.5, 2.1, noise(1.2, seed + 6, 60.)); tone = (1 + .17 * r.standard_normal(n))[plank]; c = np.array((.225, .128, .062)) * tone[..., None] * (1 + .17 * long + .13 * wide + .10 * ring + .06 * noise(1.5, 9))[..., None] * (1 - .55 * np.clip(knots, 0, 1) - .55 * split)[..., None]; c = c + np.array((.055, .05, .045)) * smooth(.2, 1.6, wide)[..., None]; z = 1.0 * smooth(.1, .9, e) + .07 * long + .06 * wide - .35 * split
    for top in (19, 91):
        m = (Y > top) & (Y < top + 13) & (X > frame) & (X < CELL - frame - 6); rust = smooth(.1, 1.5, noise(9, seed + 11) + .4 * noise(3, seed + 12)); iron = np.array((.115, .115, .125)) * (1 + .22 * noise(3, seed + 13))[..., None] * (1 - rust)[..., None] + np.array((.235, .115, .055)) * rust[..., None]; c = np.where(m[..., None], iron, c); z = np.where(m, 2.1 + .10 * noise(4, seed + 14), z); c = np.where(((Y > top + 13) & (Y < top + 17))[..., None], c * (.70 + .3 * (Y - top - 13) / 4)[..., None], c)
        for i in range(n): d = np.hypot(X - frame - (i + .5) * w, Y - top - 6.5); m2 = d < 2.6; z = np.where(m2, 2.1 + 1.5 * np.sqrt(np.clip(1 - (d / 2.6) ** 2, 0, 1)), z); c = np.where(m2[..., None], np.array((.17, .165, .17)) * (1 + .1 * noise(3, seed + 15))[..., None], c)
    d = np.hypot(X - 101, Y - 66); plate = (np.abs(X - 101) < 4) & (np.abs(Y - 59) < 6); c = np.where(plate[..., None], np.array((.13, .125, .13)), c); z = np.where(plate, 1.8, z); m = np.abs(d - 7.4) < 1.15; c = np.where(m[..., None], np.array((.42, .30, .115)) * (1 + .12 * noise(4, 3))[..., None], c); z = np.where(m, 2.4 + 1.1 * np.sqrt(np.clip(1 - ((d - 7.4) / 1.15) ** 2, 0, 1)), z)
    s, sz = stones(seed + 40, (16, 14, 17, 15, 16, 18), (3,), (.36, .33, .285), 0, .4); f = (X < frame) | (X > CELL - frame) | (Y < 9); c = np.where(f[..., None], s, c); z = np.where(f, sz + 3.2, z - 1.6); return c, z


def banner(base):
    """A cloth on its rod before a wall"""
    c, z = base; u = X - 64; fold = np.sin(u * .30 + .9 * np.sin(Y * .035) + .5) + .45 * np.sin(u * .71 + Y * .02); bottom = 106 - np.abs(u) * .62 + .7 * np.sin(u * 1.1); m = (np.abs(u) < 27.5) & (Y > 11) & (Y < bottom); weave = .05 * np.sin(X * 14) * np.sin(Y * 14); worn = noise(12, 71); red = np.array((.365, .028, .030)) * (1 + .12 * worn + weave)[..., None]; gold = np.array((.60, .41, .115)) * (1 + .10 * worn + 2 * weave)[..., None]; e = np.minimum(27.5 - np.abs(u), (bottom - Y) * .8); cloth = np.where(((e > 2.6) & (e < 4.6))[..., None], gold, red); y = Y - 50; r = np.hypot(u, y); a = np.arctan2(y, u); sun = (r < 9.5) | ((r < 13.2 + 5.5 * np.cos(a * 12)) & (r > 11.2)); cloth = np.where(sun[..., None], gold, cloth); face = ((np.hypot(u + 3.2, y + 1.6) < 1.2) | (np.hypot(u - 3.2, y + 1.6) < 1.2) | ((np.abs(np.hypot(u, y - .5) - 5) < .65) & (y > 2.6))); cloth = np.where(face[..., None], red * .8, cloth); dirt = smooth(.6, 1., Y / 106.) * .35 + .10 * np.clip(noise(20, 72), 0, 2); cloth = cloth * (1 - dirt)[..., None]
    c = np.where(m[..., None], cloth, c); z = np.where(m, 5.2 + 1.1 * fold * smooth(11, 40, Y), z); rod = (np.abs(Y - 10.5) < 1.5) & (np.abs(u) < 32); c = np.where(rod[..., None], np.array((.26, .17, .08)) * (1 + .1 * noise(3, 5, .2))[..., None], c); z = np.where(rod, 6.4 + 1.4 * np.sqrt(np.clip(1 - ((Y - 10.5) / 1.5) ** 2, 0, 1)), z); ball = np.minimum(np.hypot(u + 33, Y - 10.5), np.hypot(u - 33, Y - 10.5)); b = ball < 2.7; c = np.where(b[..., None], gold * 1.1, c); z = np.where(b, 6 + 2.4 * np.sqrt(np.clip(1 - (ball / 2.7) ** 2, 0, 1)), z); return c, z


def slabs():
    """4 slabs of the walls: stones, a banner, stones with moss, a door"""
    a = stones(21, (20, 24, 19, 23, 21, 21), (3, 4, 3), (.375, .345, .30)); b = stones(33, (22, 20, 23, 19, 22, 22), (4, 3), (.35, .33, .285), 1.0, .9); c = stones(25, (20, 24, 19, 23, 21, 21), (3, 4, 3), (.375, .345, .30))
    return [small(shade(*t)) for t in (a, banner(c), b, door(61))]


def ground():
    """The slabs of the floor and of the ceiling"""
    ids, edge, u, count = courses(5, (1, 1), (2,), .06); r = np.random.default_rng(3); g = grain(77); fine = noise(1.6, 78); mid = noise(5, 79); edge = edge + .4 * mid + .15 * fine; face = smooth(.5, 2.2, edge); crack = cracks(8, 9, (40, 90)); worn = noise(34, 80); c = np.array((.345, .325, .295)) * (1 + .09 * r.standard_normal(count))[ids][..., None] * (1 + .13 * g + .07 * fine + .12 * worn)[..., None]; c = c * face[..., None] + np.array((.13, .12, .10)) * (1 + .1 * g)[..., None] * (1 - face)[..., None]; c = c * (1 - .5 * crack)[..., None]; pits = smooth(1.6, 2.3, noise(4, 81)); z = face * (1.2 + r.uniform(-.25, .25, count)[ids] + .10 * g + .05 * fine) - .6 * crack - .45 * pits; return small(shade(c * (1 - .3 * pits)[..., None], z, sun=(-.35, -.42, .84)))


if __name__ == '__main__':
    import sys
    o = np.concatenate(slabs() + [ground()], 1); Image.fromarray((np.clip(o, 0, 1) ** (1 / 1.9) * 255).astype(np.uint8)).resize((1920, 384), 0).save(sys.argv[1])
