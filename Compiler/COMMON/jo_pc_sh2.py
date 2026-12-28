"""Jo Engine, export to PC (jo_pc.py): the assembly of the SH-2 written in a game, in C.

A game can have some lines of assembly in its C code: __asm__ volatile ("tas.b @%1..." : "=r" (x) : "r" (p) : "t"). A PC has another
processor. Each of these is replaced by the same work in C, instruction by instruction: the registers are variables, T, MACH and
MACL too. The code of the game is not changed: this is done on what the compiler reads, after its macros.

The engine has its own versions in C (under JO_PC). What is not known here (an instruction of the system, the caches...)
is refused, with its line.
"""

import re


class Unsupported(Exception):
    pass


WORD = r'(?<![\w.$])%s(?![\w.$])'
ASM = re.compile(r'(?<![\w.$])(?:__asm__|__asm|asm)(?![\w.$])')
TYPES = {'b': 'signed char', 'w': 'short', 'l': 'int'}
SIZES = {'b': 1, 'w': 2, 'l': 4}
T, MACH, MACL = '__sh_t', '__sh_mach', '__sh_macl'
MAC = '((long long)(((unsigned long long)%s << 32) | %s))' % (MACH, MACL)
# n, m: the registers of the instruction "op m, n"; s, u: signed, unsigned
TWO = {
    'mov': 'N = M', 'add': 'N += M', 'sub': 'N -= M', 'and': 'N &= M', 'or': 'N |= M', 'xor': 'N ^= M', 'neg': 'N = 0u - M', 'not': 'N = ~M',
    'extu.b': 'N = M & 0xFFu', 'extu.w': 'N = M & 0xFFFFu', 'exts.b': 'N = (unsigned int)(signed char)M', 'exts.w': 'N = (unsigned int)(short)M',
    'swap.b': 'N = (M & 0xFFFF0000u) | (M >> 8 & 0xFFu) | (M & 0xFFu) << 8', 'swap.w': 'N = M << 16 | M >> 16', 'xtrct': 'N = M << 16 | N >> 16',
    'tst': 'T = (N & M) == 0', 'cmp/eq': 'T = N == M', 'cmp/hs': 'T = N >= M', 'cmp/hi': 'T = N > M', 'cmp/ge': 'T = (int)N >= (int)M',
    'cmp/gt': 'T = (int)N > (int)M', 'mul.l': 'L = N * M', 'muls.w': 'L = (unsigned int)((int)(short)N * (short)M)',
    'mulu.w': 'L = (N & 0xFFFFu) * (M & 0xFFFFu)',
    'dmuls.l': '{ const unsigned long long p = (unsigned long long)((long long)(int)N * (int)M); H = (unsigned int)(p >> 32); L = (unsigned int)p; }',
    'dmulu.l': '{ const unsigned long long p = (unsigned long long)N * M; H = (unsigned int)(p >> 32); L = (unsigned int)p; }',
    'addc': '{ const unsigned long long p = (unsigned long long)N + M + T; N = (unsigned int)p; T = (unsigned int)(p >> 32); }',
    'subc': '{ const unsigned long long p = (unsigned long long)N - M - T; N = (unsigned int)p; T = (unsigned int)(p >> 32) & 1u; }',
    'negc': '{ const unsigned long long p = 0ull - M - T; N = (unsigned int)p; T = (unsigned int)(p >> 32) & 1u; }',
    'addv': '{ const long long p = (long long)(int)N + (int)M; N = (unsigned int)p; T = p != (int)p; }',
    'subv': '{ const long long p = (long long)(int)N - (int)M; N = (unsigned int)p; T = p != (int)p; }',
    'cmp/str': '{ const unsigned int p = N ^ M; T = !(p & 0xFFu) || !(p & 0xFF00u) || !(p & 0xFF0000u) || !(p & 0xFF000000u); }',
    'div0s': '{ __sh_q = N >> 31; __sh_m = M >> 31; T = __sh_q != __sh_m; }',
    'div1': '{ const unsigned int q = __sh_q, c = T; unsigned int k; __sh_q = N >> 31; N = N << 1 | c; '
            'if (q == __sh_m) { k = N < M; N -= M; } else { N += M; k = N < M; } __sh_q = __sh_q ^ __sh_m ^ k; T = __sh_q == __sh_m; }',
}
TWO.update({'muls': TWO['muls.w'], 'mulu': TWO['mulu.w']})
ONE = {
    'movt': 'N = T', 'dt': 'T = --N == 0', 'cmp/pl': 'T = (int)N > 0', 'cmp/pz': 'T = (int)N >= 0',
    'shll': 'T = N >> 31; N <<= 1', 'shal': 'T = N >> 31; N <<= 1', 'shlr': 'T = N & 1u; N >>= 1', 'shar': 'T = N & 1u; N = (unsigned int)((int)N >> 1)',
    'shll2': 'N <<= 2', 'shll8': 'N <<= 8', 'shll16': 'N <<= 16', 'shlr2': 'N >>= 2', 'shlr8': 'N >>= 8', 'shlr16': 'N >>= 16',
    'rotl': 'T = N >> 31; N = N << 1 | T', 'rotr': 'T = N & 1u; N = N >> 1 | T << 31',
    'rotcl': '{ const unsigned int p = N >> 31; N = N << 1 | T; T = p; }', 'rotcr': '{ const unsigned int p = N & 1u; N = N >> 1 | T << 31; T = p; }',
}
NONE = {'clrt': 'T = 0', 'sett': 'T = 1', 'clrmac': 'H = L = 0', 'nop': '', 'div0u': '__sh_q = __sh_m = T = 0'}
IMMEDIATE = ('mov', 'add', 'and', 'or', 'xor', 'tst', 'cmp/eq')
# (a VBLANK is 1024 pauses: __jo_pc_pause(). A loop with a nop takes about 7 cycles)
NOPS_OF_A_PAUSE = 64
JUMPS = ('bra', 'bt', 'bf', 'bt/s', 'bf/s', 'bt.s', 'bf.s')


def closing(text, at):
    """The place after the bracket that closes the one at `at` (the texts between quotes left out)"""
    depth, quote = 0, ''
    while at < len(text):
        c = text[at]
        if quote:
            if c == '\\':
                at += 1
            elif c == quote:
                quote = ''
        elif c in '"\'':
            quote = c
        elif c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
            if depth == 0:
                return at + 1
        at += 1
    raise Unsupported('a bracket is not closed')


def cut(text, mark):
    """The parts between the marks, out of the brackets and of the quotes"""
    parts, start, at = [], 0, 0
    while at < len(text):
        if text[at] in '([{':
            at = closing(text, at)
            continue
        if text[at] == '"':
            at += 1
            while text[at] != '"':
                at += 2 if text[at] == '\\' else 1
        elif text[at] == mark:
            parts.append(text[start:at])
            start = at + 1
        at += 1
    return parts + [text[start:]]


def plain(text):
    """The value of "a" "b" """
    pieces = re.findall(r'"((?:\\.|[^"\\])*)"', text)
    return re.sub(r'\\(.)', lambda m: {'n': '\n', 't': '\t'}.get(m.group(1), m.group(1)), ''.join(pieces))


def operands(text):
    out = []
    for part in cut(text, ',') if text.strip() else []:
        m = re.match(r'\s*(?:\[\s*(\w+)\s*\])?\s*("(?:\\.|[^"\\])*"(?:\s*"(?:\\.|[^"\\])*")*)\s*\((.*)\)\s*$', part, re.S)
        if not m:
            raise Unsupported('an operand that is not understood: %s' % part.strip())
        out.append((m.group(1), plain(m.group(2)), m.group(3)))
    return out


class Block:
    """An asm statement as a block of C"""

    def __init__(self, body, number, can_pause):
        parts = cut(body, ':')
        self.number, self.lines, self.names, self.places = number, [], {}, []
        self.can_pause = can_pause
        self.registers, self.before, self.after = set(), [], []
        outputs, inputs = [operands(parts[i]) if len(parts) > i else [] for i in (1, 2)]
        for k, (name, how, value) in enumerate(outputs + inputs):
            self.operand(k, name, how, value, k < len(outputs))
        self.code = plain(parts[0])

    def operand(self, k, name, how, value, output):
        place, kind = '__sh_o%d' % k, how.strip('=+&%')
        if re.fullmatch(r'\d+', kind):
            place = self.places[int(kind)]
            self.before.append('%s = (unsigned int)(__typeof__(sizeof(int)))(%s);' % (place, value))
        elif kind == 'm' or kind.startswith('m'):
            self.before.append('unsigned int %s = (unsigned int)(__typeof__(sizeof(int)))&(%s);' % (place, value))
            place = '@' + place
        elif kind == 't' and output:
            place = T
        elif not set(kind) <= set('rzngiIJKLMNOP0'):
            raise Unsupported('the constraint "%s"' % how)
        else:
            first = '0' if output and '+' not in how else '(unsigned int)(__typeof__(sizeof(int)))(%s)' % value
            self.before.append('unsigned int %s = %s;' % (place, first))
        if output and not place.startswith('@'):
            self.after.append('%s = (__typeof__(%s))(__typeof__(sizeof(int)))%s;' % (value, value, place))
        self.places.append(place)
        if name:
            self.names[name] = place

    # -- The operands of an instruction

    def fill(self, text):
        def one(m):
            if m.group(1):
                return self.names[m.group(1)]
            if int(m.group(2)) >= len(self.places):
                raise Unsupported('the operand %%%s' % m.group(2))
            return self.places[int(m.group(2))]
        return re.sub(r'%(?:\[(\w+)\]|[A-Za-z]?(\d+))', one, text).replace('%%', '%')

    def register(self, text):
        text = text.strip()
        if text.startswith('__sh_o') or text == T:
            return text
        if re.fullmatch(r'r(1[0-4]|\d)', text):
            self.registers.add(text)
            return '__sh_' + text
        raise Unsupported('the operand %s' % text)

    def address(self, text, size, before, after):
        """The place in the memory of @r, @r+, @-r, @(4,r), @(r0,r)"""
        if re.match(r'@\(', text):
            left, right = [x.strip() for x in text[2:-1].split(',')]
            number = left.lstrip('#')
            left = number + 'u' if re.fullmatch(r'\d+|0[xX][\da-fA-F]+', number) else self.register(left)
            return '%s + %s' % (self.register(right), left)
        if text.startswith('@-'):
            r = self.register(text[2:])
            before.append('%s -= %d;' % (r, size))
            return r
        if text.endswith('+'):
            r = self.register(text[1:-1])
            after.append('%s += %d;' % (r, size))
            return r
        return self.register(text[1:])

    @staticmethod
    def at(address, kind):
        return '*(volatile %s *)(__typeof__(sizeof(int)))(%s)' % (kind, address)

    # -- An instruction

    def instruction(self, op, args):
        before, after = [], []

        def filled(c, n='', m=''):
            c = re.sub(r'\bN\b', n, re.sub(r'\bM\b', m, c)) if n else c
            for short, name in (('T', T), ('H', MACH), ('L', MACL)):
                c = re.sub(r'\b%s\b' % short, name, c)
            return c + ('' if c.endswith('}') or not c else ';')

        if not args and op in NONE:
            return filled(NONE[op])
        base, _, size = op.partition('.')
        memory = [a for a in args if a.startswith('@')]
        special = {'mach': MACH, 'macl': MACL}
        if op in ('lds', 'sts') and len(args) == 2:
            a, b = [special.get(x) or self.register(x) for x in args]
            return '%s = %s;' % (b, a)
        if op in ('lds.l', 'sts.l') and len(args) == 2:
            place = self.at(self.address(memory[0], 4, before, after), 'int')
            text = '%s = (unsigned int)%s;' % (special[args[1]], place) if op == 'lds.l' else '%s = (int)%s;' % (place, special[args[0]])
            return ' '.join(before + [text] + after)
        if base == 'mac' and size in ('l', 'w') and len(memory) == 2:
            a, b = [self.register(x[1:-1]) for x in args]
            read = [self.at(r, TYPES[size]) for r in (a, b)]
            return ('{ const long long a = %s; %s += %d; const long long b = %s; %s += %d; const unsigned long long p = (unsigned long long)(%s + a * b); '
                    '%s = (unsigned int)(p >> 32); %s = (unsigned int)p; }' % (read[0], a, SIZES[size], read[1], b, SIZES[size], MAC, MACH, MACL))
        if op == 'tas.b' and memory:
            place = self.at(self.address(args[0], 1, before, after), 'unsigned char')
            return '{ const unsigned int p = %s; %s = p == 0; %s = (unsigned char)(p | 0x80u); }' % (place, T, place)
        if base == 'mov' and size in TYPES and len(memory) == 1:
            if args[0].startswith('@'):
                to = self.register(args[1])
                place = self.at(self.address(args[0], SIZES[size], before, after), TYPES[size])
                # (@r+ to the same r: what is read stays)
                after = [x for x in after if not x.startswith(to + ' ')]
                return ' '.join(before + ['%s = (unsigned int)(int)%s;' % (to, place)] + after)
            value = self.register(args[0])
            address = self.address(args[1], SIZES[size], before, after)
            return '{ const unsigned int v = %s; %s %s = (%s)v; }' % (value, ' '.join(before), self.at(address, TYPES[size]), TYPES[size])
        if memory:
            raise Unsupported('the instruction %s %s' % (op, ', '.join(args)))
        if len(args) == 2 and args[0].startswith('#') and op in IMMEDIATE:
            value = args[0][1:]
            value = value if value.startswith('__sh_o') else '(unsigned int)(%s)' % value
            return filled(TWO[op], self.register(args[1]), value)
        if len(args) == 2 and op in TWO:
            return filled(TWO[op], self.register(args[1]), self.register(args[0]))
        if len(args) == 1 and op in ONE:
            return filled(ONE[op], self.register(args[0]))
        raise Unsupported('the instruction %s %s' % (op, ', '.join(args)))

    # -- All of them

    def label(self, name, count):
        """1: can be there several times, 1b is the last one, 1f the next one"""
        m = re.fullmatch(r'(\d+)([bf])', name)
        if m:
            seen = count.get(m.group(1), 0)
            return '__sh_l%d_%s_%d' % (self.number, m.group(1), seen if m.group(2) == 'b' else seen + 1)
        return '__sh_l%d_%s' % (self.number, re.sub(r'\W', '_', name))

    def translate(self):
        count, code, labels, waiting = {}, [], [], None
        lines = []
        for line in re.split(r'[\n;]', re.sub(r'/\*.*?\*/', ' ', self.code, flags=re.S)):
            line = re.sub(r'!.*', '', line).strip()
            while re.match(r'[\w.$]+:', line):
                name, line = line.split(':', 1)
                lines.append((name, None))
                line = line.strip()
            if line and not line.startswith('.align'):
                lines.append((None, line))
        only_nops = bool(lines) and all(x == 'nop' for _, x in lines)
        for name, line in lines:
            if name is not None:
                if waiting:
                    raise Unsupported('a label after a jump that waits')
                if name.isdigit():
                    count[name] = count.get(name, 0) + 1
                    name = '__sh_l%d_%s_%d' % (self.number, name, count[name])
                else:
                    name = self.label(name, count)
                labels.append(name)
                code.append('%s:;' % name)
                continue
            words = line.split(None, 1)
            op, args = words[0].lower(), [self.fill(x.strip()) for x in cut(words[1], ',')] if len(words) > 1 else []
            args = [re.sub(r'\bR(\d+)\b', r'r\1', x) for x in args]
            if op in JUMPS:
                if waiting:
                    raise Unsupported('a jump after a jump')
                to = 'goto %s;' % self.label(args[0], count)
                if op == 'bra':
                    waiting = to
                    continue
                test = 'if (%s%s) ' % ('' if op[1] == 't' else '!', T)
                if len(op) == 2:
                    code.append(test + to)
                else:       # (the next instruction is done before the jump)
                    code.append('__sh_j = %s%s;' % ('' if op[1] == 't' else '!', T))
                    waiting = 'if (__sh_j) ' + to
                continue
            code.append(self.instruction(op, args))
            if waiting:
                code.append(waiting)
                waiting = None
        if waiting:
            raise Unsupported('a jump at the end')
        if only_nops:       # (a loop that waits for something, most often: the time must pass on a PC too)
            return ('static unsigned int __sh_n; __sh_n += %du; if (__sh_n >= %du) { __sh_n = 0; __jo_pc_pause(); }' % (len(lines), NOPS_OF_A_PAUSE)
                    if self.can_pause else '')
        body = ' '.join(x for x in code if x)
        first = ['__label__ %s;' % ', '.join(labels)] if labels else []
        first += self.before + ['unsigned int __sh_%s = 0;' % r for r in sorted(self.registers)]
        first += ['unsigned int %s = 0;' % x for x in (T, MACH, MACL, '__sh_q', '__sh_m', '__sh_j') if x in body + ' '.join(self.after)]
        return ' '.join(first + [body] + self.after)


def convert(text):
    """The text of a source (after its macros) without any assembly. Unsupported: with the line"""
    out, at, number = [], 0, 0
    for m in ASM.finditer(text):
        if m.start() < at or text.count('"', text.rfind('\n', 0, m.start()) + 1, m.start()) % 2:
            continue
        begin = re.compile(r'(?:\s|volatile|__volatile__|__volatile|inline|__inline__)*').match(text, m.end()).end()
        if begin >= len(text) or text[begin] != '(':
            continue
        end = closing(text, begin)
        body = text[begin + 1:end - 1]
        out.append(text[at:m.start()])
        previous = text[max(0, m.start() - 200):m.start()].rstrip()[-1:]
        try:
            if previous not in (';', '{', '}', ')', ':', ''):       # register int x asm("r1"): any place is as good
                new = ''
            else:
                number += 1
                block = Block(body, number, '__jo_pc_pause' in text)
                new = 'do { %s } while (0)' % block.translate() if block.code.strip() else 'do { } while (0)'
        except Unsupported as e:
            line = [x for x in re.finditer(r'^#\s*(?:line\s+)?(\d+)\s+"([^"]*)"', text[:m.start()], re.M)][-1:]
            where = '%s, line %d: ' % (line[0].group(2), int(line[0].group(1)) + text.count('\n', line[0].end(), m.start()) - 1) if line else ''
            raise Unsupported('%s%s in some assembly' % (where, e))
        out.append(new + '\n' * text.count('\n', m.start(), end))
        at = end
    return ''.join(out) + text[at:]
