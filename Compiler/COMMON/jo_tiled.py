"""Jo Engine: convert a map of the Tiled editor (.tmx, its tilesets inside or in .tsx files) into a tile map of the engine
(.JTM), shown on a scroll screen of the VDP2 by jo_tilemap_show_layer() (jo/tilemap.h).

Command line:
  python3 jo_tiled.py MAP.tmx OUT.JTM [--layers NAME,NAME...] [--colors16]
      the tile layers of the map (all the visible ones, or the ones named), in their order
      --colors16: tiles of 16 colors (half the VRAM), each tile in one of 16 palettes of 15 colors
  python3 jo_tiled.py info FILE.JTM
      the content of a .JTM file

Rules:
  - the tiles are squares of 8 x 8 or 16 x 16 pixels (the tile size of the map and of its tilesets)
  - the tiles flipped or turned in Tiled are new tiles in the file (the VDP2 mode of the engine has no flip bits); the
    same tiles are written once
  - one palette for the map: 255 colors at most (more are reduced), the index 0 is transparent (the pixels with an alpha
    under 128, or of the color "trans" of a tileset)
  - --colors16: the tiles share 16 palettes of 15 colors (the index 0 of each one is transparent); a tile of more than 15
    colors is reduced, and the colors of all the tiles too when 16 palettes are not enough
  - the attribute of a tile (0 to 255, for the collisions): its property "attribute" (int), or 1 for its property
    "solid" (bool) set; jo_tilemap_get_attribute()
  - the layer data: CSV, base64 (not compressed, zlib, gzip, zstd with the module zstandard), XML; infinite maps too

Format (big endian):
   0  "JTM1"
   4  u8 tile size (8 or 16), u8 layer count, u16 flags (1: attributes, 2: tiles of 16 colors)
   8  u16 width, u16 height (tiles)
  12  u16 tile count (the tile 0 is empty: transparent), u16 color count (colors 1 to count, the index 0 is transparent)
  16  u32 offset of the colors (count x u16, Saturn RGB555 with the bit 15)
  20  u32 offset of the tiles (count x size x size bytes: the 8 x 8 cells of the VDP2, 64 bytes each, rows of 8 pixels;
      a tile of 16 x 16: its 4 cells top left, top right, bottom left, bottom right). Tiles of 16 colors: cells of 32
      bytes, 2 pixels in a byte (the left one in the high bits), the colors of the palette 16 x P + 1 to 16 x P + 15 of
      the tile shown as its indexes 1 to 15
  24  u32 offset of the layers (count x 32 bytes: name (16 bytes, 0 terminated), u32 offset of its tiles (width x height
      x u16, row after row, 0: no tile), u32 offset of its attributes (width x height x u8, 0: none), 8 bytes reserved)
  28  u32 file size
  32  u16 background color of the map (Saturn RGB555, 0: none), 2 bytes reserved
  36  u32 offset of the palettes of the tiles (tiles of 16 colors: count x u8, 0 to 15; else 0), 8 bytes reserved
"""
import base64
import gzip
import os
import struct
import sys
import xml.etree.ElementTree as ET
import zlib

MAGIC = b"JTM1"
HEADER_SIZE = 48
LAYER_RECORD_SIZE = 32
LAYER_NAME_SIZE = 16
CELL = 8
TILE_SIZES = (CELL, 2 * CELL)
MAX_COLORS = 255
ALPHA_SOLID = 128
FLAG_ATTRIBUTES = 1
FLAG_16_COLORS = 2
PALETTES_16 = 16
COLORS_16 = 16
# The colors of a palette of 16 colors (its index 0 is transparent)
SOLID_COLORS_16 = COLORS_16 - 1
# The colors of all the tiles reduced step by step when 16 palettes are not enough
REDUCED_COLORS_16 = (192, 128, 96, 64, 48, 32, 24, SOLID_COLORS_16)
NIBBLE_BITS = 4
# The tiles of a map in one bank of the VRAM (128 KB): the character numbers of the VDP2 (12 bits, 32 bytes each)
VRAM_BANK_SIZE = 0x20000
MAX_MAP_SIZE = 0xFFFF
GID_FLIP_H = 0x80000000
GID_FLIP_V = 0x40000000
GID_FLIP_D = 0x20000000
GID_ROTATE_HEX = 0x10000000
GID_MASK = 0x0FFFFFFF
SATURN_RGB_MSB = 0x8000
CHANNEL_SHIFT = 3
ALIGN = 4


def fail(message):
    raise SystemExit("jo_tiled: " + message)


def saturn_color(r, g, b):
    return SATURN_RGB_MSB | ((b >> CHANNEL_SHIFT) << 10) | ((g >> CHANNEL_SHIFT) << 5) | (r >> CHANNEL_SHIFT)


def parse_color(text):
    """Tiled colors: #RRGGBB or #AARRGGBB"""
    text = text.lstrip('#')
    if len(text) == 8:
        text = text[2:]
    return int(text[0:2], 16), int(text[2:4], 16), int(text[4:6], 16)


def load_image(path, trans):
    from PIL import Image
    img = Image.open(path).convert('RGBA')
    if trans is not None:
        key = parse_color(trans)
        pixels = img.load()
        for y in range(img.height):
            for x in range(img.width):
                if pixels[x, y][:3] == key:
                    pixels[x, y] = (0, 0, 0, 0)
    return img


class Tileset:
    """The tiles of a tileset of the map: gid -> RGBA image of the tile, its attribute"""
    def __init__(self, node, base_dir):
        self.first = int(node.get('firstgid'))
        source = node.get('source')
        if source:
            path = os.path.join(base_dir, source)
            node = ET.parse(path).getroot()
            base_dir = os.path.dirname(path)
        self.tile_w = int(node.get('tilewidth'))
        self.tile_h = int(node.get('tileheight'))
        self.images = {}
        self.attributes = {}
        spacing = int(node.get('spacing', 0))
        margin = int(node.get('margin', 0))
        image = node.find('image')
        if image is not None:
            sheet = load_image(os.path.join(base_dir, image.get('source')), image.get('trans'))
            columns = int(node.get('columns', 0)) or (sheet.width - 2 * margin + spacing) // (self.tile_w + spacing)
            count = int(node.get('tilecount', 0)) or columns * ((sheet.height - 2 * margin + spacing) // (self.tile_h + spacing))
            for k in range(count):
                x = margin + (k % columns) * (self.tile_w + spacing)
                y = margin + (k // columns) * (self.tile_h + spacing)
                self.images[k] = sheet.crop((x, y, x + self.tile_w, y + self.tile_h))
        for tile in node.findall('tile'):
            k = int(tile.get('id'))
            image = tile.find('image')
            if image is not None:
                self.images[k] = load_image(os.path.join(base_dir, image.get('source')), image.get('trans'))
            props = tile.find('properties')
            if props is not None:
                for p in props.findall('property'):
                    name, value = p.get('name'), p.get('value', p.text or '')
                    if name == 'attribute':
                        self.attributes[k] = int(value) & 0xFF
                    elif name == 'solid' and value == 'true':
                        self.attributes.setdefault(k, 1)


def decode_layer_data(data, width, height):
    """The gids of a layer (row after row), a chunk of an infinite map too"""
    encoding = data.get('encoding')
    compression = data.get('compression')
    if encoding == 'csv':
        values = [int(v) for v in data.text.replace('\n', '').split(',') if v.strip()]
    elif encoding == 'base64':
        raw = base64.b64decode(data.text.strip())
        if compression == 'zlib':
            raw = zlib.decompress(raw)
        elif compression == 'gzip':
            raw = gzip.decompress(raw)
        elif compression == 'zstd':
            try:
                import zstandard
            except ImportError:
                fail('zstd layers need the module zstandard (pip install zstandard), or another compression in Tiled')
            raw = zstandard.ZstdDecompressor().decompress(raw, max_output_size=width * height * 4)
        elif compression:
            fail('unknown layer compression: %s' % compression)
        values = list(struct.unpack('<%dI' % (len(raw) // 4), raw))
    elif encoding is None:
        values = [int(t.get('gid', 0)) for t in data.findall('tile')]
    else:
        fail('unknown layer encoding: %s' % encoding)
    if len(values) != width * height:
        fail('layer data of %d tiles, %d expected' % (len(values), width * height))
    return values


def layer_gids(layer, map_w, map_h, origin):
    """The gids of a tile layer on the whole map (the chunks of an infinite map placed)"""
    data = layer.find('data')
    chunks = data.findall('chunk')
    if not chunks:
        return decode_layer_data(data, int(layer.get('width')), int(layer.get('height')))
    gids = [0] * (map_w * map_h)
    for chunk in chunks:
        cx, cy, cw, ch = (int(chunk.get(k)) for k in ('x', 'y', 'width', 'height'))
        values = decode_layer_data_like(data, chunk, cw, ch)
        for j in range(ch):
            for i in range(cw):
                gids[(cy - origin[1] + j) * map_w + cx - origin[0] + i] = values[j * cw + i]
    return gids


def decode_layer_data_like(data, chunk, width, height):
    """A chunk: the encoding and the compression of its layer"""
    for key in ('encoding', 'compression'):
        if data.get(key):
            chunk.set(key, data.get(key))
    return decode_layer_data(chunk, width, height)


def map_bounds(root):
    """The size of the map (tiles) and its origin (the first tile of an infinite map)"""
    if root.get('infinite') != '1':
        return int(root.get('width')), int(root.get('height')), (0, 0)
    xs, ys = [], []
    for chunk in root.iter('chunk'):
        x, y, w, h = (int(chunk.get(k)) for k in ('x', 'y', 'width', 'height'))
        xs += [x, x + w]
        ys += [y, y + h]
    if not xs:
        return 0, 0, (0, 0)
    return max(xs) - min(xs), max(ys) - min(ys), (min(xs), min(ys))


def transform(image, gid):
    """A tile flipped or turned in Tiled (the diagonal flip first, then the horizontal and vertical flips)"""
    from PIL import Image
    if gid & GID_FLIP_D:
        image = image.transpose(Image.TRANSPOSE)
    if gid & GID_FLIP_H:
        image = image.transpose(Image.FLIP_LEFT_RIGHT)
    if gid & GID_FLIP_V:
        image = image.transpose(Image.FLIP_TOP_BOTTOM)
    return image


def pixels_of(image):
    return list(image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata())


def tile_pixels(image):
    return tuple(p if p[3] >= ALPHA_SOLID else None for p in pixels_of(image))


def median_cut(tiles, count):
    """The colors of the tiles reduced to count (the median cut of PIL, the colors weighted by their pixels): the colors
    kept, and each color of the tiles -> the index of its color kept"""
    from PIL import Image
    every = [p[:3] for pixels in tiles for p in pixels if p is not None]
    sample = Image.new('RGB', (len(every), 1))
    sample.putdata(every)
    reduced = sample.quantize(colors=count, method=Image.Quantize.MEDIANCUT)
    pal = reduced.getpalette()[:3 * count]
    order = [tuple(pal[3 * k:3 * k + 3]) for k in range(len(pal) // 3)]
    flat = sorted(set(every))
    strip = Image.new('RGB', (len(flat), 1))
    strip.putdata(flat)
    index = pixels_of(strip.quantize(palette=reduced, dither=Image.Dither.NONE))
    return order, {c: index[k] for k, c in enumerate(flat)}


def build_palette(tiles):
    """The colors of the tiles: 255 at most (reduced by the median cut of PIL over all the tiles when there are more)"""
    colors = {p[:3] for pixels in tiles for p in pixels if p is not None}
    if len(colors) <= MAX_COLORS:
        order = sorted(colors)
        return order, {c: k + 1 for k, c in enumerate(order)}
    order, index = median_cut(tiles, MAX_COLORS)
    print('jo_tiled: %d colors reduced to %d' % (len(colors), len(order)))
    return order, {c: k + 1 for c, k in index.items()}


def recolor(pixels, mapping):
    """A tile with its colors replaced"""
    return tuple(None if p is None else mapping[p[:3]] + (p[3],) for p in pixels)


def pack_palettes_16(color_sets):
    """The tiles in 16 palettes of 15 colors at most: each tile in the palette that grows the least (the tiles of the
    most colors first); None if 16 palettes are not enough"""
    palettes = []
    owner = [0] * len(color_sets)
    for k in sorted(range(len(color_sets)), key=lambda i: -len(color_sets[i])):
        best = None
        for p, pal in enumerate(palettes):
            grown = len(pal | color_sets[k])
            if grown <= SOLID_COLORS_16 and (best is None or grown - len(pal) < best[0]):
                best = (grown - len(pal), p)
        if best is None:
            if len(palettes) == PALETTES_16:
                return None
            palettes.append(set())
            best = (0, len(palettes) - 1)
        palettes[best[1]] |= color_sets[k]
        owner[k] = best[1]
    return palettes, owner


def build_palettes_16(tiles):
    """The 16 palettes of the tiles of 16 colors: the colors (cram index - 1 -> color, the index 0 of each palette
    unused), the palette of each tile, the tiles (their colors reduced when needed)"""
    reduced_tiles = 0
    out = []
    for pixels in tiles:
        if len({p[:3] for p in pixels if p is not None}) > SOLID_COLORS_16:
            order, index = median_cut([pixels], SOLID_COLORS_16)
            pixels = recolor(pixels, {c: order[k] for c, k in index.items()})
            reduced_tiles += 1
        out.append(pixels)
    if reduced_tiles:
        print('jo_tiled: %d tiles of more than %d colors reduced' % (reduced_tiles, SOLID_COLORS_16))
    work = out
    steps = iter(REDUCED_COLORS_16)
    while True:
        packed = pack_palettes_16([{p[:3] for p in pixels if p is not None} for pixels in work])
        if packed is not None:
            break
        count = next(steps)
        order, index = median_cut(out, count)
        work = [recolor(pixels, {c: order[k] for c, k in index.items()}) for pixels in out]
        print('jo_tiled: %d palettes of %d colors not enough, the colors reduced to %d' % (PALETTES_16, SOLID_COLORS_16, count))
    palettes, owner = packed
    colors = [(0, 0, 0)] * (len(palettes) * COLORS_16 - 1)
    lookups = []
    for p, pal in enumerate(palettes):
        lookup = {}
        for k, c in enumerate(sorted(pal)):
            lookup[c] = k + 1
            colors[p * COLORS_16 + k] = c
        lookups.append(lookup)
    return colors, owner, work, lookups


def cells_of(pixels, size, lookup):
    """The bytes of a tile: its 8 x 8 cells (top left, top right, bottom left, bottom right), rows of 8 pixels"""
    out = bytearray()
    for cy in range(0, size, CELL):
        for cx in range(0, size, CELL):
            for y in range(CELL):
                for x in range(CELL):
                    p = pixels[(cy + y) * size + cx + x]
                    out.append(0 if p is None else lookup[p[:3]])
    return bytes(out)


def cells_16_of(pixels, size, lookup):
    """The bytes of a tile of 16 colors: its cells, 2 pixels in a byte (the left one in the high bits)"""
    one = cells_of(pixels, size, lookup)
    return bytes((one[k] << NIBBLE_BITS) | one[k + 1] for k in range(0, len(one), 2))


def convert(path, only_layers=None, colors_16=False):
    root = ET.parse(path).getroot()
    if root.tag != 'map':
        fail('%s is not a Tiled map' % path)
    if root.get('orientation', 'orthogonal') != 'orthogonal':
        fail('only the orthogonal maps are supported')
    size = int(root.get('tilewidth'))
    if size != int(root.get('tileheight')) or size not in TILE_SIZES:
        fail('the tiles must be squares of 8 or 16 pixels (%sx%s)' % (root.get('tilewidth'), root.get('tileheight')))
    base_dir = os.path.dirname(os.path.abspath(path))
    tilesets = sorted((Tileset(n, base_dir) for n in root.findall('tileset')), key=lambda t: t.first)
    for ts in tilesets:
        if ts.images and (ts.tile_w != size or ts.tile_h != size):
            fail('a tileset with tiles of %dx%d, the map has tiles of %dx%d' % (ts.tile_w, ts.tile_h, size, size))
    width, height, origin = map_bounds(root)
    if width > MAX_MAP_SIZE or height > MAX_MAP_SIZE:
        fail('map too big')
    layers = [l for l in root.iter('layer') if (only_layers and l.get('name') in only_layers) or
              (not only_layers and l.get('visible', '1') != '0')]
    if only_layers:
        layers.sort(key=lambda l: only_layers.index(l.get('name')))
    if not layers:
        fail('no tile layer')

    def tileset_of(gid):
        found = None
        for ts in tilesets:
            if ts.first <= gid:
                found = ts
        return found

    unique = {}
    images = []
    keys = {}
    layer_tiles = []
    layer_attrs = []
    for layer in layers:
        gids = layer_gids(layer, width, height, origin)
        tiles = []
        attrs = []
        for raw in gids:
            gid = raw & GID_MASK
            if gid == 0:
                tiles.append(0)
                attrs.append(0)
                continue
            if raw & GID_ROTATE_HEX:
                fail('the hexagonal rotation is not supported')
            ts = tileset_of(gid)
            local = gid - ts.first
            if local not in ts.images:
                fail('tile %d without image' % gid)
            key = (raw & ~GID_MASK, ts.first, local)
            if key not in keys:
                pixels = tile_pixels(transform(ts.images[local], raw))
                if all(p is None for p in pixels):
                    keys[key] = 0
                else:
                    if pixels not in unique:
                        images.append(pixels)
                        unique[pixels] = len(images)
                    keys[key] = unique[pixels]
            tiles.append(keys[key])
            attrs.append(ts.attributes.get(local, 0))
        layer_tiles.append(tiles)
        layer_attrs.append(attrs)
    count = len(images) + 1
    bytes_per_tile = size * size // 2 if colors_16 else size * size
    if count * bytes_per_tile > VRAM_BANK_SIZE:
        fail('%d tiles: %d at most in a bank of the VRAM (%d KB)' % (count, VRAM_BANK_SIZE // bytes_per_tile,
                                                                  VRAM_BANK_SIZE // 1024))
    background = root.get('backgroundcolor')
    m = {
        'size': size, 'width': width, 'height': height, 'background': background, 'tile_palettes': None,
        'layers': [(l.get('name', 'layer'), t, a) for l, t, a in zip(layers, layer_tiles, layer_attrs)],
    }
    if colors_16:
        colors, owner, images, lookups = build_palettes_16(images)
        m['colors'] = colors
        m['tile_palettes'] = [0] + owner
        m['tiles'] = [bytes(bytes_per_tile)] + [cells_16_of(p, size, lookups[owner[k]]) for k, p in enumerate(images)]
    else:
        order, lookup = build_palette(images)
        m['colors'] = order
        m['tiles'] = [bytes(bytes_per_tile)] + [cells_of(p, size, lookup) for p in images]
    return m


def align(n):
    return (n + ALIGN - 1) & ~(ALIGN - 1)


def write_jtm(path, m):
    layers = m['layers']
    has_attrs = any(any(a) for _, _, a in layers)
    o = HEADER_SIZE
    colors_at = o
    o = align(o + 2 * len(m['colors']))
    tiles_at = o
    o += sum(len(t) for t in m['tiles'])
    palettes_at = 0
    if m['tile_palettes'] is not None:
        palettes_at = o
        o += len(m['tile_palettes'])
    layers_at = align(o)
    o = layers_at + LAYER_RECORD_SIZE * len(layers)
    blobs = []
    records = []
    cells = m['width'] * m['height']
    for name, tiles, attrs in layers:
        t_at = align(o)
        o = t_at + 2 * cells
        a_at = 0
        if has_attrs and any(attrs):
            a_at = align(o)
            o = a_at + cells
        records.append((name, t_at, a_at))
        blobs.append((t_at, struct.pack('>%dH' % cells, *tiles)))
        if a_at:
            blobs.append((a_at, bytes(attrs)))
    size = align(o)
    out = bytearray(size)
    bg = saturn_color(*parse_color(m['background'])) if m['background'] else 0
    flags = (FLAG_ATTRIBUTES if has_attrs else 0) | (FLAG_16_COLORS if palettes_at else 0)
    struct.pack_into('>4sBBHHHHHIIIIHxxI', out, 0, MAGIC, m['size'], len(layers), flags, m['width'], m['height'],
                     len(m['tiles']), len(m['colors']), colors_at, tiles_at, layers_at, size, bg, palettes_at)
    for k, c in enumerate(m['colors']):
        struct.pack_into('>H', out, colors_at + 2 * k, saturn_color(*c))
    o = tiles_at
    for t in m['tiles']:
        out[o:o + len(t)] = t
        o += len(t)
    if palettes_at:
        out[palettes_at:palettes_at + len(m['tile_palettes'])] = bytes(m['tile_palettes'])
    for k, (name, t_at, a_at) in enumerate(records):
        rec = layers_at + LAYER_RECORD_SIZE * k
        out[rec:rec + LAYER_NAME_SIZE] = name.encode('ascii', 'replace')[:LAYER_NAME_SIZE - 1].ljust(LAYER_NAME_SIZE, b'\0')
        struct.pack_into('>II', out, rec + LAYER_NAME_SIZE, t_at, a_at)
    for at, blob in blobs:
        out[at:at + len(blob)] = blob
    open(path, 'wb').write(out)
    return out


def info(path):
    d = open(path, 'rb').read()
    if d[:4] != MAGIC:
        fail('%s is not a .JTM file' % path)
    size, nl, flags, w, h, tiles, colors, _, _, layers_at, total = struct.unpack_from('>BBHHHHHIIII', d, 4)
    colors_16 = flags & FLAG_16_COLORS
    print('%s: %d x %d tiles of %d x %d%s, %d layers, %d tiles (%d KB of VRAM), %d colors, %d bytes' % (
        os.path.basename(path), w, h, size, size, ' (16 colors)' if colors_16 else '', nl, tiles,
        tiles * size * size // (2 if colors_16 else 1) // 1024, colors, total))
    for k in range(nl):
        rec = layers_at + LAYER_RECORD_SIZE * k
        name = d[rec:rec + LAYER_NAME_SIZE].split(b'\0')[0].decode('ascii', 'replace')
        t_at, a_at = struct.unpack_from('>II', d, rec + LAYER_NAME_SIZE)
        print('  layer %d "%s"%s' % (k, name, ', attributes' if a_at else ''))


def main(argv):
    if len(argv) == 3 and argv[1] == 'info':
        info(argv[2])
        return
    rest = list(argv[1:])
    only = None
    colors_16 = '--colors16' in rest
    if '--layers' in rest:
        k = rest.index('--layers')
        only = rest[k + 1].split(',')
        del rest[k:k + 2]
    args = [a for a in rest if not a.startswith('--')]
    if len(args) != 2:
        print(__doc__)
        sys.exit(1)
    m = convert(args[0], only, colors_16)
    out = write_jtm(args[1], m)
    print('%s: %d x %d tiles of %d x %d, %d layers, %d tiles, %d colors, %d bytes' % (
        args[1], m['width'], m['height'], m['size'], m['size'], len(m['layers']), len(m['tiles']), len(m['colors']), len(out)))


if __name__ == '__main__':
    main(sys.argv)
