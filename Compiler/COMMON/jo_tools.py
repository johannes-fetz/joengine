#!/usr/bin/env python3
"""Jo Tools: the tools of the Jo Engine for everybody, without a command line to learn.

Windows: drop files on "Jo Tools.bat", or double-click it for the menu. Linux and macOS: ./jo_tools.sh [files]

    jo_tools.py                     the menu
    jo_tools.py FILE...             convert files: what they are is found by itself
    jo_tools.py check FOLDER        check a project: what is missing, what will not work, and how to fix it
    jo_tools.py new NAME            a new project
    jo_tools.py pc MAKEFILE         export a project to PC (or drop its makefile here)
    jo_tools.py example KIND        an example to play with (see KINDS)
    jo_tools.py test                try all the tools on small files (is everything installed?)

--yes: no question, the first answer of each one. --out FOLDER: write there instead of asking.
"""
import glob
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import traceback
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
PROJECTS = os.path.join(ROOT, 'Projects')
SAMPLES = os.path.join(ROOT, 'Samples')
API_INDEX = os.path.join(ROOT, 'Documentation', 'api_index.md')
TEMPLATE = os.path.join(SAMPLES, 'demo - minimal')
sys.path.insert(0, HERE)

IMAGES = ('.png', '.tga', '.bmp', '.gif', '.jpg', '.jpeg')
MODELS = ('.obj', '.glb', '.gltf')
SONGS = ('.xm', '.mod')
SOUNDS = ('.mp3', '.ogg', '.flac', '.m4a', '.aac', '.aif', '.aiff', '.wma')
SOURCES = ('.c', '.cpp', '.h')
# The files of a CD: 8 characters, a point, 3 characters
NAME_CHARACTERS, EXTENSION_CHARACTERS = 8, 3
SPRITE_WIDTH_MOST, SPRITE_WIDTH_STEP, SPRITE_HEIGHT_MOST = 504, 8, 255
SCREEN = (320, 240)
# A model is written with this radius: the camera of its example sees it whole
MODEL_RADIUS = 64
# The file of a model is read whole in the memory of the game
MODEL_BYTES_MOST = 350 * 1024
# Each texture of a model is a sprite: how many are left for the game
SPRITES_FREE = 150
# In a project: the scales of its models
SCALES = 'models.txt'
# A sound longer than this (samples) is a music, read from the CD while it plays
SOUND_SAMPLES_MOST = 65535
SOUND_RATE_MOST = 44100
WAV_PCM, WAV_FLOAT, WAV_IMA, WAV_EXTENSIBLE = 1, 3, 0x11, 0xFFFE
SOLID_ALPHA = 128
MAZE_SIZES = (4, 8, 16)
# The color of the strongest light of the floor (LIT of jo_maze.py)
LAMP_COLOR = (1.06, .92, .72)
# The first one found runs the game: the ones the user installed, then the ones of the engine that need no BIOS
EMULATORS = (('mednafen/mednafen.exe', 'run_with_mednafen.bat'), ('Ymir/ymir-sdl3.exe', 'run_with_ymir.bat'), ('yabause/yabause.exe', 'run_with_yabause.bat'),
             ('YabaSanshiro/yabasanshiro.exe', 'run_with_yabaSanshiro.bat'), ('kronos/kronos.exe', 'run_with_kronos.bat'))
CD_FILES = {'ABS.TXT': 'ABS.TXT\n', 'BIB.TXT': 'BIB.TXT\n', 'CPY.TXT': 'CPY\n'}
# Their functions do nothing when they are off
SILENT_MODULES = ('JO_COMPILE_WITH_PROFILER_MODULE',)
SCRIPT_PATTERNS = ('*.bat', '*.sh', '*.ps1')

ASK = True


class Problem(Exception):
    """Something the user can fix: the message says how"""


# ---- The conversation -----------------------------------------------------------------------------------------------

def say(text=''):
    try:
        print(text, flush=True)
    except UnicodeEncodeError:
        print(text.encode('ascii', 'replace').decode(), flush=True)


def ask(question, answers):
    """The number of the answer chosen. The first one is the default"""
    say()
    say(question)
    for i, answer in enumerate(answers):
        say('  %d. %s%s' % (i + 1, answer, '   (just press Enter)' if i == 0 else ''))
    while ASK:
        try:
            text = input('> ').strip()
        except EOFError:
            break
        if not text:
            break
        if text.isdigit() and 1 <= int(text) <= len(answers):
            return int(text) - 1
        say('Type a number from 1 to %d.' % len(answers))
    return 0


def ask_text(question, default):
    say()
    say('%s   (just press Enter: %s)' % (question, default))
    if not ASK:
        return default
    try:
        return input('> ').strip().strip('"') or default
    except EOFError:
        return default


# ---- Names, folders -------------------------------------------------------------------------------------------------

def cd_name(path, extension):
    """A name for the CD: 8 characters, upper case"""
    name = re.sub('[^A-Z0-9_]', '', os.path.splitext(os.path.basename(path))[0].upper().replace(' ', '_').replace('-', '_'))
    return (name[:NAME_CHARACTERS] or 'FILE') + '.' + extension


def project_of(path):
    """The folder of the project that holds a path (a makefile and a folder cd), or None"""
    folder = os.path.abspath(path if os.path.isdir(path) else os.path.dirname(path))
    while True:
        if os.path.isfile(os.path.join(folder, 'makefile')) and os.path.isdir(os.path.join(folder, 'cd')):
            return folder
        parent = os.path.dirname(folder)
        if parent == folder:
            return None
        folder = parent


def free_folder(name):
    """A folder of Projects that does not exist yet"""
    path, k = os.path.join(PROJECTS, name), 2
    while os.path.exists(path):
        path, k = os.path.join(PROJECTS, '%s %d' % (name, k)), k + 1
    return path


def write_text(path, text):
    with open(path, 'w', encoding='utf-8', newline='\r\n' if os.name == 'nt' else '\n') as f:
        f.write(text)


def read_text(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


# ---- What a conversion gives ----------------------------------------------------------------------------------------

class Result:
    """files: {name on the CD: bytes}. code: the example (main.c). modules: the lines of the makefile. use: the lines to
    copy in a game. notes: what the user should know"""

    def __init__(self, title, files, code, modules=(), use='', notes=(), scales=None):
        self.title, self.files, self.code, self.modules, self.use, self.notes = title, files, code, list(modules), use, list(notes)
        self.scales = scales or {}


def run_tool(function, *arguments, passed=()):
    """Run a converter of the engine: its messages (a Problem when it refuses the file)"""
    text = io.StringIO()
    try:
        with redirect_stdout(text), redirect_stderr(text):
            code = function(*arguments)
    except SystemExit as e:
        code = e.code
    except (Problem, *passed):
        raise
    except Exception as e:
        raise Problem('%s\n%s: %s' % (text.getvalue().strip(), type(e).__name__, e))
    if code:
        raise Problem((text.getvalue() + ('' if isinstance(code, int) else str(code))).strip())
    return text.getvalue()


def converted(extension, function):
    """The bytes of the file a converter writes: function(path)"""
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, 'OUT.' + extension)
        text = function(path)
        with open(path, 'rb') as f:
            return f.read(), text


def notes_of(text, most=4):
    """The warnings of a converter, not too many of them"""
    lines = [l.strip() for l in text.split('\n') if 'warning' in l.lower()]
    return lines[:most] + (['... and %d more like these' % (len(lines) - most)] if len(lines) > most else [])


HEADER = '''#include <jo/jo.h>

/*
** %s
** Made by Jo Tools. It is yours: change it, break it, try again!
*/

'''

CODE_MODEL = '''static jo_camera        camera;
static jo_3d_model      *model;
static int              turn = 0;
static int              tilt = 15;

static void             draw(void)
{
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        turn -= 3;
    else if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        turn += 3;
    else
        ++turn;
    if (jo_is_pad1_key_pressed(JO_KEY_UP) && tilt < 80)
        ++tilt;
    if (jo_is_pad1_key_pressed(JO_KEY_DOWN) && tilt > -80)
        --tilt;
    jo_3d_camera_look_at(&camera);
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_x(tilt);
        jo_3d_rotate_matrix_y(turn);
        jo_3d_translate_matrix_fixed(-model->center.x, -model->center.y, -model->center.z);
        jo_3d_model_draw(model);
    }
    jo_3d_pop_matrix();
    jo_printf(1, 1, "%(file)s: %%d POLYGONS  FPS %%d ", model->mesh->data.polygon_count, jo_core_get_fps());
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_RGB(60, 90, 140));
    model = jo_3d_load_model("%(file)s");
    if (model == JO_NULL)
        return;
    jo_3d_camera_init(&camera);
    jo_3d_camera_set_viewpoint(&camera, 0, 0, -2 * jo_fixed2int(model->radius));
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_MAP = '''#define SPEED           (3)

static jo_tilemap       map;
static jo_tilemap_layer views[%(layers)d];
static int              x = 0;
static int              y = 0;

static void             draw(void)
{
    int                 i;

    x += SPEED * (jo_is_pad1_key_pressed(JO_KEY_RIGHT) - jo_is_pad1_key_pressed(JO_KEY_LEFT));
    y += SPEED * (jo_is_pad1_key_pressed(JO_KEY_DOWN) - jo_is_pad1_key_pressed(JO_KEY_UP));
    x = JO_CLAMP(x, 0, JO_MAX(map.width * map.tile_size - JO_TV_WIDTH, 0));
    y = JO_CLAMP(y, 0, JO_MAX(map.height * map.tile_size - JO_TV_HEIGHT, 0));
    for (i = 0; i < JO_COUNT_OF(views); ++i)
        jo_tilemap_move_layer(&views[i], x, y);
}

void                    jo_main(void)
{
    // From the back to the front
    static const jo_scroll_screen screens[] = {JO_NBG1_SCREEN, JO_NBG2_SCREEN, JO_NBG3_SCREEN};
    int                 i;

    jo_core_init(JO_COLOR_Black);
    if (!jo_tilemap_load("%(file)s", &map))
        return;
    for (i = 0; i < JO_COUNT_OF(views); ++i)
        jo_tilemap_show_layer(&map, i, screens[i], false, &views[i]);
    jo_core_set_screens_order(JO_NBG0_SCREEN, JO_SPRITE_SCREEN, JO_NBG3_SCREEN, JO_NBG2_SCREEN, JO_NBG1_SCREEN);
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_SONG = '''static jo_song          song;

static void             draw(void)
{
    if (jo_is_pad1_key_down(JO_KEY_START))
    {
        if (jo_audio_is_song_playing())
            jo_audio_stop_song();
        else
            jo_audio_play_song(&song, true);
    }
    jo_printf(1, 1, "%(file)s");
    jo_printf(1, 3, "START: PLAY, STOP");
    jo_printf(1, 5, "PLACE %%d LINE %%d  ", jo_audio_get_song_order(), jo_audio_get_song_row());
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_DarkBlue);
    if (jo_audio_load_song("%(file)s", &song))
        jo_audio_play_song(&song, true);
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_SOUND = '''static jo_sound         sound;

static void             draw(void)
{
    jo_printf(1, 1, "%(file)s");
    jo_printf(1, 3, "A: PLAY THE SOUND");
    if (jo_is_pad1_key_down(JO_KEY_A))
        jo_audio_play_sound(&sound);
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_DarkBlue);
    if (!jo_audio_load_wav("%(file)s", &sound))
        return;
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_MUSIC = '''static void             draw(void)
{
    jo_printf(1, 1, "%(file)s");
    jo_printf(1, 3, "START: PLAY, STOP");
    if (!jo_is_pad1_key_down(JO_KEY_START))
        return;
    if (jo_audio_is_music_playing())
        jo_audio_stop_music();
    else
        jo_audio_play_music("%(file)s", true);
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_DarkBlue);
    jo_audio_play_music("%(file)s", true);
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_SPRITE = '''#define SPEED           (2)
#define DEPTH           (500)

static int              sprite;
static int              x = 0;
static int              y = 0;

static void             draw(void)
{
    x += SPEED * (jo_is_pad1_key_pressed(JO_KEY_RIGHT) - jo_is_pad1_key_pressed(JO_KEY_LEFT));
    y += SPEED * (jo_is_pad1_key_pressed(JO_KEY_DOWN) - jo_is_pad1_key_pressed(JO_KEY_UP));
    // (0, 0) is the center of the screen
    jo_sprite_draw3D(sprite, x, y, DEPTH);
    jo_printf(1, 1, "%(file)s: MOVE IT WITH THE PAD");
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_RGB(60, 90, 140));
    sprite = %(load)s;
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_BACKGROUND = '''static void             draw(void)
{
    jo_printf(1, 1, "%(file)s");
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_set_background_tga(JO_ROOT_DIR, "%(file)s", JO_COLOR_Transparent);
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_SOFT = '''#define SPEED           (2)
#define DEPTH           (500)

static jo_palette       palette;
static int              sprite;
static int              x = 0;
static int              y = 0;

static void             draw(void)
{
    x += SPEED * (jo_is_pad1_key_pressed(JO_KEY_RIGHT) - jo_is_pad1_key_pressed(JO_KEY_LEFT));
    y += SPEED * (jo_is_pad1_key_pressed(JO_KEY_DOWN) - jo_is_pad1_key_pressed(JO_KEY_UP));
    jo_sprite_draw3D(sprite, x, y, DEPTH);
}

void                    jo_main(void)
{
    // (bands of colors behind it: its transparency is seen)
    static jo_color     lines[JO_TV_HEIGHT];
    int                 i;

    jo_core_init(JO_COLOR_Black);
    for (i = 0; i < JO_TV_HEIGHT; ++i)
        lines[i] = (i / 16) & 1 ? JO_COLOR_RGB(40, 80, 160) : JO_COLOR_RGB(180, 120, 40);
    jo_set_background_line_colors(lines);
    sprite = jo_sprite_load_soft("%(file)s", &palette);
    if (sprite < 0)
        return;
    jo_sprite_enable_soft();
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_RELIEF = '''#define CUBE_SIZE       (48)
#define CUBE_FACES      (6)

static jo_camera        camera;
static jo_vertice       vertices[] = JO_3D_CUBE_VERTICES(CUBE_SIZE);
static jo_3d_mesh       *cube;
static jo_bump_material material;
static jo_bump_mesh     bump;
static jo_angle         light = 0;
static int              turn = 0;

static void             draw(void)
{
    jo_fixed            sine;
    jo_fixed            cosine;
    jo_vector_fixed     direction;

    // The light turns around the cube
    light += JO_DEG_TO_ANGLE(2);
    jo_sincos_angle(light, &sine, &cosine);
    direction.x = sine;
    direction.y = -cosine / 2;
    direction.z = -JO_FIXED_1;
    jo_vector_fixed_normalize(&direction, &direction);
    jo_3d_light_fixed(direction.x, direction.y, direction.z);
    if (jo_is_pad1_key_pressed(JO_KEY_LEFT))
        --turn;
    if (jo_is_pad1_key_pressed(JO_KEY_RIGHT))
        ++turn;
    jo_3d_camera_look_at(&camera);
    jo_3d_push_matrix();
    {
        jo_3d_rotate_matrix_x(20);
        jo_3d_rotate_matrix_y(30 + turn);
        jo_bump_mesh_light(&bump);
        jo_3d_mesh_draw(cube);
    }
    jo_3d_pop_matrix();
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_RGB(12, 14, 22));
    jo_3d_camera_init(&camera);
    jo_3d_turn_quads_inside_out(vertices, CUBE_FACES);
    cube = jo_3d_create_mesh_from_vertices(CUBE_FACES, vertices);
    if (cube == JO_NULL || !jo_bump_load(&material, JO_ROOT_DIR, "%(file)s") || !jo_bump_mesh_create(&bump, cube, &material))
        return;
    jo_core_add_callback(draw);
    jo_core_run();
}
'''

CODE_MAZE = '''#define EYE_HEIGHT      (64)
#define FOCAL           (190)

static jo_vdp2_maze     *maze;
/** The player: its size, its speeds */
static jo_grid_walker   player = {.size = 30, .speed = JO_FLOAT_TO_FIXED(1.6f), .turn_speed = 260, .run = 2};

static void             draw(void)
{
    // Pad: walk, turn. L, R: walk sideways. A: faster. Start: it walks by itself again
    jo_grid_move_with_pad(&maze->grid, &player);
    jo_vdp2_maze_draw(maze, player.x, player.z, player.yaw);
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    if ((maze = jo_vdp2_load_maze("%(file)s", EYE_HEIGHT, FOCAL)) == JO_NULL)
        return;
    // The cell where the player starts: column, line
    jo_grid_start(&maze->grid, &player, %(x)d, %(z)d);
    // The color of the lamps
    jo_vdp2_set_depth_light(150, 112, 64);
    jo_core_set_screens_order(JO_SPRITE_SCREEN, JO_RBG0_SCREEN, JO_NBG0_SCREEN);
    jo_core_add_callback(draw);
    jo_core_run();
}
'''


CODE_RAYS = '''#define TEXT_LEFT       (8)
#define TEXT_TOP        (8)
#define TEXT_LINE       (10)

static jo_ray_tracing_view  view;
static jo_font          *text;

static void             draw(void)
{
    int                 current;

    // First: a scene that moves is written during the VBLANK
    jo_ray_tracing_draw(&view);
    jo_ray_tracing_move_with_pad(&view);
    if (jo_is_pad1_key_down(JO_KEY_A))
        jo_ray_tracing_show(jo_ray_tracing_get_current() + 1);
    current = jo_ray_tracing_get_current();
    jo_font_printf(text, TEXT_LEFT, TEXT_TOP, 1.0f, "%%s %%d/%%d %%s", jo_ray_tracing_get_name(current), current + 1, jo_ray_tracing_get_count(),
                   jo_ray_tracing_is_ready() ? "" : "LOADING...");
    jo_font_printf(text, TEXT_LEFT, TEXT_TOP + TEXT_LINE, 1.0f, "PAD: MOVE  A: NEXT  START: AUTO");
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    text = jo_font_create_printf(JO_COLOR_DarkBlue);
    if (!jo_ray_tracing_load("%(file)s"))
        return;
    jo_core_add_callback(draw);
    jo_core_run();
}
'''


# ---- The converters -------------------------------------------------------------------------------------------------

def convert_model(paths):
    import jo_gltf
    import jo_model
    import jo_prepare
    path = paths[0]

    notes, sprites, animated = [], [0], False
    kept = tempfile.TemporaryDirectory()

    def prepared(obj, keep_shape=False):
        """The OBJ file to convert: this one if it is ready for the Saturn, or a model made from it"""
        try:
            out, sprites[0], found = jo_prepare.prepare(obj, kept.name, keep_shape=keep_shape)
        except jo_prepare.TooDetailed:
            raise
        except jo_model.ModelError as e:
            raise Problem(str(e))
        notes[:] = found
        return out or obj

    def with_bones(out, scale):
        return run_tool(lambda: jo_gltf.convert(path, out, prepare=lambda obj, bones: prepared(obj, bones), keep_triangles=True, **dict(options, scale=scale)) and None, passed=(jo_prepare.TooDetailed,))

    say('Reading the model... (up to a minute for a big one)')
    options = dict(embed_textures=True, quiet=True)
    source = path
    if not path.lower().endswith('.obj'):
        with redirect_stdout(io.StringIO()):
            scene = jo_gltf.read_scene(path, jo_gltf.KEY_TIME, [])
        if scene.bones:
            try:
                options['sort'] = False
                radius = jom_radius(converted('JOM', lambda out: with_bones(out, 1))[0])
                options['sort'] = animated = True
            except jo_prepare.TooDetailed as e:
                notes[:] = ['Its animation is lost: %s. Simplify it in Blender (Decimate) to keep it' % e]
        if not animated:
            raw = os.path.join(kept.name, 'raw')
            os.makedirs(raw)
            source, _ = jo_gltf.write_obj(scene, raw)
    if not animated:
        lost, original = list(notes), source
        source = prepared(source)
        notes[:0] = lost
        options['sort'] = True
        options['keep_triangles'] = source != original
        radius = obj_radius(source)
    if radius <= 0:
        raise Problem('This model has no polygon.')
    name = cd_name(path, 'JOM')
    scale = known_scale(project_of(path), name, radius) or MODEL_RADIUS / radius
    data, _ = converted('JOM', lambda out: with_bones(out, scale) if animated else run_tool(lambda: jo_model.convert(source, out, scale=scale, **options) and None))
    if len(data) > MODEL_BYTES_MOST:
        raise Problem('This model is too big for the memory of the Saturn (%d KB, %d KB at most): make its textures smaller.' % (len(data) // 1024, MODEL_BYTES_MOST // 1024))
    notes += ['The model was made %.4g times its size (kept in %s: change it there and drop the model again)' % (scale, SCALES)]
    return Result('A 3D model', {name: data}, CODE_MODEL % {'file': name}, ['JO_COMPILE_WITH_3D_MODULE = 1'] + (['JO_MAX_SPRITE = %d' % (sprites[0] + SPRITES_FREE)] if sprites[0] > SPRITES_FREE else []),
                  'model = jo_3d_load_model("%s");      // once\njo_3d_model_draw(model);                    // each frame, after the camera' % name, notes, {name: scale})


def obj_radius(path):
    """The radius of the bounding sphere of an OBJ file (its center: see jo_model.convert())"""
    import jo_model
    points, _, _, faces, _, _ = jo_model.read_obj(path, [])
    used = [points[i] for i in {i for f in faces for i in f[0]}]
    center = [(min(v) + max(v)) / 2 for v in zip(*used)]
    return max(jo_model.length(jo_model.sub(p, center)) for p in used)


def known_scale(project, name, radius):
    """The scale of a model already in a project: the one written in its file of scales, or the one that keeps its size"""
    if project is None:
        return None
    path = os.path.join(project, SCALES)
    if os.path.isfile(path):
        found = re.search(r'^%s\s*=\s*([0-9.eE+-]+)' % re.escape(name), read_text(path), re.M)
        if found and float(found.group(1)) > 0:
            return float(found.group(1))
    path = os.path.join(project, 'cd', name)
    if os.path.isfile(path):
        with open(path, 'rb') as f:
            return jom_radius(f.read()) / radius
    return None


def keep_scale(project, name, scale):
    path = os.path.join(project, SCALES)
    text = read_text(path) if os.path.isfile(path) else '# The sizes of the 3D models: how many times bigger than in their files\n'
    text = re.sub(r'^%s\s*=.*\n?' % re.escape(name), '', text, flags=re.M)
    write_text(path, text + '%s = %.6g\n' % (name, scale))


def jom_radius(data):
    """The radius of the bounding sphere of a JOM file (see jo_engine/jo/model.h)"""
    import jo_model
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, 'M.JOM')
        with open(path, 'wb') as f:
            f.write(data)
        text = run_tool(jo_model.main, ['--info', path])
    found = re.search(r'radius ([0-9.]+)', text)
    return float(found.group(1)) if found and float(found.group(1)) > 0 else 0.05


def convert_map(paths):
    import jo_tiled
    data, text = converted('JTM', lambda out: run_tool(jo_tiled.main, ['jo_tiled.py', paths[0], out]))
    found = re.search(r'(\d+) layers', text)
    layers = min(int(found.group(1)) if found else 1, 3)
    name = cd_name(paths[0], 'JTM')
    notes = notes_of(text) + ([] if not found or int(found.group(1)) <= 3 else ['The example shows the first 3 layers of %s' % found.group(1)])
    return Result('A map of Tiled', {name: data}, CODE_MAP % {'file': name, 'layers': layers}, [],
                  'jo_tilemap_load("%s", &map);\njo_tilemap_show_layer(&map, 0, JO_NBG1_SCREEN, false, &view);\njo_tilemap_move_layer(&view, x, y);         // each frame' % name, notes)


def convert_song(paths):
    import jo_tracker

    def write(out):
        old, sys.argv = sys.argv, ['jo_tracker.py', paths[0], out]
        try:
            return run_tool(jo_tracker.main)
        finally:
            sys.argv = old
    data, text = converted('JOT', write)
    name = cd_name(paths[0], 'JOT')
    return Result('A song', {name: data}, CODE_SONG % {'file': name}, ['JO_COMPILE_WITH_AUDIO_MODULE = 1', 'JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1'],
                  'jo_audio_load_song("%s", &song);\njo_audio_play_song(&song, true);' % name, notes_of(text))


def open_image(path):
    from PIL import Image
    try:
        with Image.open(path) as image:
            return image.convert('RGBA')
    except Exception as e:
        raise Problem('%s cannot be read as an image (%s).\nOpen it in a drawing program and save it as PNG.' % (os.path.basename(path), e))


def fit(image, width_most, height_most, notes):
    """An image that is not too big, in a width that the VDP1 can draw (a multiple of 8)"""
    from PIL import Image
    w, h = image.size
    if w > width_most or h > height_most:
        k = min(width_most / w, height_most / h)
        image = image.resize((max(1, int(w * k)), max(1, int(h * k))), Image.LANCZOS)
        notes.append('The image was %d x %d pixels: too big, it is now %d x %d' % ((w, h) + image.size))
    w, h = image.size
    wide = (w + SPRITE_WIDTH_STEP - 1) // SPRITE_WIDTH_STEP * SPRITE_WIDTH_STEP
    if wide != w:
        larger = Image.new('RGBA', (wide, h))
        larger.paste(image, ((wide - w) // 2, 0))
        image = larger
        notes.append('Its width is now %d pixels instead of %d: the Saturn draws multiples of %d (transparent columns were added)' % (wide, w, SPRITE_WIDTH_STEP))
    return image


def tga_bytes(image):
    out = io.BytesIO()
    image.save(out, 'TGA')
    return out.getvalue()


def convert_sprite(paths):
    notes, files = [], {}
    for path in paths:
        image = fit(open_image(path), SPRITE_WIDTH_MOST, SPRITE_HEIGHT_MOST, notes)
        soft = [a for a in image.getchannel('A').tobytes() if 0 < a < 255]
        if len(soft) > image.width * image.height // 20:
            notes.append('%s has half transparent pixels: here they are opaque or empty. For a real transparency, choose "soft sprite"' % os.path.basename(path))
        image.putalpha(image.getchannel('A').point(lambda a: 255 if a >= SOLID_ALPHA else 0))
        name = cd_name(path, 'TGA')
        if name in files:
            raise Problem('2 images get the same name on the CD (%s): rename one, only the first %d characters count.' % (name, NAME_CHARACTERS))
        files[name] = tga_bytes(image)
    name = next(iter(files))
    load = 'jo_sprite_add_tga(JO_ROOT_DIR, "%s", JO_COLOR_Transparent)' % name
    return Result('A sprite', files, CODE_SPRITE % {'file': name, 'load': load}, ['JO_COMPILE_WITH_TGA_MODULE = 1'],
                  'sprite = %s;   // once\njo_sprite_draw3D(sprite, x, y, 500);        // each frame' % load, notes)


def convert_background(paths):
    from PIL import Image
    image = open_image(paths[0]).convert('RGB')
    w, h = image.size
    k = max(SCREEN[0] / w, SCREEN[1] / h)
    image = image.resize((max(SCREEN[0], round(w * k)), max(SCREEN[1], round(h * k))), Image.LANCZOS)
    left, top = (image.width - SCREEN[0]) // 2, (image.height - SCREEN[1]) // 2
    image = image.crop((left, top, left + SCREEN[0], top + SCREEN[1]))
    name = cd_name(paths[0], 'TGA')
    return Result('A background', {name: tga_bytes(image)}, CODE_BACKGROUND % {'file': name}, ['JO_COMPILE_WITH_TGA_MODULE = 1'],
                  'jo_set_background_tga(JO_ROOT_DIR, "%s", JO_COLOR_Transparent);' % name,
                  [] if (w, h) == SCREEN else ['The image was %d x %d pixels: resized and cut to the screen, %d x %d' % (w, h, SCREEN[0], SCREEN[1])])


def convert_soft(paths):
    import jo_soft
    notes = []
    image = fit(open_image(paths[0]), SPRITE_WIDTH_MOST, SPRITE_HEIGHT_MOST, notes)
    if image.getchannel('A').getextrema()[0] == 255:
        notes.append('This image has no transparency: save it as a PNG with a transparent background')

    def write(out):
        old, sys.argv = sys.argv, ['jo_soft.py', out, out + '.png']
        image.save(out + '.png')
        try:
            return run_tool(jo_soft.main)
        finally:
            sys.argv = old
    data, text = converted('SFT', write)
    name = cd_name(paths[0], 'SFT')
    return Result('A soft sprite', {name: data}, CODE_SOFT % {'file': name}, [],
                  'sprite = jo_sprite_load_soft("%s", &palette);\njo_sprite_enable_soft();' % name, notes + notes_of(text))


def convert_relief(paths):
    import jo_bump
    if len(paths) != 2:
        raise Problem('A relief needs 2 images of the same size, dropped together: the colors, and the heights in grey (white is high).\n'
                      'Put "height" in the name of the second one.')
    heights = [p for p in paths if re.search('height|relief|bump|depth|haut', os.path.basename(p), re.I)]
    height = heights[0] if heights else paths[1]
    color = [p for p in paths if p != height][0]
    sizes = [open_image(p).size for p in (color, height)]
    if sizes[0] != sizes[1]:
        raise Problem('The 2 images must have the same size: %s is %d x %d, %s is %d x %d.' % (os.path.basename(color), *sizes[0], os.path.basename(height), *sizes[1]))
    data, text = converted('JBM', lambda out: run_tool(jo_bump.main, [color, height, out]))
    name = cd_name(color, 'JBM')
    return Result('A texture with a relief', {name: data}, CODE_RELIEF % {'file': name}, ['JO_COMPILE_WITH_3D_MODULE = 1'],
                  'jo_bump_load(&material, JO_ROOT_DIR, "%s");\njo_bump_mesh_create(&bump, mesh, &material);\njo_bump_mesh_light(&bump);                  // each frame, before jo_3d_mesh_draw()' % name, notes_of(text))


def maze_lines(path):
    return [l.rstrip('\r') for l in read_text(path).split('\n') if l.strip()]


def is_maze(path):
    lines = maze_lines(path)
    return len(lines) >= MAZE_SIZES[0] and sum(l.count('#') for l in lines) * 4 > sum(map(len, lines))


def check_maze(lines):
    """A maze that will work, or what to change in it"""
    n = len(lines)
    if n not in MAZE_SIZES:
        raise Problem('The maze has %d lines. It must have 4, 8 or 16 lines (and as many characters in each one).' % n)
    for i, line in enumerate(lines):
        if len(line) != n:
            raise Problem('The maze has %d lines, but its line %d has %d characters:\n  %s\nIt must be a square: 4 x 4, 8 x 8 or 16 x 16.' % (n, i + 1, len(line), line))
    free = [(x, z) for z in range(n) for x in range(n) if lines[z][x] != '#']
    if not free:
        raise Problem('The maze has only walls (#): put spaces where one can walk.')
    start = next(((x, z) for x, z in free if any(((x + a) % n, (z + b) % n) in free for a, b in ((0, 1), (1, 0), (0, -1), (-1, 0)))), None)
    if start is None:
        raise Problem('Each free place of the maze is alone between 4 walls: there is no way to walk.')
    seen, todo = {start}, [start]
    while todo:
        x, z = todo.pop()
        for a, b in ((0, 1), (1, 0), (0, -1), (-1, 0)):
            p = ((x + a) % n, (z + b) % n)
            if p in free and p not in seen:
                seen.add(p)
                todo.append(p)
    notes = []
    if len(seen) < len(free):
        lost = next(p for p in free if p not in seen)
        notes.append('%d places cannot be reached from the start, for example line %d, column %d' % (len(free) - len(seen), lost[1] + 1, lost[0] + 1))
    if not any('*' in l for l in lines):
        notes.append('The maze has no lamp: it is dark. Put some * in it')
    longest = max(longest_way(lines, x, z, a, b) for x, z in free for a, b in ((1, 0), (0, 1)))
    if longest > MAZE_VIEW:
        notes.append('A corridor is %s cells long: the walls at its end, more than %d cells away, are not drawn' % ('without end,' if longest >= n else longest, MAZE_VIEW))
    return start, notes


# The cells seen in a corridor (see jo_vdp2_maze_draw())
MAZE_VIEW = 9


def longest_way(lines, x, z, a, b):
    n = len(lines)
    k = 0
    while k < n and lines[(z + k * b) % n][(x + k * a) % n] != '#':
        k += 1
    return k


def sample_maze_textures():
    """The textures of the maze of the samples, as images: walls, floor"""
    import numpy as np
    with open(os.path.join(SAMPLES, 'demo - VDP2 maze', 'cd', 'MAZE.BIN'), 'rb') as f:
        data = f.read()
    map_shift, cell_shift, height, side, objects = struct.unpack('>5h', data[:10])
    colors = np.frombuffer(data, '>u2', 512, 16).astype(int)
    rgb = np.stack([(colors >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1).astype(np.uint8)
    at = 16 + 1024 + (1 << 2 * map_shift) + (1 << 2 * (map_shift + cell_shift - 4)) + 8 * objects
    cells = np.frombuffer(data, np.uint8, side * side * 128, at)
    pixels = np.stack((cells >> 4, cells & 15), -1).reshape(side, side, 2, 2, 8, 8).transpose(0, 2, 4, 1, 3, 5).reshape(side * 16, side * 16)
    walls = np.frombuffer(data, np.uint8, height * 512, at + len(cells)).reshape(height, 512)
    # (the floor in its strongest light: without the color of this light)
    floor = np.clip(rgb[256 + 240 + pixels.astype(int)] / np.array(LAMP_COLOR), 0, 255).astype(np.uint8)
    return rgb[walls], floor


def convert_maze(paths):
    import jo_maze
    import numpy as np
    text = next(p for p in paths if p.lower().endswith('.txt'))
    images = [p for p in paths if p != text]
    beside = [os.path.join(os.path.dirname(os.path.abspath(text)), n) for n in ('WALLS.PNG', 'FLOOR.PNG')]
    lines = maze_lines(text)
    start, notes = check_maze(lines)
    walls, floor = None, None
    for path in images or [p for p in beside if os.path.isfile(p)]:
        image = open_image(path).convert('RGB')
        if image.width == image.height:
            floor = np.asarray(image)
        else:
            walls = np.asarray(image)
            if image.width != 512 or image.height != 128:
                raise Problem('%s is %d x %d pixels: the picture of the walls must be 512 x 128.' % (os.path.basename(path), image.width, image.height))
    if floor is not None and len(floor) not in (16, 32, 64, 128):
        raise Problem('The picture of the floor is %d x %d pixels: it must be 128 x 128 (or 64, 32, 16).' % floor.shape[:2])
    if walls is None or floor is None:
        ready = sample_maze_textures()
        notes.append('Your own %s: drop the images with the text (walls 512 x 128, floor 128 x 128)' % ' and '.join(n for n, t in (('walls', walls), ('floor', floor)) if t is None))
        walls, floor = ready[0] if walls is None else walls, ready[1] if floor is None else floor
    say('Computing the light of the lamps...')
    with tempfile.TemporaryDirectory() as folder:
        from PIL import Image
        names = [os.path.join(folder, n) for n in ('M.TXT', 'W.PNG', 'F.PNG', 'OUT.BIN')]
        write_text(names[0], '\n'.join(lines) + '\n')
        Image.fromarray(walls).save(names[1])
        Image.fromarray(floor).save(names[2])
        run_tool(jo_maze.main, *names)
        with open(names[3], 'rb') as f:
            data = f.read()
    name = cd_name(text, 'BIN')
    return Result('A maze in 3D', {name: data}, CODE_MAZE % {'file': name, 'x': start[0], 'z': start[1]}, ['JO_LOW_WORK_RAM_FOR_MALLOC = 1'],
                  'maze = jo_vdp2_load_maze("%s", 64, 190);\njo_vdp2_maze_draw(maze, player.x, player.z, player.yaw);   // each frame' % name, notes)


def is_rays(path):
    """The text of ray traced pictures: a line scene or shape"""
    return re.search(r'^\s*(scene|shape)\b', read_text(path), re.M | re.I) is not None


# (the test of the tools: fast, not beautiful)
RAYS_DRAFT = False


def convert_rays(paths):
    import jo_ray
    text = next(p for p in paths if p.lower().endswith('.txt'))
    name = cd_name(text, 'RAY')
    say('Tracing the rays... (some seconds for a picture, some minutes for a scene that moves)')
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, name)
        try:
            count = len(jo_ray.make(text, path, RAYS_DRAFT, say))
        except jo_ray.RayError as e:
            raise Problem(str(e))
        with open(path, 'rb') as f:
            data = f.read()
    return Result('Ray traced pictures', {name: data}, CODE_RAYS % {'file': name}, ['JO_LOW_WORK_RAM_FOR_MALLOC = 1', 'JO_COMPILE_WITH_DUAL_CPU_MODULE = 1'],
                  'jo_ray_tracing_load("%s");              // once\njo_ray_tracing_move_with_pad(&view);        // each frame\njo_ray_tracing_draw(&view);' % name,
                  ['%d picture%s. What can be written in the text: Documentation/ray_tracing.md' % (count, 's' if count > 1 else '')])


def read_wav(data):
    """The format of a WAV file: (format, channels, rate, bits, its samples), or None"""
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        return None
    at, form, samples = 12, None, b''
    while at + 8 <= len(data):
        name, size = data[at:at + 4], struct.unpack('<I', data[at + 4:at + 8])[0]
        body = data[at + 8:at + 8 + size]
        if name == b'fmt ' and len(body) >= 16:
            form = struct.unpack('<HHIIHH', body[:16])
            if form[0] == WAV_EXTENSIBLE and len(body) >= 26:
                form = struct.unpack('<H', body[24:26]) + form[1:]
        elif name == b'data':
            samples = body
        at += 8 + size + (size & 1)
    return None if form is None or not samples else (form[0], form[1], form[2], form[5], samples)


def write_wav(channels, rate, samples):
    """A WAV file of 16 bits (samples: an array of int16, channel after channel in a line)"""
    raw = samples.astype('<i2').tobytes()
    return b'RIFF' + struct.pack('<I', 36 + len(raw)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, WAV_PCM, channels, rate, rate * channels * 2, channels * 2, 16) + b'data' + struct.pack('<I', len(raw)) + raw


def convert_sound(paths):
    path, notes = paths[0], []
    if not path.lower().endswith('.wav'):
        program = shutil.which('ffmpeg')
        if program is None:
            raise Problem('%s: only WAV files are read here. Open it in a sound editor (Audacity is free) and export it as "WAV, 16 bits".' % os.path.basename(path))
        with tempfile.TemporaryDirectory() as folder:
            out = os.path.join(folder, 'S.WAV')
            done = subprocess.run([program, '-v', 'error', '-i', path, '-ar', str(SOUND_RATE_MOST // 2), '-acodec', 'pcm_s16le', out], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if done.returncode:
                raise Problem('%s cannot be read as a sound.' % os.path.basename(path))
            with open(out, 'rb') as f:
                data = f.read()
        notes.append('Converted by ffmpeg to 22050 Hz')
    else:
        with open(path, 'rb') as f:
            data = f.read()
    wav = read_wav(data)
    if wav is None:
        raise Problem('%s is not a WAV file that can be read.' % os.path.basename(path))
    form, channels, rate, bits, samples = wav
    ready = (form == WAV_PCM and bits in (8, 16) or form == WAV_IMA) and rate <= SOUND_RATE_MOST and channels <= 2
    if not ready:
        import numpy as np
        if form == WAV_FLOAT and bits == 32:
            values = np.frombuffer(samples, '<f4', len(samples) // 4)
        elif form == WAV_PCM and bits == 24:
            b = np.frombuffer(samples, np.uint8, len(samples) // 3 * 3).reshape(-1, 3).astype(np.int32)
            values = ((b[:, 0] << 8 | b[:, 1] << 16 | b[:, 2] << 24) / 2 ** 31).astype(float)
        elif form == WAV_PCM and bits in (8, 16, 32):
            kind = {8: 'u1', 16: '<i2', 32: '<i4'}[bits]
            values = np.frombuffer(samples, kind, len(samples) * 8 // bits).astype(float)
            values = (values - 128) / 128 if bits == 8 else values / 2 ** (bits - 1)
        else:
            raise Problem('This WAV file is compressed in a way the engine does not read (format %d). Export it as "WAV, 16 bits".' % form)
        values = values[:len(values) // channels * channels].reshape(-1, channels)[:, :2]
        step = 1
        while rate / step > SOUND_RATE_MOST:
            step += 1
        if step > 1:
            values = values[:len(values) // step * step].reshape(-1, step, values.shape[1]).mean(1)
        rate, channels, bits = rate // step, values.shape[1], 16
        data = write_wav(channels, rate, np.clip(np.round(values * 32767), -32768, 32767))
        samples = b'\0' * (len(values) * channels * 2)
        notes.append('Converted to 16 bits, %d Hz' % rate)
    name = cd_name(path, 'WAV')
    length = len(samples) * 8 // max(bits, 1) // channels
    music = length > SOUND_SAMPLES_MOST or form == WAV_IMA
    if music:
        notes.append('%.0f seconds: played as a music, read from the CD while the game runs' % (length / rate))
    return Result('A music' if music else 'A sound', {name: data}, (CODE_MUSIC if music else CODE_SOUND) % {'file': name}, ['JO_COMPILE_WITH_AUDIO_MODULE = 1'],
                  'jo_audio_play_music("%s", true);' % name if music else 'jo_audio_load_wav("%s", &sound);          // once\njo_audio_play_sound(&sound);' % name, notes)


def convert_data(paths):
    import jo_lz
    with open(paths[0], 'rb') as f:
        data = f.read()
    packed = jo_lz.compress_file(data)
    small = len(packed) < len(data)
    name = cd_name(paths[0], (os.path.splitext(paths[0])[1][1:].upper() or 'BIN')[:EXTENSION_CHARACTERS])
    note = '%d bytes instead of %d: the engine reads it as if it was not compressed' % (len(packed), len(data)) if small else 'Compressed, it would be bigger: copied as it is'
    return Result('A file of data', {name: packed if small else data}, None, [], 'data = jo_fs_read_file("%s", &length);' % name, [note])


# ---- What is this file? ---------------------------------------------------------------------------------------------

KINDS = {
    'model': ('a 3D model', convert_model),
    'map': ('a map of Tiled', convert_map),
    'song': ('a song of a tracker', convert_song),
    'sound': ('a sound or a music', convert_sound),
    'sprite': ('a sprite (a character, an object)', convert_sprite),
    'background': ('a background (the whole screen)', convert_background),
    'soft': ('a soft sprite (smoke, light: half transparent)', convert_soft),
    'relief': ('a texture with a relief for the 3D', convert_relief),
    'maze': ('a maze in 3D', convert_maze),
    'rays': ('ray traced pictures (mirrors, gold, glass)', convert_rays),
    'data': ('a file of data, compressed', convert_data),
}
ALREADY = {'.jom': 'a 3D model', '.jtm': 'a map', '.jot': 'a song', '.sft': 'a soft sprite', '.jbm': 'a texture with a relief', '.spr': 'a pack of sprites', '.jol': 'a level', '.ray': 'a file of ray traced pictures'}


def other_half(path):
    """The heights next to an image of colors (STONE.PNG, STONE_height.PNG), or the colors next to the heights"""
    base, extension = os.path.splitext(path)
    stem = re.sub('[_ -]?(height|relief|bump|color|colour)$', '', base, flags=re.I)
    for name in sorted(os.listdir(os.path.dirname(path) or '.')):
        other = os.path.join(os.path.dirname(path), name)
        found = re.fullmatch('(.*?)[_ -]?(height|relief|bump|color|colour)?', os.path.splitext(other)[0], re.I)
        if other != path and name.lower().endswith(IMAGES) and found.group(1).lower() == stem.lower():
            if re.search('height|relief|bump', os.path.basename(path) + name, re.I):
                return [other]
    return []


def find_kind(paths):
    """What the files are (a question when they can be several things)"""
    extensions = [os.path.splitext(p)[1].lower() for p in paths]
    if extensions[0] in ALREADY and len(paths) == 1:
        raise Problem('%s is already converted (%s of the Jo Engine): copy it in the folder "cd" of your project.' % (os.path.basename(paths[0]), ALREADY[extensions[0]]))
    if '.txt' in extensions and is_rays(paths[extensions.index('.txt')]):
        return 'rays'
    if '.txt' in extensions and is_maze(paths[extensions.index('.txt')]):
        return 'maze'
    for kind, known in (('model', MODELS), ('map', ('.tmx',)), ('song', SONGS), ('sound', ('.wav',) + SOUNDS)):
        for path, extension in zip(paths, extensions):
            if extension in known:
                paths[:] = [path] + [p for p in paths if p != path]
                return kind
    if '.mtl' in extensions or '.tsx' in extensions:
        raise Problem('Drop the .%s file instead: it finds this one by itself.' % ('obj' if '.mtl' in extensions else 'tmx'))
    if '.blend' in extensions:
        raise Problem('In Blender: File, Export, glTF 2.0 (.glb), then drop the .glb file here.')
    if all(e in IMAGES for e in extensions):
        if len(paths) == 1:
            paths += other_half(paths[0])
        if len(paths) == 2 and any(re.search('height|relief|bump|haut', os.path.basename(p), re.I) for p in paths):
            return 'relief'
        image = open_image(paths[0])
        big = image.width >= SCREEN[0] and image.height >= SCREEN[1] * 3 // 4
        alpha = image.getchannel('A').histogram()
        soft = sum(alpha[1:255]) * 5 > sum(alpha[1:])
        kinds = sorted(['sprite', 'background', 'soft'] + (['relief'] if len(paths) == 2 else []), key=lambda k: k != ('soft' if soft else 'background' if big else 'sprite'))
        return kinds[ask('This image is:', [KINDS[k][0] for k in kinds])]
    return 'data'


# ---- Projects -------------------------------------------------------------------------------------------------------

def make_project(folder, title, code, modules, files):
    """A project ready to build"""
    os.makedirs(os.path.join(folder, 'cd'))
    for pattern in SCRIPT_PATTERNS:
        for path in glob.glob(os.path.join(glob.escape(TEMPLATE), pattern)):
            shutil.copy(path, folder)
    back = os.path.relpath(ROOT, folder).replace(os.sep, '/')
    if ' ' in back:
        raise Problem('A project must be in the folder of the engine ("Projects").')
    lines = ['# The parts of the engine your game uses (see Documentation/api_index.md)'] + modules
    lines += ['# 1: errors are explained on the screen. 0 for the last version of your game', 'JO_DEBUG = 1', '# The name of the game on the CD',
              'JO_GAME_TITLE = ' + re.sub('[^A-Z0-9 ]', ' ', title.upper()).strip()[:40], 'JO_GAME_VERSION = V1.000', '# Your C files: main.c player.c enemies.c...', 'SRCS=main.c',
              'JO_ENGINE_SRC_DIR=%s/jo_engine' % back, 'COMPILER_DIR=%s/Compiler' % back, 'include $(COMPILER_DIR)/COMMON/jo_engine_makefile']
    write_text(os.path.join(folder, 'makefile'), '\n'.join(lines) + '\n')
    write_text(os.path.join(folder, 'main.c'), HEADER % title + code)
    for name, text in CD_FILES.items():
        write_text(os.path.join(folder, 'cd', name), text)
    for name, data in files.items():
        with open(os.path.join(folder, 'cd', name), 'wb') as f:
            f.write(data)


CODE_NEW = '''static void             draw(void)
{
    // Your game: 60 times per second
    jo_printf(10, 13, "Hello, Saturn!");
}

void                    jo_main(void)
{
    jo_core_init(JO_COLOR_DarkBlue);
    jo_core_add_callback(draw);
    jo_core_run();
}
'''


def new_project(name=None):
    name = re.sub(r'[\\/:*?"<>|]', '', name or ask_text('The name of your project?', 'My game')).strip() or 'My game'
    folder = free_folder(name)
    make_project(folder, name, CODE_NEW, [], {})
    say()
    say('Your project is ready: %s' % folder)
    offer_build(folder)


def open_folder(folder):
    if not ASK:
        return
    if os.name == 'nt':
        os.startfile(folder)
    elif sys.platform == 'darwin':
        subprocess.run(['open', folder], check=False)
    elif shutil.which('xdg-open') and os.environ.get('DISPLAY'):
        subprocess.Popen(['xdg-open', folder], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def offer_build(folder):
    answer = ask('Now?', ['Build it and run it', 'Build it only', 'Open its folder', 'Nothing more']) if ASK else 3
    if answer in (0, 1) and build(folder) and answer == 0:
        run_emulator(folder)
    if answer == 2:
        open_folder(folder)


# ---- Build, with the errors explained -------------------------------------------------------------------------------

def build(folder):
    """Compile a project. The errors are said in plain words"""
    say('Building... (about a minute the first time)')
    game = os.path.join(folder, 'game.cue')
    if os.path.exists(game):
        os.remove(game)
    command = ['cmd', '/c', 'compile.bat'] if os.name == 'nt' else ['bash', 'compile.sh']
    done = subprocess.run(command, cwd=folder, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    text = done.stdout.replace('\r', '')
    if os.path.exists(game) and os.path.getsize(game):
        say('It is built: %s' % game)
        return True
    say()
    say('It does not build. Here is why:')
    for line in explain_build(text) or text.strip().split('\n')[-12:]:
        say('  ' + line)
    return False


def explain_build(text):
    """The errors of a build, with what to do"""
    index, out = read_index(), []
    for line in text.split('\n'):
        found = re.match(r'(.*?):(\d+):(?:\d+:)? (?:fatal )?error: (.*)', line)
        advice = None
        if found:
            out.append('%s, line %s: %s' % (os.path.basename(found.group(1)), found.group(2), found.group(3)))
            message = found.group(3)
            if "expected ';'" in message or "expected ‘;’" in message:
                advice = 'a ; is missing at the end of the line before'
            elif 'undeclared' in message or 'unknown type name' in message:
                advice = missing_name(re.findall(r"[‘'](\w+)[’']", message), index)
            elif 'No such file' in message:
                advice = 'check the name of this file (and its capital letters)'
        for name in re.findall(r"undefined reference to [`'‘]_?(\w+)", line):
            entry = '%s() is not found' % name
            if not any(o.startswith(entry) for o in out):
                out.append(entry)
                advice = missing_name([name], index)
        if advice:
            out.append('   -> ' + advice)
        if 'Program too big' in line or 'will not fit in region' in line:
            out += ['The program is too big for the memory of the Saturn.', '   -> put your images, models and sounds in the folder "cd" instead of in the code, and see "Program too big" in FAQ.TXT']
        if re.search(r'(make|sh-elf-gcc).*(not found|No such file|introuvable|not recognized)', line) and 'error:' not in line:
            out += [line.strip(), '   -> the project must be in "Projects", inside the folder of the engine' if os.name == 'nt' else '   -> the compiler is missing: see Compiler/%s' % ('MACOS/README.txt' if sys.platform == 'darwin' else 'LINUX')]
    return out[:16]


def missing_name(names, index):
    """Why a name of the engine is not known: a module, or a mistake in it"""
    import difflib
    for name in names:
        if name in index:
            modules = [m for m in index[name] if m.endswith('= 1')]
            return 'add in your makefile: %s' % ', '.join(modules) if modules else 'write #include <jo/jo.h> at the start of the file'
        for path in glob.glob(os.path.join(glob.escape(ROOT), 'jo_engine', 'jo', '*.h')) if name.lower().startswith('jo_') else ():
            text = read_text(path)
            if re.search(r'\}\s*%s;|typedef\s[^;{]*\b%s;|#\s*define\s+%s\b' % (name, name, name), text):
                module = re.search(r'#\s*if(?:def)?\b\D*?(JO_COMPILE_WITH_\w+)_SUPPORT', text)
                return 'add in your makefile: %s_MODULE = 1' % module.group(1) if module else 'write #include <jo/jo.h> at the start of the file'
        near = difflib.get_close_matches(name, index, 1, .85)
        if near:
            return 'did you mean %s ?' % near[0]
    return 'it is written nowhere: is its name right? Is its C file in SRCS, in the makefile?'


def export_to_pc(project):
    """The game as a program for PC (jo_pc.py)"""
    import jo_pc
    try:
        program = jo_pc.export(project)
    except jo_pc.Problem as e:
        raise Problem(str(e))
    answer = ask('Now?', ['Play', 'Open its folder', 'Nothing more']) if ASK else 2
    if answer < 2:
        open_folder(os.path.dirname(program) if answer else program)


def run_emulator(folder):
    if os.name == 'nt':
        for program, script in EMULATORS:
            if os.path.exists(os.path.join(ROOT, 'Emulators', *program.split('/'))):
                say('Starting %s...' % program.split('/')[0])
                subprocess.Popen(['cmd', '/c', script], cwd=folder)
                return
        say('There is no emulator in the folder "Emulators": see https://jo-engine.org/')
    elif shutil.which('mednafen'):
        subprocess.Popen(['mednafen', 'game.cue'], cwd=folder)
    else:
        say('Open game.cue with an emulator: %s' % folder)


# ---- The check of a project -----------------------------------------------------------------------------------------

def read_index():
    """The names of the engine and the modules they need, from Documentation/api_index.md"""
    names, section = {}, []
    if not os.path.isfile(API_INDEX):
        return names
    for line in read_text(API_INDEX).split('\n'):
        if line.startswith('## '):
            section = []
        elif line.startswith('In the makefile of the game:'):
            section = re.findall(r'JO_COMPILE_WITH_\w+ = 1', line)
        elif line.startswith('- `'):
            code, _, rest = line[3:].partition('`')
            found = re.match(r'(?:typedef .*?)?(\w+)', code)
            own = re.match(r' \(([^)]*)\)', rest)
            if found:
                names.setdefault(found.group(1), section + (re.findall(r'JO_COMPILE_WITH_\w+ = 1', own.group(1)) if own else []))
    return names


def makefile_values(text):
    values = {}
    for line in text.split('\n'):
        found = re.match(r'\s*(\w+)\s*[:?+]?=\s*(.*?)\s*(#.*)?$', line)
        if found:
            values[found.group(1)] = (values.get(found.group(1), '') + ' ' + found.group(2)).strip() if '+=' in line else found.group(2)
    return values


def without_comments(text):
    return re.sub(r'//[^\n]*|/\*.*?\*/', ' ', text, flags=re.S)


def check_image(path):
    """What the VDP1 does not like in a TGA file"""
    with open(path, 'rb') as f:
        head = f.read(18)
    if len(head) < 18:
        return ['the file is empty or cut']
    kind, width, height, bits = head[2], struct.unpack('<H', head[12:14])[0], struct.unpack('<H', head[14:16])[0], head[16]
    out = []
    if bits not in (8, 24, 32) or kind & ~8 not in (1, 2, 3):
        out.append('a TGA of %d bits is not read: save it with 24 bits, or drop it on Jo Tools' % bits)
    elif not width or not height:
        out.append('its size is 0')
    return out


def check_project(folder):
    """What is wrong in a project: a list of (is it serious?, what, how to fix it)"""
    problems, makefile, cd = [], os.path.join(folder, 'makefile'), os.path.join(folder, 'cd')

    def bad(what, how):
        problems.append((True, what, how))

    def note(what, how):
        problems.append((False, what, how))
    if not os.path.isfile(makefile):
        bad('There is no file "makefile" here', 'choose the folder of a project, or make a new one with Jo Tools')
        return problems
    values = makefile_values(read_text(makefile))
    engine = os.path.join(folder, values.get('JO_ENGINE_SRC_DIR', '../../jo_engine'))
    if not os.path.isdir(engine):
        bad('The engine is not found (%s)' % values.get('JO_ENGINE_SRC_DIR', '../../jo_engine'), 'put the folder of your project in "Projects", inside the folder of the engine')
    if ' ' in values.get('SRCS', '').replace('.c ', '.c').replace('.cpp ', '.cpp'):
        note('SRCS in the makefile has spaces in the name of a file', 'use names without spaces')
    if not os.path.isdir(cd):
        bad('There is no folder "cd"', 'make it: the files of the game go in it')
        return problems
    sources = [os.path.join(folder, s) for s in values.get('SRCS', '').split() if s.endswith(SOURCES)]
    for path in sources:
        if not os.path.isfile(path):
            bad('%s is in SRCS (makefile) but it does not exist' % os.path.relpath(path, folder), 'fix its name in the makefile')
    for path in glob.glob(os.path.join(glob.escape(folder), '*.c')):
        if os.path.normpath(path) not in map(os.path.normpath, sources):
            note('%s is not in SRCS (makefile): it is not compiled' % os.path.basename(path), 'write it after SRCS= if it is part of the game')
    files = {}
    for path, _, names in os.walk(cd):
        for name in names:
            files.setdefault(name.upper(), os.path.join(path, name))
            base, _, extension = name.partition('.')
            shown = os.path.relpath(os.path.join(path, name), folder)
            if len(base) > NAME_CHARACTERS or len(extension) > EXTENSION_CHARACTERS or not re.fullmatch(r'\w+(\.\w+)?', name, re.A):
                bad('%s: this name is not possible on the CD' % shown, 'at most 8 letters or digits, a point, 3 letters, like %s' % cd_name(name, (extension or 'BIN').upper()[-EXTENSION_CHARACTERS:]))
            if name.upper().endswith('.TGA'):
                for what in check_image(os.path.join(path, name)):
                    bad('%s: %s' % (shown, what), 'make it again with Jo Tools')
    for name in CD_FILES:
        if name not in files:
            bad('cd/%s is missing: the CD cannot be made' % name, 'copy it from the folder "cd" of a sample')
    code = '\n'.join(without_comments(read_text(p)) for p in sources + glob.glob(os.path.join(glob.escape(folder), '*.h')) if os.path.isfile(p))
    check_modules(code, values, bad)
    # The names of files in the code (not the ones computed: LEVEL%d.BIN)
    for name in sorted(set(re.findall(r'"([A-Za-z0-9_]{1,8}\.[A-Za-z0-9]{1,3})"', code))):
        if name.upper() not in files and not name.lower().endswith(('.h', '.c')):
            bad('The code reads "%s" but it is not in the folder "cd"' % name, 'put it there, or fix its name in the code')
    if re.search(r'\bmain\s*\(', code) and 'jo_main' not in code:
        bad('The program starts with main()', 'its name is jo_main() with the Jo Engine')
    elif code and 'jo_main' not in code:
        bad('There is no jo_main() in the code', 'void jo_main(void) is where the game starts')
    if re.search(r'\b(jo_malloc|jo_sprite_add_tga|jo_fs_read_file|jo_3d_load_model)\s*\(', in_callbacks(code)):
        note('A function called at each frame loads a file or takes memory', 'load once, in jo_main() or at the start of a level: the memory fills up otherwise')
    if values.get('JO_DEBUG') == '0':
        note('JO_DEBUG = 0: the errors are not shown on the screen', 'write JO_DEBUG = 1 while you make the game')
    return problems


def in_callbacks(code):
    """The code of the functions given to jo_core_add_callback()"""
    out = []
    for name in set(re.findall(r'jo_core_add_(?:vblank_)?callback\s*\(\s*&?(\w+)', code)):
        found = re.search(r'\b%s\s*\([^;{)]*\)\s*\{' % name, code)
        if found:
            depth, at = 1, found.end()
            while depth and at < len(code):
                depth += {'{': 1, '}': -1}.get(code[at], 0)
                at += 1
            body = code[found.end():at]
            # (behind a test: loaded when a level changes)
            out.append(re.sub(r'\bif\s*\([^{;]*\)\s*(\{[^{}]*\}|[^;{]*;)', ' ', body))
    return '\n'.join(out)


def check_modules(code, values, bad):
    index, missing = read_index(), {}
    for name in sorted(set(re.findall(r'\b(jo_\w+|JO_\w+)\s*\(', code))):
        for module in index.get(name, []):
            key = module.split(' ')[0]
            if key in SILENT_MODULES:
                continue
            if values.get(key) != '1' and not (key == 'JO_COMPILE_WITH_KEYBOARD_SUPPORT' and values.get('JO_COMPILE_WITH_CONSOLE_SUPPORT') == '1'):
                if not re.search(r'#\s*if(def)?\b[^\n]*%s' % key.replace('_MODULE', '_SUPPORT'), code):
                    missing.setdefault(module, name)
    for module, name in missing.items():
        bad('%s() needs a part of the engine that is off' % name, 'write in the makefile, before the line "include": %s' % module)


def show_check(folder):
    say()
    say('Checking %s' % folder)
    problems = check_project(folder)
    for serious, what, how in sorted(problems, key=lambda p: not p[0]):
        say()
        say('%s %s' % ('[!]' if serious else '[i]', what))
        say('    -> ' + how)
    say()
    serious = sum(p[0] for p in problems)
    say('Nothing wrong found.' if not problems else '%d thing%s to fix.' % (serious, '' if serious == 1 else 's') if serious else 'Nothing serious.')
    return serious


# ---- The files dropped ----------------------------------------------------------------------------------------------

def convert(paths, kind=None, out=None):
    paths = [os.path.abspath(p) for p in paths]
    for path in paths:
        if not os.path.exists(path):
            raise Problem('%s does not exist.' % path)
    if len(paths) == 1 and os.path.isdir(paths[0]):
        return show_check(paths[0])
    kind = kind or find_kind(paths)
    say()
    say('%s: %s' % (', '.join(os.path.basename(p) for p in paths), KINDS[kind][0]))
    result = KINDS[kind][1](paths)
    if out:
        os.makedirs(out, exist_ok=True)
        for name, data in result.files.items():
            with open(os.path.join(out, name), 'wb') as f:
                f.write(data)
        where, project = out, None
    else:
        where, project = place(paths, result)
    say()
    for name, data in result.files.items():
        say('[OK] %s  (%.1f KB)' % (os.path.join(where, name), len(data) / 1024))
    for text in result.notes:
        say('[i] ' + text)
    if project:
        say()
        say('A project that shows it is ready: %s' % project)
        offer_build(project)
    else:
        say()
        if result.modules:
            say('In your makefile, before the line "include":')
            for line in result.modules:
                say('    ' + line)
        say('In your code:')
        for line in result.use.split('\n'):
            say('    ' + line)
    return 0


def place(paths, result):
    """Where the files go: (the folder, the new project or None)"""
    here = project_of(paths[0])
    choices = []
    if result.code:
        choices.append('A new project that shows it, ready to run')
    if here:
        # (a sample of the engine is not changed by the default answer)
        in_sample = os.path.commonpath([here, SAMPLES]) == SAMPLES if os.path.splitdrive(here)[0] == os.path.splitdrive(SAMPLES)[0] else False
        choices.insert(1 if in_sample else 0, 'In the project "%s"' % os.path.basename(here))
    choices.append('Next to the file')
    choice = choices[ask('Where do you want it?', choices)]
    if choice.startswith('In the project'):
        write_files(os.path.join(here, 'cd'), result.files)
        keep_scales(here, result)
        return os.path.join(here, 'cd'), None
    if choice == 'Next to the file':
        folder = os.path.dirname(paths[0])
        write_files(folder, result.files)
        return folder, None
    name = os.path.splitext(os.path.basename(paths[0]))[0]
    folder = free_folder(name)
    make_project(folder, '%s: %s' % (result.title, name), result.code, result.modules, result.files)
    keep_scales(folder, result)
    return os.path.join(folder, 'cd'), folder


def keep_scales(project, result):
    for name, scale in result.scales.items():
        keep_scale(project, name, scale)


def write_files(folder, files):
    for name, data in files.items():
        path = os.path.join(folder, name)
        if os.path.exists(path) and ask('%s exists already.' % path, ['Replace it', 'Stop here']) == 1:
            raise Problem('Nothing was changed.')
        with open(path, 'wb') as f:
            f.write(data)


# ---- The examples ---------------------------------------------------------------------------------------------------

STARTER_MAZE = '''################
#*     #      *#
# ### ## #### ##
#   #    #  # ##
### ###### ## ##
#*  #      #  ##
# ### #### # ###
#     #  # #  *#
##### #  # ### #
#   # #  # #   #
# # # #### # # #
# #*#      # # #
# ######## ### #
#        #     #
###### *   ### #
################
'''


STARTER_RAYS = '''# What is in the picture: change a line, drop this file on Jo Tools, choose the project
#
# what  matter   right  up  forward  size
#
# what:   ball, box, ring, knot, cone, letter-j, letter-o, picture LOGO.PNG (black on white)
# matter: chrome, gold, copper, glass, red, green, blue, orange, yellow, white, black
# moves:  orbit=1.8  turn=1  spin=1  bounce=1  swing=30  float=.1    (with a line: poses 32)

scene CHROME AND GOLD
ball  chrome    0     floor   0.6   1
ring  gold     -1.7   floor   0.2   0.45   thick=.35 yaw=25
ball  glass     1.6   floor  -0.6   0.6
ball  red      -0.6   floor  -1.5   0.35
cone  blue      0.7   floor  -1.6   0.6

scene THE RED BALL TURNS
poses 32
frames 3
ball  gold      0     floor   0.5   0.9
ball  red       0     floor   0.5   0.35   orbit=1.6
'''


def make_starter(kind, folder):
    """The files of an example: something to draw on"""
    import numpy as np
    from PIL import Image, ImageDraw
    os.makedirs(folder, exist_ok=True)
    path = lambda name: os.path.join(folder, name)
    y, x = np.mgrid[0:64, 0:64]
    if kind == 'maze':
        write_text(path('MAZE.TXT'), STARTER_MAZE)
        for name, pixels in zip(('WALLS.PNG', 'FLOOR.PNG'), sample_maze_textures()):
            Image.fromarray(pixels).save(path(name))
        return [path('MAZE.TXT'), path('WALLS.PNG'), path('FLOOR.PNG')]
    if kind == 'rays':
        write_text(path('RAYS.TXT'), STARTER_RAYS)
        return [path('RAYS.TXT')]
    if kind == 'sprite':
        image = Image.new('RGBA', (48, 48))
        draw = ImageDraw.Draw(image)
        draw.ellipse((2, 2, 45, 45), (250, 200, 40, 255), (120, 80, 10, 255), 2)
        for left in (15, 29):
            draw.ellipse((left, 15, left + 5, 23), (60, 40, 10, 255))
        draw.arc((12, 14, 35, 36), 20, 160, (60, 40, 10, 255), 3)
        image.save(path('SMILE.PNG'))
        return [path('SMILE.PNG')]
    if kind == 'soft':
        k = np.clip(1 - np.hypot(x - 31.5, y - 31.5) / 31, 0, 1) ** 1.5
        rgba = np.stack((np.full(k.shape, 255.), 200 + 55 * k, 90 + 165 * k, 255 * k), -1).astype(np.uint8)
        Image.fromarray(rgba, 'RGBA').save(path('LIGHT.PNG'))
        return [path('LIGHT.PNG')]
    if kind == 'relief':
        edge = np.minimum(np.minimum(x % 32, 31 - x % 32), np.minimum(y % 32, 31 - y % 32))
        height = np.clip(edge * 60, 0, 255).astype(np.uint8)
        color = np.stack([height // 3 + v for v in (90, 70, 50)], -1).astype(np.uint8)
        Image.fromarray(color).save(path('TILE.PNG'))
        Image.fromarray(height).save(path('TILE_height.PNG'))
        return [path('TILE.PNG'), path('TILE_height.PNG')]
    if kind == 'background':
        y, x = np.mgrid[0:240, 0:320]
        sky = np.stack((40 + y // 2, 90 + y // 3, 200 - y // 4), -1)
        sky[y > 170 + 12 * np.sin(x / 30.)] = (50, 130, 60)
        Image.fromarray(sky.astype(np.uint8)).save(path('HILLS.PNG'))
        return [path('HILLS.PNG')]
    if kind == 'sound':
        t = np.arange(11025) / 22050
        with open(path('BEEP.WAV'), 'wb') as f:
            f.write(write_wav(1, 22050, np.sin(t * 2 * np.pi * (440 + 440 * t)) * np.exp(-6 * t) * 24000))
        return [path('BEEP.WAV')]
    if kind == 'model':
        points = [(a, b, c) for a in (-1, 1) for b in (-1, 1) for c in (-1, 1)]
        faces = ((1, 2, 4, 3), (5, 7, 8, 6), (1, 5, 6, 2), (3, 4, 8, 7), (1, 3, 7, 5), (2, 6, 8, 4))
        names = ('red', 'green', 'blue', 'yellow', 'orange', 'white')
        colors = ((.9, .1, .1), (.1, .7, .2), (.1, .3, .9), (.95, .85, .1), (.95, .5, .1), (.95, .95, .95))
        write_text(path('CUBE.MTL'), ''.join('newmtl %s\nKd %g %g %g\n' % ((n,) + c) for n, c in zip(names, colors)))
        write_text(path('CUBE.OBJ'), 'mtllib CUBE.MTL\n' + ''.join('v %d %d %d\n' % p for p in points) + ''.join('usemtl %s\nf %d %d %d %d\n' % ((n,) + f) for n, f in zip(names, faces)))
        return [path('CUBE.OBJ')]
    if kind == 'map':
        tiles = Image.new('RGBA', (48, 16))
        draw = ImageDraw.Draw(tiles)
        draw.rectangle((0, 0, 15, 15), (90, 170, 250, 255))
        draw.rectangle((16, 0, 31, 15), (130, 80, 40, 255))
        draw.rectangle((16, 0, 31, 4), (60, 180, 60, 255))
        draw.rectangle((32, 0, 47, 15), (120, 70, 35, 255))
        tiles.save(path('TILES.PNG'))
        rows = [[1 if z < 9 + int(2 * np.sin(c / 4.)) else 2 if z == 9 + int(2 * np.sin(c / 4.)) else 3 for c in range(64)] for z in range(16)]
        write_text(path('LEVEL.TMX'), '<?xml version="1.0" encoding="UTF-8"?>\n<map version="1.10" orientation="orthogonal" renderorder="right-down" width="64" height="16" tilewidth="16" tileheight="16" infinite="0">\n'
                   ' <tileset firstgid="1" name="tiles" tilewidth="16" tileheight="16" tilecount="3" columns="3">\n  <image source="TILES.PNG" width="48" height="16"/>\n </tileset>\n'
                   ' <layer id="1" name="ground" width="64" height="16">\n  <data encoding="csv">\n' + ',\n'.join(','.join(map(str, r)) for r in rows) + '\n  </data>\n </layer>\n</map>\n')
        return [path('LEVEL.TMX')]
    raise Problem('There is no example for this.')


EXAMPLES = ('maze', 'rays', 'model', 'map', 'sprite', 'background', 'soft', 'relief', 'sound')


def example(kind=None):
    kind = kind or EXAMPLES[ask('An example of:', [KINDS[k][0] for k in EXAMPLES])]
    folder = free_folder('My ' + {'soft': 'soft sprite', 'model': '3D model'}.get(kind, kind))
    with tempfile.TemporaryDirectory() as temporary:
        names = [os.path.basename(p) for p in make_starter(kind, temporary)]
        result = KINDS[kind][1]([os.path.join(temporary, n) for n in names])
        make_project(folder, os.path.basename(folder), result.code, result.modules, result.files)
        keep_scales(folder, result)
        shutil.copytree(temporary, os.path.join(folder, 'originals'))
    say()
    say('Your example is ready: %s' % folder)
    say('What it is made from is in its folder "originals": %s' % ', '.join(names))
    say('Change %s, drop %s on Jo Tools, choose the project: the game changes.' % (names[0], 'them' if len(names) > 1 else 'it'))
    offer_build(folder)


# ---- The test of the tools ------------------------------------------------------------------------------------------

def test():
    """Each converter on a small file, and the check of what it gives"""
    global RAYS_DRAFT
    bad, RAYS_DRAFT = 0, True
    say('Python %s, %s' % (sys.version.split()[0], sys.platform))
    for name in ('numpy', 'PIL'):
        try:
            say('%s %s' % (name, __import__(name).__version__))
        except ImportError as e:
            say('[FAILED] %s is not installed (%s)%s' % (name, e, '' if os.name == 'nt' else ': delete the folder Compiler/.python and run ./jo_tools.sh again'))
            return 1
    for kind in EXAMPLES:
        try:
            with tempfile.TemporaryDirectory(dir=PROJECTS if os.path.isdir(PROJECTS) else None) as folder:
                hold = io.StringIO()
                with redirect_stdout(hold):
                    result = KINDS[kind][1](make_starter(kind, os.path.join(folder, 'originals')))
                    make_project(os.path.join(folder, 'p'), kind, result.code, result.modules, result.files)
                text = read_text(os.path.join(folder, 'p', 'makefile')).replace(os.path.relpath(ROOT, os.path.join(folder, 'p')).replace(os.sep, '/'), ROOT.replace(os.sep, '/'))
                write_text(os.path.join(folder, 'p', 'makefile'), text)
                wrong = [w for serious, w, _ in check_project(os.path.join(folder, 'p')) if serious]
            say('[%s] %s%s' % ('FAILED' if wrong else 'OK', KINDS[kind][0], ': ' + '; '.join(wrong) if wrong else ''))
            bad += bool(wrong)
        except Exception as e:
            say('[FAILED] %s: %s' % (KINDS[kind][0], e))
            bad += 1
    say()
    say('All the tools work.' if not bad else '%d of them failed.' % bad)
    return bad


# ---- The menu -------------------------------------------------------------------------------------------------------

def choose_project():
    found = sorted((os.path.dirname(p) for p in glob.glob(os.path.join(glob.escape(PROJECTS), '*', 'makefile'))), key=os.path.getmtime, reverse=True)
    if not found:
        raise Problem('There is no project in the folder "Projects" yet.')
    return found[ask('Which project?', [os.path.basename(p) for p in found[:20]])]


def menu():
    say('Jo Tools')
    say('========')
    say('Tip: drop a file on "%s" (an image, a 3D model, a sound, a map of Tiled...).' % ('Jo Tools.bat' if os.name == 'nt' else 'jo_tools.sh'))
    while True:
        choice = ask('What do you want to do?', ['Try an example', 'Start a new project', 'Convert a file', 'Check a project (it does not work, why?)', 'Build and run a project', 'Export a project to PC', 'Test the tools', 'Quit'])
        try:
            if choice == 0:
                example()
            elif choice == 1:
                new_project()
            elif choice == 2:
                name = ask_text('The file (you can drop it in this window)', '')
                if name:
                    convert([name])
            elif choice == 3:
                show_check(choose_project())
            elif choice == 4:
                folder = choose_project()
                if not show_check(folder) and build(folder):
                    run_emulator(folder)
            elif choice == 5:
                export_to_pc(choose_project())
            elif choice == 6:
                test()
            else:
                return 0
        except Problem as e:
            say()
            say('[!] %s' % e)
        if not ASK:
            return 0


def main(argv):
    global ASK
    out, kind = None, None
    if '--yes' in argv:
        ASK = False
        argv = [a for a in argv if a != '--yes']
    for name in ('--out', '--kind'):
        if name in argv:
            i = argv.index(name)
            value = argv[i + 1]
            argv = argv[:i] + argv[i + 2:]
            out, kind = (value, kind) if name == '--out' else (out, value)
    try:
        if not argv:
            return menu()
        if argv[0] in ('-h', '--help'):
            say(__doc__)
        elif argv[0] == 'check':
            return 1 if show_check(os.path.abspath(argv[1]) if len(argv) > 1 else choose_project()) else 0
        elif argv[0] == 'new':
            new_project(' '.join(argv[1:]) or None)
        elif argv[0] == 'example':
            example(argv[1] if len(argv) > 1 else None)
        elif argv[0] == 'pc' or os.path.basename(argv[0]).lower() == 'makefile':
            export_to_pc(argv[0] if argv[0] != 'pc' else argv[1] if len(argv) > 1 else choose_project())
        elif argv[0] == 'test':
            return 1 if test() else 0
        else:
            return 1 if convert(argv, kind, out) else 0
        return 0
    except Problem as e:
        say()
        say('[!] %s' % e)
    except KeyboardInterrupt:
        say()
    except ImportError as e:
        say()
        say('[!] %s' % e)
        say('    -> %s' % ('download the engine again: Compiler\\WINDOWS\\python is not complete' if os.name == 'nt' else 'delete the folder Compiler/.python and run ./jo_tools.sh again'))
    except Exception:
        say()
        say('[!] Jo Tools has a bug. Please send this text (https://github.com/johannes-fetz/joengine/issues):')
        say(traceback.format_exc())
    return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
