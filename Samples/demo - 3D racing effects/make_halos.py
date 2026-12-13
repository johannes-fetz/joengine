"""The halos of the demo, drawn by the VDP1 in the transparency layer of the engine (jo/transparency.h) and added to the
image by the VDP2: the light of a lamp seen through the air and the lens (a bright core, a wide soft bloom), at a few
levels of brightness (the color of a texel is the light it adds: black adds nothing): the lamps (cd/LAMP2.TGA, their
brightest level only: main.c draws them as they are), the rear lights (cd/TAIL0.TGA to TAIL2.TGA), the headlights white
in a soft bloom with faint rays (cd/HEAD0.TGA to HEAD2.TGA). Only the files that main.c loads. Needs numpy and Pillow.

    python3 make_halos.py
"""
import math
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
LEVELS = 3                      # Brightness levels of a halo (main.c: HALO_LEVELS)
SIZE = 32
# The light added at the middle of a halo at its brightest level: over 1, its core saturates (a white hot lamp) and its
# bloom reaches farther
GAIN = 1.8
# The part of the radius where a halo fades to nothing
EDGE_FADE = 0.55
# The headlights: a small white hot core in a soft bloom (HEAD_BLOOM of the core, fading over HEAD_GLOW of the radius)
# and faint thin rays (the light of a lamp seen through a lens): RAY_COUNT rays, the
# first one across the screen (the longest, RAY_LONG of the radius), the others RAY_SHORT; RAY_WIDTH texels wide at the core
HEAD_CORE = 0.08
HEAD_GLOW = 0.3
HEAD_BLOOM = 0.55
RAY_COUNT = 8
RAY_LONG = 0.85
RAY_SHORT = 0.5
RAY_WIDTH = 0.9
RAY_PART = 0.35
# (a texel darker than this adds too little to be worth drawing: transparent, the VDP1 skips it)
FLOOR = 6


def radial(size, core, bloom, core_part):
    """A light seen through the air: a sharp core and a wide bloom (exponential), 1 in the middle, 0 at the edge"""
    c = (size - 1) / 2.0
    y, x = np.mgrid[0:size, 0:size]
    r = np.hypot(x - c, y - c) / c
    light = core_part * np.exp(-(r / core) ** 2) + (1 - core_part) * np.exp(-r / bloom)
    # (to nothing at the edge of the texture, slowly: a step of the 32768 colors on a dark wall near the camera showed
    # the circle of its edge)
    edge = np.clip((1 - r) / EDGE_FADE, 0, 1)
    return light * edge ** 3


def rays(size):
    """The light of a headlight: a small hot core, a short glow and thin rays that fade to their tips"""
    c = (size - 1) / 2.0
    y, x = np.mgrid[0:size, 0:size]
    dx, dy = x - c, y - c
    r = np.hypot(dx, dy) / c
    light = np.exp(-(r / HEAD_CORE) ** 2) + HEAD_BLOOM * np.exp(-r / HEAD_GLOW)
    beams = np.zeros_like(r)
    for k in range(RAY_COUNT):
        a = math.pi * k / RAY_COUNT
        reach = RAY_LONG if k == 0 else RAY_SHORT if k % 2 == 0 else RAY_SHORT * 0.6
        across = np.abs(-dx * math.sin(a) + dy * math.cos(a))
        beams = np.maximum(beams, np.exp(-(across / RAY_WIDTH) ** 2) * np.clip(1 - r / reach, 0, 1) ** 1.5)
    edge = np.clip((1 - r) / EDGE_FADE, 0, 1)
    return np.clip(light * edge + RAY_PART * beams, 0, 1.2)


def save(name, light, color, level, gain=GAIN):
    rgb = np.clip(light[..., None] * np.array(color, float) * level * gain, 0, 255)
    rgb[rgb.max(-1) < FLOOR] = 0
    Image.fromarray(rgb.astype(np.uint8), 'RGB').save(os.path.join(HERE, 'cd', name + '.TGA'))


def main():
    brightest = [LEVELS - 1]
    kinds = [
        ('LAMP', radial(SIZE, 0.16, 0.32, 0.55), (255, 214, 150), brightest),
        ('TAIL', radial(SIZE, 0.20, 0.28, 0.6), (255, 40, 20), range(LEVELS)),
        ('HEAD', rays(SIZE), (235, 242, 255), range(LEVELS)),
    ]
    for name, light, color, levels in kinds:
        for k in levels:
            save('%s%d' % (name, k), light, color, (k + 1) / float(LEVELS))


if __name__ == '__main__':
    main()
