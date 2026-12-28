"""Jo Engine: the memory of a PC program in the order of the Saturn (used by jo_pc.py).

The SH-2 writes the high byte of a number first, a PC the low one. A game reads its files, the textures, the registers with
that in mind, so its code can't run as it is on a PC. Instead of changing it, the compiler's own intermediate code (LLVM IR,
as text) is changed: each number of 16, 32 or 64 bits read from the memory or written in it is turned round, and the constants of
the program too. The memory then holds the same bytes as on the Saturn, and the code sees the same numbers. (Pointers stay in the
order of the PC: they have 64 bits there, no file has any. The fields of bits too: they are laid out from the other end.)

Three other things done here:
  - an address has 32 bits on the Saturn: `p[-1 - n]` with an unsigned n goes back before p there, and 4 GB after it on a PC. The
    unsigned numbers of 32 bits added to an address are taken as signed ones: the same place, in the first 4 GB.
  - a loop that does nothing but look at the memory waits for the hardware (a VBLANK, the end of a DMA). A PC has none: the next
    VBLANK is made to happen in it, each time it goes round. One that counts too waits for a limited time, most often for the other CPU:
    that one goes on in it.
  - in the code of the game, a write in a volatile address can start something (a DMA, a sound): the program looks at it.
"""

import re
import struct

WIDTHS = ('16', '32', '64')
NATIVE = re.compile(r'%"?(vaarg\.|vaargs\.|gp_offset_p|fp_offset_p|gr_offs_p|vr_offs_p|argp\.cur|overflow_arg_area)')     # the arguments of printf()...: the compiler's own
LOAD = re.compile(r'\s*(%[\w.$"-]+) = (load (?:volatile )?)(i16|i32|i64|float|double)(, ptr (.+?), align .*)$')
STORE = re.compile(r'\s*(store (?:volatile )?)(i16|i32|i64|float|double) (.+?)(, ptr (.+?), align .*)$')
FIELD = re.compile(r'%bf\.load')
FIELD_SET = re.compile(r'%bf\.set')
BITS = {'i16': '16', 'i32': '32', 'i64': '64', 'float': '32', 'double': '64'}
PLACE = re.compile(r'(\s*%(?:idxprom|idx\.ext)\d* = )zext (?:nneg )?(i32 )')
NUMBER = re.compile(r'-?\d+$')
WAIT, TURN, WRITTEN = '__jo_pc_loop', '__jo_pc_turn', '__jo_pc_written'
HARDWARE, HARDWARE_SIZE = 0x25A00000, 0x600000     # the registers of the sound chip, of the VDPs and of the SCU
QUIET = re.compile(r'@llvm\.(dbg|lifetime|assume|bswap|experimental\.noalias)')
CALLED = re.compile(r' call [^@]*@("[^"]+"|[\w.$-]+)\(')
LOCAL = re.compile(r'\s*(%[\w.$"-]+) = alloca ')


class Unsupported(Exception):
    """The compiler gave something not known here"""


def turned(number, bits):
    size = int(bits) // 8
    value = int.from_bytes((int(number) & ((1 << int(bits)) - 1)).to_bytes(size, 'little'), 'big')
    return str(value - (1 << int(bits)) if value >> (int(bits) - 1) else value)


def turned_real(kind, text):
    """A floating point number: LLVM writes it in tens, or as the 64 bits of a double"""
    value = struct.unpack('>d', bytes.fromhex(text[2:].rjust(16, '0')))[0] if text.startswith('0x') else float(text)
    number = struct.unpack('<I' if kind == 'float' else '<Q', struct.pack('>f' if kind == 'float' else '>d', value))[0]
    return 'bitcast (i%s %d to %s)' % (BITS[kind], number, kind)


def closing(text, at):
    """The place after the parenthesis that closes the one at `at`"""
    depth = 0
    while True:
        c = text[at]
        if c == '"':
            at = text.index('"', at + 1)
        depth += (c == '(') - (c == ')')
        at += 1
        if depth == 0:
            return at


PIECE = re.compile(r'"|\b(?:getelementptr|ptrtoint|inttoptr|addrspacecast|sub|add|trunc)\b|\bi(16|32|64) (-?\d+)\b|\b(float|double) (0x[0-9A-F]+|-?\d[\d.e+-]*)')


def constant(line):
    """The numbers of a variable's first value"""
    out, at = [], 0
    while True:
        m = PIECE.search(line, at)
        if not m:
            return ''.join(out) + line[at:]
        out.append(line[at:m.start()])
        if m.group(1):
            out.append('i%s %s' % (m.group(1), turned(m.group(2), m.group(1))))
            at = m.end()
        elif m.group(3):
            out.append('%s %s' % (m.group(3), turned_real(m.group(3), m.group(4))))
            at = m.end()
        elif m.group(0) == '"':
            at = line.index('"', m.end()) + 1
            out.append(line[m.start():at])
        else:
            if m.group(0) == 'ptrtoint' and re.search(r'\bi(16|32|64) $', line[:m.start()]):
                raise Unsupported('an address as a number in a constant')
            at = closing(line, line.index('(', m.end()))
            out.append(line[m.start():at])


def is_quiet(line, quiet_functions, local=()):
    """Nothing changes in the memory (but in the function's own variables, for a function called)"""
    if ' call ' in line or line.startswith('call '):
        called = CALLED.search(line)
        return bool(QUIET.search(line)) or bool(called) and called.group(1) in quiet_functions
    m = STORE.match(line) or re.match(r'\s*()()(store) ()(?:volatile )?.*, ptr (%[\w.$"-]+)', line)
    if m:
        return m.group(5) in local
    return not re.search(r'\b(store|atomicrmw|cmpxchg|invoke|fence)\b|\basm\b', line)


PAUSE = re.compile(r' call void asm sideeffect "(nop|\\0A|\\09|[;\s])*"')


def is_slow(line, pauses, local):
    """The same, in a loop that counts, or that does nothing for a while"""
    return bool(PAUSE.search(line)) or is_quiet(line, pauses, local)


def pausing_functions(functions):
    """The functions of the file that do nothing but spend time"""
    out = set()
    for name, lines in functions.items():
        local = {m.group(1) for m in map(LOCAL.match, lines) if m}
        if any(PAUSE.search(x) for x in lines) and all(is_slow(x, (), local) for x in lines):
            out.add(name)
    return out


def split_blocks(lines):
    """{name of the block: [its lines]}, in their order"""
    blocks, name = {'': []}, ''
    for line in lines:
        m = LABEL.match(line)
        if m:
            name = m.group(1)
            blocks[name] = []
        elif line.strip():
            blocks[name].append(line)
    return blocks


def quiet_functions(functions):
    """The functions of the file that only look at the memory, without a loop"""
    found, more = set(), True
    while more:
        more = False
        for name, lines in functions.items():
            if name in found or any('br label' in x and '!llvm.loop' in x or ', !llvm.loop' in x for x in lines):
                continue
            local = {m.group(1) for m in map(LOCAL.match, lines) if m}
            if all(is_quiet(x, found, local) for x in lines):
                found.add(name)
                more = True
    return found


def waiting_loops(blocks, is_quiet_line):
    """The ways back of the loops that only read: {(block, block it goes back to): the loop's blocks}"""
    names = list(blocks)
    place = {name: i for i, name in enumerate(names)}
    quiet = {name for name in names if all(map(is_quiet_line, blocks[name]))}
    follow = {}
    for name in names:
        text = '\n'.join(blocks[name][-1:]) if not any('switch ' in x for x in blocks[name]) else '\n'.join(blocks[name])
        follow[name] = {x for x in re.findall(r'label %("[^"]+"|[\w.$-]+)', text) if x in place}
    out = {}
    for name in names:
        for back in follow[name]:
            if place[back] > place[name] or name not in quiet or back not in quiet:
                continue
            # All that is between them, in the loop: from the start, what leads to the way back
            loop, todo = {name, back}, [name]
            while todo:
                x = todo.pop()
                if x == back:
                    continue
                for y in names:
                    if x in follow[y] and y not in loop:
                        loop.add(y)
                        todo.append(y)
            if loop <= quiet:
                out[name, back] = loop
    return out


LABEL = re.compile(r'("[^"]+"|[\w.$-]+):(\s|$)')


def all_waiting_loops(lines, quiet, pauses):
    """{(block, block it goes back to): what is called there}"""
    blocks, local = split_blocks(lines), {m.group(1) for m in map(LOCAL.match, lines) if m}
    out = {}
    for way, loop in waiting_loops(blocks, lambda x: is_slow(x, quiet | pauses, local)).items():
        if any('load volatile' in x or 'load atomic' in x for name in loop for x in blocks[name]):
            out[way] = TURN
    out.update(dict.fromkeys(waiting_loops(blocks, lambda x: is_quiet(x, quiet)), WAIT))
    return out


def body(lines, quiet, pauses, of_the_game):
    """A function, without its first and its last lines"""
    text = '\n'.join(lines)
    backs = all_waiting_loops(lines, quiet, pauses) if 'br ' in text else {}
    fields = {x for x in re.findall(r'(%bf\.load\d*)', text) if re.search(r'%bf\.\w+ = \w+ i\d+ ' + re.escape(x) + r',', text)}
    out, count, name, new = [], 0, '', []
    for line in lines:
        m = LABEL.match(line)
        if m:
            name = m.group(1)
        line = PLACE.sub(r'\1sext \2', line)
        if 'getelementptr' in line:
            line = line.replace('getelementptr inbounds nuw ', 'getelementptr ').replace('getelementptr nuw ', 'getelementptr ')
        for back in [b for a, b in backs if a == name] if 'label %' in line and backs else ():
            wait = 'jo.wait.%d' % len(new)
            changed = re.sub(r'label %' + re.escape(back) + r'(?![\w.$-])', 'label %' + wait, line)
            if changed != line:
                line = changed
                new.append((wait, backs[name, back], back))
        m = LOAD.match(line)
        if m and not NATIVE.match(m.group(5)) and m.group(1) not in fields:
            result, load, kind, tail, _ = m.groups()
            bits = BITS[kind]
            count += 1
            out.append('  %%be.%d = %si%s%s' % (count, load, bits, tail))
            if kind[0] == 'i':
                out.append('  %s = call i%s @llvm.bswap.i%s(i%s %%be.%d)' % (result, bits, bits, bits, count))
            else:
                out.append('  %%be.%d.i = call i%s @llvm.bswap.i%s(i%s %%be.%d)' % (count, bits, bits, bits, count))
                out.append('  %s = bitcast i%s %%be.%d.i to %s' % (result, bits, count, kind))
            continue
        m = STORE.match(line)
        if m and not NATIVE.match(m.group(5)) and not FIELD_SET.match(m.group(3)):
            store, kind, value, tail, address = m.groups()
            bits = BITS[kind]
            count += 1
            if NUMBER.match(value):
                value = turned(value, bits)
            else:
                if kind[0] != 'i':
                    out.append('  %%be.%d.i = bitcast %s %s to i%s' % (count, kind, value, bits))
                    value = '%%be.%d.i' % count
                out.append('  %%be.%d = call i%s @llvm.bswap.i%s(i%s %s)' % (count, bits, bits, bits, value))
                value = '%%be.%d' % count
            out.append('  %si%s %s%s' % (store, bits, value, tail))
            if of_the_game and 'volatile' in store:
                out.append('  call void @jo.written(ptr %s)' % address)
            continue
        if re.match(r'\s*(%\S+ = )?(atomicrmw|cmpxchg|load atomic (?!i8)|store atomic (?!i8))', line):
            raise Unsupported(line.strip())
        out.append(line)
    if new:
        for wait, called, back in new:
            if any(' = phi ' in x for x in split_blocks(out).get(back, ())):
                raise Unsupported('a value at the start of a loop that waits')
            out += ['', '%s:' % wait, '  call void @%s()' % called, '  br label %%%s' % back]
    return out


# The check after a volatile write: is it a register?
LOOK = '''define internal void @jo.written(ptr %%p) alwaysinline {
  %%a = ptrtoint ptr %%p to i64
  %%b = trunc i64 %%a to i32
  %%c = sub i32 %%b, %d
  %%d = icmp ult i32 %%c, %d
  br i1 %%d, label %%yes, label %%no
yes:
  call void @%s(i32 %%b)
  br label %%no
no:
  ret void
}''' % (HARDWARE, HARDWARE_SIZE, WRITTEN)


FRAME_BUFFERS = (0x05C80000, 0x25C80000)    # of the VDP1: with the cache, without it
FRAME_BUFFER_SIZE = 0x40000


def reads_frame(text):
    """Whether the code has an address of the frame buffer of the VDP1"""
    return any(0 <= int(n) - first < FRAME_BUFFER_SIZE for n in set(re.findall(r'\b\d{8,9}\b', text)) for first in FRAME_BUFFERS)


def convert(text, of_the_game=True):
    """The intermediate code of a source, for a memory in the order of the Saturn"""
    parts, functions, inside, name = [], {}, None, ''
    for line in text.split('\n'):
        if inside is not None:
            if line == '}':
                functions[name] = inside
                parts.append(name)
                parts.append(line)
                inside = None
            else:
                inside.append(line)
        elif line.startswith('define '):
            parts.append(line)
            name, inside = re.search(r'@("[^"]+"|[\w.$-]+)\(', line).group(1), []
        elif line.startswith('@'):
            parts.append(constant(line))
        elif not re.match(r'declare .*@(llvm\.bswap\.i(16|32|64)|%s|%s|%s)\(' % (WAIT, TURN, WRITTEN), line):
            parts.append(line)
    quiet, pauses, out, i = quiet_functions(functions), pausing_functions(functions), [], 0
    while i < len(parts):
        out.append(parts[i])
        if parts[i].startswith('define '):
            i += 1
            out += body(functions[parts[i]], quiet, pauses, of_the_game)
        i += 1
    out += ['declare i%s @llvm.bswap.i%s(i%s)' % (b, b, b) for b in WIDTHS]
    for name in (WAIT, TURN):
        if '@%s(' % name not in ''.join(x for x in out if x.startswith('define ')):
            out.append('declare void @%s()' % name)
    if of_the_game:
        out += [LOOK, 'declare void @%s(i32)' % WRITTEN]
    return '\n'.join(out) + '\n'
