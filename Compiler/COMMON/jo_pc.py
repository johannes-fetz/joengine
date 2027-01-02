"""Jo Engine: export a game to PC. One program, that needs nothing else.

    jo_pc.py PROJECT [--system windows|linux] [-DNAME=VALUE ...]
        PROJECT: the folder of the game, or its makefile. The program: build_pc/<system>/<name of the game>

What it does:
  1. asks the makefile of the game what to compile (its target pc_project)
  2. copies the engine in build_pc/engine: what is only for a PC is there under JO_PC, or in jo/pc.h
  3. compiles the engine and the game for a memory in the order of the Saturn (jo_pc_saturn.py): the files, the textures, the
     registers are read as they are there, the code of the game doesn't change. Then the hardware in software (jo_engine/pc)
  4. puts the files of the game (the folder cd), its CD audio tracks and the icon in the program

In the makefile, all optional:
    JO_PC_PROGRAM = my-game         the name of the program (default: the name of the folder)
    JO_PC_TITLE = My Game           the title of the window (default: JO_GAME_TITLE, or the folder)
    JO_PC_PICTURE = art.png         a picture of the game, while it starts and in its menu (png, jpg, tga, bmp...)
    JO_PC_SPLASH_PICTURE = a.png    another one while it starts, or none
    JO_PC_MENU_PICTURE = b.png      another one in the menu, or none: the game itself is seen beside the menu
    JO_PC_MENU_COLOR = 06243f       the color of the menu, red green blue, without # (default: 12161f, nearly black)
    JO_PC_MENU_ACCENT = ff9a1f      the one of what is chosen (default: 2468e0, blue)
    JO_PC_MENU_TEXT = ffffff        the one of the texts
    JO_PC_MENU_SLANTED = 0          the letters and the side of the menu upright
    JO_PC_ICON = icon.png           the icon (default: icon.png or icon.ico in the project, else the one of the Jo Engine)

The folder pc_textures of the project, if there is one: finer textures, shown in place of the ones of the game. NAME.game.png is the one of the
game, NAME.png the fine one, 2, 4 or 8 times as big.

The picture is as good as it can be, without a line in the makefile. To keep the one of the Saturn, all of it or a part (the
player can change them in the menu, Escape):
    JO_PC_AS_SATURN = 1             all of these as on the Saturn. One of them written too has the last word:
    JO_PC_RESOLUTION = 1            the sprites and the polygons with so many times more dots, 1 to 4
    JO_PC_ANTIALIASING = 1          smooth edges: so many samples for a dot, both ways, 1 to 4
    JO_PC_SMOOTH_MESH = 0           real transparency in place of the dotted one (the mesh of the VDP1, "screen door")
    JO_PC_SMOOTH_COLORS = 0         shades of light without bands: 24 bits, not 15
    JO_PC_PRECISE_3D = 0            the 3D without its shakes, and textures that follow the perspective
    JO_PC_SMOOTH_TEXTURES = 0       the textures of the 3D without squares
    JO_PC_SOFT_SHADOWS = 0          a shadow in the corners of the 3D
    JO_PC_GLOW = 0                  a halo around what is bright
    JO_PC_LIGHTS = 0                the lamps and the sun of the 3D light it and make shadows (OpenGL)
    JO_PC_SMOOTH_MOTION = 0         a game of 30 images a second seen at 60, or 100, 144... on a screen that has them (OpenGL)
    JO_PC_DETAILED_TEXTURES = 0     the textures of the 3D seen from near without blur, with a fine grain (OpenGL)
    JO_PC_FINE_2D = 0               the sprites and the pictures behind them without squares (OpenGL)
    JO_PC_WIDE = 1                  the 3D on a whole wide screen, 16 / 9 (OpenGL)
    JO_PC_SUNLIGHT = 0              outside, the light of the sun and the shadows it casts (OpenGL)
    JO_PC_REFLECTIONS = 0           the mirrors of the engine round, not by facets (OpenGL)
    JO_PC_AIR = 0                   a haze far away, the light seen in the air: around the lamps, past the trees (OpenGL)
    JO_PC_WATER = 0                 the waters of the engine clear, with their ripples and what they reflect (OpenGL)
    JO_PC_SHARP_DETAILS = 0         the details of the textures sharper (OpenGL)
    JO_PC_COLORS = vivid            the colors: natural, vivid, warm, film (OpenGL)
    JO_PC_DRAW_DISTANCE = 1         so many times farther, 1 to 8
    JO_PC_FULL_MODELS = 0           the detailed models at any distance
    JO_PC_SCREEN = sharp            how the picture is made bigger: sharp, smooth, scanlines, tube (curved)
    JO_PC_RENDERING = software      opengl: the graphics card draws; software: the processor; auto: opengl if it can (at first)
    JO_PC_FULL_SCREEN = 0           the first start in a window (F11 to change)

What is plugged in the Saturn at first is what the sources of the game read. To say it instead:
    JO_PC_PORT1 = 3dpad             nothing pad 3dpad stick wheel mouse shuttlemouse keyboard gun multitap
    JO_PC_PORT2 = pad
    JO_PC_PLAYERS = 2               1 to 12: over 2, a multitap or two as soon as enough gamepads are plugged in

The constants of the game that its sources let the makefile change (#ifndef NAME), with another value on a PC:
    JO_PC_DEFINES = "TREE_DISTANCE=900" "MAX_TREES=64"

For the engine:
    jo_pc.py --test [SAMPLE...]     some samples (all: "all of them") compile, run and show something. Their pictures are compared with the
                                    ones kept by --test --before, run before a change that must not be seen
"""

import concurrent.futures
import glob
import hashlib
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import time
import zipfile

import jo_pc_saturn
import jo_pc_sh2

COMMON = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(COMMON))
ENGINE = os.path.join(ROOT, 'jo_engine')
TOOLS = os.path.join(ROOT, 'Compiler', '.pc')
LOGO = os.path.join(ROOT, 'Logos', 'logo-mark.png')
COPIED = ('*.c', '*.cpp', '*.h', 'jo/*.h', 'internal/*.h', 'sound_driver/*.c', 'sound_driver/*.h')
OF_GAME = ('pc_sound.c', 'pc_dsp.c', 'pc_sound_dsp.c')     # of jo_engine/pc: their variables are kept with those of the game (pc_state.c)
SATURN_SIDE = ('pc_sound_driver.c',)       # of jo_engine/pc: compiled as the engine (it is a source of the engine)
SATURN_PROGRAM = '0.bin'          # in the folder cd once the game is compiled for the Saturn: nothing to do in a PC program
SECTOR = 2048               # bytes of a sector of the disc
OBJECTS_KEPT = 24 * 3600    # seconds since the last export that used a compiled file, then it is deleted
CD_SOUND = (1, 2, 44100)    # of a WAV: PCM, stereo, its rate...
CD_BITS = 16                # ...and the bits of a sample
ICON_SIZES = (256, 64, 48, 32, 16)
RT_ICON, RT_GROUP_ICON, RT_VERSION, RT_MANIFEST = 3, 14, 16, 24
LANGUAGE, UNICODE_PAGE = 0x0409, 1200
VERSION_SIGNATURE, VERSION_WINDOWS, VERSION_PROGRAM = 0xFEEF04BD, 0x40004, 1
MANIFEST = '''<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
<trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges>
<requestedExecutionLevel level="asInvoker" uiAccess="false"/>
</requestedPrivileges></security></trustInfo>
<compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application>
<supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/>
</application></compatibility>
</assembly>
'''
PE_HIGH_ENTROPY_VA, PE_DYNAMIC_BASE = 0x0020, 0x0040
PE_HEADER_AT = 0x3C
PE_CHARACTERISTICS_AT = 24 + 70     # after the start of the PE header: the signature and the COFF header, then the field
WAITS = (.2, .5, 1, 2, 3, 4)        # seconds between the tries to write a program

# The C compiler of the exports, for the systems without one: a single package, that makes programs for all the systems
ZIG = '0.17.1'
ZIG_URL = 'https://files.pythonhosted.org/packages/%s'
ZIG_PACKAGES = {
    'linux_arm64': ('91/72/bb7c4f098ba3e535fa2ebefd9f26327ba63fb0672562959255cb5dd37aff/ziglang-0.17.1-py3-none-manylinux_2_17_aarch64.manylinux2014_aarch64.musllinux_1_1_aarch64.whl',
        98063064, 'b7c5f02fccd40f89b999ee16a1f5ddced56e6182370f8affe494bcf8a28cf07e'),
    'linux_x86_64': ('59/e3/2a34676370a11c36b7cd04ffb2439c1089c0530cf4b01408c77cf7f8d9c3/ziglang-0.17.1-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.musllinux_1_1_x86_64.whl',
        101083562, 'ea6cc5d87b033cf0aedfbc8f9549a908cae6c50ac31f1698188fa48a74524b54'),
    'macos_arm64': ('ea/e1/4a9a97324fcf2d292c14a2e0121ea0df86c01d0c307ea24fa35aebaccd15/ziglang-0.17.1-py3-none-macosx_13_0_arm64.whl',
        100390379, '09953b6af7f64168b915180a42774f520f92d86ef6331b28e33915c7e1f0bb23'),
    'macos_x86_64': ('17/f6/f4dfc8cf0e510980fda251a8edf99823b9446f5d7a2a6a24801e55e09c28/ziglang-0.17.1-py3-none-macosx_13_0_x86_64.whl',
        104485232, '4e0b4b9c02b8d0d220e9948010f860b62ff11d96abb39762eca5fa2ef3f7bc97'),
    'win_amd64': ('c8/6c/2013114fa780f0cf490cdc98bdd5bf7dce706a5dbd86e50ec4132cf7d4b1/ziglang-0.17.1-py3-none-win_amd64.whl',
        101924940, '69c3dfc3aff6a297ec4017aa904782c0e450eb988982d7f675d83edce27526fb'),
}

# SDL: the window, the keyboard, the gamepads and the sound card on any system. Its sources, compiled once in the programs for
# Windows (Linux has it already)
SDL = '2.32.10'
SDL_PACKAGE = ('https://static.crates.io/crates/sdl2-sys/sdl2-sys-0.39.0.crate', 7886742,
               '7c6f83100927a1ac6c5b7be4b3c570570bde498ab9c1ac7bd389498d422967dd')
SDL_SOURCES = 'sdl2-sys-0.39.0/SDL/'        # their place in the package
SDL_TAKEN = ('', 'atomic', 'audio', 'audio/directsound', 'audio/dummy', 'audio/wasapi', 'core/windows', 'cpuinfo', 'dynapi', 'events',
               'file', 'filesystem/windows', 'haptic', 'haptic/windows', 'hidapi', 'joystick', 'joystick/dummy', 'joystick/hidapi',
               'joystick/windows', 'libm', 'loadso/windows', 'locale', 'locale/windows', 'misc', 'misc/windows', 'power', 'power/windows',
               'render', 'render/direct3d', 'render/direct3d11', 'render/opengl', 'render/software', 'sensor', 'sensor/dummy', 'stdlib', 'thread',
               'thread/generic/SDL_syscond.c', 'thread/windows', 'timer', 'timer/windows', 'video', 'video/dummy', 'video/windows', 'video/yuv2rgb')
SDL_FLAGS = ['-O2', '-w', '-fno-sanitize=undefined', '-ffunction-sections', '-fdata-sections', '-Iinclude', '-Isrc/video/khronos',
             '-include', 'pc_sdl_config.h']
SDL_CONFIG = os.path.join(ENGINE, 'pc', 'sdl', 'pc_sdl_config.h')
SDL_LIBRARIES = ['-lgdi32', '-luser32', '-lwinmm', '-limm32', '-lole32', '-loleaut32', '-lshell32', '-ladvapi32', '-lsetupapi', '-lversion',
                 '-ldxguid', '-luuid']

YES_NO = ('0', '1')
TO_FOUR = tuple('1234')
# (name of the setting, and JO_PC_NAME in the makefile; its value when nothing is said; the ones it can have)
IMPROVEMENTS = (('smooth_mesh', '1', YES_NO), ('smooth_colors', '1', YES_NO),
                ('precise_3d', '1', YES_NO), ('smooth_textures', '1', YES_NO), ('soft_shadows', '1', YES_NO), ('glow', '1', YES_NO), ('lights', '1', YES_NO), ('sunlight', '1', YES_NO), ('reflections', '1', YES_NO), ('air', '1', YES_NO), ('water', '1', YES_NO), ('smooth_motion', '1', YES_NO), ('wide', '0', YES_NO), ('sharp_details', '1', YES_NO), ('smooth_text', '1', YES_NO), ('fine_2d', '1', YES_NO), ('detailed_textures', '1', YES_NO), ('colors', 'natural', ('natural', 'vivid', 'warm', 'film')), ('draw_distance', '3', tuple('12345678')),
                ('full_models', '1', YES_NO), ('resolution', '4', TO_FOUR), ('antialiasing', '4', TO_FOUR), ('light_antialiasing', '0', YES_NO),
                ('rendering', 'auto', ('auto', 'opengl', 'software')), ('screen', '', ('sharp', 'smooth', 'scanlines', 'tube')), ('full_screen', '1', YES_NO), ('vsync', '1', YES_NO))

# always the player's: a game can't lock it (the controls, the sound and the languages aren't in IMPROVEMENTS)
OF_PLAYER = ('full_screen',)

# the memories of the Saturn are in the program for Windows (jo_engine/pc/windows/pc_system.c)
BUILD_LENGTH = 32                   # PC_BUILD_LENGTH
PROGRAM_START, FIRST_MEMORY, MEMORIES_END = 0x00400000, 0x05800000, 0x26000000
ANTIVIRUS_WAIT = 1.5                # seconds before a look at the new program: is it still there?
TAKEN_AWAY = '''Your antivirus took the program away as soon as it was made:
    %s
It does not know it, and it is not signed: it is a false alarm. Look at the quarantine of your antivirus, and either
tell it that this folder is safe (this one only), or send the program to its makers as a false alarm.'''


class Problem(Exception):
    """Something the person can put right"""


def say(text=''):
    print(text, flush=True)


def read(path):
    with open(path, encoding='utf-8', errors='surrogateescape') as f:
        return f.read()


def write(path, text):
    """Only when it is new: what is compiled from it stays"""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if not os.path.exists(path) or read(path) != text:
        with open(path, 'w', encoding='utf-8', errors='surrogateescape', newline='\n') as f:
            f.write(text)


# ---- The engine -----------------------------------------------------------------------------------------------------

def engine_files():
    for pattern in COPIED:
        for path in sorted(glob.glob(os.path.join(glob.escape(ENGINE), *pattern.split('/')))):
            yield os.path.relpath(path, ENGINE).replace(os.sep, '/')


def copy_engine(folder):
    """The files that are the same stay: what is compiled from them too"""
    for name in engine_files():
        write(os.path.join(folder, *name.split('/')), read(os.path.join(ENGINE, *name.split('/'))))
    shutil.copytree(os.path.join(ENGINE, 'pc'), os.path.join(folder, 'pc'), dirs_exist_ok=True, ignore=shutil.ignore_patterns('tests', 'engine'))


# ---- The project ----------------------------------------------------------------------------------------------------

def make_program():
    if os.name == 'nt':
        return os.path.join(ROOT, 'Compiler', 'WINDOWS', 'Other Utilities', 'make.exe')
    return shutil.which('make') or shutil.which('gmake') or 'make'


def read_project(folder):
    """What the makefile says"""
    done = subprocess.run([make_program(), '--no-print-directory', 'pc_project'], cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, encoding='utf-8', errors='replace')
    values = dict((line + ' ').split(' ', 1) for line in done.stdout.replace('\r', '').split('\n') if line)
    if 'END' not in values:
        raise Problem('The makefile of this project says:\n    ' + done.stdout.strip().replace('\n', '\n    '))
    return {k: v.strip() for k, v in values.items()}


def program_name(folder, values):
    name = values.get('PROGRAM') or os.path.basename(folder)
    return re.sub(r'[^\w.-]+', '-', re.sub(r'^demo - ', '', name)).strip('-') or 'game'


def choices(values, folder):
    """The settings chosen in the makefile, as the program reads them (pc_config.c): NAME=VALUE NAME=VALUE"""
    saturn, out = values.get('AS_SATURN') or '0', []
    if saturn not in YES_NO:
        raise Problem('JO_PC_AS_SATURN = %s, in the makefile: it can be %s.' % (saturn, ' '.join(YES_NO)))
    for name, better, allowed in IMPROVEMENTS:
        if name.upper() not in values:
            raise Problem('JO_PC_%s is missing in pc_project, in Compiler/COMMON/jo_engine_makefile: a game could not choose it.' % name.upper())
        value = values.get(name.upper()) or ''
        if value and value not in allowed:
            raise Problem('JO_PC_%s = %s, in the makefile: it can be %s.' % (name.upper(), value, ' '.join(allowed)))
        value = value or (better if saturn == '0' or name in ('full_screen', 'vsync') else 'software' if name == 'rendering' else '')
        if value:
            out.append('%s=%s' % (name, value))
    return ' '.join(out + accessories(values, folder))


def locked(values):
    """The settings that the game keeps for itself (JO_PC_LOCKED): NAME NAME"""
    names, lockable = (values.get('LOCKED') or '').split(), [name for name, _, _ in IMPROVEMENTS if name not in OF_PLAYER]
    for name in names:
        if name not in lockable:
            raise Problem('JO_PC_LOCKED = %s, in the makefile: a game can lock %s.' % (name, ' '.join(lockable)))
    return ' '.join(names)


# What a game reads (its sources), and what is plugged in the port 1 for that
READS = (('3dpad', r'\bJoNightsPad\b|\bjo_get_input_(stick|axis|axis_centered)\b|\bjo_is_input_analog\b'), ('stick', r'\bJoMissionStick\b'),
         ('wheel', r'\bJoRacingWheel\b'), ('gun', r'\bjo_get_input_gun_position\b|\bJoLightGun\b'),
         ('mouse', r'\bjo_get_mouse_pos_[xy]\b|\bJoNetLinkMouse\b|\bJoShuttleMouse\b'))
TWO_PLAYERS = r'\bjo_(is_pad2|get_\w*pad2|is_input_available\s*\(\s*JO_INPUT_PORT2)|\bJO_INPUT_PORT2_FIRST_DEVICE\b|\bjo_input_set_player_count\b|\bjo_\w*pad2\w*\b'
MANY_PLAYERS = r'\bJO_INPUT_MAX_DEVICE\b|\bjo_get_player_input_port\b|\bjo_get_input_count\b'
PLUGGED = ('nothing', 'pad', '3dpad', 'stick', 'wheel', 'mouse', 'shuttlemouse', 'keyboard', 'gun', 'multitap')
MOST_PLAYERS = 12
DIRECTIONS = r'\bJO_KEY_(UP|DOWN|LEFT|RIGHT)\b|\bjo_get_input_direction_pressed\b'


def without_comments(text):
    return re.sub(r'/\*.*?\*/|//[^\n]*', ' ', text, flags=re.S)


def accessories(values, folder):
    """What is plugged in the Saturn at first (pc_ports.c). A pad that is analog plays the games of the others too: the special
    ones only for a game that reads nothing else"""
    code = '\n'.join(without_comments(read(path)) for pattern in ('*.c', '*.cpp', '*.h') for path in sorted(glob.glob(os.path.join(glob.escape(folder), pattern))))
    found = [kind for kind, names in READS if re.search(names, code)]
    port, other = values.get('PORT1') or '', values.get('PORT2') or ''
    pointer = next((kind for kind in ('gun', 'mouse') if kind in found), '')
    if not port and pointer and not re.search(DIRECTIONS, code):
        port = pointer
    elif not other and pointer:         # (the game wants a pad too)
        other = pointer
    if not port and not re.search(r'\bJoNightsPad\b', code) and len([kind for kind in found if kind in ('wheel', 'stick')]) == 1:
        port = 'wheel' if 'wheel' in found else 'stick'
    elif not port and {'3dpad', 'wheel', 'stick'} & set(found):
        port = '3dpad'
    players = values.get('PLAYERS') or (str(MOST_PLAYERS) if re.search(MANY_PLAYERS, code) else '2' if re.search(TWO_PLAYERS, code) else '')
    out = []
    for name, value in (('port1', port), ('port2', other)):
        if value and value not in PLUGGED:
            raise Problem('JO_PC_%s = %s, in the makefile: it can be %s.' % (name.upper(), value, ' '.join(PLUGGED)))
        if value:
            out.append('%s=%s' % (name, value))
    if players and not (players.isdigit() and 1 <= int(players) <= MOST_PLAYERS):
        raise Problem('JO_PC_PLAYERS = %s, in the makefile: 1 to %d.' % (players, MOST_PLAYERS))
    return out + (['players=' + players] if players else [])


# ---- The compiler ---------------------------------------------------------------------------------------------------

def host():
    import platform
    machine = platform.machine().lower()
    if os.name == 'nt':
        return 'win_amd64'
    return ('macos_' if sys.platform == 'darwin' else 'linux_') + ('arm64' if machine in ('arm64', 'aarch64') else 'x86_64')


def download(url, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    curl = shutil.which('curl')
    if curl:
        ok = subprocess.run([curl, '-L', '--fail', '--progress-bar', '-o', path, url]).returncode == 0
    else:
        import urllib.request
        try:
            urllib.request.urlretrieve(url, path)
            ok = True
        except OSError:
            ok = False
    if not ok:
        raise Problem('The compiler could not be downloaded. Is there a connection to the Internet?\n    ' + url)


def fetch(url, digest, name):
    """A file of the Internet, the one expected or none"""
    path = os.path.join(TOOLS, name)
    download(url, path)
    with open(path, 'rb') as f:
        found = hashlib.file_digest(f, 'sha256').hexdigest()
    if found != digest:
        os.remove(path)
        raise Problem('The download is not the file expected. It was deleted: try again.')
    return path


def zig():
    folder = os.path.join(TOOLS, 'zig-' + ZIG)
    program = os.path.join(folder, 'ziglang', 'zig.exe' if os.name == 'nt' else 'zig')
    if os.path.exists(os.path.join(folder, 'ready')):
        return program
    if host() not in ZIG_PACKAGES:
        raise Problem('There is no compiler for this computer (%s).' % host())
    place, size, digest = ZIG_PACKAGES[host()]
    say('The first export needs a C compiler for PC: %d MB to download, once (in Compiler/.pc).' % (size // 1000000))
    package = fetch(ZIG_URL % place, digest, 'zig.zip')
    say('Unpacking...')
    shutil.rmtree(folder, ignore_errors=True)
    with zipfile.ZipFile(package) as z:
        z.extractall(folder)
    patiently(lambda: os.remove(package))
    if os.name != 'nt':
        os.chmod(program, 0o755)
    write(os.path.join(folder, 'ready'), ZIG)
    return program


class Target:
    """How to compile for a system"""

    def __init__(self, system, folder):
        self.system = system
        self.environment = dict(os.environ)
        # jo keeps addresses in 32 bits: the program, its variables and its stack are all under 4 GB
        if system == 'windows':
            self.saturn = self.compiler = [zig(), 'cc', '-target', 'x86_64-windows-gnu']
            self.own = ['pc/windows/pc_system.c', 'pc/sdl/*.c']
            self.flags = []
            self.link = ['-Wl,--subsystem,windows', '-Wl,--image-base,0x%X' % PROGRAM_START, '-Wl,--no-dynamicbase', '-Wl,--gc-sections', '-s']
            self.libraries = []
            self.extension = '.exe'
        else:
            if not shutil.which('gcc') or not shutil.which('sdl2-config'):
                raise Problem('Install first gcc and SDL2 (on Debian or Ubuntu: sudo apt install gcc libsdl2-dev genisoimage)')
            sdl = [subprocess.run(['sdl2-config', x], stdout=subprocess.PIPE, text=True).stdout.split() for x in ('--cflags', '--libs')]
            self.compiler = ['gcc']
            # (the libraries of the system have their own `new`: without that, they would use the one of the engine)
            self.saturn = [zig(), 'cc', '-target', 'x86_64-linux-gnu', '-fvisibility-global-new-delete=force-hidden']
            self.own = ['pc/posix/*.c', 'pc/sdl/*.c']
            # (no guard in the stack: it has another value each time, and pc_state.c gives back a stack of another time)
            self.flags = ['-fno-pie', '-fno-stack-protector', '-fvisibility=hidden'] + sdl[0]
            # (over the memories of the Saturn: Linux puts the memory of malloc() after the program)
            self.link = ['-no-pie', '-Wl,-Ttext-segment=0x30000000', '-Wl,--gc-sections', '-pthread', '-s']
            self.libraries = sdl[1] + ['-lm']
            self.extension = ''
        # What zig keeps: its libraries, for all the games, and each file that it compiles, of no use after the export (compile_all() has its own)
        self.kept_by_zig = os.path.join(folder, 'build_pc', 'zig')
        self.environment['ZIG_GLOBAL_CACHE_DIR'] = os.path.join(TOOLS, 'libraries')
        self.environment['ZIG_LOCAL_CACHE_DIR'] = self.kept_by_zig
        if self.compiler is self.saturn:
            self.flags += ['-fno-sanitize=undefined']
        if system == 'windows':
            flags, library = sdl_library(self)
            self.flags += flags
            self.libraries += library + SDL_LIBRARIES

    def archive(self, library, objects, folder):
        return self.run(['rcs', library] + objects, folder, [self.compiler[0], 'ar'])

    def run(self, arguments, folder, program=None):
        return subprocess.run((program or self.compiler) + arguments, cwd=folder, env=self.environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, encoding='utf-8', errors='replace')


def sdl_sources():
    folder = os.path.join(TOOLS, 'sdl-' + SDL)
    if os.path.exists(os.path.join(folder, 'ready')):
        return folder
    url, size, digest = SDL_PACKAGE
    say('It needs SDL too, for the window, the gamepads and the sound: %d MB, once.' % (size // 1000000))
    package = fetch(url, digest, 'sdl.tar.gz')
    with tarfile.open(package) as t:
        for member in t:
            name = member.name.removeprefix(SDL_SOURCES)
            if member.isfile() and name != member.name and re.match(r'(src|include)/[\w./-]+$|LICENSE.txt$', name) and '..' not in name:
                path = os.path.join(folder, *name.split('/'))
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, 'wb') as f:
                    f.write(t.extractfile(member).read())
    patiently(lambda: os.remove(package))
    write(os.path.join(folder, 'ready'), SDL)
    return folder


def in_parallel(action, jobs):
    """(the first one alone: the compiler prepares itself)"""
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 2) as pool:
        return [action(jobs[0])] + list(pool.map(action, jobs[1:]))


def sdl_library(target):
    """SDL as a library for Windows, compiled once. Returns what the compiler needs to use it"""
    folder = sdl_sources()
    key = hashlib.sha256((repr((ZIG, SDL_FLAGS, SDL_TAKEN)) + read(SDL_CONFIG)).encode()).hexdigest()[:16]
    library = 'windows-%s/SDL2.lib' % key
    if not os.path.exists(os.path.join(folder, library)):
        shutil.copyfile(SDL_CONFIG, os.path.join(folder, 'include', os.path.basename(SDL_CONFIG)))
        sources = [os.path.relpath(path, folder).replace(os.sep, '/') for x in SDL_TAKEN
                   for path in sorted(glob.glob(os.path.join(glob.escape(folder), 'src', *x.split('/'), '' if x.endswith('.c') else '*.c').rstrip('/\\')))]
        say('Compiling SDL (%d files, once)...' % len(sources))
        os.makedirs(os.path.join(folder, os.path.dirname(library)), exist_ok=True)
        objects = ['%s/%s.o' % (os.path.dirname(library), s[4:-2].replace('/', '_')) for s in sources]
        results = in_parallel(lambda job: target.run(SDL_FLAGS + ['-c', job[0], '-o', job[1]], folder), list(zip(sources, objects)))
        bad = [s + '\n    ' + d.stdout[-600:] for s, d in zip(sources, results) if d.returncode]
        if not bad:
            done = target.archive(library + '.new', objects, folder)
            bad = [done.stdout[-600:]] if done.returncode else []
        if bad:
            raise Problem('SDL does not compile:\n    ' + '\n    '.join(bad[:3]))
        patiently(lambda: os.replace(os.path.join(folder, library + '.new'), os.path.join(folder, library)))
        for path in objects:
            patiently(lambda: os.remove(os.path.join(folder, path)))
    return ['-I' + os.path.join(folder, 'include')], [os.path.join(folder, library)]


FLAGS = ['-O2', '-fms-extensions', '-fno-common', '-fno-strict-aliasing', '-fwrapv', '-fno-builtin', '-ffunction-sections', '-fdata-sections',
         '-w', '-DJO_PC']
SATURN_FLAGS = ['-fno-sanitize=undefined', '-fno-stack-protector', '-fno-discard-value-names', '-g0']
C_ONLY = ('-fms-extensions', '-fno-common', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics', '-fpermissive', '-fno-discard-value-names')
AS_WRITTEN = ['-Xclang', '-disable-llvm-passes', '-S', '-emit-llvm']      # the intermediate code, before any optimization
CPP_FLAGS = ['-std=gnu++2b', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics', '-fpermissive']


# An option as the shell cuts it: \" is a quote, '...' as it is, "a b" in one part. A \ before something else stays (a Windows path)
OPTION = re.compile(r"""(?:\\["'\\\s]|'[^']*'|"(?:\\["\\]|[^"])*"|[^\s])+""")
QUOTED = re.compile(r"""\\(["'\\\s])|'([^']*)'|"((?:\\["\\]|[^"])*)\"""")
WITH_VALUE = ('-D', '-I')
SATURN_LIBRARY = 'sh-elf'


def option_list(text):
    """The options of the makefile, as the compiler of the Saturn receives them from the shell: -DNAME='"a b"' is one"""
    def plain(found):
        escaped, single, double = found.groups()
        return escaped if escaped is not None else single if single is not None else re.sub(r'\\(["\\])', r'\1', double)
    return [QUOTED.sub(plain, x) for x in OPTION.findall(text)]


def game_options(text):
    """The names and the folders of the makefile, the only options of the Saturn's compiler that a PC needs"""
    options, before = [], ''
    for x in option_list(text):
        if before in WITH_VALUE:
            options.append(before + x)
        elif x not in WITH_VALUE and x[:2] in WITH_VALUE:
            options.append(x)
        before = x if before not in WITH_VALUE else ''
    return options


def for_saturn(path, engine):
    """A folder of headers that a PC has its own version of: the engine, the C library of the Saturn's compiler"""
    return path == engine or SATURN_LIBRARY in path.replace(os.sep, '/').split('/')


INCLUDE = re.compile(rb'^[ \t]*#[ \t]*(?:include|include_next|embed)[ \t]*(?:"([^"\r\n]+)"|<([^>\r\n]+)>|\w)', re.M)


def included(folder, source, options, known):
    """The files that a file of the game includes, and the ones that these include... The engine's are not looked at. known: what
    was read already"""
    places = [os.path.join(folder, x[2:]) for x in options if x.startswith('-I')]
    files, todo = {}, [os.path.normpath(os.path.join(folder, source))]
    while todo:
        path = todo.pop()
        if path in files:
            continue
        if path not in known:
            with open(path, 'rb') as f:
                text = f.read()
            known[path] = hashlib.sha256(text).hexdigest(), [(a or b).decode(errors='replace') for a, b in INCLUDE.findall(text)]
        files[path], names = known[path]
        for name in names:
            if not name:                # (the name is a macro: any header of the game)
                found = [x for x in glob.glob(os.path.join(glob.escape(folder), '**', '*.h'), recursive=True)
                         if not x.startswith(os.path.join(folder, 'build_pc'))]
            else:
                found = [x for x in (os.path.join(place, name) for place in [os.path.dirname(path)] + places) if os.path.isfile(x)][:1]
            todo += [os.path.normpath(x) for x in found]
    return sorted(files.items())


def compile_for_saturn(target, folder, source, flags, path):
    """The code of the game or of the engine: its memory in the order of the Saturn (jo_pc_saturn.py)"""
    middle, plain = path + '.ll', path + ('.ii' if source.endswith('.cpp') else '.i')
    if not source.startswith('build_pc/') and jo_pc_sh2.ASM.search(read(os.path.join(folder, source))):
        # (its assembly first: written again in C, after the macros)
        done = target.run(flags + ['-E', source, '-o', plain], folder, target.saturn)
        if done.returncode:
            return done
        try:
            write(os.path.join(folder, plain), jo_pc_sh2.convert(read(os.path.join(folder, plain))))
        except jo_pc_sh2.Unsupported as e:
            raise Problem('%s.\nThis can not be done in C by itself: it needs its own version under #ifdef JO_PC.' % e)
        source = plain
    done = target.run(flags + AS_WRITTEN + [source, '-o', middle], folder, target.saturn)
    if done.returncode == 0:
        write(os.path.join(folder, path + '.reads'), '1' if jo_pc_saturn.reads_frame(read(os.path.join(folder, middle))) else '0')
        try:
            text = jo_pc_saturn.convert(read(os.path.join(folder, middle)), source == plain or not source.startswith('build_pc/'))
        except jo_pc_saturn.Unsupported as e:
            raise Problem('%s: this can not be exported yet (%s).' % (source, e))
        write(os.path.join(folder, middle), text)
        done = target.run([x for x in flags if x[:2] in ('-O', '-f') and x not in C_ONLY] + ['-w', '-c', middle, '-o', path + '.new'], folder, target.saturn)
    for made in (middle, plain):
        try:
            os.remove(os.path.join(folder, made))
        except OSError:
            pass
    return done


def is_of_game(source, saturn):
    return saturn or os.path.basename(source) in OF_GAME or os.path.basename(source).startswith(MARK_FILE)


MARK_FILE = 'pc_state_mark_'


def write_marks(folder):
    """What is before and after the variables of the game: pc_state.c copies all that is between them"""
    out = []
    for names in MARKS:
        path = 'build_pc/%s%d.c' % (MARK_FILE, len(out))
        write(os.path.join(folder, path), '/* Written by jo_pc.py */\nchar %s[16] = {1}, %s[16];\n' % tuple(x.decode() for x in names))
        out.append(path)
    return out


def digest_of_files(folder):
    """All that the game reads on its disc"""
    digest = hashlib.sha256()
    for top in ('cd', 'cd_pc'):
        for path in sorted(glob.glob(os.path.join(glob.escape(folder), top, '**'), recursive=True)):
            if os.path.isfile(path) and os.path.basename(path).lower() != SATURN_PROGRAM:
                digest.update(os.path.relpath(path, folder).encode() + b'\0')
                with open(path, 'rb') as f:
                    digest.update(hashlib.file_digest(f, 'sha256').digest())
    return digest.hexdigest()


def reads_frame(folder, objects):
    """Whether the game looks at the frame buffer of the VDP1 by itself: else the graphics card draws alone, far faster"""
    return any(read(os.path.join(folder, path + '.reads')) == '1' for path in objects)


GAME_SECTION, FIRST_SECTION, LAST_SECTION = '~jo', '~', '~~'      # after all the names of C, in the order that the linker gives to what follows the $
MARKS = (b'pc_state_data_from', b'pc_state_bss_from'), (b'pc_state_data_to', b'pc_state_bss_to')


def together(path):
    """Of an object for Windows: its variables, in sections whose names put them beside those of the other files of the game, between the
    two marks. (For Linux the order of the files is enough)"""
    with open(path, 'rb') as f:
        data = bytearray(f.read())
    sections, _, symbols, count, header = struct.unpack_from('<HIIIH', data, 2)
    texts = symbols + count * 18
    room = struct.unpack_from('<I', data, texts)[0]
    names = {}
    for at in range(20 + header, 20 + header + sections * 40, 40):
        name = bytes(data[at:at + 8]).rstrip(b'\0')
        if name[:1] == b'/':
            start = texts + int(name[1:])
            name = bytes(data[start:data.index(0, start)])
        kind, _, own = name.partition(b'$')
        if kind not in (b'.data', b'.bss'):
            continue
        new = kind + b'$' + (FIRST_SECTION if own in MARKS[0] else LAST_SECTION if own in MARKS[1] else GAME_SECTION).encode()
        if new not in names:
            names[new] = room
            data += new + b'\0'
            room += len(new) + 1
        data[at:at + 8] = (b'/%d' % names[new]).ljust(8, b'\0')
    struct.pack_into('<I', data, texts, room)
    with open(path, 'wb') as f:
        f.write(data)


def compile_all(target, folder, jobs, options, engine, headers):
    """jobs: [(source, more options, for the memory of the Saturn)]. An object is named after all that makes it: nothing is
    compiled twice"""
    objects, todo = [], []
    os.makedirs(os.path.join(folder, 'build_pc', 'objects'), exist_ok=True)
    known = {}
    converter = hashlib.sha256((read(jo_pc_saturn.__file__) + read(jo_pc_sh2.__file__)).encode()).hexdigest()
    for source, more, saturn in jobs:
        flags = FLAGS + (CPP_FLAGS if source.endswith('.cpp') else ['-std=gnu99']) + (SATURN_FLAGS if saturn else target.flags) + options + ['-I' + engine] + more
        files = [digest for _, digest in included(folder, source, options + more, known)]
        of_game = target.system == 'windows' and is_of_game(source, saturn)
        key = hashlib.sha256(repr((target.saturn + [converter] if saturn else target.compiler, flags, headers, files, of_game)).encode()).hexdigest()[:24]
        path = 'build_pc/objects/%s-%s.o' % (os.path.basename(source), key)
        objects.append(path)
        if not os.path.exists(os.path.join(folder, path)):
            todo.append((source, flags, path, saturn, of_game))

    def one(job):
        source, flags, path, saturn, of_game = job
        if saturn:
            done = compile_for_saturn(target, folder, source, flags, path)
        else:
            done = target.run(flags + ['-c', source, '-o', path + '.new'], folder)
        if done.returncode == 0:
            if of_game:
                together(os.path.join(folder, path + '.new'))
            patiently(lambda: os.replace(os.path.join(folder, path + '.new'), os.path.join(folder, path)))
        return source, done

    if todo:
        say('Compiling %d files...' % len(todo))
        results = in_parallel(one, todo)
        bad = [(s, d.stdout) for s, d in results if d.returncode]
        if bad:
            lines = [x for _, text in bad for x in text.split('\n') if 'error' in x]
            raise Problem('It does not compile:\n    ' + '\n    '.join(lines[:12] or [bad[0][1][-1500:]]))
    return objects


# ---- What goes in the program ---------------------------------------------------------------------------------------

def make_disc(folder):
    """The files of the game, as the image of a CD: the engine reads them as on the Saturn"""
    disc = os.path.join(folder, 'build_pc', 'game.iso')
    files = 'cd'
    if not os.path.isdir(os.path.join(folder, files)):
        files = 'build_pc/no_files'
        os.makedirs(os.path.join(folder, files), exist_ok=True)
    better = os.path.join(folder, 'cd_pc')
    if os.path.isdir(better):           # (files for the PC only: in place of the ones of the same name, or more)
        both = os.path.join(folder, 'build_pc', 'disc')
        shutil.rmtree(both, ignore_errors=True)
        shutil.copytree(os.path.join(folder, files), both)
        shutil.copytree(better, both, dirs_exist_ok=True)
        files = 'build_pc/disc'
        print('Files of cd_pc: %d' % sum(len(names) for _, _, names in os.walk(better)))
    if os.name == 'nt':
        program = os.path.join(ROOT, 'Compiler', 'WINDOWS', 'Other Utilities', 'mkisofs.exe')
    else:
        program = shutil.which('genisoimage') or shutil.which('mkisofs') or shutil.which('xorrisofs')
        if not program:
            raise Problem('Install genisoimage first: it puts the files of the game together.')
    done = subprocess.run([program, '-quiet', '-full-iso9660-filenames', '-m', SATURN_PROGRAM, '-m', SATURN_PROGRAM.upper(), '-o', 'build_pc/game.iso', files], cwd=folder, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors='replace')
    if done.returncode or os.path.getsize(disc) < SECTOR:
        raise Problem('The files of the folder "cd" could not be put together:\n    ' + done.stdout.strip()[-800:])


def wave_samples(path):
    """Where the samples of a WAV are: (place, bytes). None: it is not the sound of a CD"""
    good = False
    with open(path, 'rb') as f:
        if f.read(12)[8:] != b'WAVE':
            return None
        while True:
            head = f.read(8)
            if len(head) < 8:
                return None
            size = struct.unpack('<I', head[4:])[0]
            if head[:4] == b'data':
                return (f.tell(), min(size, os.path.getsize(path) - f.tell())) if good else None
            chunk = f.read(size + (size & 1))
            if head[:4] == b'fmt ' and size >= 16:
                good = struct.unpack_from('<HHI', chunk) == CD_SOUND and struct.unpack_from('<H', chunk, 14)[0] == CD_BITS


def find_music(folder, values):
    """The CD audio tracks: the same files in the same order as JoEngineCueMaker, the track 2 first. [(file, place, bytes)]"""
    where, out = values.get('CD_AUDIO_DIR') or '.', []
    names = os.listdir(os.path.join(folder, where)) if os.path.isdir(os.path.join(folder, where)) else []
    for name in sorted(names, key=lambda n: (n.upper(), n)):
        low, path = name.lower(), os.path.join(folder, where, name)
        if low.endswith(('.wav', '.wave')):
            found = wave_samples(path)
        elif low.endswith('.bin') and not low.endswith('.ip.bin') and low != 'game.bin':
            found = (0, os.path.getsize(path))
        elif low.endswith('.mp3'):
            found = None
        else:
            continue
        if found is None:
            say('[!] %s is not the sound of a CD (WAV, 44100 Hz, 16 bits, stereo): the track %d is silent.' % (name, len(out) + 2))
        out.append((os.path.normpath(os.path.join(where, name)).replace(os.sep, '/'),) + (found or (0, 0)))
    return out


def carried(folder, system, values, pictures, fine):
    """What goes after the program, in its file: the disc image, the pictures, the fine textures, then the music. [(file, place, bytes)]"""
    cue = os.path.join(folder, 'build_pc', system, 'game.cue')
    if os.path.exists(cue):     # (of an export before: it would come first)
        os.remove(cue)
    tracks = find_music(folder, values)
    if tracks:
        say('Music: %d track%s of the CD' % (len(tracks), 's' if len(tracks) > 1 else ''))
    return [('build_pc/game.iso', 0, os.path.getsize(os.path.join(folder, 'build_pc', 'game.iso')))] + [(path, 0, width * height * 3) for path, width, height in pictures if path] + ([(FINE_FILE, 0, fine)] if fine else []) + tracks


def places_of(parts):
    """Where each of them starts, before the end of the file"""
    out, left = [], sum(size for _, _, size in parts)
    for _, _, size in parts:
        out.append('{%dLL, %d}' % (left, size))
        left -= size
    return out


NO_TITLE = 'JO ENGINE'      # the one of jo_engine_makefile, for a game without JO_GAME_TITLE


def title_of(values, folder):
    title = values.get('TITLE')
    return title if title and title != NO_TITLE else os.path.basename(os.path.abspath(folder))


def write_data(folder, title, name, chosen, kept, parts, pictures, fine, colors, slanted):
    """The title, the settings of the makefile, and where the disc image, the pictures and the music are, as a source"""
    disc, *others = places_of(parts)
    shown = ['{%s, %d, %d}' % (others.pop(0) if path else '{0, 0}', width, height) for path, width, height in pictures]
    fine = others.pop(0) if fine else '{0, 0}'
    tracks = others
    write(os.path.join(folder, 'build_pc', 'pc_data.c'),
          '/* Written by jo_pc.py */\nconst char pc_title[] = "%s", pc_program[] = "%s", pc_choices[] = "%s", pc_locked[] = "%s";\n'
          'typedef struct { long long from_end; unsigned int bytes; } pc_carried;\nconst pc_carried pc_disc = %s, pc_tracks[] = {%s};\nconst int pc_track_count = %d;\n'
          'typedef struct { pc_carried at; int width, height; } pc_carried_picture;\nconst pc_carried_picture pc_splash_picture = %s, pc_menu_picture = %s;\nconst pc_carried pc_fine_file = %s;\n'
          'typedef struct { unsigned int panel, accent, text, soft, ink; } pc_menu_palette;\nconst pc_menu_palette pc_menu_colors = {%s};\nconst _Bool pc_menu_slanted = %d;\n'
          % (title.replace('\\', '\\\\').replace('"', '\\"'), name, chosen, kept, disc, ', '.join(tracks) or '{0, 0}', len(tracks),
             *shown, fine, ', '.join('0xFF%02X%02X%02Xu' % tuple(round(x * 255) for x in c) for c in colors), slanted))


def one_of(name, value, allowed):
    if value not in allowed:
        raise Problem('JO_PC_%s = %s, in the makefile: it can be %s.' % (name, value, ' '.join(allowed)))
    return value


# ---- The pictures and the colors of the menu ------------------------------------------------------------------------

PICTURES_SHOWN = (('SPLASH_PICTURE', 960, 540), ('MENU_PICTURE', 1920, 1080))    # (the most dots that are kept of each one)
NO_PICTURE = 'none'


def menu_pictures(folder, values):
    """The one of the start, the one of the menu, as the program reads them: [(file or None, width, height)]"""
    out = []
    for name, most_width, most_height in PICTURES_SHOWN:
        given = values.get(name) or values.get('PICTURE') or NO_PICTURE
        if given == NO_PICTURE:
            out.append((None, 0, 0))
            continue
        from PIL import Image
        path = os.path.join(folder, given)
        try:
            image = Image.open(path)
            image.load()
        except FileNotFoundError:
            raise Problem('The picture %s (JO_PC_%s, in the makefile) does not exist.' % (given, name if values.get(name) else 'PICTURE'))
        except (OSError, SyntaxError, ValueError):
            raise Problem('%s is not a picture that can be read: png, jpg, tga, bmp...' % given)
        ground = Image.new('RGBA', image.size, (0, 0, 0, 255))
        image = Image.alpha_composite(ground, image.convert('RGBA')).convert('RGB')
        scale = min(1, max(most_width / image.width, most_height / image.height))
        image = image.resize((max(1, round(image.width * scale)), max(1, round(image.height * scale))), Image.LANCZOS)
        out.append(('build_pc/%s.rgb' % name.lower(), image.width, image.height))
        with open(os.path.join(folder, *out[-1][0].split('/')), 'wb') as f:
            f.write(image.tobytes())
    return out


# ---- The fine textures ----------------------------------------------------------------------------------------------

FINE_FOLDER, FINE_FILE = 'pc_textures', 'build_pc/fine.bin'
GAME_ONE = '.game.png'       # NAME.game.png: a texture of the game, all its texels. NAME.png: the one to show in its place
MOST_FINE = 1024            # dots of a side: the card keeps them all in one picture


def fine_textures(folder):
    """Those of the project, for pc_fine.c: how many, then for each the sizes, the texels of the game (15 bits), the fine ones (RGB). Gives the bytes"""
    names = sorted(glob.glob(os.path.join(glob.escape(folder), FINE_FOLDER, '*' + GAME_ONE)))
    out = []
    for name in names:
        from PIL import Image
        fine = name[:-len(GAME_ONE)] + '.png'
        if not os.path.exists(fine):
            raise Problem('%s: %s is missing beside it.' % (os.path.relpath(name, folder), os.path.basename(fine)))
        small, big = Image.open(name).convert('RGB'), Image.open(fine).convert('RGB')
        if big.width % small.width or big.height % small.height or max(big.size) > MOST_FINE:
            raise Problem('%s is %d x %d: each side has to be so many times the one of the texture of the game (%d x %d), and %d at most.' %
                          (os.path.relpath(fine, folder), *big.size, *small.size, MOST_FINE))
        dots = small.tobytes()
        texels = [dots[i] >> 3 | dots[i + 1] >> 3 << 5 | dots[i + 2] >> 3 << 10 for i in range(0, len(dots), 3)]
        out.append(struct.pack('<4i', *small.size, *big.size) + struct.pack('<%dH' % len(texels), *texels) + big.tobytes())
    if not out:
        return 0
    say('Fine textures: %d' % len(out))
    data = struct.pack('<i', len(out)) + b''.join(out)
    with open(os.path.join(folder, *FINE_FILE.split('/')), 'wb') as f:
        f.write(data)
    return len(data)


USUAL_COLORS = (0.071, 0.086, 0.122), (0.141, 0.408, 0.878)       # of the menu, the same for all the games: panel, accent
LEAST_CONTRAST = 4.5        # under it, a text is hard to read
WHITE, BLACK = (1.0, 1.0, 1.0), (0.04, 0.05, 0.08)


def light_of(color):
    return sum(k * (x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4) for k, x in zip((0.2126, 0.7152, 0.0722), color))


def contrast(a, b):
    low, high = sorted((light_of(a), light_of(b)))
    return (high + 0.05) / (low + 0.05)


def menu_colors(values):
    """Panel, accent, text, soft text, text on the accent: those of the makefile, else the usual ones"""
    def given(name):
        text = values.get(name) or ''
        if text and not re.fullmatch(r'#?[0-9a-fA-F]{6}', text):
            raise Problem('JO_PC_%s = %s, in the makefile: it is 6 figures, red, green, blue, as ff9a1f.' % (name, text))
        return tuple(int(text[-6:][i:i + 2], 16) / 255 for i in (0, 2, 4)) if text else None

    panel, accent, text = given('MENU_COLOR'), given('MENU_ACCENT'), given('MENU_TEXT')
    panel, accent = panel or USUAL_COLORS[0], accent or USUAL_COLORS[1]
    text = text or max(WHITE, BLACK, key=lambda c: contrast(c, panel))
    ink = max(panel, text, BLACK, WHITE, key=lambda c: (contrast(c, accent) >= LEAST_CONTRAST and c in (panel, text), contrast(c, accent)))
    soft = tuple(0.74 * t + 0.26 * p for t, p in zip(text, panel))
    for name, one, other in (('MENU_TEXT', text, panel), ('MENU_ACCENT', accent, panel)):
        if contrast(one, other) < (LEAST_CONTRAST if name == 'MENU_TEXT' else 2):
            say('The colors of the menu: JO_PC_%s is hard to see on JO_PC_MENU_COLOR' % name)
    return panel, accent, text, soft, ink


ICONS = ('icon.png', 'icon.ico')


def icon_image(folder, values):
    from PIL import Image
    path = values.get('ICON') and os.path.join(folder, values['ICON'])
    if path and not os.path.exists(path):
        raise Problem('The icon %s (JO_PC_ICON, in the makefile) does not exist.' % values['ICON'])
    for name in ICONS:
        if not path and os.path.exists(os.path.join(folder, name)):
            path = os.path.join(folder, name)
    image = Image.open(path or LOGO).convert('RGBA')
    image = image.crop(image.getbbox())
    side = max(image.size)
    square = Image.new('RGBA', (side, side))
    square.paste(image, ((side - image.width) // 2, (side - image.height) // 2))
    return square, Image


def resource(kind, number, data):
    """An entry of a .res file"""
    head = struct.pack('<HHHHIHHII', 0xFFFF, kind, 0xFFFF, number, 0, 0x1030, 0, 0, 0)
    out = struct.pack('<II', len(data), 8 + len(head)) + head + data
    return out + bytes(-len(out) % 4)


def version_block(name, kind, value, children=b''):
    """A part of the version of a program: its size, its value, its name, its parts"""
    count = len(value) // 2 if kind else len(value)
    out = struct.pack('<HHH', 0, count, kind) + (name + '\0').encode('utf-16le')
    out += bytes(-len(out) % 4) + value
    if children:
        out += bytes(-len(out) % 4) + children
    return struct.pack('<H', len(out)) + out[2:]


def version_of(values, folder, name):
    """What Windows shows in the properties of the program: the title and the version of the game"""
    numbers = ([int(x) for x in re.findall(r'\d+', values.get('VERSION', ''))] + [0] * 4)[:4]
    if not any(numbers):
        numbers[0] = 1
    text, title = '.'.join(map(str, numbers)), title_of(values, folder)
    strings = b''
    for key, value in (('FileDescription', title), ('ProductName', title), ('FileVersion', text), ('ProductVersion', text), ('InternalName', name),
                       ('OriginalFilename', name + '.exe'), ('Comments', 'Made with the Jo Engine')):
        strings += bytes(-len(strings) % 4) + version_block(key, 1, (value + '\0').encode('utf-16le'))
    table = version_block('%04X%04X' % (LANGUAGE, UNICODE_PAGE), 1, b'', strings)
    parts = version_block('StringFileInfo', 1, b'', table)
    parts += bytes(-len(parts) % 4) + version_block('VarFileInfo', 1, b'', version_block('Translation', 0, struct.pack('<HH', LANGUAGE, UNICODE_PAGE)))
    high, low = numbers[0] << 16 | numbers[1], numbers[2] << 16 | numbers[3]
    fixed = struct.pack('<13I', VERSION_SIGNATURE, 0x10000, high, low, high, low, 0x3F, 0, VERSION_WINDOWS, VERSION_PROGRAM, 0, 0, 0)
    return version_block('VS_VERSION_INFO', 0, fixed, parts)


def write_resources(folder, values, name):
    """The icon, the version, and what the program asks of Windows (nothing: no rights)"""
    image, Image = icon_image(folder, values)
    out, group = resource(0, 0, b''), struct.pack('<HHH', 0, 1, len(ICON_SIZES))
    for number, size in enumerate(ICON_SIZES, 1):
        small = image.resize((size, size), Image.LANCZOS)
        if size == ICON_SIZES[0]:
            data = io.BytesIO()
            small.save(data, 'PNG')
            data = data.getvalue()
        else:   # (32 bits from the bottom, then the mask: 1 bit a pixel, lines of 4 bytes)
            pixels = small.transpose(Image.FLIP_TOP_BOTTOM).tobytes('raw', 'BGRA')
            data = struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0) + pixels + bytes((size + 31) // 32 * 4 * size)
        out += resource(RT_ICON, number, data)
        group += struct.pack('<BBBBHHIH', size % 256, size % 256, 0, 0, 1, 32, len(data), number)
    out += resource(RT_GROUP_ICON, 1, group) + resource(RT_VERSION, 1, version_of(values, folder, name)) + resource(RT_MANIFEST, 1, MANIFEST.encode())
    with open(os.path.join(folder, 'build_pc', 'program.res'), 'wb') as f:
        f.write(out)


def patiently(action):
    """An antivirus holds a new program for a moment: try again for a while"""
    for wait in WAITS:
        try:
            return action()
        except PermissionError:
            time.sleep(wait)
    return action()


def keep_low(data):
    """The stack and the memory of a Windows program under 4 GB, as its addresses"""
    data = bytearray(data)
    at = struct.unpack_from('<I', data, PE_HEADER_AT)[0] + PE_CHARACTERISTICS_AT
    struct.pack_into('<H', data, at, struct.unpack_from('<H', data, at)[0] & ~(PE_HIGH_ENTROPY_VA | PE_DYNAMIC_BASE))
    return data


def size_in_memory(program):
    """Of a program for Windows (SizeOfImage, in its headers)"""
    with open(program, 'rb') as file:
        head = file.read(4096)
    at = int.from_bytes(head[60:64], 'little')
    return int.from_bytes(head[at + 80:at + 84], 'little')


COPIED_AT_ONCE = 1 << 20
MOST_FILE = (1 << 32) - 1       # bytes: Windows starts no bigger program


def add_parts(program, folder, parts):
    for path, place, size in parts:
        with open(os.path.join(folder, path), 'rb') as f:
            f.seek(place)
            while size > 0:
                some = f.read(min(size, COPIED_AT_ONCE))
                if not some:
                    raise Problem('%s has changed during the export.' % path)
                program.write(some)
                size -= len(some)


def finish_program(made, path, system, folder, parts):
    """The program made by the compiler, put right, under its name, with its disc and its music. (Not changed in place: Windows can refuse it)"""
    def take():
        with open(made, 'rb') as f:
            return f.read()

    def put():
        with open(path, 'wb') as f:
            f.write(data)
            add_parts(f, folder, parts)

    try:
        data = patiently(take)
        if system == 'windows' and len(data) + sum(size for _, _, size in parts) > MOST_FILE:
            raise Problem('The game has more than 4 GB of files and music, over 5 CDs: Windows can not start such a program.')
        if system == 'windows':
            data = keep_low(data)
        patiently(put)
    except FileNotFoundError:
        raise Problem(TAKEN_AWAY % made)
    except PermissionError:
        raise Problem('Windows does not let the program be written:\n    %s\nIs the game still running? Close it. Else an antivirus holds it: try again.' % path)
    if os.name != 'nt':
        os.chmod(path, 0o755)
    try:
        os.remove(made)
    except OSError:
        pass


# ---- The export -----------------------------------------------------------------------------------------------------

def clean(target, folder, used):
    """Only what the next exports can use stays: a change of the engine compiles all its files again"""
    objects = os.path.join(folder, 'build_pc', 'objects')
    now = time.time()
    for path in used:
        for kept in glob.glob(os.path.join(glob.escape(folder), path) + '*'):       # (and what compile_for_saturn() noted beside it)
            os.utime(kept)
    for name in os.listdir(objects):
        path = os.path.join(objects, name)
        if now - os.path.getmtime(path) > OBJECTS_KEPT:
            try:
                os.remove(path)
            except OSError:     # (held by an antivirus: at the next export)
                pass
    old = os.path.join(TOOLS, 'cache')      # (of zig, before: never emptied)
    if os.path.isdir(old):
        say('Deleting the old files of the compiler (Compiler/.pc/cache), once...')
        shutil.rmtree(old, ignore_errors=True)
    shutil.rmtree(target.kept_by_zig, ignore_errors=True)


def export(project, system=None, options=()):
    """Compile a game for a PC. Returns the program"""
    folder = os.path.abspath(project)
    if os.path.isfile(folder):
        folder = os.path.dirname(folder)
    if not os.path.exists(os.path.join(folder, 'makefile')):
        raise Problem('There is no makefile in %s' % folder)
    system = system or ('windows' if os.name == 'nt' else 'linux')
    if system not in ('windows', 'linux'):
        raise Problem('A system is windows or linux, not %s.' % system)
    values = read_project(folder)
    if values.get('MODULE_SRCS'):
        raise Problem('This game loads code from the CD: it can not be exported yet.')
    name = program_name(folder, values)
    say('Export of "%s" for %s' % (name, system.capitalize()))
    sources, pristine = [], os.path.normpath(os.path.join(folder, values['ENGINE']))
    engine = os.path.join(folder, 'build_pc', 'engine')
    copy_engine(engine)
    for source in values['SRCS'].split():
        path = os.path.normpath(os.path.join(folder, source))
        if os.path.dirname(path) == pristine:
            sources.append(('build_pc/engine/' + os.path.basename(path), []))
        else:
            sources.append((source, []))
    target = Target(system, folder)
    make_disc(folder)
    pictures = menu_pictures(folder, values)
    fine = fine_textures(folder)
    parts = carried(folder, system, values, pictures, fine)
    write_data(folder, title_of(values, folder), name, choices(values, folder), locked(values), parts, pictures, fine, menu_colors(values),
               one_of('MENU_SLANTED', values.get('MENU_SLANTED') or '1', YES_NO) == '1')
    rename = ['-Dmain=pc_game_main']
    sources = [(s, rename if s.endswith('engine/core.c') else m, True) for s, m in sources]
    fast = ['-O3', '-fbuiltin']     # (the drawing of each pixel)
    for pattern in ['pc/*.c'] + target.own:
        for path in sorted(glob.glob(os.path.join(glob.escape(ENGINE), *pattern.split('/')))):
            sources.append(('build_pc/engine/' + os.path.relpath(path, ENGINE).replace(os.sep, '/'), fast, os.path.basename(path) in SATURN_SIDE))
    first, last = write_marks(folder)
    sources.append(('build_pc/pc_data.c', [], False))
    seen = {}
    sources = [seen.setdefault(job[0], job) for job in sources if job[0] not in seen]
    of_game = [job for job in sources if is_of_game(job[0], job[2])]
    sources = [(first, [], False)] + of_game + [(last, [], False)] + [job for job in sources if job not in of_game]
    headers = hashlib.sha256()
    for path in sorted(glob.glob(os.path.join(glob.escape(engine), '**', '*.h'), recursive=True)):
        with open(path, 'rb') as f:
            headers.update(f.read())
    flags = [x for x in game_options(values['OPTIONS']) if not (x.startswith('-I') and for_saturn(os.path.normpath(os.path.join(folder, x[2:])), pristine))]
    flags += ['-D' + x for x in option_list(values.get('DEFINES') or '')]
    objects = compile_all(target, folder, sources, flags + list(options), 'build_pc/engine', headers.hexdigest())
    own = [path for path, job in zip(objects, sources) if not job[0].startswith('build_pc/')]
    write(os.path.join(folder, 'build_pc', 'pc_reads.c'), '/* Written by jo_pc.py */\nconst _Bool pc_reads_frame = %d;\nconst char pc_build[] = "%s";\n'
          % (reads_frame(folder, own), hashlib.sha256(repr((ZIG, target.link, objects, digest_of_files(folder))).encode()).hexdigest()[:BUILD_LENGTH]))
    objects += compile_all(target, folder, [('build_pc/pc_reads.c', [], False)], [], 'build_pc/engine', '')
    if system == 'windows':
        write_resources(folder, values, name)
        objects.append('build_pc/program.res')
    os.makedirs(os.path.join(folder, 'build_pc', system), exist_ok=True)
    program = 'build_pc/%s/%s%s' % (system, name, target.extension)
    made = os.path.join(folder, 'build_pc', 'program.new')
    libraries = target.libraries + (['-lc++' if system == 'windows' else '-lstdc++'] if any(job[0].endswith('.cpp') for job in sources) else [])
    done = target.run(target.link + objects + ['-o', 'build_pc/program.new'] + libraries, folder)
    path = os.path.join(folder, *program.split('/'))
    if done.returncode or not os.path.exists(made):
        raise Problem('The program can not be put together:\n    ' + '\n    '.join([x for x in done.stdout.split('\n') if x][:12]))
    if system == 'windows' and size_in_memory(made) - (MEMORIES_END - PROGRAM_START) > FIRST_MEMORY - PROGRAM_START:
        raise Problem('The program is too big: its variables go over the memories of the Saturn')
    finish_program(made, path, system, folder, parts)
    clean(target, folder, objects)
    if system == 'windows':
        time.sleep(ANTIVIRUS_WAIT)
        if not os.path.exists(path):
            raise Problem(TAKEN_AWAY % path)
    say('It is ready: %s (%.1f MB)' % (path, os.path.getsize(path) / 1e6))
    return path


# ---- The test of the engine -----------------------------------------------------------------------------------------

SAMPLES = os.path.join(ROOT, 'Samples')
TESTED = ('3D water', 'anti-gravity racing', 'first person shooter', 'fighters', 'software rendering', 'sonic', 'transparency', 'video')
PRESSED = ('150:START:5', '250:A:5', '300:UP:60', '360:RIGHT:60')
PICTURES = (100, 300, 460)          # the VBLANKs looked at
TEST_TIME = 180                     # seconds for a sample, at most


def is_plain(picture):
    """A picture of one color: nothing is drawn"""
    with open(picture, 'rb') as f:
        dots = f.read()[54:]
    return dots == dots[:4] * (len(dots) // 4)


def test_sample(folder, before):
    """Compiled, run without a window as on the Saturn (the same pictures at each run), looked at. Returns what is wrong"""
    name = os.path.basename(folder)
    kept = os.path.join(TOOLS, 'test')
    os.makedirs(kept, exist_ok=True)
    try:
        program = export(folder)
    except Problem as e:
        return ['%s: %s' % (name, e)]
    pictures = {v: os.path.join(kept, '%s.%d.bmp' % (name, v)) for v in PICTURES}
    command = [program, '--hidden', '--as-saturn', '--frames', str(max(PICTURES) + 1)]
    for press in PRESSED:
        command += ['--press', press]
    for vblank, path in pictures.items():
        if os.path.exists(path):
            os.remove(path)
        command += ['--shot', '%d:%s' % (vblank, path)]
    try:
        done = subprocess.run(command, cwd=folder, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=TEST_TIME)
    except subprocess.TimeoutExpired:
        return ['%s: it does not end' % name]
    said = [x for x in done.stdout.decode('utf-8', 'replace').split('\n') if 'CRASH' in x or 'STUCK' in x]
    if done.returncode or said:
        return ['%s: %s' % (name, ' '.join(said) or 'it ends with the code %d' % done.returncode)]
    wrong = ['%s: no picture at the VBLANK %d' % (name, v) for v, path in pictures.items() if not os.path.exists(path)]
    if not wrong and all(is_plain(path) for path in pictures.values()):
        wrong.append('%s: nothing is drawn' % name)
    for vblank, path in pictures.items():
        reference = path[:-4] + '.before.bmp'
        if before and not wrong:
            shutil.copyfile(path, reference)
        elif not wrong and os.path.exists(reference) and open(path, 'rb').read() != open(reference, 'rb').read():
            wrong.append('%s: the picture has changed at the VBLANK %d: %s, before: %s' % (name, vblank, path, os.path.basename(reference)))
    return wrong


def test(names):
    before = '--before' in names
    names = [x for x in names if x != '--before'] or TESTED
    wrong = []
    folders = [os.path.join(SAMPLES, x if x.startswith('demo - ') else 'demo - ' + x) for x in names]
    if list(names) == ['all']:
        folders = [os.path.dirname(x) for x in sorted(glob.glob(os.path.join(glob.escape(SAMPLES), '*', 'makefile')))]
    for folder in folders:
        wrong += test_sample(folder, before)
    say()
    say('\n'.join(['[!] %d to look at:' % len(wrong)] + ['    ' + x for x in wrong]) if wrong else 'The PC version works: %d samples.' % len(folders))
    return 1 if wrong else 0


def main(argv):
    try:
        options = [a for a in argv if a.startswith('-D')]
        argv = [a for a in argv if not a.startswith('-D')]
        system = None
        if '--system' in argv:
            i = argv.index('--system')
            system = (argv[i + 1:] + [''])[0]
            argv = argv[:i] + argv[i + 2:]
        if not argv or argv[0] in ('-h', '--help'):
            say(__doc__)
        elif argv[0] == '--test':
            return test(argv[1:])
        else:
            export(argv[0], system, options)
        return 0
    except Problem as e:
        say()
        say('[!] %s' % e)
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
