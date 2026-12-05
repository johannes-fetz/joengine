"""Test of the sound driver of the 68000 (jo_engine/sound_driver, its binary in jo_engine/audio_driver_68k.h): Musashi
(pip install machine68k) with the sound RAM and a model of the registers of the SCSP that the driver uses (the slots,
the key execute, SCIPD: timer A and the sample flag). The IMA ADPCM jobs (WAV blocks, chunks, mono and stereo) are
compared with a decoder in Python. Run: python3 tools/test_sound_driver.py"""
import os
import random
import re
import struct
import sys
import machine68k as m

HDR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'jo_engine', 'audio_driver_68k.h')
CYCLES_PER_SAMPLE = 256        # 11.2896 MHz / 44.1 kHz

# The driver of JO_COMPILE_WITH_AUDIO_TRACKER_MODULE (--tracker): the second array of the header, its own layout
TRACKER = '--tracker' in sys.argv
MAILBOX, JOBS, QUEUE, CODE_END = (0x3000, 0x3020, 0x3400, 0x3000) if TRACKER else (0x0B00, 0x0B10, 0x0C00, 0x0B00)
STATE, HEAD, TAIL, TICKS = MAILBOX, MAILBOX + 0x02, MAILBOX + 0x04, MAILBOX + 0x06
JOB_HEAD, JOB_TAIL = MAILBOX + 0x08, MAILBOX + 0x0A
JOB_STEREO, JOB_CHUNK, JOB_BLOCK_START = 1, 2, 4

IMA_STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
             107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724,
             796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,
             4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
             20350, 22385, 24623, 27086, 29794, 32767]
IMA_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def ima_step(sample, index, code):
    step = IMA_STEPS[index]
    d = (step >> 3) + (step if code & 4 else 0) + (step >> 1 if code & 2 else 0) + (step >> 2 if code & 1 else 0)
    sample = max(-32768, min(32767, sample - d if code & 8 else sample + d))
    return sample, max(0, min(88, index + IMA_INDEX[code & 7]))


def ima_encode(samples, sample, index):
    """IMA ADPCM codes of samples (the encoder of the format), the state after them"""
    codes = []
    for x in samples:
        step = IMA_STEPS[index]
        diff = x - sample
        code = 8 if diff < 0 else 0
        diff = abs(diff)
        for bit, s in ((4, step), (2, step >> 1), (1, step >> 2)):
            if diff >= s:
                code |= bit
                diff -= s
        codes.append(code)
        sample, index = ima_step(sample, index, code)
    return codes, sample, index


class Scsp:
    def __init__(self):
        self.slots = [[0] * 16 for _ in range(32)]
        self.sample = 0
        self.scipd = 0
        self.timer_a = 0
        self.timer_reload = None
        self.key_exec_pending = False
        self.keys = []            # (sample, slot, on)
        self.keybit = [0] * 32
        self.playing = [False] * 32
        self.pitch_log = {}       # slot -> [(sample, value)]

    def read(self, addr):
        off = addr - 0x100000
        if off < 0x400:
            return self.slots[off >> 5][(off & 0x1F) >> 1]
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
                self.slots[s][0] = val & 0x0FFF
                self.keybit[s] = (val >> 11) & 1
            else:
                self.slots[s][r] = val
                if r == 8:
                    self.pitch_log.setdefault(s, []).append((self.sample, val))
        elif off == 0x418:
            self.timer_reload = val & 0xFF
        elif off == 0x422:
            self.scipd &= ~val

    def run_sample(self):
        self.sample += 1
        if self.key_exec_pending:
            for s in range(32):
                if self.keybit[s] and not self.playing[s]:
                    self.playing[s] = True
                    self.keys.append((self.sample, s, True))
                elif not self.keybit[s] and self.playing[s]:
                    self.playing[s] = False
                    self.keys.append((self.sample, s, False))
            self.key_exec_pending = False
        if self.timer_reload is not None:
            self.timer_a = self.timer_reload
            self.timer_reload = None
        else:
            self.timer_a = (self.timer_a + 1) & 0xFF
        if self.timer_a == 0xFF:
            self.scipd |= 0x40
        self.scipd |= 0x400


def load_driver():
    text = open(HDR).read()
    if TRACKER:
        text = text[text.index('}') + 1:]
    body = text[text.index('{') + 1:text.index('}')]
    return bytes(int(v, 16) for v in re.findall(r'0x([0-9A-F]{2})', body))


class Machine:
    def __init__(self):
        self.m = m.Machine(m.CPUType.M68000, 512)
        self.mem = self.m.mem
        self.scsp = Scsp()
        for width in (0, 1, 2):
            self.mem.set_special_range_read_func(0x100000, width, self.rd(width))
            self.mem.set_special_range_write_func(0x100000, width, self.wr(width))
        drv = load_driver()
        assert len(drv) <= CODE_END
        for k, b in enumerate(drv):
            self.mem.w8(k, b)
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
        for _ in range(samples):
            self.m.cpu.execute(CYCLES_PER_SAMPLE)
            self.scsp.run_sample()

    def job(self, index, flags, samples, src, ring, ring_samples, place):
        base = JOBS + (index & 7) * 16
        for k, w in enumerate((flags, samples, src >> 16, src & 0xFFFF, ring >> 16, ring & 0xFFFF, ring_samples - 1,
                               place & (ring_samples - 1))):
            self.mem.w16(base + 2 * k, w)
        self.mem.w16(JOB_HEAD, (index + 1) & 0xFFFF)

    def command(self, words):
        head = self.mem.r16(HEAD)
        base = QUEUE + head * 32
        for k, w in enumerate(words):
            self.mem.w16(base + 2 * k, w & 0xFFFF)
        self.mem.w16(HEAD, (head + 1) & 31)


def p_reg(p):
    return (((p >> 10) & 0xF) << 11) | (p & 0x3FF)


def main():
    t = Machine()
    t.run(50)
    assert t.mem.r16(STATE) == 0x4A6F, 'the driver does not run (state %04X)' % t.mem.r16(STATE)
    print('driver running (state %04X)' % t.mem.r16(STATE))
    # (the table of the IMA decoder built after the state: about 35 ms)
    t.run(2000)
    # 2 slots keyed on in one batch
    regs = [0x0120, 0x1000, 0, 63, 0x001F, 0x001F, 0x0010, 0, p_reg(1024 + 300), 0, 0x0007, 0xE000]
    t.command([(1 << 8) | 3] + regs)
    regs2 = list(regs)
    regs2[11] = 0x0000
    t.command([(1 << 8) | 4] + regs2)
    t.run(20)
    assert t.mem.r16(TAIL) == 2, 'tail %d' % t.mem.r16(TAIL)
    ons = [k for k in t.scsp.keys if k[2]]
    assert {k[1] for k in ons} == {3, 4} and ons[0][0] == ons[1][0], ons
    assert t.scsp.slots[3][1:12] == regs[1:12] and t.scsp.slots[3][0] == (0x0120 | 0x0800), t.scsp.slots[3]
    print('key on of 2 slots together at sample %d, registers ok' % ons[0][0])
    # The same slot again (it played to its end, still keyed on): keyed off, then on 2 samples later at least
    t.scsp.keys.clear()
    t.command([(1 << 8) | 3] + regs)
    t.run(20)
    ev = [k for k in t.scsp.keys if k[1] == 3]
    assert len(ev) == 2 and not ev[0][2] and ev[1][2] and ev[1][0] - ev[0][0] >= 1, ev
    print('replay: key off at %d, key on at %d' % (ev[0][0], ev[1][0]))
    # Glide: 300 ms, from 2 octaves up to the base pitch, speed 1/64 of the difference per ms
    start, target, speed = 2048 + 500, 0, 512
    n0 = len(t.scsp.pitch_log[3])
    t.command([(4 << 8) | 3, target, speed, start])
    ms0 = t.mem.r16(TICKS)
    t.run(44 * 400)
    log = t.scsp.pitch_log[3][n0:]
    ticks = t.mem.r16(TICKS) - ms0
    vals = [v for _, v in log]
    def to_p(v):
        o = (v >> 11) & 0xF
        o = o - 16 if o & 8 else o
        return o * 1024 + (v & 0x3FF)
    ps = [to_p(v) for v in vals]
    assert all(b <= a for a, b in zip(ps, ps[1:])), 'not monotonic'
    assert ps[-1] == target, ps[-5:]
    # (the model: p -= p * speed / 32768 each ms: 1/e after 64 ms)
    k = next(i for i, p in enumerate(ps) if p <= start / 2.718)
    print('glide: %d ms ticks in %.0f ms of samples; %d pitch writes; 1/e reached after %d ms (model 64); end %d' %
          (ticks, 400 * 44 / 44.1, len(ps), k, ps[-1]))
    assert 55 <= k <= 75
    # A pitch write stops the glide
    t.command([(4 << 8) | 3, 3000, 100, 0])
    t.run(44 * 5)
    t.command([(3 << 8) | 3, 0x10, 0x1234])
    t.run(44 * 5)
    n = len(t.scsp.pitch_log[3])
    t.run(44 * 20)
    assert len(t.scsp.pitch_log[3]) == n and t.scsp.slots[3][8] == 0x1234
    print('a write of the pitch stops the glide')
    # Key off
    t.scsp.keys.clear()
    t.command([(2 << 8) | 4])
    t.run(10)
    assert t.scsp.keys == [(t.scsp.keys[0][0], 4, False)], t.scsp.keys
    # A full queue: 31 commands written at once
    for k in range(31):
        t.command([(3 << 8) | (k % 32), 0x0C, k])
    t.run(200)
    assert t.mem.r16(TAIL) == t.mem.r16(HEAD)
    print('key off ok; 31 commands in a batch ok; driver: %d bytes' % len(load_driver()))
    test_ima(t)
    print('ALL OK')


def test_ima(t):
    """IMA ADPCM jobs: the samples in the rings, as a decoder in Python gives them"""
    rnd = random.Random(1)
    ring, ring_samples, data = 0x20000, 4096, 0x30000
    side = ring_samples * 2 + 4
    job = [0]

    def wave(n, f):
        return [int(9000 * ((k * f) % 97 - 48) / 48 + rnd.randint(-2000, 2000)) for k in range(n)]

    def run_job(flags, samples, payload, place):
        for k, b in enumerate(payload):
            t.mem.w8(data + k, b)
        t.job(job[0], flags, samples, data, ring, ring_samples, place)
        job[0] += 1
        for _ in range(100000):
            t.run(64)
            if t.mem.r16(JOB_TAIL) == job[0] & 0xFFFF:
                return
        raise AssertionError('job not done')

    def ring_read(c, place, n):
        return [struct.unpack('>h', struct.pack('>H', t.mem.r16(ring + c * side + 2 * ((place + k) % ring_samples))))[0]
                for k in range(n)]

    def check_guard(c):
        g = t.mem.r16(ring + c * side + 2 * ring_samples)
        assert g == t.mem.r16(ring + c * side), 'guard of the channel %d' % c

    # A chunk (mono, then stereo): header big endian, the high code first; at the end of the ring (it wraps)
    for channels in (1, 2):
        place = ring_samples - 300
        n = 777
        payload, want = b'', []
        for c in range(channels):
            pcm = wave(n, 3 + c)
            codes, _, _ = ima_encode(pcm, 100 * c, 20)
            payload += struct.pack('>hBB', 100 * c, 20, 0)
            codes2 = codes + [0] * (n & 1)
            payload += bytes((codes2[k] << 4) | codes2[k + 1] for k in range(0, len(codes2), 2))
            s, i, out = 100 * c, 20, []
            for code in codes:
                s, i = ima_step(s, i, code)
                out.append(s)
            want.append(out)
        cycles0 = t.m.cpu.get_total_cycles() if hasattr(t.m.cpu, 'get_total_cycles') else None
        run_job(JOB_CHUNK | (JOB_STEREO if channels == 2 else 0), n, payload, place)
        for c in range(channels):
            got = ring_read(c, place, n)
            assert got == want[c], 'chunk %d channels: channel %d differs at %d' % (
                channels, c, next(k for k in range(n) if got[k] != want[c][k]))
            check_guard(c)
        print('IMA chunk, %d channel(s), %d samples over the end of the ring: identical' % (channels, n))
    # WAV blocks (Microsoft IMA ADPCM), mono then stereo: a block in 3 jobs (the first with its header)
    for channels in (1, 2):
        per_block = 1017 if channels == 1 else 1017
        header = b''
        pcm = [wave(per_block, 5 + c) for c in range(channels)]
        codes, want = [], []
        for c in range(channels):
            first = pcm[c][0]
            header += struct.pack('<hBB', first, 30, 0)
            cs, _, _ = ima_encode(pcm[c][1:], first, 30)
            codes.append(cs)
            s, i, out = first, 30, [first]
            for code in cs:
                s, i = ima_step(s, i, code)
                out.append(s)
            want.append(out)
        body = b''
        ncodes = per_block - 1
        if channels == 1:
            body = bytes(codes[0][k] | (codes[0][k + 1] << 4) for k in range(0, ncodes, 2))
        else:
            for g in range(0, ncodes, 8):
                for c in range(2):
                    body += bytes(codes[c][g + k] | (codes[c][g + k + 1] << 4) for k in range(0, 8, 2))
        place = 1000
        flags = JOB_STEREO if channels == 2 else 0
        parts = [1 + 336, 336, ncodes - 672]
        at, done = 0, 0
        for k, n in enumerate(parts):
            size = (n - 1 if k == 0 else n)
            nbytes = (size // 2 if channels == 1 else size) + (len(header) if k == 0 else 0)
            run_job(flags | (JOB_BLOCK_START if k == 0 else 0) | (1 << 3), n, (header + body)[at:at + nbytes],
                    place + done)
            at += nbytes
            done += n
        for c in range(channels):
            got = ring_read(c, place, per_block)
            assert got == want[c], 'WAV %d channels: channel %d differs at %d' % (
                channels, c, next(k for k in range(per_block) if got[k] != want[c][k]))
        print('IMA WAV block, %d channel(s), %d samples in 3 jobs: identical' % (channels, per_block))
    # The speed: a long stereo chunk
    n = 4000
    payload = b''
    for c in range(2):
        codes, _, _ = ima_encode(wave(n, 7 + c), 0, 0)
        payload += struct.pack('>hBB', 0, 0, 0) + bytes((codes[k] << 4) | codes[k + 1] for k in range(0, n, 2))
    s0 = t.scsp.sample
    run_job(JOB_CHUNK | JOB_STEREO, n, payload, 0)
    used = t.scsp.sample - s0
    print('IMA speed: %d stereo samples decoded in %d samples of time (%.0f %% of the 68000 at 44100 Hz stereo)' %
          (n, used, 100.0 * used / n))


if __name__ == '__main__':
    main()
