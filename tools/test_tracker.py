"""Test of the sequencer of the sound driver (jo_engine/sound_driver/tracker.c, the driver with JO_DRIVER_TRACKER in
jo_engine/audio_driver_68k.h): Musashi (pip install machine68k) runs the driver with a model of the SCSP (its slots
rendered at 44100 Hz with the linear interpolation of the SCSP), the song converted by Compiler/COMMON/jo_tracker.py.
The rendering is compared with the one of openmpt123 (apt install openmpt123): the spectrum of each 1/20 s.
Run: python3 tools/test_tracker.py [song.xm [seconds]] [--wav out.wav]
Without song: the song of the sample (Samples/demo - tracker music/song.xm), checked (ALL OK or an assertion). Without
openmpt123, the driver is only checked to play (the rows go on, a sound)"""
import shutil
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import wave

import machine68k as m
import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
HDR = os.path.join(ROOT, 'jo_engine', 'audio_driver_68k.h')
sys.path.insert(0, os.path.join(ROOT, 'Compiler', 'COMMON'))
import jo_tracker  # noqa: E402

RATE = 44100
CYCLES_PER_SAMPLE = 256
CHUNK = 8
MAILBOX = 0x3000
STATE, HEAD, TAIL = MAILBOX, MAILBOX + 2, MAILBOX + 4
SONG_STATE, SONG_ORDER, SONG_ROW, SONG_LOOPS = MAILBOX + 0x0C, MAILBOX + 0x0E, MAILBOX + 0x10, MAILBOX + 0x12
QUEUE = 0x3400
SONG_AT = 0x8000
SAMPLE_SONG = os.path.join(ROOT, 'Samples', 'demo - tracker music', 'song.xm')
SAMPLE_SECONDS = 20.0
SAMPLE_MIN_SIMILARITY = 0.85
SONG_PLAY, SONG_STOP = 5, 6


class Scsp:
    """The registers and the slots of the SCSP that the driver uses, the register writes logged for the rendering"""
    def __init__(self):
        self.regs = [[0] * 16 for _ in range(32)]
        self.sample = 0
        self.scipd = 0
        self.timer_a = 0
        self.timer_a_reload = None
        self.timer_b = 0
        self.key_exec_pending = False
        self.keybit = [0] * 32
        self.on = [False] * 32
        self.events = []          # (sample, slot, 'on'|'off'|reg, value)

    def read(self, addr):
        off = addr - 0x100000
        if off < 0x400:
            s, r = off >> 5, (off & 0x1F) >> 1
            return self.regs[s][r] | (self.keybit[s] << 11 if r == 0 else 0)
        if off == 0x420:
            return self.scipd
        return 0

    def write(self, addr, val):
        off = addr - 0x100000
        if off < 0x400:
            s, r = off >> 5, (off & 0x1F) >> 1
            if r == 0:
                if val & 0x1000:
                    self.key_exec_pending = True
                self.keybit[s] = (val >> 11) & 1
                val &= 0x07FF
            self.regs[s][r] = val
            self.events.append((self.sample, s, r, val))
        elif off == 0x418:
            self.timer_a_reload = val & 0xFF
        elif off == 0x41A:
            self.timer_b = val & 0xFF
        elif off == 0x422:
            self.scipd &= ~val

    def run_samples(self, n):
        for _ in range(n):
            self.sample += 1
            if self.key_exec_pending:
                for s in range(32):
                    if self.keybit[s] and not self.on[s]:
                        self.on[s] = True
                        self.events.append((self.sample, s, 'on', list(self.regs[s])))
                    elif not self.keybit[s] and self.on[s]:
                        self.on[s] = False
                        self.events.append((self.sample, s, 'off', 0))
                self.key_exec_pending = False
            if self.timer_a_reload is not None:
                self.timer_a = self.timer_a_reload
                self.timer_a_reload = None
            else:
                self.timer_a = (self.timer_a + 1) & 0xFF
                if self.timer_a == 0xFF:
                    self.scipd |= 0x40
            self.timer_b = (self.timer_b + 1) & 0xFF
            if self.timer_b == 0:
                self.scipd |= 0x80
            self.scipd |= 0x400


def load_driver(tracker=True):
    text = open(HDR).read()
    part = text.split('#else')[1] if tracker else text.split('#else')[0]
    body = part[part.index('{') + 1:part.index('}')]
    return bytes(int(v, 16) for v in re.findall(r'0x([0-9A-F]{2})', body))


class Machine:
    def __init__(self, song):
        self.m = m.Machine(m.CPUType.M68000, 512)
        self.mem = self.m.mem
        self.scsp = Scsp()
        for width in (0, 1, 2):
            self.mem.set_special_range_read_func(0x100000, width, self.rd(width))
            self.mem.set_special_range_write_func(0x100000, width, self.wr(width))
        for k, b in enumerate(load_driver()):
            self.mem.w8(k, b)
        for k, b in enumerate(song):
            self.mem.w8(SONG_AT + k, b)
        self.ram_bytes = None
        self.m.cpu.pulse_reset()

    def rd(self, width):
        def f(addr):
            if width == 2:
                return (self.scsp.read(addr) << 16) | self.scsp.read(addr + 2)
            v = self.scsp.read(addr & ~1)
            if width == 0:
                return (v >> 8) & 0xFF if not addr & 1 else v & 0xFF
            return v
        return f

    def wr(self, width):
        def f(addr, val):
            if width == 2:
                self.scsp.write(addr, val >> 16)
                self.scsp.write(addr + 2, val & 0xFFFF)
            else:
                self.scsp.write(addr & ~1, val)
        return f

    def run(self, samples):
        for _ in range(samples // CHUNK):
            self.m.cpu.execute(CYCLES_PER_SAMPLE * CHUNK)
            self.scsp.run_samples(CHUNK)

    def command(self, words):
        head = self.mem.r16(HEAD)
        base = QUEUE + head * 32
        for k, w in enumerate(words):
            self.mem.w16(base + 2 * k, w & 0xFFFF)
        self.mem.w16(HEAD, (head + 1) & 31)

    def sound_ram(self):
        return bytes(self.mem.r8(k) for k in range(0x80000))


def render(events, ram, total):
    """The slots played from the register writes and the keys (linear interpolation, the levels of the SCSP)"""
    out = np.zeros((total, 2))
    ram = np.frombuffer(ram, dtype=np.uint8)
    by_slot = {}
    for e in events:
        by_slot.setdefault(e[1], []).append(e)
    for slot, evs in by_slot.items():
        regs = [0] * 16
        playing = None
        k = 0
        evs.sort(key=lambda e: e[0])
        times = sorted(set([e[0] for e in evs] + [total]))
        pos = 0.0
        loop_dir = 1
        for t0, t1 in zip(times[:-1], times[1:]):
            while k < len(evs) and evs[k][0] == t0:
                _, _, r, v = evs[k]
                if r == 'on':
                    regs = list(v)
                    playing = True
                    pos = 0.0
                    loop_dir = 1
                elif r == 'off':
                    playing = None
                else:
                    regs[r] = v
                k += 1
            if not playing or t0 >= total:
                continue
            n = min(t1, total) - t0
            r0 = regs[0]
            sa = ((r0 & 0xF) << 16) | regs[1]
            lsa, lea = regs[2], regs[3]
            pcm8 = bool(r0 & 0x10)
            lpctl = (r0 >> 5) & 3
            oct_ = (regs[8] >> 11) & 0xF
            oct_ = oct_ - 16 if oct_ >= 8 else oct_
            step = (2.0 ** oct_) * (1 + (regs[8] & 0x3FF) / 1024.0)
            tl = regs[6] & 0xFF
            amp = 10 ** (-tl * 0.375 / 20)
            mix = regs[11]
            level = (mix >> 13) & 7
            pan = (mix >> 8) & 0x1F
            att = 0 if level == 0 else 10 ** (-(7 - level) * 6 / 20)
            side = 10 ** (-(pan & 0xF) * 3 / 20) if (pan & 0xF) != 0xF else 0.0
            gl, gr = (1.0, side) if pan & 0x10 else (side, 1.0)
            count = lea + 1 if lpctl == 0 else lea
            if pcm8:
                data = ram[sa:sa + count + 2].astype(np.int8).astype(np.float64) / 128.0
            else:
                b = ram[sa:sa + (count + 2) * 2]
                data = (b[0::2].astype(np.int16) * 256 + b[1::2]).astype(np.int16).astype(np.float64) / 32768.0
            if len(data) < 2:
                continue
            idx = np.empty(n)
            p = pos
            ended = False
            for i in range(n):
                if p >= count:
                    if lpctl == 0:
                        idx[i:] = -1
                        ended = True
                        break
                    if lpctl == 1:
                        p = lsa + (p - count) % max(1, count - lsa)
                idx[i] = p
                p += step
            pos = p
            valid = idx >= 0
            i0 = np.floor(idx[valid]).astype(int).clip(0, len(data) - 2)
            fr = idx[valid] - np.floor(idx[valid])
            v = data[i0] * (1 - fr) + data[i0 + 1] * fr
            seg = np.zeros(n)
            seg[valid] = v * amp * att
            out[t0:t0 + n, 0] += seg * gl
            out[t0:t0 + n, 1] += seg * gr
            if ended:
                playing = None
    return out


def run_driver(song_bytes, seconds, slots_mask=0xFFF0FFFF, volume=127):
    t = Machine(song_bytes)
    t.run(64)
    assert t.mem.r16(STATE) == 0x4A6F, 'the driver does not run'
    t.run(2200)
    start = t.scsp.sample
    t.command([SONG_PLAY << 8, SONG_AT >> 16, SONG_AT & 0xFFFF, slots_mask >> 16, slots_mask & 0xFFFF, 0, volume])
    total = int(seconds * RATE)
    t.run(total)
    first = [e[0] for e in t.scsp.events if e[0] >= start and e[2] == 'on']
    start = first[0] if first else start
    events = [(e[0] - start, e[1], e[2], e[3]) for e in t.scsp.events if e[0] >= start]
    return t, events, render(events, t.sound_ram(), total)


def openmpt_render(path, seconds):
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, 'song' + os.path.splitext(path)[1])
        open(src, 'wb').write(open(path, 'rb').read())
        subprocess.run(['openmpt123', '--quiet', '--render', '--samplerate', str(RATE), '--channels', '2', '--no-float',
                        '--filter', '2', '--ramping', '0', '--subsong', '0', '--stereo', '100', '--end-time', str(seconds), src],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        w = wave.open(src + '.wav')
        raw = w.readframes(w.getnframes())
    return (np.frombuffer(raw, dtype='<i2').astype(np.float64) / 32768.0).reshape(-1, 2)


SPECTRA_FLOOR = 1e-3
SILENCE = 0.05


def spectra(x, frame=2205):
    mono = x.mean(axis=1)
    n = len(mono) // frame
    win = np.hanning(frame)
    out = []
    for k in range(n):
        s = np.abs(np.fft.rfft(mono[k * frame:(k + 1) * frame] * win))
        out.append(s)
    return np.array(out)


def compare(ours, ref):
    n = min(len(ours), len(ref))
    a, b = spectra(ours[:n]), spectra(ref[:n])
    rms_a = np.sqrt((ours[:n] ** 2).mean(axis=1))
    rms_b = np.sqrt((ref[:n] ** 2).mean(axis=1))
    scores = []
    for fa, fb in zip(a, b):
        if fb.max() < SILENCE and fa.max() < SILENCE:
            scores.append(1.0)
            continue
        floor = max(fa.max(), fb.max()) * SPECTRA_FLOOR
        la, lb = np.log(np.maximum(fa, floor) / floor), np.log(np.maximum(fb, floor) / floor)
        scores.append(float(np.dot(la, lb) / (np.linalg.norm(la) * np.linalg.norm(lb) + 1e-12)))
    level = 20 * np.log10((rms_a.mean() + 1e-9) / (rms_b.mean() + 1e-9))
    return np.array(scores), level


def write_wav(path, x):
    peak = max(1e-9, np.abs(x).max())
    y = (x / max(1.0, peak) * 32767).astype('<i2')
    w = wave.open(path, 'wb')
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(y.tobytes())
    w.close()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    check = not args
    path = args[0] if args else SAMPLE_SONG
    seconds = float(args[1]) if len(args) > 1 else SAMPLE_SECONDS
    song, jot = jo_tracker.convert(path)
    t, events, ours = run_driver(jot, seconds)
    if shutil.which('openmpt123') is None:
        rows = t.mem.r16(SONG_ORDER) * 64 + t.mem.r16(SONG_ROW)
        assert rows > 0 and np.abs(ours).max() > 0, 'the song does not play'
        print('%s: %d events, order %d row %d (openmpt123 not found: no comparison)%s' % (
            os.path.basename(path), len(events), t.mem.r16(SONG_ORDER), t.mem.r16(SONG_ROW), '\nALL OK' if check else ''))
        return
    ref = openmpt_render(path, seconds)
    scores, level = compare(ours, ref)
    if '--wav' in sys.argv:
        out = sys.argv[sys.argv.index('--wav') + 1]
        write_wav(out, ours)
        write_wav(out.replace('.wav', '_ref.wav'), ref)
    worst = np.argsort(scores)[:5]
    print('%s: %.1f s, %d events, spectra similarity mean %.3f, min %.3f (at %s s), level %+.1f dB, order %d row %d' % (
        os.path.basename(path), seconds, len(events), scores.mean(), scores.min(),
        ', '.join('%.2f' % (w / 20.0) for w in worst), level, t.mem.r16(SONG_ORDER), t.mem.r16(SONG_ROW)))
    if check:
        assert scores.mean() >= SAMPLE_MIN_SIMILARITY, 'the song differs from the reference'
        print('ALL OK')


if __name__ == '__main__':
    main()
