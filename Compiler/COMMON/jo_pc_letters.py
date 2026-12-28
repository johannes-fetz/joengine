#!/usr/bin/env python3
"""Jo Engine: the letters of the menu of the PC version.

    jo_pc_letters.py FONT_JAPANESE FONT_CHINESE

Reads the texts of jo_engine/pc (pc_texts.c, pc_config.c, pc_ports.c), draws each letter of theirs, and all those of a keyboard,
with the fonts given (files .ttf, .otf or .ttc; FILE:N, the font N of a .ttc) and writes jo_engine/pc/pc_letters.c. To run again
when a text changes. A letter is kept as how far each of its dots is from its outline: sharp at any size.
Needs Pillow and numpy.
"""
import os
import re
import sys

import numpy
from PIL import Image, ImageDraw, ImageFont

SIDE = 40               # PC_LETTER_SIDE
EM = 32                 # PC_LETTER_EM
LEFT, BASELINE = 4, 31  # PC_LETTER_LEFT, PC_LETTER_BASELINE
REACH = 3               # PC_LETTER_REACH: dots, as far as it is measured
FINE = 8                # drawn so many times bigger, to measure
MOST = 63               # a distance: 0 (REACH dots outside) to MOST (inside)
FIRST = 40              # the character of 0 in the file; those that C would take for something else have another one
OTHERS = {92: 122}
FIRST_FAR = 0x2E80      # the first code of the letters of East Asia
KEYBOARD = [chr(c) for c in range(33, 127)]
PC = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'jo_engine', 'pc')
JAPANESE, CHINESE = -2, -1      # the columns of pc_texts.c, from the last one


def strings(line):
    return re.findall(r'"((?:[^"\\]|\\.)*)"', line)


def used():
    """The letters of each language: Japanese and all those that aren't of East Asia, Chinese"""
    letters = [set(KEYBOARD), set()]
    with open(os.path.join(PC, 'pc_texts.c'), encoding='utf-8') as file:
        for line in file:
            texts = strings(line) if line.startswith('    {"') else []
            if len(texts) > 2:
                letters[0].update(texts[JAPANESE])
                letters[1].update(texts[CHINESE])
                for text in texts:
                    letters[0].update(c for c in text if ord(c) < FIRST_FAR)
    for name in ('pc_config.c', 'pc_ports.c'):          # the names of the languages: 日本語, 简体中文
        with open(os.path.join(PC, name), encoding='utf-8') as file:
            for text in strings(file.read()):
                letters['简' in text].update(c for c in text if ord(c) >= FIRST_FAR)
                letters[0].update(c for c in text if 0xA0 < ord(c) < FIRST_FAR)
    return [sorted(c for c in letters[0] if ord(c) > 32), sorted(c for c in letters[1] if ord(c) >= FIRST_FAR)]


def distances(inside):
    """How far each dot is from the nearest one that is inside, up to REACH dots of the letter"""
    reach = REACH * FINE + 1
    out = numpy.full(inside.shape, float(reach))
    for y in range(-reach, reach + 1):
        for x in range(-reach, reach + 1):
            far = (x * x + y * y) ** 0.5
            if far < reach:
                moved = numpy.roll(inside, (y, x), (0, 1))
                out[moved & (out > far)] = far
    return out


def letter_of(font, letter):
    picture = Image.new('L', (SIDE * FINE, SIDE * FINE), 0)
    ImageDraw.Draw(picture).text((LEFT * FINE, BASELINE * FINE), letter, 255, font=font, anchor='ls')
    inside = numpy.asarray(picture) > 127
    far = distances(~inside) - distances(inside)
    small = far.reshape(SIDE, FINE, SIDE, FINE).mean((1, 3)) / FINE
    levels = numpy.clip(numpy.rint((small / REACH + 1) / 2 * MOST), 0, MOST).astype(int).ravel()
    return ''.join(chr(OTHERS.get(v + FIRST, v + FIRST)) for v in levels), round(font.getlength(letter) / FINE)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    out = ['/** @file pc_letters.c', ' *  @brief The letters of the menu. Made by Compiler/COMMON/jo_pc_letters.py: not to be changed by hand',
           ' */', '#include "pc_internal.h"', '', 'const pc_letter         pc_letters[] = {']
    count = 0
    for chinese, (name, letters) in enumerate(zip(sys.argv[1:], used())):
        path, _, index = name.partition(':')
        font = ImageFont.truetype(path, EM * FINE, index=int(index or 0))
        for letter in letters:
            text, width = letter_of(font, letter)
            out.append('    {0x%04X, %d, %d, "%s"},' % (ord(letter), chinese, width, text))
            count += 1
    out += ['};', 'const int               pc_letter_count = sizeof(pc_letters) / sizeof(pc_letters[0]);', '']
    with open(os.path.join(PC, 'pc_letters.c'), 'w', encoding='utf-8', newline='\n') as file:
        file.write('\n'.join(out))
    print('%d letters' % count)


if __name__ == '__main__':
    main()
