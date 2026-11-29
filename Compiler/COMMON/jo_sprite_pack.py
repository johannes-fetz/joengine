"""Sprite packs of the Jo Engine: the 16 colors textures of a game in one file, each with its color lookup table and its
anchor (the pixel drawn at the position of the object), read by jo_sprite_add_pack() one texture after the other.
Format: Documentation/sprite_pack_format.md.

Command line:
  python3 jo_sprite_pack.py build OUT.SPR IMAGE[@X,Y] ... [--anchor center|bottom|top-left] [--colors N] [--compress]
      a texture per image (PNG, TGA...: transparent pixels by their alpha, or the color of the top left pixel with
      --key), its colors reduced to N (14 by default, 15 at most: the index 0 is transparent), its width padded to a
      multiple of 8; @X,Y gives the anchor of an image, else --anchor
  python3 jo_sprite_pack.py info PACK.SPR
      the textures of a pack (a pack compressed by jo_lz.py -f too): sizes, anchors, colors, VRAM
  python3 jo_sprite_pack.py palette OUT.PAL IMAGE
      a palette file (jo_palette_load()) of the colors of an image of 255 colors at most, in their order

From a Python program (the assets of a game made by code):
  import jo_sprite_pack as JSP
  tex = JSP.Texture(width, height, indices, colors, anchor_x, anchor_y)   # indices: rows of 0 to 15, colors: 16 words
  JSP.write_pack("cd/HERO.SPR", [tex, ...])
  JSP.write_palette("cd/HUD.PAL", [JSP.saturn_color(r, g, b), ...])
"""
import os
import struct
import sys

MAGIC = b"JSP1"
PALETTE_MAGIC = b"JPL1"
COLORS = 16
# Colors of a texture: 15 indexes (the index 0 is transparent); the index 15 is also the end code of the VDP1 for the
# 3D polygons that use the texture (jo_model.py keeps 14 colors), so 14 by default
MAX_COLORS = 15
DEFAULT_COLORS = 14
WIDTH_STEP = 8
MAX_WIDTH = 504
MAX_HEIGHT = 255
PALETTE_MAX_COLORS = 255
SATURN_RGB_MSB = 0x8000
CHANNEL_MAX = 31
BYTE_MAX = 255
ALPHA_SOLID = 128
TEXTURE_ALIGN = 32
LUT_BYTES = COLORS * 2
ANCHORS = ("center", "bottom", "top-left")


def saturn_color(r, g, b):
    """An RGB color (0 to 255 each) as a color of the Saturn (RGB 555, its bit 15 set)"""
    def c(v):
        return int(round(max(0, min(BYTE_MAX, v)) * CHANNEL_MAX / BYTE_MAX))
    return SATURN_RGB_MSB | (c(b) << 10) | (c(g) << 5) | c(r)


def rgb_of(color):
    """A color of the Saturn (RGB 555) as RGB (0 to 255 each)"""
    return tuple((color >> shift & CHANNEL_MAX) * BYTE_MAX // CHANNEL_MAX for shift in (0, 5, 10))


class Texture:
    """A 16 colors texture of a pack: its width (a multiple of 8, 504 at most), its height (255 at most), its pixels
    (height rows of width indexes, 0 transparent), its 16 colors (index 0 unused: 0), its anchor (pixels from its top
    left corner, may be outside of it)"""

    def __init__(self, width, height, indices, colors, anchor_x=0, anchor_y=0, name=""):
        self.width, self.height, self.indices, self.colors = width, height, indices, list(colors)
        self.anchor_x, self.anchor_y, self.name = int(anchor_x), int(anchor_y), name

    def check(self):
        if self.width % WIDTH_STEP or not 0 < self.width <= MAX_WIDTH or not 0 < self.height <= MAX_HEIGHT:
            raise ValueError("%s: %d x %d (width a multiple of %d up to %d, height up to %d)" %
                             (self.name, self.width, self.height, WIDTH_STEP, MAX_WIDTH, MAX_HEIGHT))
        if len(self.colors) != COLORS:
            raise ValueError("%s: %d colors (%d needed)" % (self.name, len(self.colors), COLORS))

    def data(self):
        """The bytes of the texture in a pack"""
        self.check()
        out = bytearray(struct.pack(">HHhh", self.width, self.height, self.anchor_x, self.anchor_y))
        out += struct.pack(">%dH" % COLORS, *self.colors)
        return bytes(out) + self.pixel_bytes()

    def pixel_bytes(self):
        """The pixels, 2 per byte (the left one in the high bits)"""
        try:
            import numpy as np
        except ImportError:
            np = None
        if np is not None:
            px = np.asarray(self.indices, dtype=np.uint8)
            if px.shape != (self.height, self.width):
                raise ValueError("%s: pixels %s (%d x %d needed)" % (self.name, px.shape, self.height, self.width))
            return ((px[:, 0::2] << 4) | px[:, 1::2]).tobytes()
        out = bytearray()
        for row in self.indices:
            row = [int(v) for v in row]
            if len(row) != self.width:
                raise ValueError("%s: a row of %d pixels (%d needed)" % (self.name, len(row), self.width))
            out += bytes((row[i] << 4) | row[i + 1] for i in range(0, self.width, 2))
        return bytes(out)

    def vram(self):
        """The bytes taken in the VRAM of the VDP1: the pixels (rounded up to the alignment of the textures) and the
        table"""
        return (self.width * self.height // 2 + TEXTURE_ALIGN - 1) // TEXTURE_ALIGN * TEXTURE_ALIGN + LUT_BYTES


def pack_data(textures):
    """The bytes of a pack: "JSP1", the count, the textures (Texture, or any object with a data() method giving the
    bytes of a texture)"""
    textures = list(textures)
    return MAGIC + struct.pack(">H", len(textures)) + b"".join(t.data() for t in textures)


def write_pack(path, textures):
    with open(path, "wb") as f:
        f.write(pack_data(textures))


def palette_data(colors):
    """The bytes of a palette file: "JPL1", the count, the colors (the color k: the index k + 1 of the palette)"""
    colors = list(colors)
    if len(colors) > PALETTE_MAX_COLORS:
        raise ValueError("%d colors (%d at most)" % (len(colors), PALETTE_MAX_COLORS))
    return PALETTE_MAGIC + struct.pack(">H", len(colors)) + struct.pack(">%dH" % len(colors), *colors)


def write_palette(path, colors):
    with open(path, "wb") as f:
        f.write(palette_data(colors))


def decompressed(raw):
    """The content of a file compressed by jo_lz.py -f, else the file as it is"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import jo_lz
    return jo_lz.decompress(raw[len(jo_lz.MAGIC):]) if raw[:len(jo_lz.MAGIC)] == jo_lz.MAGIC else raw


def read_pack(path_or_bytes):
    """The textures of a pack (Texture objects), from a file (compressed or not) or its bytes"""
    raw = path_or_bytes
    if not isinstance(raw, (bytes, bytearray)):
        with open(raw, "rb") as f:
            raw = f.read()
    raw = decompressed(raw)
    if raw[:len(MAGIC)] != MAGIC:
        raise ValueError("not a sprite pack (%r)" % raw[:len(MAGIC)])
    count = struct.unpack(">H", raw[4:6])[0]
    pos = 6
    out = []
    for k in range(count):
        width, height, ax, ay = struct.unpack(">HHhh", raw[pos:pos + 8])
        colors = list(struct.unpack(">%dH" % COLORS, raw[pos + 8:pos + 8 + LUT_BYTES]))
        pos += 8 + LUT_BYTES
        size = width * height // 2
        px = raw[pos:pos + size]
        if len(px) != size:
            raise ValueError("texture %d cut short" % k)
        pos += size
        rows = []
        for y in range(height):
            line = px[y * width // 2:(y + 1) * width // 2]
            rows.append([v for b in line for v in (b >> 4, b & 15)])
        out.append(Texture(width, height, rows, colors, ax, ay, "%d" % k))
    return out


def anchor_of(mode, width, height):
    if mode == "center":
        return width // 2, height // 2
    if mode == "bottom":
        return width // 2, height - 1
    return 0, 0


def pixels_of(img):
    """The pixels of a PIL image, row after row"""
    return list(img.get_flattened_data() if hasattr(img, "get_flattened_data") else img.getdata())


def texture_from_image(path, anchor=None, anchor_mode="center", colors=DEFAULT_COLORS, key=False):
    """A texture of an image: its transparent pixels (alpha under half, or the color of its top left pixel with key) at
    the index 0, its colors reduced to colors (they are kept as they are when they are not more), its width padded with
    transparent pixels to a multiple of 8"""
    from PIL import Image
    img = Image.open(path).convert("RGBA")
    width, height = img.size
    px = pixels_of(img)
    keyed = px[0][:3] if key else None
    solid = [p[3] >= ALPHA_SOLID and (keyed is None or p[:3] != keyed) for p in px]
    rgb = Image.new("RGB", img.size)
    rgb.putdata([p[:3] if s else (0, 0, 0) for p, s in zip(px, solid)])
    used = sorted({saturn_color(*p[:3]) for p, s in zip(px, solid) if s})
    if len(used) > colors:
        # (the colors reduced among the solid pixels only: the transparent ones would take a color)
        sample = Image.new("RGB", (max(1, sum(solid)), 1))
        sample.putdata([p[:3] for p, s in zip(px, solid) if s])
        reduced = sample.quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal = reduced.getpalette()[:colors * 3]
        mapped = pixels_of(reduced)
        index_of = {}
        idx = [0] * len(px)
        table = []
        k = 0
        for i, s in enumerate(solid):
            if not s:
                continue
            entry = mapped[k]
            k += 1
            c = saturn_color(*pal[3 * entry:3 * entry + 3])
            if c not in index_of:
                table.append(c)
                index_of[c] = len(table)
            idx[i] = index_of[c]
    else:
        table = used
        index_of = {c: k + 1 for k, c in enumerate(table)}
        idx = [index_of[saturn_color(*p[:3])] if s else 0 for p, s in zip(px, solid)]
    padded = (width + WIDTH_STEP - 1) // WIDTH_STEP * WIDTH_STEP
    rows = [idx[y * width:(y + 1) * width] + [0] * (padded - width) for y in range(height)]
    lut = [0] + table + [0] * (COLORS - 1 - len(table))
    ax, ay = anchor if anchor is not None else anchor_of(anchor_mode, width, height)
    return Texture(padded, height, rows, lut, ax, ay, os.path.basename(path))


def parse_image_arg(arg):
    """IMAGE or IMAGE@X,Y"""
    if "@" in arg:
        path, at = arg.rsplit("@", 1)
        x, y = at.split(",")
        return path, (int(x), int(y))
    return arg, None


def print_info(path):
    textures = read_pack(path)
    print("%s: %d textures, %d bytes of VRAM" % (path, len(textures), sum(t.vram() for t in textures)))
    for k, t in enumerate(textures):
        used = len({v for row in t.indices for v in row if v})
        print("  %3d: %3d x %3d, anchor (%d, %d), %d colors" % (k, t.width, t.height, t.anchor_x, t.anchor_y, used))


def main(argv):
    if len(argv) < 2 or argv[0] not in ("build", "info", "palette"):
        sys.exit(__doc__)
    if argv[0] == "info":
        for path in argv[1:]:
            print_info(path)
        return
    if argv[0] == "palette":
        from PIL import Image
        img = Image.open(argv[2]).convert("RGB")
        seen = []
        for p in pixels_of(img):
            c = saturn_color(*p)
            if c not in seen:
                seen.append(c)
        write_palette(argv[1], seen)
        print("%s: %d colors" % (argv[1], len(seen)))
        return
    out, images, mode, colors, key, compress = argv[1], [], "center", DEFAULT_COLORS, False, False
    args = iter(argv[2:])
    for a in args:
        if a == "--anchor":
            mode = next(args)
            if mode not in ANCHORS:
                sys.exit("--anchor: one of %s" % ", ".join(ANCHORS))
        elif a == "--colors":
            colors = int(next(args))
            if not 1 <= colors <= MAX_COLORS:
                sys.exit("--colors: 1 to %d" % MAX_COLORS)
        elif a == "--key":
            key = True
        elif a == "--compress":
            compress = True
        else:
            images.append(parse_image_arg(a))
    textures = [texture_from_image(p, at, mode, colors, key) for p, at in images]
    data = pack_data(textures)
    if compress:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import jo_lz
        data = jo_lz.compress_file(data)
    with open(out, "wb") as f:
        f.write(data)
    print("%s: %d textures, %d bytes of VRAM, %d bytes" % (out, len(textures), sum(t.vram() for t in textures), len(data)))


if __name__ == "__main__":
    main(sys.argv[1:])
