#!/usr/bin/env python3
"""Make the liquid metal of the environment mapping demo: one object, its shapes and the wave that runs on it.

    python3 models/make_liquid.py

It writes models/shapes/*.obj, models/shapes.json, cd/LIQUID.JOM, and the pictures of cd/ from the ones of textures/. All the
shapes have the same points and the same polygons, those of a cube swollen into a ball: only quads, no pole. Each shape is a
vertex animation of one frame, the demo mixes them (jo_3d_mix_mesh_shapes()). The wave is made of 2 shapes, the ball with the
wave and with the wave a quarter of a turn later. Needs numpy and Pillow.
"""
import json
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
DEMO = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(DEMO, '..', '..', 'Compiler', 'COMMON'))
import jo_model  # noqa: E402

CELLS = 8                                   # polygons on an edge of the cube: 6 x 8 x 8 = 384
SCALE = 50
HIT = np.array([.30, .45, .84])             # where the wave starts (Y up, the front of the object is +Z)
WAVE_HEIGHT = .16
WAVE_COUNT = 8.                             # radians of wave per radian of surface
WAVE_REACH = 1.7
STAR_ARMS = 5
VASE_LOBES = 5
PICTURES = ('CHROME', 'GOLD', 'COPPER', 'GLASS', 'BACK')


def ball():
    """The points on the unit sphere and the quads (counterclockwise seen from outside)"""
    index, points, quads = {}, [], []
    steps = np.tan(np.linspace(-np.pi / 4, np.pi / 4, CELLS + 1))
    for axis in range(3):
        for side in (-1, 1):
            grid = np.zeros((CELLS + 1, CELLS + 1), int)
            for i, a in enumerate(steps):
                for j, b in enumerate(steps):
                    p = np.zeros(3)
                    p[axis], p[(axis + 1) % 3], p[(axis + 2) % 3] = side, a, b
                    p /= np.linalg.norm(p)
                    key = tuple(np.round(p, 6) + 0.)
                    if key not in index:
                        index[key] = len(points)
                        points.append(p)
                    grid[i, j] = index[key]
            for i in range(CELLS):
                for j in range(CELLS):
                    q = [grid[i, j], grid[i + 1, j], grid[i + 1, j + 1], grid[i, j + 1]]
                    quads.append(q if side > 0 else q[::-1])
    return np.array(points), quads


def star(d):
    x, y, z = d.T
    r = .88 + .36 * np.cos(STAR_ARMS * np.arctan2(x, y)) * (x * x + y * y)
    return np.stack([x * r * 1.12, y * r * 1.12, z * .62], 1)


def vase(d):
    x, y, z = d.T
    turn = np.arctan2(x, z)
    r = np.minimum(np.sqrt(np.maximum(0, 1 - y * y)) * 1.7, 1) ** .8
    r *= (.67 + .30 * np.sin((y + .25) * 3 + 3.4)) * (1 + .15 * np.cos(VASE_LOBES * turn))
    return np.stack([r * np.sin(turn + y * 1.5), y * 1.3, r * np.cos(turn + y * 1.5)], 1)


def wave(d, phase):
    a = np.arccos(np.clip(d @ (HIT / np.linalg.norm(HIT)), -1, 1))
    return d * (1 + WAVE_HEIGHT * np.exp(-(a / WAVE_REACH) ** 2) * np.cos(a * WAVE_COUNT - phase))[:, None]


def write_obj(path, points, quads):
    with open(path, 'w', newline='\n') as f:
        f.write('mtllib ../liquid.mtl\nusemtl metal\n')
        f.writelines('v %.5f %.5f %.5f\n' % tuple(p) for p in points)
        f.writelines('f %s\n' % ' '.join(str(i + 1) for i in q) for q in quads)


def main():
    d, quads = ball()
    shapes = {'ball': d, 'star': star(d), 'vase': vase(d), 'wave0': wave(d, 0), 'wave1': wave(d, np.pi / 2)}
    os.makedirs(os.path.join(HERE, 'shapes'), exist_ok=True)
    with open(os.path.join(HERE, 'liquid.mtl'), 'w', newline='\n') as f:
        f.write('newmtl metal\nKd 1 1 1\n')
    for name, points in shapes.items():
        write_obj(os.path.join(HERE, 'shapes', name + '.obj'), points, quads)
    with open(os.path.join(HERE, 'shapes.json'), 'w', newline='\n') as f:
        json.dump({'animations': [{'name': n, 'frames': ['shapes/%s.obj' % n]} for n in shapes]}, f, indent=1)
    if jo_model.main([os.path.join(HERE, 'shapes', 'ball.obj'), '-o', os.path.join(DEMO, 'cd', 'LIQUID.JOM'), '--scale', str(SCALE),
                      '--morph', os.path.join(HERE, 'shapes.json')]):
        sys.exit(1)
    for name in PICTURES:
        Image.open(os.path.join(DEMO, 'textures', name + '.png')).convert('RGB').save(os.path.join(DEMO, 'cd', name + '.TGA'))


if __name__ == '__main__':
    main()
