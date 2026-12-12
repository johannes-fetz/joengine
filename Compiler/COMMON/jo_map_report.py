"""The memory of a game of the Jo Engine, read in its game.map (written by each build): the high work RAM used by the
program, by the engine work area and by the pool of jo_malloc(), what is left to jo_malloc(), the code moved to the low
work RAM, and the biggest functions and data. With --compare, what grew or shrank since another game.map.

    python3 jo_map_report.py game.map
    python3 jo_map_report.py game.map --top 30
    python3 jo_map_report.py game.map --compare old/game.map

The sizes are the ones of the program after the link (the functions the game doesn't call are not in it). The memory
that jo_malloc() really gets at the start (the pool, the free high work RAM, the low work RAM, a RAM cartridge):
jo_memory_usage_percent() and jo_get_memory_info() while the game runs (see Documentation/memory.md).
"""
import argparse
import re
import sys

HIGH_WORK_RAM = 0x06000000
HIGH_WORK_RAM_SIZE = 0x100000
PROGRAM_START = 0x06004000
STACK_BOTTOM = 0x060FBC00
LOW_WORK_RAM = 0x00200000
MALLOC_POOL = 'global_memory'
FREE_ZONE_ALIGN = 16
FREE_ZONE_MIN = 1024
KB = 1024.0
DEFAULT_TOP = 15
DEFAULT_COMPARE = 20

SECTION_LINE = re.compile(r'^(\S+)\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)')
SECTION_NAME = re.compile(r'^(\S+)\s*$')
INPUT_LINE = re.compile(r'^ (\.text\S*|\.rodata\S*|\.data\S*|\.bss\S*|JO_WORK\S*|JO_LOW_WORK_RAM\S*)\s*'
                        r'(0x[0-9a-fA-F]+)?\s*(0x[0-9a-fA-F]+)?')
ADDRESS_SIZE = re.compile(r'^\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)')
SYMBOL_LINE = re.compile(r'^\s+(0x[0-9a-fA-F]+)\s+(\w+) = ')
KINDS = (('.text', 'code'), ('.rodata', 'constant'), ('.data', 'data'), ('.bss', 'zeroed data'))


def parse(path):
    """The output sections (name: address, size), the symbols of the linker script (name: address) and the input
    sections kept by the link (kind, name, address, size)."""
    lines = open(path, encoding='utf-8', errors='replace').read().split('\n')
    sections = {}
    symbols = {}
    items = []
    for i, line in enumerate(lines):
        m = SECTION_LINE.match(line)
        if m is None:
            n = SECTION_NAME.match(line)
            if n is not None and i + 1 < len(lines):
                m2 = ADDRESS_SIZE.match(lines[i + 1])
                if m2 is not None:
                    sections[n.group(1)] = (int(m2.group(1), 16), int(m2.group(2), 16))
        else:
            sections[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))
        s = SYMBOL_LINE.match(line)
        if s is not None:
            symbols[s.group(2)] = int(s.group(1), 16)
        m = INPUT_LINE.match(line)
        if m is None:
            continue
        address, size = m.group(2), m.group(3)
        if address is None and i + 1 < len(lines):
            m2 = ADDRESS_SIZE.match(lines[i + 1])
            if m2 is not None:
                address, size = m2.group(1), m2.group(2)
        if address is None or size is None:
            continue
        address, size = int(address, 16), int(size, 16)
        # (an address of 0: a section removed by the link)
        if address == 0 or size == 0:
            continue
        name = m.group(1)
        kind = 'other'
        for prefix, label in KINDS:
            if name.startswith(prefix):
                kind = label
                name = name[len(prefix):].lstrip('.')
                break
        # (the copies made by the optimizer: name.constprop.0, name.part.0, name.isra.0)
        name = re.sub(r'^(startup|unlikely|hot)\.', '', name)
        name = re.sub(r'(\.(constprop|part|isra|cold|lto_priv)\.\d+)+$', '', name)
        if re.search(r'\.str1\.\d+$', name):
            name = '(the strings of the program, together)'
        elif kind == 'other' and name.startswith('JO_LOW_WORK_RAM'):
            kind, name = 'low RAM', '(the functions marked JO_LOW_WORK_RAM_CODE)'
        elif kind == 'other' and name.startswith('JO_WORK'):
            kind, name = 'engine work', '(the work area of the engine)'
        items.append((kind, name or '(the code without a section of its own: assembly)', address, size))
    return sections, symbols, items


def kb(n):
    return '%7.1f KB' % (n / KB)


def free_zone(begin, end):
    begin = (begin + FREE_ZONE_ALIGN - 1) & ~(FREE_ZONE_ALIGN - 1)
    return end - begin if end > begin and end - begin >= FREE_ZONE_MIN else 0


def report(path, top):
    sections, symbols, items = parse(path)
    pool = sum(size for kind, name, _, size in items if kind == 'zeroed data' and name.split('.')[0] == MALLOC_POOL)
    end_bss = symbols.get('__bend', 0)
    work_start = symbols.get('__jo_work_start', end_bss)
    work_end = symbols.get('__jo_work_end', work_start)
    text = sections.get('.text', (0, 0))[1] + sections.get('JO_START', (0, 0))[1]
    rodata = sections.get('.rodata', (0, 0))[1] + sections.get('.tors', (0, 0))[1]
    data = sections.get('.data', (0, 0))[1]
    bss = sections.get('.bss', (0, 0))[1]
    work = sections.get('JO_WORK', (0, 0))[1]
    low = sections.get('JO_LOW_WORK_RAM', (0, 0))[1]
    free = free_zone(end_bss, work_start) + free_zone(work_end, STACK_BOTTOM)
    print('High work RAM (1 MB): %s' % path)
    print('  code                     %s' % kb(text))
    print('  constants                %s' % kb(rodata))
    print('  data                     %s' % kb(data))
    print('  zeroed data              %s' % kb(bss - pool))
    print('  pool of jo_malloc()      %s   (JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC)' % kb(pool))
    print('  engine work area         %s   (JO_WORK: VDP1 commands, 3D buffers, ...)' % kb(work))
    print('  left, given to jo_malloc %s' % kb(free))
    print('  stack and BIOS           %s' % kb(HIGH_WORK_RAM_SIZE - (STACK_BOTTOM - PROGRAM_START)))
    print('  -> jo_malloc() in the high work RAM: about %s; program, constants and data: %s' %
          (kb(pool + free).strip(), kb(text + rodata + data + bss - pool).strip()))
    if work_end > STACK_BOTTOM:
        print('  !! the program and the engine work area overlap the stack by %s' % kb(work_end - STACK_BOTTOM).strip())
    if low:
        print('Low work RAM: %s of functions and data marked JO_LOW_WORK_RAM_CODE (from 0x%08X)' % (kb(low).strip(), LOW_WORK_RAM))
    for kind, title in (('code', 'Biggest functions'), (None, 'Biggest data')):
        chosen = [i for i in items if (i[0] == kind if kind else i[0] in ('constant', 'data', 'zeroed data'))]
        if kind is None:
            chosen = [i for i in chosen if i[1].split('.')[0] != MALLOC_POOL]
        chosen.sort(key=lambda i: -i[3])
        print('%s:' % title)
        for k, name, address, size in chosen[:top]:
            print('  %8d  %-12s %s' % (size, k, name))
    return items


def compare(path, old_path, top):
    new = {}
    old = {}
    for target, p in ((new, path), (old, old_path)):
        for kind, name, _, size in parse(p)[2]:
            target[(kind, name)] = target.get((kind, name), 0) + size
    changes = []
    for key in set(new) | set(old):
        d = new.get(key, 0) - old.get(key, 0)
        if d:
            changes.append((d, key))
    changes.sort(key=lambda c: -abs(c[0]))
    total = sum(new.values()) - sum(old.values())
    print('Since %s: %+d bytes in all' % (old_path, total))
    for d, (kind, name) in changes[:top]:
        state = ' (new)' if (kind, name) not in old else (' (gone)' if (kind, name) not in new else '')
        print('  %+8d  %-12s %s%s' % (d, kind, name, state))


def main():
    parser = argparse.ArgumentParser(description='The memory of a game of the Jo Engine, from its game.map')
    parser.add_argument('map', help='game.map of the game')
    parser.add_argument('--top', type=int, default=DEFAULT_TOP, help='number of functions and data listed')
    parser.add_argument('--compare', help='an older game.map: what grew or shrank since')
    args = parser.parse_args()
    report(args.map, args.top)
    if args.compare:
        compare(args.map, args.compare, max(args.top, DEFAULT_COMPARE))
    return 0


if __name__ == '__main__':
    sys.exit(main())
