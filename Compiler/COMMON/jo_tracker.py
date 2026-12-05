#!/usr/bin/env python3
"""Jo Engine: convert a tracker module (ProTracker MOD, FastTracker 2 XM) into a song of the engine (.JOT), played by the
sound driver of the 68000 (JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1, see jo_audio_load_song()).

Usage: python3 jo_tracker.py song.xm SONG.JOT

The .JOT file (big endian, the offsets from its start; the engine copies it whole in the sound RAM):
  header (96 bytes)
     0  'JOT1'
     4  u8 channels, u8 orders, u8 restart order, u8 flags (1: linear frequencies (XM), 2: ProTracker rules (MOD))
     8  u8 speed (ticks per row), u8 tempo (BPM), u8 global volume (0 to 64), u8 instruments
    12  u16 patterns, u16 samples
    16  u32 orders (u8 each)
    20  u32 patterns (a u32 offset for each one)
    24  u32 instruments (212 bytes each)
    28  u32 samples (16 bytes each)
    32  s16 pitch constant: 768 x log2(frequency / 44100) of the reference (linear: 8363 Hz; Amiga: clock / 1712)
    34  u16 0
    36  u32 size of the file
    64  u8 panning of each channel (32 bytes, 0 left to 255 right)
  orders, then the pattern table, then the patterns (2 bytes aligned): u16 rows, then each row: events then 0xFF. An
  event: u8 channel, u8 mask (1 note, 2 instrument, 4 volume column, 8 effect, 16 parameter), then the bytes of the mask
  (note: 1 to 96, 97 key off; effect: 0 to 35, the XM numbering: 0-F, then G = 16 ... Z = 35)
  instruments (212 bytes): u8 sample of each note (96: the sample + 1, 0 none), volume envelope then panning envelope
  (u8 points, sustain, loop start, loop end, flags (1 on, 2 sustain, 4 loop), 0, 12 x (u16 x, u16 y)), u16 fadeout,
  u8 auto vibrato type, sweep, depth, rate, then 2 zeros
  samples (16 bytes): u32 data offset, u16 length, u16 loop start, u16 loop end (the samples), u8 flags (1: 16 bits;
  bits 1-2: the loop: 0 none, 1 forward, 3 ping pong), u8 volume (0 to 64), u8 panning, s8 relative note, s8 finetune
  (1/128 semitone), u8 octaves shifted (a sample longer than 65535 samples is resampled at a half rate)
  the data of the samples (4 bytes aligned): 8 bits signed, or 16 bits signed big endian
"""
import math
import struct
import sys

MAX_SAMPLE_LENGTH = 0xFFFF
MAX_CHANNELS = 28
NOTE_KEY_OFF = 97
FLAG_LINEAR = 1
FLAG_PROTRACKER = 2
LOOP_FORWARD = 1
LOOP_PING_PONG = 3
OUTPUT_RATE = 44100
LINEAR_REFERENCE = 8363
AMIGA_REFERENCE_PERIOD = 1712
AMIGA_PAL_CLOCK = 7093789.2 * 2
XM_AMIGA_CLOCK = 8363 * 1712
UNITS_PER_OCTAVE = 768
INSTRUMENT_SIZE = 212
SAMPLE_SIZE = 16
HEADER_SIZE = 96
ENVELOPE_POINTS = 12

MOD_PERIODS = [1712, 1616, 1525, 1440, 1357, 1281, 1209, 1141, 1077, 1017, 961, 907,
               856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
               428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
               214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
               107, 101, 95, 90, 85, 80, 76, 71, 67, 64, 60, 57]
# (MOD period 1712: the note C-2 of the XM numbering, 1 = C-0; 428 = C-4: 8287 Hz on a PAL Amiga)
MOD_FIRST_NOTE = 25


class Sample:
    def __init__(self):
        self.data = []
        self.bits16 = False
        self.loop = 0
        self.loop_start = 0
        self.loop_end = 0
        self.volume = 64
        self.pan = 128
        self.relnote = 0
        self.finetune = 0
        self.shift = 0


class Envelope:
    def __init__(self):
        self.points = []
        self.sustain = 0
        self.loop_start = 0
        self.loop_end = 0
        self.flags = 0


class Instrument:
    def __init__(self):
        self.map = [0] * 96
        self.volume = Envelope()
        self.panning = Envelope()
        self.fadeout = 0
        self.vibrato = (0, 0, 0, 0)


class Song:
    def __init__(self):
        self.channels = 4
        self.orders = []
        self.restart = 0
        self.flags = 0
        self.speed = 6
        self.tempo = 125
        self.global_volume = 64
        self.patterns = []
        self.instruments = []
        self.samples = []
        self.pans = []
        self.clock = AMIGA_PAL_CLOCK
        self.warnings = set()


def u16le(b, o):
    return b[o] | (b[o + 1] << 8)


def u32le(b, o):
    return b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)


def s8(v):
    return v - 256 if v >= 128 else v


def read_mod(data):
    song = Song()
    magic = data[1080:1084].decode('latin-1')
    if magic in ('M.K.', 'M!K!', 'FLT4', '4CHN'):
        song.channels = 4
    elif magic == 'FLT8':
        song.channels = 8
    elif magic[1:] == 'CHN' and magic[0].isdigit():
        song.channels = int(magic[0])
    elif magic[2:] in ('CH', 'CN') and magic[:2].isdigit():
        song.channels = int(magic[:2])
    else:
        raise ValueError('not a 31 samples MOD (magic %r)' % magic)
    song.flags = FLAG_PROTRACKER
    song.clock = AMIGA_PAL_CLOCK
    lengths = []
    for i in range(31):
        o = 20 + i * 30
        s = Sample()
        length = (data[o + 22] << 8 | data[o + 23]) * 2
        ft = data[o + 24] & 0xF
        s.finetune = (ft - 16 if ft >= 8 else ft) * 16
        s.volume = min(64, data[o + 25])
        ls = (data[o + 26] << 8 | data[o + 27]) * 2
        ll = (data[o + 28] << 8 | data[o + 29]) * 2
        if ll > 2 and ls < length:
            s.loop = LOOP_FORWARD
            s.loop_start = ls
            s.loop_end = min(length, ls + ll)
        lengths.append(length)
        song.samples.append(s)
        ins = Instrument()
        ins.map = [i + 1] * 96
        song.instruments.append(ins)
    song_length = data[950]
    song.restart = data[951] if data[951] < song_length else 0
    song.orders = list(data[952:952 + song_length])
    pattern_count = max(data[952:952 + 128]) + 1
    o = 1084
    for p in range(pattern_count):
        rows = []
        for r in range(64):
            row = []
            for c in range(song.channels):
                b0, b1, b2, b3 = data[o:o + 4]
                o += 4
                period = ((b0 & 0xF) << 8) | b1
                instrument = (b0 & 0xF0) | (b2 >> 4)
                effect = b2 & 0xF
                param = b3
                note = 0
                if period:
                    best = min(range(len(MOD_PERIODS)), key=lambda k: abs(MOD_PERIODS[k] - period))
                    note = MOD_FIRST_NOTE + best
                if effect == 0xE and (param >> 4) == 8:
                    effect, param = 8, (param & 0xF) * 17
                row.append((note, instrument, 0, effect, param))
            rows.append(row)
        song.patterns.append(rows)
    for i, s in enumerate(song.samples):
        raw = data[o:o + lengths[i]]
        o += lengths[i]
        s.data = [s8(v) for v in raw]
        if len(s.data) < lengths[i]:
            song.warnings.add('the file is cut: sample %d is shorter' % (i + 1))
    song.pans = [0 if (c & 3) in (0, 3) else 255 for c in range(song.channels)]
    return song


def read_envelope(data, o, count, sustain, loop_start, loop_end, flags):
    env = Envelope()
    count = min(count, ENVELOPE_POINTS)
    env.points = [(u16le(data, o + k * 4), u16le(data, o + k * 4 + 2)) for k in range(count)]
    env.sustain, env.loop_start, env.loop_end, env.flags = sustain, loop_start, loop_end, flags & 7
    if count == 0:
        env.flags = 0
    return env


def read_xm(data):
    if data[:17] != b'Extended Module: ':
        raise ValueError('not an XM file')
    song = Song()
    header_size = u32le(data, 60)
    song_length = u16le(data, 64)
    song.restart = u16le(data, 66)
    song.channels = u16le(data, 68)
    pattern_count = u16le(data, 70)
    instrument_count = u16le(data, 72)
    song.flags = FLAG_LINEAR if u16le(data, 74) & 1 else 0
    song.clock = XM_AMIGA_CLOCK
    song.speed = u16le(data, 76)
    song.tempo = u16le(data, 78)
    song.orders = list(data[80:80 + song_length])
    if song.restart >= song_length:
        song.restart = 0
    o = 60 + header_size
    for p in range(pattern_count):
        h = u32le(data, o)
        rows_count = u16le(data, o + 5)
        size = u16le(data, o + 7)
        d = o + h
        end = d + size
        rows = []
        for r in range(rows_count):
            row = []
            for c in range(song.channels):
                if size == 0:
                    row.append((0, 0, 0, 0, 0))
                    continue
                b = data[d]
                if b & 0x80:
                    d += 1
                    fields = []
                    for bit in range(5):
                        if b & (1 << bit):
                            fields.append(data[d])
                            d += 1
                        else:
                            fields.append(0)
                else:
                    fields = list(data[d:d + 5])
                    d += 5
                row.append(tuple(fields))
            rows.append(row)
        if size and d != end:
            song.warnings.add('pattern %d: packed size differs' % p)
        song.patterns.append(rows)
        o = o + h + size
    for i in range(instrument_count):
        h = u32le(data, o)
        sample_count = u16le(data, o + 27)
        ins = Instrument()
        if sample_count == 0:
            song.instruments.append(ins)
            o += h
            continue
        sample_header = u32le(data, o + 29)
        keymap = data[o + 33:o + 33 + 96]
        vpts = data[o + 225]
        ppts = data[o + 226]
        ins.volume = read_envelope(data, o + 129, vpts, data[o + 227], data[o + 228], data[o + 229], data[o + 233])
        ins.panning = read_envelope(data, o + 177, ppts, data[o + 230], data[o + 231], data[o + 232], data[o + 234])
        ins.vibrato = (data[o + 235], data[o + 236], data[o + 237], data[o + 238])
        ins.fadeout = u16le(data, o + 239)
        first = len(song.samples)
        ins.map = [first + min(k, sample_count - 1) + 1 for k in keymap]
        o += h
        headers = []
        for k in range(sample_count):
            sh = o + k * sample_header
            headers.append((u32le(data, sh), u32le(data, sh + 4), u32le(data, sh + 8), data[sh + 12], s8(data[sh + 13]),
                            data[sh + 14], data[sh + 15], s8(data[sh + 16])))
        o += sample_count * sample_header
        for (length, ls, ll, vol, ft, typ, pan, rel) in headers:
            s = Sample()
            s.bits16 = bool(typ & 0x10)
            s.volume = min(64, vol)
            s.finetune = ft
            s.pan = pan
            s.relnote = rel
            raw = data[o:o + length]
            o += length
            if s.bits16:
                values, acc = [], 0
                for k in range(0, len(raw) - 1, 2):
                    acc = (acc + (raw[k] | (raw[k + 1] << 8))) & 0xFFFF
                    values.append(acc - 0x10000 if acc >= 0x8000 else acc)
                div = 2
            else:
                values, acc = [], 0
                for v in raw:
                    acc = (acc + v) & 0xFF
                    values.append(acc - 256 if acc >= 128 else acc)
                div = 1
            s.data = values
            if (typ & 3) and ll // div > 0:
                s.loop = LOOP_PING_PONG if (typ & 3) == 2 else LOOP_FORWARD
                s.loop_start = min(ls // div, len(values))
                s.loop_end = min((ls + ll) // div, len(values))
                if s.loop_end <= s.loop_start:
                    s.loop = 0
            song.samples.append(s)
        song.instruments.append(ins)
    song.pans = [128] * song.channels
    return song


def fit_sample(s, song, index):
    """A sample of 65535 samples at most (the loop end of the SCSP): resampled at half rate, an octave down"""
    while len(s.data) > MAX_SAMPLE_LENGTH:
        s.data = [(s.data[k] + s.data[k + 1]) // 2 if k + 1 < len(s.data) else s.data[k] for k in range(0, len(s.data), 2)]
        s.loop_start //= 2
        s.loop_end //= 2
        s.shift += 1
        song.warnings.add('sample %d: longer than 65535 samples, played at half rate' % index)
    if s.loop and s.loop_end - s.loop_start < 2:
        s.loop = 0


KNOWN_EFFECTS = set(range(16)) | {16, 17, 20, 21, 25, 27, 29, 33}
KNOWN_EXTENDED = {0x1, 0x2, 0x4, 0x5, 0x6, 0x7, 0x9, 0xA, 0xB, 0xC, 0xD, 0xE}


def pack_pattern(song, rows):
    out = bytearray(struct.pack('>H', len(rows)))
    for row in rows:
        for c, (note, ins, vol, fx, param) in enumerate(row):
            if fx == 0xE and (param >> 4) not in KNOWN_EXTENDED and param:
                song.warnings.add('effect E%X is not played' % (param >> 4))
            elif fx not in KNOWN_EFFECTS:
                song.warnings.add('effect %s is not played' % ('0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ'[fx] if fx < 36 else fx))
            mask = 0
            fields = []
            if note:
                mask |= 1
                fields.append(NOTE_KEY_OFF if note >= NOTE_KEY_OFF else note)
            if ins:
                mask |= 2
                fields.append(ins)
            if vol:
                mask |= 4
                fields.append(vol)
            if fx:
                mask |= 8
                fields.append(fx)
            if param:
                mask |= 16
                fields.append(param)
            if mask:
                out += bytes([c, mask] + fields)
        out.append(0xFF)
    if len(out) & 1:
        out.append(0)
    return bytes(out)


def pack_envelope(env):
    out = bytearray([len(env.points), env.sustain, env.loop_start, env.loop_end, env.flags, 0])
    for k in range(ENVELOPE_POINTS):
        x, y = env.points[k] if k < len(env.points) else (0, 0)
        out += struct.pack('>HH', x, y)
    return bytes(out)


def write_jot(song):
    # (an order of a pattern that doesn't exist: an empty pattern of 64 rows, as FastTracker 2)
    empty = [[(0, 0, 0, 0, 0)] * song.channels for _ in range(64)]
    while song.orders and max(song.orders) >= len(song.patterns):
        song.patterns.append(empty)
    if song.channels > MAX_CHANNELS:
        raise ValueError('%d channels: %d at most' % (song.channels, MAX_CHANNELS))
    if len(song.samples) > 255:
        raise ValueError('%d samples: 255 at most' % len(song.samples))
    for i, s in enumerate(song.samples):
        fit_sample(s, song, i + 1)
    patterns = [pack_pattern(song, p) for p in song.patterns]
    orders = bytes(song.orders)
    off_orders = HEADER_SIZE
    off_table = (off_orders + len(orders) + 3) & ~3
    off_patterns = off_table + 4 * len(patterns)
    pattern_offsets = []
    o = off_patterns
    for p in patterns:
        pattern_offsets.append(o)
        o += len(p)
    off_instruments = (o + 3) & ~3
    off_samples = off_instruments + INSTRUMENT_SIZE * len(song.instruments)
    o = off_samples + SAMPLE_SIZE * len(song.samples)
    data_offsets = []
    blobs = []
    for s in song.samples:
        o = (o + 3) & ~3
        if s.bits16:
            blob = struct.pack('>%dh' % len(s.data), *s.data)
        else:
            blob = bytes(v & 0xFF for v in s.data)
        data_offsets.append(o)
        blobs.append(blob)
        o += len(blob)
    size = (o + 3) & ~3
    if song.flags & FLAG_LINEAR:
        constant = UNITS_PER_OCTAVE * math.log2(LINEAR_REFERENCE / OUTPUT_RATE)
    else:
        constant = UNITS_PER_OCTAVE * math.log2(song.clock / AMIGA_REFERENCE_PERIOD / OUTPUT_RATE)
    out = bytearray(size)
    struct.pack_into('>4sBBBBBBBBHHIIIIhHI', out, 0, b'JOT1', song.channels, len(song.orders), song.restart,
                     song.flags, song.speed, song.tempo, song.global_volume, len(song.instruments), len(patterns),
                     len(song.samples), off_orders, off_table, off_instruments, off_samples, int(round(constant)), 0,
                     size)
    for c, pan in enumerate(song.pans):
        out[64 + c] = pan
    out[off_orders:off_orders + len(orders)] = orders
    for k, po in enumerate(pattern_offsets):
        struct.pack_into('>I', out, off_table + 4 * k, po)
        out[po:po + len(patterns[k])] = patterns[k]
    for k, ins in enumerate(song.instruments):
        o = off_instruments + INSTRUMENT_SIZE * k
        rec = bytes(ins.map) + pack_envelope(ins.volume) + pack_envelope(ins.panning)
        rec += struct.pack('>HBBBBH', min(ins.fadeout, 0xFFFF), *ins.vibrato, 0)
        out[o:o + INSTRUMENT_SIZE] = rec
    for k, s in enumerate(song.samples):
        o = off_samples + SAMPLE_SIZE * k
        length = len(s.data)
        loop_end = s.loop_end if s.loop else length
        struct.pack_into('>IHHHBBBbbB', out, o, data_offsets[k], length, s.loop_start if s.loop else 0, loop_end,
                         (1 if s.bits16 else 0) | (s.loop << 1), s.volume, s.pan, s.relnote, s.finetune, s.shift)
        out[data_offsets[k]:data_offsets[k] + len(blobs[k])] = blobs[k]
    return bytes(out)


def convert(path):
    data = open(path, 'rb').read()
    song = read_xm(data) if data[:17] == b'Extended Module: ' else read_mod(data)
    return song, write_jot(song)


def main():
    if len(sys.argv) != 3:
        print(__doc__.split('\n\n')[0])
        print('usage: python3 jo_tracker.py song.xm|song.mod SONG.JOT')
        return 1
    try:
        song, jot = convert(sys.argv[1])
    except (ValueError, IndexError, struct.error) as e:
        print('jo_tracker: %s: %s' % (sys.argv[1], e))
        return 1
    open(sys.argv[2], 'wb').write(jot)
    print('%s: %d channels, %d patterns, %d instruments, %d samples, %d bytes' % (
        sys.argv[2], song.channels, len(song.patterns), len(song.instruments), len(song.samples), len(jot)))
    for w in sorted(song.warnings):
        print('  warning: %s' % w)
    return 0


if __name__ == '__main__':
    sys.exit(main())
