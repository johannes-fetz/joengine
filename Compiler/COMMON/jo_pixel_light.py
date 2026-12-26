"""Jo Engine: the tables of the light by pixel of the point lights (.JPX), read by jo_3d_point_lights_load_per_pixel()
(jo/light.h): a light that multiplies the textures instead of being added to them.

Command line:
  python3 jo_pixel_light.py -o cd/LIGHT.JPX cd/WALL.JOM cd/FLOOR.JOM ...
      the textures of 16 colors embedded in these models: all the ones of the meshes lit by the point lights
In a generator (textures: jo_mesh.Texture objects of 16 colors):
  jo_pixel_light.write('cd/LIGHT.JPX', textures)

How it works:
  - a pixel drawn by the VDP1 is a code: 1024 + 32 x level of blue + level of red. A level is a logarithm: 1 / STEPS_PER_HALF of
    a factor of 2. The gouraud shading adds the levels of the light: a product
  - the VDP2 makes the color of each code. The green comes from the red and from the blue (GREENS): a warm, white or cold light on
    stone, wood or metal, not a green, purple or pure red one. A warning tells the textures too far from these colors

Format (big endian):
   0  "JPX1"
   4  u16 texture count, u16 reserved
   8  32 x u16: for each value of a channel of the usual gouraud color, the level to add
  72  1024 x u16: the color of each code (RGB 555 of the Saturn)
      then for each texture: its name (16 characters), its 16 colors as codes, its mean color as a code, u16 reserved
"""

import argparse
import math
import struct
import sys

import numpy as np

import jo_model

MAGIC = b'JPX1'
COLOR_LEVELS = 31
GOURAUD_NEUTRAL = 16
LEVELS = 32
BRIGHTEST = LEVELS - 1
STEPS_PER_HALF = 6.0
# The level of a texel of brightness 1: the levels over it are for the light
TEXEL_LEVEL = 22
FIRST_COLOR = LEVELS * LEVELS
LUT_COLORS = 16
# (the last color is the end code of the VDP1, never a pixel: see jo_mesh.Texture)
LUT_PIXELS = slice(1, LUT_COLORS - 1)
TEXTURE_HEADER = 24
FORMAT_16_COLORS = 1
# The green of a color, out of its brightest channel, by log2(red / blue): from the light of the sky to the one of embers
GREENS = ((-4.0, 0.25), (-2.6, 0.38), (-1.6, 0.58), (-0.7, 0.82), (0.0, 1.0), (0.45, 0.87), (1.2, 0.66), (2.3, 0.46), (3.2, 0.2))
# A texture whose green is farther than this from the green made (out of its brightest channel) gets a warning
MAX_GREEN_ERROR = 0.25


def channels(color):
    return [color & COLOR_LEVELS, (color >> 5) & COLOR_LEVELS, (color >> 10) & COLOR_LEVELS]


def saturn(color):
    r, g, b = (int(min(COLOR_LEVELS, max(0, round(c)))) for c in color)
    return 0x8000 | (b << 10) | (g << 5) | r


def texel_level(value):
    return int(max(0, round(TEXEL_LEVEL + STEPS_PER_HALF * math.log2(max(value, 1.0) / COLOR_LEVELS))))


def code(color):
    return FIRST_COLOR | texel_level(color[2]) * LEVELS | texel_level(color[0])


def green_part(octaves):
    """The green of a color out of its brightest channel. octaves: log2(red / blue)"""
    return np.interp(octaves, *zip(*GREENS))


def green_error(color):
    r, g, b = (max(c, 1.0) for c in color)
    return abs(green_part(math.log2(r / b)) - g / max(r, b))


def light_levels(palettes, values):
    """The level that gives the textures the same mean brightness as each value of the usual gouraud shading (at most the one
    that brings the brightest texel to the last level: over it, the VDP1 would wrap around to dark)"""
    most = COLOR_LEVELS / max(palette[LUT_PIXELS].max() for palette in palettes)
    levels = []
    for gouraud in range(LEVELS):
        power = min(most, np.clip(values + gouraud - GOURAUD_NEUTRAL, 0, COLOR_LEVELS).mean() / values.mean())
        level = GOURAUD_NEUTRAL + BRIGHTEST - TEXEL_LEVEL + STEPS_PER_HALF * math.log2(power) if power > 0 else 0
        levels.append(int(min(BRIGHTEST, max(0, math.floor(level + 0.5 if power < most else level)))))
    return levels


def screen_colors():
    """The color of each code"""
    colors = []
    for blue in range(LEVELS):
        for red in range(LEVELS):
            r, b = (COLOR_LEVELS * 2.0 ** ((level - BRIGHTEST) / STEPS_PER_HALF) if level else 0.0 for level in (red, blue))
            colors.append(saturn((r, max(r, b) * green_part((red - blue) / STEPS_PER_HALF), b)))
    return colors


def build(textures):
    """The bytes of the file. textures: (name, the 16 colors (RGB 555), the index of each pixel) each"""
    palettes = [np.array([channels(c) for c in palette], float) for _, palette, _ in textures]
    pixels = [palette[np.asarray(index).reshape(-1)] for palette, (_, _, index) in zip(palettes, textures)]
    out = MAGIC + struct.pack('>HH', len(textures), 0)
    out += struct.pack('>%dH' % LEVELS, *light_levels(palettes, np.concatenate(pixels).max(1)))
    out += struct.pack('>%dH' % FIRST_COLOR, *screen_colors())
    for (name, _, _), palette, seen in zip(textures, palettes, pixels):
        mean = seen.mean(0)
        error = green_error(mean)
        if error > MAX_GREEN_ERROR:
            print('jo_pixel_light: warning: %s: its color changes (green off by %d %%): grey, warm or bluish textures only' %
                  (name, round(100 * error)))
        out += jo_model.name16(name) + struct.pack('>%dH' % (LUT_COLORS + 2), *[code(c) for c in palette], code(mean), 0)
    return out


def write(path, textures):
    """textures: the jo_mesh.Texture objects (16 colors) of the meshes lit by the point lights"""
    data = build([(t.name, t.palette, t.index) for t in textures])
    with open(path, 'wb') as f:
        f.write(data)
    return len(data)


def read_textures(path):
    """The textures of 16 colors embedded in a JOM file: (name, colors, the index of each pixel) each"""
    data = jo_model.read_jom(path)['chunks'].get('TIMG')
    if data is None:
        return []
    textures = []
    p = 4
    for _ in range(struct.unpack_from('>I', data)[0]):
        name = data[p:p + 16].split(b'\0')[0].decode()
        width, height, kind = struct.unpack_from('>HHH', data, p + 16)
        p += TEXTURE_HEADER
        if kind != FORMAT_16_COLORS:
            print('jo_pixel_light: warning: %s of %s has not 16 colors: not lit by pixel' % (name, path))
            p += (width * height * 2 + 3) // 4 * 4
            continue
        palette = struct.unpack_from('>%dH' % LUT_COLORS, data, p)
        packed = np.frombuffer(data, np.uint8, width * height // 2, p + 2 * LUT_COLORS)
        textures.append((name, palette, np.stack([packed >> 4, packed & 15], 1).reshape(-1)))
        p += (2 * LUT_COLORS + width * height // 2 + 3) // 4 * 4
    return textures


def main(argv=None):
    parser = argparse.ArgumentParser(description='The tables of the light by pixel (.JPX) from the textures of JOM models')
    parser.add_argument('models', nargs='+', help='the .JOM files lit by the point lights (their embedded textures of 16 colors)')
    parser.add_argument('-o', '--output', required=True, help='the .JPX file')
    args = parser.parse_args(argv)
    textures = {}
    for path in args.models:
        for texture in read_textures(path):
            textures.setdefault(texture[0], texture)
    if not textures:
        print('jo_pixel_light: no texture of 16 colors embedded in these models (jo_model.py --embed-textures)')
        return 1
    data = build(list(textures.values()))
    with open(args.output, 'wb') as f:
        f.write(data)
    print('%s: %d textures (%s), %d bytes' % (args.output, len(textures), ', '.join(textures), len(data)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
