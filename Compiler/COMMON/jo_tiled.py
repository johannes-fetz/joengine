"""Jo Engine: convert a map of the Tiled editor (.tmx, its tilesets inside or in .tsx files) into a tile map of the engine
(.JTM), shown on a scroll screen of the VDP2 by jo_tilemap_show_layer() (jo/tilemap.h).

Command line:
  python3 jo_tiled.py MAP.tmx OUT.JTM [--layers NAME,NAME...]
      the tile layers of the map (all the visible ones, or the ones named), in their order
  python3 jo_tiled.py info FILE.JTM
      the content of a .JTM file

Rules:
  - the tiles are squares of 8 x 8 or 16 x 16 pixels (the tile size of the map and of its tilesets)
  - the tiles flipped or turned in Tiled are new tiles in the file (the VDP2 mode of the engine has no flip bits); the
    same tiles are written once
  - one palette for the map: 255 colors at most (more are reduced), the index 0 is transparent (the pixels with an alpha
    under 128, or of the color "trans" of a tileset)
  - the attribute of a tile (0 to 255, for the collisions): its property "attribute" (int), or 1 for its property
    "solid" (bool) set; jo_tilemap_get_attribute()
  - the layer data: CSV, base64 (not compressed, zlib, gzip, zstd with the module zstandard), XML; infinite maps too

Format (big endian):
   0  "JTM1"
   4  u8 tile size (8 or 16), u8 layer count, u16 flags (1: attributes)
   8  u16 width, u16 height (tiles)
  12  u16 tile count (the tile 0 is empty: transparent), u16 color count (colors 1 to count, the index 0 is transparent)
  16  u32 offset of the colors (count x u16, Saturn RGB555 with the bit 15)
  20  u32 offset of the tiles (count x size x size bytes: the 8 x 8 cells of the VDP2, 64 bytes each, rows of 8 pixels;
      a tile of 16 x 16: its 4 cells top left, top right, bottom left, bottom right)
  24  u32 offset of the layers (count x 32 bytes: name (16 bytes, 0 terminated), u32 offset of its tiles (width x height
      x u16, row after row, 0: no tile), u32 offset of its attributes (width x height x u8, 0: none), 8 bytes reserved)
  28  u32 file size
  32  u16 background color of the map (Saturn RGB555, 0: none), 14 bytes reserved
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


def build_palette(tiles):
    """The colors of the tiles: 255 at most (reduced by the median cut of PIL over all the tiles when there are more)"""
    colors = {}
    for pixels in tiles:
        for p in pixels:
            if p is not None:
                colors[p[:3]] = colors.get(p[:3], 0) + 1
    if len(colors) <= MAX_COLORS:
        order = sorted(colors)
        return order, {c: k + 1 for k, c in enumerate(order)}
    from PIL import Image
    # (the colors weighted by their pixels: the median cut of all the pixels of the tiles, then each color mapped)
    every = [p[:3] for pixels in tiles for p in pixels if p is not None]
    sample = Image.new('RGB', (len(every), 1))
    sample.putdata(every)
    reduced = sample.quantize(colors=MAX_COLORS, method=Image.Quantize.MEDIANCUT)
    pal = reduced.getpalette()[:3 * MAX_COLORS]
    order = [tuple(pal[3 * k:3 * k + 3]) for k in range(len(pal) // 3)]
    flat = list(colors)
    strip = Image.new('RGB', (len(flat), 1))
    strip.putdata(flat)
    index = pixels_of(strip.quantize(palette=reduced, dither=Image.Dither.NONE))
    print('jo_tiled: %d colors reduced to %d' % (len(colors), len(order)))
    return order, {c: index[k] + 1 for k, c in enumerate(flat)}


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


def convert(path, only_layers=None):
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
    bytes_per_tile = size * size
    if count * bytes_per_tile > VRAM_BANK_SIZE:
        fail('%d tiles: %d at most in a bank of the VRAM (%d KB)' % (count, VRAM_BANK_SIZE // bytes_per_tile,
                                                                  VRAM_BANK_SIZE // 1024))
    order, lookup = build_palette(images)
    background = root.get('backgroundcolor')
    return {
        'size': size, 'width': width, 'height': height, 'colors': order, 'background': background,
        'tiles': [bytes(bytes_per_tile)] + [cells_of(p, size, lookup) for p in images],
        'layers': [(l.get('name', 'layer'), t, a) for l, t, a in zip(layers, layer_tiles, layer_attrs)],
    }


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
    struct.pack_into('>4sBBHHHHHIIIIH', out, 0, MAGIC, m['size'], len(layers), FLAG_ATTRIBUTES if has_attrs else 0,
                     m['width'], m['height'], len(m['tiles']), len(m['colors']), colors_at, tiles_at, layers_at, size, bg)
    for k, c in enumerate(m['colors']):
        struct.pack_into('>H', out, colors_at + 2 * k, saturn_color(*c))
    o = tiles_at
    for t in m['tiles']:
        out[o:o + len(t)] = t
        o += len(t)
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
    print('%s: %d x %d tiles of %d x %d, %d layers, %d tiles (%d KB of VRAM), %d colors, %d bytes' % (
        os.path.basename(path), w, h, size, size, nl, tiles, tiles * size * size // 1024, colors, total))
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
    if '--layers' in rest:
        k = rest.index('--layers')
        only = rest[k + 1].split(',')
        del rest[k:k + 2]
    args = [a for a in rest if not a.startswith('--')]
    if len(args) != 2:
        print(__doc__)
        sys.exit(1)
    m = convert(args[0], only)
    out = write_jtm(args[1], m)
    print('%s: %d x %d tiles of %d x %d, %d layers, %d tiles, %d colors, %d bytes' % (
        args[1], m['width'], m['height'], m['size'], m['size'], len(m['layers']), len(m['tiles']), len(m['colors']), len(out)))


if __name__ == '__main__':
    main(sys.argv)
