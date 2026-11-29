"""Makes the textures of the sprite pack demo (shaded and textured by code: stone, wood, canvas, brass, bark, leaves),
saves them in images/ and writes cd/SPRITES.SPR with Compiler/COMMON/jo_sprite_pack.py, each texture with its anchor:
the foot of the tower and of the tree, the hub of the sails, the hook of the lantern.

    python3 make_pack.py
"""
import os
import sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Compiler", "COMMON"))
import jo_sprite_pack as JSP  # noqa: E402

LIGHT = np.array([-0.55, -0.45, 0.70])
LIGHT = LIGHT / np.linalg.norm(LIGHT)
AMBIENT = 0.38
SUPERSAMPLE = 4
SEED = 7

# Sizes (pixels of the screen) and anchors of the textures, in the order of the pack (sprite.h of the demo)
TOWER_SIZE = (48, 104)
SAILS_SIZE = (120, 120)
LANTERN_SIZE = (24, 44)
TREE_SIZE = (72, 96)


def noise(h, w, scale, rng):
    """Smooth value noise (0 to 1): a coarse random grid enlarged with bicubic interpolation"""
    gh, gw = max(2, int(h / scale) + 2), max(2, int(w / scale) + 2)
    grid = Image.fromarray((rng.random((gh, gw)) * 255).astype(np.uint8))
    return np.asarray(grid.resize((w, h), Image.BICUBIC), np.float64) / 255


def fractal(h, w, rng, scales=(16, 8, 4, 2)):
    out = sum(noise(h, w, s, rng) / (k + 1) for k, s in enumerate(scales))
    return out / sum(1 / (k + 1) for k in range(len(scales)))


def lit(albedo, nx, ny, nz):
    """Lambert light from the top left and an ambient light"""
    d = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    return np.clip(albedo * (AMBIENT + (1 - AMBIENT) * d)[..., None], 0, 1)


def finish(rgb, alpha, size, name):
    """The supersampled render reduced to the size of the screen, its alpha cut (the Saturn has no partial alpha)"""
    img = np.dstack([rgb, alpha[..., None]])
    big = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "RGBA")
    small = big.resize(size, Image.LANCZOS)
    px = np.asarray(small).copy()
    px[..., 3] = np.where(px[..., 3] >= JSP.ALPHA_SOLID, 255, 0)
    path = os.path.join(HERE, "images", name + ".png")
    Image.fromarray(px, "RGBA").save(path)
    return path


def tower(rng):
    w, h = TOWER_SIZE[0] * SUPERSAMPLE, TOWER_SIZE[1] * SUPERSAMPLE
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    roof_h = 0.2 * h
    t = np.clip((y - roof_h) / (h - roof_h), 0, 1)
    half = (0.30 + 0.17 * t) * w
    u = (x - w / 2) / half
    body = (np.abs(u) <= 1) & (y >= roof_h)
    course = 6.0 * SUPERSAMPLE
    row = np.floor((y - roof_h) / course)
    block = 9.0 * SUPERSAMPLE
    col = np.floor((x + (row % 2) * block / 2) / block)
    mortar = ((y - roof_h) % course < SUPERSAMPLE * 0.9) | ((x + (row % 2) * block / 2) % block < SUPERSAMPLE * 0.9)
    tint = rng.random((int(row.max()) + 3, int(col.max()) + 3))
    stone = np.array([0.62, 0.57, 0.50]) * (0.78 + 0.35 * tint[row.astype(int) + 1, col.astype(int) + 1])[..., None]
    stone *= (0.85 + 0.3 * fractal(h, w, rng))[..., None]
    stone = np.where(mortar[..., None], np.array([0.40, 0.37, 0.33]), stone)
    nz = np.sqrt(np.clip(1 - u * u, 0, 1))
    rgb = lit(stone, u, np.zeros_like(u), nz)
    door_half, door_top = 0.09 * w, 0.87 * h
    door = ((np.abs(x - w / 2) < door_half) & (y >= door_top)) | ((x - w / 2) ** 2 + (y - door_top) ** 2 < door_half ** 2)
    rgb = np.where(door[..., None], np.array([0.20, 0.12, 0.07]) * (0.8 + 0.4 * fractal(h, w, rng))[..., None], rgb)
    window = (np.abs(x - w / 2 - 0.08 * w) < 0.05 * w) & (np.abs(y - 0.45 * h) < 0.05 * h)
    rgb = np.where(window[..., None], np.array([0.08, 0.07, 0.09]), rgb)
    roof_half = 0.36 * w * np.clip((y + 0.02 * h) / roof_h, 0, 1)
    roof = (np.abs(x - w / 2) <= roof_half) & (y < roof_h + SUPERSAMPLE)
    shingle = (np.floor(y / (3 * SUPERSAMPLE)) % 2) * 0.12 + 0.88 * (0.8 + 0.3 * fractal(h, w, rng, (6, 3, 2)))
    ru = np.clip((x - w / 2) / np.maximum(roof_half, 1), -1, 1)
    roof_rgb = lit(np.array([0.36, 0.20, 0.12]) * shingle[..., None], ru * 0.8, -0.5 * np.ones_like(ru),
                   np.sqrt(np.clip(1 - 0.64 * ru * ru - 0.25, 0, 1)))
    rgb = np.where(roof[..., None], roof_rgb, rgb)
    alpha = (body | roof).astype(np.float64)
    return finish(rgb, alpha, TOWER_SIZE, "tower"), (TOWER_SIZE[0] // 2, TOWER_SIZE[1] - 1)


def sails(rng):
    w, h = SAILS_SIZE[0] * SUPERSAMPLE, SAILS_SIZE[1] * SUPERSAMPLE
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    cx, cy = w / 2, h / 2
    rgb = np.zeros((h, w, 3))
    alpha = np.zeros((h, w))
    grain = fractal(h, w, rng, (24, 6, 2))
    weave = 0.9 + 0.1 * ((np.floor(x / SUPERSAMPLE) + np.floor(y / SUPERSAMPLE)) % 2)
    for k in range(4):
        a = k * np.pi / 2
        along = (x - cx) * np.cos(a) + (y - cy) * np.sin(a)
        across = -(x - cx) * np.sin(a) + (y - cy) * np.cos(a)
        spar = (along > 0) & (along < 0.49 * w) & (np.abs(across) < 0.022 * w)
        sail = (along > 0.12 * w) & (along < 0.47 * w) & (across > 0.03 * w) & (across < 0.15 * w)
        lattice = sail & (((along / w * 100) % 7 < 0.9) | (np.abs(across - 0.09 * w) < 0.004 * w))
        cloth = lit(np.array([0.86, 0.82, 0.72]) * (weave * (0.9 + 0.15 * grain))[..., None],
                    -0.25 * np.sin(across / (0.15 * w) * np.pi) * np.ones_like(x), np.zeros_like(x), np.ones_like(x))
        wood = lit(np.array([0.45, 0.30, 0.17]) * (0.75 + 0.4 * grain)[..., None], np.zeros_like(x),
                   -np.sign(across) * 0.5, np.ones_like(x) * 0.85)
        rgb = np.where(sail[..., None] & ~lattice[..., None], cloth, rgb)
        rgb = np.where((spar | lattice)[..., None], wood, rgb)
        alpha = np.maximum(alpha, (spar | sail).astype(np.float64))
    r = np.hypot(x - cx, y - cy) / (0.06 * w)
    hub = r <= 1
    nz = np.sqrt(np.clip(1 - r * r, 0, 1))
    iron = lit(np.array([0.30, 0.29, 0.28]) * (0.85 + 0.2 * grain)[..., None], (x - cx) / (0.06 * w), (y - cy) / (0.06 * w), nz)
    rgb = np.where(hub[..., None], iron, rgb)
    alpha = np.maximum(alpha, hub.astype(np.float64))
    return finish(rgb, alpha, SAILS_SIZE, "sails"), (SAILS_SIZE[0] // 2, SAILS_SIZE[1] // 2)


def lantern(rng):
    w, h = LANTERN_SIZE[0] * SUPERSAMPLE, LANTERN_SIZE[1] * SUPERSAMPLE
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    u = (x - w / 2) / (0.42 * w)
    ring = (np.abs(np.hypot(x - w / 2, y - 0.07 * h) - 0.05 * h) < 0.016 * h)
    cap = (np.abs(x - w / 2) < (0.12 + 0.30 * np.clip((y - 0.12 * h) / (0.12 * h), 0, 1)) * w) & (y >= 0.12 * h) & (y < 0.26 * h)
    glass = (np.abs(u) <= 1) & (y >= 0.26 * h) & (y < 0.82 * h)
    base = (np.abs(x - w / 2) < 0.38 * w) & (y >= 0.82 * h) & (y < 0.92 * h)
    bars = glass & ((np.abs(u) > 0.86) | (np.abs(u) < 0.06))
    brass_tex = (0.8 + 0.3 * fractal(h, w, rng, (8, 3, 1)))[..., None]
    nz = np.sqrt(np.clip(1 - np.clip(u, -1, 1) ** 2, 0, 1))
    brass = lit(np.array([0.78, 0.58, 0.24]) * brass_tex, np.clip(u, -1, 1), np.zeros_like(u), nz)
    brass += 0.35 * np.clip(1 - np.abs(u + 0.45) / 0.15, 0, 1)[..., None]
    flame_r = np.hypot((x - w / 2) / (0.12 * w), (y - 0.58 * h) / (0.16 * h))
    glow = np.clip(1.2 - flame_r * 0.55, 0, 1)
    glass_rgb = np.array([0.55, 0.32, 0.08]) + glow[..., None] * np.array([0.45, 0.55, 0.45])
    glass_rgb = np.clip(glass_rgb + 0.25 * np.clip(1 - np.abs(u + 0.55) / 0.12, 0, 1)[..., None], 0, 1)
    rgb = np.where(glass[..., None], glass_rgb, 0)
    rgb = np.where((cap | base | bars | ring)[..., None], np.clip(brass, 0, 1), rgb)
    alpha = (ring | cap | glass | base).astype(np.float64)
    return finish(rgb, alpha, LANTERN_SIZE, "lantern"), (LANTERN_SIZE[0] // 2, 0)


def tree(rng):
    w, h = TREE_SIZE[0] * SUPERSAMPLE, TREE_SIZE[1] * SUPERSAMPLE
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    trunk_half = (0.06 + 0.05 * np.clip((y - 0.55 * h) / (0.45 * h), 0, 1)) * w
    trunk = (np.abs(x - w / 2) < trunk_half) & (y > 0.45 * h)
    bark = np.array([0.33, 0.24, 0.16]) * (0.6 + 0.6 * noise(h, w, 3, rng) * noise(h, w, 40, rng))[..., None]
    tu = np.clip((x - w / 2) / np.maximum(trunk_half, 1), -1, 1)
    rgb = lit(bark, tu, np.zeros_like(tu), np.sqrt(1 - tu * tu))
    alpha = trunk.astype(np.float64)
    blobs = [(0.50, 0.33, 0.30), (0.30, 0.42, 0.20), (0.70, 0.42, 0.21), (0.42, 0.20, 0.19), (0.60, 0.22, 0.18),
             (0.50, 0.50, 0.20)]
    leaves = fractal(h, w, rng, (10, 5, 2))
    for bx, by, br in blobs:
        dx, dy = (x - bx * w) / (br * w), (y - by * h) / (br * w)
        d = dx * dx + dy * dy
        inside = d <= 1 + 0.35 * (leaves - 0.5)
        nz = np.sqrt(np.clip(1 - np.clip(d, 0, 1), 0, 1))
        green = np.array([0.20, 0.36, 0.12]) * (0.55 + 0.8 * leaves)[..., None]
        shade = lit(green, dx * 0.9, dy * 0.9, nz)
        shade *= (0.75 + 0.25 * (1 - np.clip(by - 0.2, 0, 1)))
        rgb = np.where(inside[..., None], shade, rgb)
        alpha = np.maximum(alpha, inside.astype(np.float64))
    return finish(rgb, alpha, TREE_SIZE, "tree"), (TREE_SIZE[0] // 2, TREE_SIZE[1] - 1)


def main():
    rng = np.random.default_rng(SEED)
    os.makedirs(os.path.join(HERE, "images"), exist_ok=True)
    textures = [JSP.texture_from_image(path, anchor) for path, anchor in (tower(rng), sails(rng), lantern(rng), tree(rng))]
    out = os.path.join(HERE, "cd", "SPRITES.SPR")
    JSP.write_pack(out, textures)
    JSP.print_info(out)


if __name__ == "__main__":
    main()
