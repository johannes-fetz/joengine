"""Jo Engine: make the picture of the surroundings that an object reflects (jo_3d_set_mesh_environment(),
jo_3d_model_set_varnish(), jo_3d_set_mesh_environment_mirror()): a mirror ball seen from the front.

Command line:
  python3 jo_environment.py PANORAMA.png OUT.TGA [--size N]
      PANORAMA: the surroundings all around (twice as wide as high, its middle: ahead of the camera); OUT.TGA: N x N (64)
  python3 jo_environment.py PANORAMA.png OUT.BIN [--size WxH]
      the same for a mirror: the light of each pixel in 14 shades, 4 bits per pixel (64x128), for jo_sprite_add_4bits_lut()

In the generator of a game, the surroundings are a function of a direction:
  def light(d):                     # d: an array of directions (right, up, away from the camera), ... x 3
      return ...                    # the color (... x 3), or the light (...)
  ball = jo_environment.mirror_ball(light, 64, 64)
  pixels = jo_environment.to_4bits(jo_environment.to_shades(jo_environment.mirror_ball(light, 64, 128)))

The colors of a mirror are 14 entries of a color lookup table, from dark to light: mirror_ramp(color), or gloss_ramp(color) for a
paint under a thick varnish (the paint nearly alone, with the lights of the surroundings over it).
"""
import sys

import numpy as np

SHADES = 14                 # (the color 0 is transparent, the color 15 is the end code)
EDGE = .985                 # The picture goes on out of the ball with the color of its edge
DITHER = .3                 # Part of a shade
BALL_SIZE = (64, 64)
MIRROR_SIZE = (64, 128)
SAMPLES = 4                 # For a pixel, on a side
# The ramps: the light where the white starts, how white the lightest shade is
MIRROR_WHITE_START = .74
MIRROR_WHITE = .85
GLOSS_DARKEST = .38         # The paint in the darkest shade
GLOSS_WHITE_START = .46
GLOSS_WHITE = .95
GLOSS_WHITE_CURVE = 1.35


def mirror_ball(light, width, height, samples=SAMPLES):
    """What a mirror ball shows: light(directions) in each pixel (height x width x what it returns)"""
    u, v = np.meshgrid((np.arange(width * samples) + .5) / (width * samples) * 2 - 1,
                       (np.arange(height * samples) + .5) / (height * samples) * 2 - 1)
    r = np.hypot(u, v)
    k = np.where(r > EDGE, EDGE / np.maximum(r, 1e-6), 1)
    normal = np.stack([u * k, -v * k, -np.sqrt(1 - np.minimum(r, EDGE) ** 2)], -1)
    way = np.array((0, 0, 1.))
    seen = np.asarray(light(way - 2 * (normal @ way)[..., None] * normal))
    return seen.reshape((height, samples, width, samples) + seen.shape[2:]).mean((1, 3))


def to_shades(light, dither=DITHER):
    """A picture of the light (0 to 1) in the SHADES of a mirror: the index of each pixel, 1 (dark) to SHADES"""
    h, w = light.shape
    order = np.array(((0, 2), (3, 1))) / 4 + .125 - .5
    grain = np.tile(order, (h // 2 + 1, w // 2 + 1))[:h, :w] * dither
    return np.clip(np.round(light * (SHADES - 1) + grain), 0, SHADES - 1).astype(np.uint8) + 1


def to_4bits(index):
    """The bytes of a picture of 16 colors: 2 pixels per byte, the left one in the high bits"""
    return ((index[:, 0::2] << 4) | index[:, 1::2]).astype(np.uint8).tobytes()


def mirror_ramp(color):
    """The SHADES of a mirror of this tint (0 to 255), from dark to light: the tint, then white"""
    t = np.arange(SHADES)[:, None] / (SHADES - 1)
    tint = np.array(color, float) * np.minimum(t / MIRROR_WHITE_START, 1)
    return tint + (255 - tint) * np.maximum(t - MIRROR_WHITE_START, 0) / (1 - MIRROR_WHITE_START) * MIRROR_WHITE


def gloss_ramp(color):
    """The SHADES of a paint (0 to 255) under a thick varnish, from dark to light"""
    t = np.arange(SHADES)[:, None] / (SHADES - 1)
    paint = np.array(color, float) * (GLOSS_DARKEST + (1 - GLOSS_DARKEST) * np.minimum(t / GLOSS_WHITE_START, 1))
    return paint + (255 - paint) * (np.maximum(t - GLOSS_WHITE_START, 0) / (1 - GLOSS_WHITE_START)) ** GLOSS_WHITE_CURVE * GLOSS_WHITE


def panorama(pixels):
    """The light(d) of a picture of the surroundings all around (h x w x 3)"""
    h, w = pixels.shape[:2]

    def light(d):
        across = np.arctan2(d[..., 0], d[..., 2]) / (2 * np.pi) + .5
        down = .5 - np.arcsin(np.clip(d[..., 1], -1, 1)) / np.pi
        return pixels[np.clip((down * h).astype(int), 0, h - 1), (across * w).astype(int) % w]
    return light


def main(args):
    from PIL import Image
    size = None
    if '--size' in args:
        k = args.index('--size')
        size = [int(n) for n in args[k + 1].lower().split('x')]
        del args[k:k + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    pixels = np.asarray(Image.open(args[0]).convert('RGB'), float)
    mirror = not args[1].lower().endswith('.tga')
    width, height = size * 2 if size and len(size) == 1 else size or (MIRROR_SIZE if mirror else BALL_SIZE)
    if width % 8:
        sys.exit('the width must be a multiple of 8')
    if mirror:
        light = pixels.mean(-1) / 255
        with open(args[1], 'wb') as f:
            f.write(to_4bits(to_shades(mirror_ball(panorama(light), width, height))))
    else:
        Image.fromarray(np.round(mirror_ball(panorama(pixels), width, height)).astype(np.uint8)).save(args[1])
    print('%s: %d x %d' % (args[1], width, height))


if __name__ == '__main__':
    main(sys.argv[1:])
