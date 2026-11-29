"""Report of the program counter sampling (jo_profile_sampling_start(), histograms at the end of the LWRAM in a Mednafen
save state): python3 pcprof_report.py state elf [top] [function [lines|asm]]
- no function: the functions (symbols of game.elf) of each CPU, by sample count
- function: the source lines of its address range (game.elf linked with -g: make CC="... -g" _CCFLAGS="-g")
- function asm: its disassembly with the samples of each counter (each instruction with JO_PROFILE_BIN=2)
The binutils of the SH-2 (nm, objdump, addr2line: not in Compiler/): from the PATH (sh-elf-nm...), or the prefix in
the variable JO_SH_BINUTILS (for example C:/saturn/bin/sh-elf- or /opt/toolchain/bin/sh-none-elf-). Without nm, the
symbols are read by pyelftools (pip install pyelftools; the function report only).
A program over 256 KB of code: its end falls in the last counter ("outside code"). Build it with
-DJO_PROFILE_SAMPLING_BINS=32768 (512 KB of code: 128 KB per histogram, the slave one given as JO_NULL to
jo_profile_sampling_start()) and run this report with the variable JO_PROFILE_BINS=32768 (the master CPU only)
A counter per instruction: build with -DJO_PROFILE_SAMPLING_BIN_SIZE=2 -DJO_PROFILE_SAMPLING_BINS=131072, give the
histograms in the RAM of the 4 MB cartridge (jo_profile_sampling_start((unsigned int *)0x22400000,
(unsigned int *)0x22480000), Mednafen -ss.cart extram4), then run this report with JO_PROFILE_BIN=2
JO_PROFILE_BINS=131072 JO_PROFILE_HISTOGRAMS=0x22400000,0x22480000. JO_PROFILE_HISTOGRAMS: the addresses given to
jo_profile_sampling_start() (master,slave; in the low work RAM or the cartridge), the end of the low work RAM by default"""
import gzip, struct, subprocess, sys, collections, bisect, os
TC = os.environ.get('JO_SH_BINUTILS', 'sh-elf-')
ADDR2LINE = TC + 'addr2line'
BIN = int(os.environ.get('JO_PROFILE_BIN', '16'))
BINS = int(os.environ.get('JO_PROFILE_BINS', '16384'))
BASE = 0x06004000
if os.environ.get('JO_PROFILE_HISTOGRAMS'):
    _h = [int(x, 0) for x in os.environ['JO_PROFILE_HISTOGRAMS'].split(',') if x.strip()]
    OFFSETS = tuple(zip(('master', 'slave'), _h))
else:
    OFFSETS = (('master', 0x002E0000), ('slave', 0x002F0000)) if BINS * 4 <= 0x10000 else (('master', 0x002E0000),)
state, elf = sys.argv[1], sys.argv[2]
top = int(sys.argv[3]) if len(sys.argv) > 3 else 25
func = sys.argv[4] if len(sys.argv) > 4 else None
mode = sys.argv[5] if len(sys.argv) > 5 else 'lines'
d = gzip.open(state).read()
o = d.index(b'\x08WorkRAML') + 1 + 8 + 4
lw = d[o:o + 0x100000]
cart = None
if any((a & 0x0FFFFFFF) >= 0x02000000 for _, a in OFFSETS):
    # (the RAM of the cartridge in the save state: the chunk CART_EXTRAM, its variable LO)
    i = d.find(b'CART_EXTRAM')
    k = d.find(b'\x02LO', i)
    if i < 0 or k < 0:
        sys.exit('no cartridge RAM in the save state (Mednafen -ss.cart extram4)')
    n = struct.unpack('<I', d[k + 3:k + 7])[0]
    cart = d[k + 7:k + 7 + n]

def hist(addr):
    a = addr & 0x0FFFFFFF
    if a >= 0x02000000:
        mem, off = cart, a - 0x02400000
    else:
        mem, off = lw, a - 0x00200000
    words = struct.unpack('<%dH' % (BINS * 2), mem[off:off + BINS * 4])
    return [(words[2 * i] << 16) | words[2 * i + 1] for i in range(BINS)]

def elf_symbols(path):
    """The symbols of the code (functions, and the labels of the assembly) read by pyelftools: (address, size, name)"""
    from elftools.elf.elffile import ELFFile
    out = []
    with open(path, 'rb') as f:
        e = ELFFile(f)
        code = [i for i, s in enumerate(e.iter_sections()) if s['sh_flags'] & 4]
        for s in e.get_section_by_name('.symtab').iter_symbols():
            kind = s['st_info']['type']
            if s.name and (kind == 'STT_FUNC' or (kind == 'STT_NOTYPE' and s['st_shndx'] in code)):
                out.append((s['st_value'], s['st_size'], s.name))
    return out


try:
    nm = subprocess.run([TC + 'nm', '-n', '-S', elf], capture_output=True, text=True).stdout
    syms = []
    for line in nm.split('\n'):
        p = line.split()
        if len(p) >= 3 and p[-2].lower() in ('t', 'w'):
            syms.append((int(p[0], 16), int(p[1], 16) if len(p) >= 4 else 0, p[-1]))
except FileNotFoundError:
    syms = elf_symbols(elf)
syms.sort()
addrs = [a for a, _, _ in syms]

def name(a):
    i = bisect.bisect_right(addrs, a) - 1
    return syms[i][2] if i >= 0 else '?'

if func:
    m = [s for s in syms if s[2] == func or s[2] == '_' + func or s[2].startswith('_' + func + '.')]
    if not m:
        m = [s for s in syms if func in s[2]]
    if not m:
        sys.exit('no symbol ' + func)
    lo, hi = m[0][0], m[0][0] + m[0][1]
    if m[0][1] == 0:
        # No size (assembly): up to the next symbol
        hi = min([a for a, _, _ in syms if a > lo] or [lo + 4096])
    print('%s: 0x%x-0x%x (%d bytes)' % (m[0][2], lo, hi, m[0][1]))
for cpu, off in OFFSETS:
    h = hist(off)
    total = sum(h)
    print('== %s: %d samples' % (cpu, total))
    if not total:
        continue
    if not func:
        by = collections.Counter()
        for i, c in enumerate(h[:-1]):
            if c:
                by[name(BASE + i * BIN)] += c
        by['(outside code / idle loop?)'] += h[-1]
        if h[-1] and syms and syms[-1][0] >= BASE + (BINS - 1) * BIN:
            print('  (the code goes past the %d counters: JO_PROFILE_SAMPLING_BINS bigger, see the help)' % BINS)
        for n, c in by.most_common(top):
            print('  %5.1f %%  %6d  %s' % (100.0 * c / total, c, n))
        continue
    idx = [i for i in range(BINS - 1) if h[i] and lo <= BASE + i * BIN < hi]
    counts = [h[i] for i in idx]
    print('  %d samples in the range (%.1f %%)' % (sum(counts), 100.0 * sum(counts) / total))
    if mode == 'asm':
        dis = subprocess.run([TC + 'objdump', '-d', '--start-address=0x%x' % lo, '--stop-address=0x%x' % hi, elf],
                             capture_output=True, text=True).stdout.split('\n')
        for line in dis:
            p = line.split(':')
            try:
                a = int(p[0].strip(), 16)
            except ValueError:
                continue
            c = h[(a - BASE) // BIN] if (a - BASE) % BIN == 0 else 0
            print('  %6s  %s' % (str(c) if c else '', line.strip()[:110]))
        continue
    r = subprocess.run([ADDR2LINE, '-f', '-e', elf] + ['0x%x' % (BASE + i * BIN + BIN // 2) for i in idx],
                       capture_output=True, text=True).stdout.split('\n')
    res = collections.Counter()
    for k, c in enumerate(counts):
        fn, loc = r[2 * k], r[2 * k + 1]
        res[(fn, loc.split('/')[-1].split(' ')[0])] += c
    for (fn, loc), c in res.most_common(top):
        print('  %5.2f %%  %6d  %-40s %s' % (100.0 * c / total, c, fn[:40], loc))
