"""Soft sprites of the Jo Engine: pictures with a transparency for each pixel (smoke, clouds, light, soft shadows), read by
jo_sprite_load_soft(). The VDP2 mixes each pixel with the screens behind it, with one of 8 transparencies.

Command line:
  python3 jo_soft.py OUT.SFT IMAGE [--colors N]
      an image with its alpha (PNG, TGA...), its width padded to a multiple of 8, 255 lines at most

From a Python program:
  import jo_soft
  jo_soft.write("cd/SMOKE.SFT", light, alpha)
      light: height x width x 3, the color of each pixel already multiplied by its alpha (0 to 1, as displayed), or the light
      it adds; alpha: height x width, the part of what is behind that is hidden (0 to 1)

The file: width, height (16 bits), 255 colors, the pixels (transparency << 11 | color, 0: nothing).
"""
import argparse
import struct
import sys

import numpy as np
from PIL import Image

LEVELS = 8
COLORS = 255
MAX_LINES = 255
NOISE_SIZE = 32
# How far the steps between 2 transparencies are spread (0: clean steps, 1: no step, more grain)
SPREAD = .7


def spread_noise(height, width):
    """Numbers from 0 to 1 without groups of near ones: the steps between 2 transparencies are not seen"""
    n = NOISE_SIZE
    y, x = np.mgrid[0:n, 0:n]
    y, x = np.minimum(y, n - y), np.minimum(x, n - x)
    near = np.fft.fft2(np.exp(-(x * x + y * y) / 4.5))
    used, out = np.zeros((n, n)), np.zeros((n, n))
    energy = np.random.default_rng(5).random((n, n)) * 1e-3
    for i in range(n * n):
        k = np.unravel_index((energy + used * 1e9).argmin(), used.shape)
        used[k] = 1
        out[k] = (i + .5) / (n * n)
        energy = np.real(np.fft.ifft2(np.fft.fft2(used) * near))
    return np.tile(out, (height // n + 1, width // n + 1))[:height, :width]


def convert(light, alpha, colors=COLORS):
    """The pixels and the palette"""
    height, width = alpha.shape
    assert width % 8 == 0 and height <= MAX_LINES, 'width: a multiple of 8, %d lines at most' % MAX_LINES
    light = np.clip(np.asarray(light, float), 0, 1)
    noise = spread_noise(height, width)
    # The part of the pixel in the mix, in eighths: at least what its light needs
    part = np.maximum(np.clip(alpha, 0, 1), light.max(-1)) * LEVELS
    part = np.clip(np.floor(part + .5 + (noise - .5) * SPREAD), 0, LEVELS).astype(int)
    shown = part > 0
    color = light * LEVELS / np.maximum(part, 1)[..., None]
    color = np.clip(color * 31 + (noise[..., None] - .5) * .9, 0, 31).round().astype(np.uint8) * 8
    index = np.zeros((height, width), int)
    palette = np.zeros((COLORS, 3), int)
    if shown.any():
        q = Image.fromarray(color[shown][None]).quantize(colors, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE)
        found = np.array((q.getpalette() + [0] * COLORS * 3)[:COLORS * 3]).reshape(-1, 3)
        palette[:] = found
        index[shown] = np.array(q)[0] + 1
    return np.where(shown, (LEVELS - part) << 11 | index, 0), palette


def save(path, pixels, palette):
    """A part of a picture made by convert(): several files can share a palette"""
    height, width = pixels.shape
    level = np.minimum((palette + 4) >> 3, 31)
    words = 0x8000 | level[:, 2] << 10 | level[:, 1] << 5 | level[:, 0]
    with open(path, 'wb') as f:
        f.write(struct.pack('>2H', width, height) + words.astype('>u2').tobytes() + pixels.astype('>u2').tobytes())


def write(path, light, alpha, colors=COLORS):
    save(path, *convert(light, alpha, colors))


def main():
    parser = argparse.ArgumentParser(description='Soft sprites: a transparency for each pixel')
    parser.add_argument('out')
    parser.add_argument('image')
    parser.add_argument('--colors', type=int, default=COLORS)
    options = parser.parse_args()
    picture = np.array(Image.open(options.image).convert('RGBA')).astype(float) / 255
    picture = np.pad(picture, ((0, 0), (0, -picture.shape[1] % 8), (0, 0)))
    if picture.shape[0] > MAX_LINES:
        sys.exit('%s: %d lines, %d at most' % (options.image, picture.shape[0], MAX_LINES))
    write(options.out, picture[..., :3] * picture[..., 3:], picture[..., 3], options.colors)


if __name__ == '__main__':
    main()
