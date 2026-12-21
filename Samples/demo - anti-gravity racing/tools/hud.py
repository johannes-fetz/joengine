"""The fonts of the head-up display: angular glyphs, big ones (the position, the lap, the speed, the start: cd/HUDBIG.TGA)
and small ones (the labels: cd/HUDSML.TGA), drawn by program; the game loads them with jo_font_load() (the same glyphs, see
main.c)"""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

BIG_GLYPHS = '0123456789/GO!'
BIG_W, BIG_H = 16, 16
COUNT_W, COUNT_H = 40, 48
MARGIN = 1.6                                # Pixels of a big glyph of BIG_H around its strokes
SMALL_GLYPHS = ' 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ./!-:'
SMALL_W, SMALL_H = 8, 10
SMALL_PER_ROW = 32
SUPERSAMPLE = 8
SLANT = 0.15                                # The italic of the big glyphs (of their height)
STROKE = 0.3                                # The stroke of the big glyphs (of their width)
GLYPH_ASPECT = 0.55                         # The width of the big glyphs (of their height)
OUTLINE = (8, 30, 16)                      # Never black: black is the transparent color of the TGA
FILL_TOP = (240, 255, 244)
FILL_BOTTOM = (90, 255, 140)
SMALL_COLOR = (130, 255, 170)

# 7 segments (A top, B top right, C bottom right, D bottom, E bottom left, F top left, G middle) in a box of 1 x 2
SEGMENTS = {'A': ((0, 0), (1, 0)), 'B': ((1, 0), (1, 1)), 'C': ((1, 1), (1, 2)), 'D': ((0, 2), (1, 2)),
            'E': ((0, 1), (0, 2)), 'F': ((0, 0), (0, 1)), 'G': ((0, 1), (1, 1))}
BIG_STROKES = {'0': 'ABCDEF', '1': 'BC', '2': 'ABGED', '3': 'ABGCD', '4': 'FGBC', '5': 'AFGCD', '6': 'AFGEDC',
               '7': 'ABC', '8': 'ABCDEFG', '9': 'GFABCD', 'G': 'AFEDC', 'O': 'ABCDEF'}

# 5 x 7 pixels
SMALL_BITMAPS = {
    ' ': [], '.': ['00000'] * 6 + ['00100'], '/': ['00001', '00010', '00010', '00100', '01000', '01000', '10000'],
    '!': ['00100'] * 5 + ['00000', '00100'], '-': ['00000'] * 3 + ['11111'] + ['00000'] * 3,
    ':': ['00000', '00100', '00000', '00000', '00000', '00100', '00000'],
    '0': ['01110', '10001', '10011', '10101', '11001', '10001', '01110'],
    '1': ['00100', '01100', '00100', '00100', '00100', '00100', '01110'],
    '2': ['01110', '10001', '00001', '00110', '01000', '10000', '11111'],
    '3': ['11110', '00001', '00001', '01110', '00001', '00001', '11110'],
    '4': ['00010', '00110', '01010', '10010', '11111', '00010', '00010'],
    '5': ['11111', '10000', '11110', '00001', '00001', '10001', '01110'],
    '6': ['00110', '01000', '10000', '11110', '10001', '10001', '01110'],
    '7': ['11111', '00001', '00010', '00100', '01000', '01000', '01000'],
    '8': ['01110', '10001', '10001', '01110', '10001', '10001', '01110'],
    '9': ['01110', '10001', '10001', '01111', '00001', '00010', '01100'],
    'A': ['01110', '10001', '10001', '11111', '10001', '10001', '10001'],
    'B': ['11110', '10001', '10001', '11110', '10001', '10001', '11110'],
    'C': ['01111', '10000', '10000', '10000', '10000', '10000', '01111'],
    'D': ['11110', '10001', '10001', '10001', '10001', '10001', '11110'],
    'E': ['11111', '10000', '10000', '11110', '10000', '10000', '11111'],
    'F': ['11111', '10000', '10000', '11110', '10000', '10000', '10000'],
    'G': ['01111', '10000', '10000', '10011', '10001', '10001', '01111'],
    'H': ['10001', '10001', '10001', '11111', '10001', '10001', '10001'],
    'I': ['01110', '00100', '00100', '00100', '00100', '00100', '01110'],
    'J': ['00111', '00010', '00010', '00010', '00010', '10010', '01100'],
    'K': ['10001', '10010', '10100', '11000', '10100', '10010', '10001'],
    'L': ['10000', '10000', '10000', '10000', '10000', '10000', '11111'],
    'M': ['10001', '11011', '10101', '10101', '10001', '10001', '10001'],
    'N': ['10001', '11001', '10101', '10011', '10001', '10001', '10001'],
    'O': ['01110', '10001', '10001', '10001', '10001', '10001', '01110'],
    'P': ['11110', '10001', '10001', '11110', '10000', '10000', '10000'],
    'Q': ['01110', '10001', '10001', '10001', '10101', '10010', '01101'],
    'R': ['11110', '10001', '10001', '11110', '10100', '10010', '10001'],
    'S': ['01111', '10000', '10000', '01110', '00001', '00001', '11110'],
    'T': ['11111', '00100', '00100', '00100', '00100', '00100', '00100'],
    'U': ['10001', '10001', '10001', '10001', '10001', '10001', '01110'],
    'V': ['10001', '10001', '10001', '10001', '10001', '01010', '00100'],
    'W': ['10001', '10001', '10001', '10101', '10101', '10101', '01010'],
    'X': ['10001', '10001', '01010', '00100', '01010', '10001', '10001'],
    'Y': ['10001', '10001', '01010', '00100', '00100', '00100', '00100'],
    'Z': ['11111', '00001', '00010', '00100', '01000', '10000', '11111'],
}


def big_glyph(c, cell_w=BIG_W, cell_h=BIG_H):
    """A big glyph (cell_w x cell_h): angular strokes, slanted, white to green with a dark outline"""
    s = SUPERSAMPLE
    w, h = cell_w * s, cell_h * s
    margin = MARGIN * cell_h / BIG_H * s
    gw, gh = min(w - 2 * margin - SLANT * (h - 2 * margin), (h - 2 * margin) * GLYPH_ASPECT), (h - 2 * margin) / 2
    stroke = STROKE * gw

    def at(px, py):
        y = margin + py * gh
        return (margin + px * gw + SLANT * (h - y - margin), y)
    shape = Image.new('L', (w, h), 0)
    draw = ImageDraw.Draw(shape)
    if c == '/':
        draw.line([at(0.1, 2), at(0.9, 0)], fill=255, width=int(stroke))
    elif c == '!':
        draw.line([at(0.5, 0), at(0.5, 1.45)], fill=255, width=int(stroke))
        draw.line([at(0.5, 1.75), at(0.5, 2)], fill=255, width=int(stroke))
    else:
        for seg in BIG_STROKES[c]:
            (x0, y0), (x1, y1) = SEGMENTS[seg]
            if c == '1':
                x0 = x1 = 0.5
            draw.line([at(x0, y0), at(x1, y1)], fill=255, width=int(stroke))
            for px, py in ((x0, y0), (x1, y1)):
                cx, cy = at(px, py)
                draw.rectangle((cx - stroke / 2, cy - stroke / 2, cx + stroke / 2, cy + stroke / 2), fill=255)
        if c == 'G':
            draw.line([at(0.45, 1), at(1, 1)], fill=255, width=int(stroke))
    inner = np.asarray(shape.resize((cell_w, cell_h), Image.LANCZOS), float) / 255.0
    grown = np.asarray(shape.filter(ImageFilter.MaxFilter(2 * s + 1))
                       .resize((cell_w, cell_h), Image.LANCZOS), float) / 255.0
    t = np.linspace(0, 1, cell_h)[:, None, None]
    fill = np.array(FILL_TOP) * (1 - t) + np.array(FILL_BOTTOM) * t
    img = np.zeros((cell_h, cell_w, 3))
    # (the edge of the stroke between the fill and the outline: smooth at the size of the screen)
    edge = np.clip(inner, 0, 1)[..., None]
    on = grown > 0.45
    img[on] = (np.broadcast_to(fill, (cell_h, cell_w, 3)) * edge + np.array(OUTLINE) * (1 - edge))[on]
    return img


def small_glyph(c):
    """A small glyph (SMALL_W x SMALL_H): 5 x 7 pixels and a dark outline"""
    img = np.zeros((SMALL_H, SMALL_W, 3))
    bits = np.zeros((SMALL_H, SMALL_W), bool)
    for r, row in enumerate(SMALL_BITMAPS[c]):
        for k, b in enumerate(row):
            if b == '1':
                bits[1 + r, 1 + k] = True
    grown = bits.copy()
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            grown |= np.roll(np.roll(bits, dy, 0), dx, 1)
    img[grown & ~bits] = OUTLINE
    img[bits] = SMALL_COLOR
    return img


def big_font(cell_w=BIG_W, cell_h=BIG_H):
    """The big glyphs in a row (jo_font_load(): cell_w x cell_h each); COUNT_W x COUNT_H: the countdown, its own size (a
    font scaled by the VDP1 shows its pixels)"""
    img = np.zeros((cell_h, cell_w * len(BIG_GLYPHS), 3))
    for k, c in enumerate(BIG_GLYPHS):
        img[:, k * cell_w:(k + 1) * cell_w] = big_glyph(c, cell_w, cell_h)
    return np.clip(img, 0, 255).astype(np.uint8)


def small_font():
    """The small glyphs in rows of SMALL_PER_ROW (the mapping of jo_font_load() has a new line after each row)"""
    rows = -(-len(SMALL_GLYPHS) // SMALL_PER_ROW)
    img = np.zeros((rows * SMALL_H, SMALL_PER_ROW * SMALL_W, 3))
    for k, c in enumerate(SMALL_GLYPHS):
        y = (k // SMALL_PER_ROW) * SMALL_H
        x = (k % SMALL_PER_ROW) * SMALL_W
        img[y:y + SMALL_H, x:x + SMALL_W] = small_glyph(c)
    return np.clip(img, 0, 255).astype(np.uint8)


