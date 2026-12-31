Jo Engine documentation {#mainpage}
=======================

Jo Engine is an open source 2D and 3D game engine for the **Sega Saturn**, written in C under the MIT license.
It lets you develop games without extensive knowledge of embedded development, and the games run on emulators
as well as on the original console.

The engine talks directly to the hardware (VDP1, VDP2, SCSP, SMPC, CD block): it doesn't need any Sega library.

- Website: https://jo-engine.org/
- Source code: https://github.com/johannes-fetz/joengine
- Forum: https://segaxtreme.net/forums/saturn-dev.34/

Getting started
---------------

Development works on Windows, Linux and macOS. The fastest way to start is to copy a folder from `Samples`
(for instance `Samples/demo1`) and to modify it:

1. Write your game in `main.c` (and add your other source files to `SRCS` in the `makefile`).
2. Put your assets (images, sounds, maps, etc) in the `cd` folder: it becomes the file system of the CD.
3. Run `compile.bat` (Windows) or `compile.sh` (Linux and macOS): it builds `game.iso` and `game.cue`.
4. Run the game with one of the `run_with_*` scripts (Yabause, Mednafen, Kronos, SSF, etc) or burn it.

A minimal game, which displays a sprite loaded from the CD:

~~~{.c}
#include <jo/jo.h>

void            my_draw(void)
{
    jo_sprite_draw3D(0, 0, 0, 500);
}

void            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_sprite_add_tga("TEX", "SONIC.TGA", JO_COLOR_Transparent);
    jo_core_add_callback(my_draw);
    jo_core_run();
}
~~~

`jo_main()` is the entry point. jo_core_init() initializes the hardware, jo_core_add_callback() registers a
function called every frame and jo_core_run() starts the main loop (it never returns).

The project makefile
--------------------

The `makefile` of a game sets its options, then includes `Compiler/COMMON/jo_engine_makefile` (the options must come
before the include). A changed option rebuilds the engine by itself. For example:

~~~{.mk}
JO_COMPILE_WITH_VIDEO_MODULE = 0
JO_COMPILE_WITH_TGA_MODULE = 1
JO_COMPILE_WITH_AUDIO_MODULE = 1
JO_COMPILE_WITH_3D_MODULE = 0
JO_DEBUG = 1
JO_GAME_TITLE = MY GAME
SRCS = main.c
JO_ENGINE_SRC_DIR = ../../jo_engine
COMPILER_DIR = ../../Compiler
include $(COMPILER_DIR)/COMMON/jo_engine_makefile
~~~

The parts of the engine without an option (the sprites, the maps, the sprite animations, the physics, the palettes,
the math, the lists, the input, the backup memory, the serial link, the Video CD card, the software renderer, the voxels,
the pseudo mode 7, the levels) are always compiled: the link time optimization keeps only the functions the game calls,
a part that is not used costs no byte.

### The sources

| Option | Default | Description |
|--------|---------|-------------|
| `SRCS` | | The source files of the game (`main.c other.c`); `.cpp` files are compiled in C++23 (no exceptions, no RTTI) |
| `JO_ENGINE_SRC_DIR` | `../../jo_engine` | The folder of the engine |
| `COMPILER_DIR` | `../../Compiler` | The folder of the compilers |
| `_CCFLAGS`, `_CXXFLAGS` | | Options of the compiler for the C files, for the C++ files of the game |
| `LDFILE` | `jo.linker` | A linker script of the game instead of `Compiler/COMMON/jo.linker` |
| `JO_LINK_WARNINGS` | 1 | 0: no warning of the link for the functions that use the float emulation of libgcc |

### The modules

| Option | Default | Description |
|--------|---------|-------------|
| `JO_MINIMAL` | 0 | 1: the smallest engine (the core, the VDP1 and VDP2 basics, the sprites, the input, jo_malloc()): every module off, the 5 modules on by default too; each module can still be turned on |
| `JO_COMPILE_WITH_FS_MODULE` | 1 | The files of the CD (\ref fs.h); on with the TGA, audio and video modules in `JO_MINIMAL` |
| `JO_COMPILE_WITH_PRINTF_MODULE` | 1 | jo_printf() and the text of the error screen |
| `JO_COMPILE_WITH_DUAL_CPU_MODULE` | 1 | The slave SH-2: jo_core_exec_on_slave(), the 3D drawn by both CPUs |
| `JO_COMPILE_WITH_SPRITE_HASHTABLE` | 1 | jo_sprite_name2id(): a sprite found by the name of its file |
| `JO_COMPILE_WITH_RAM_CARD_MODULE` | 0 | The RAM cartridge (1 or 4 MB) given to jo_malloc() when it is in the console |
| `JO_COMPILE_WITH_TGA_MODULE` | 0 | TGA images (\ref tga.h) |
| `JO_COMPILE_WITH_AUDIO_MODULE` | 0 | PCM sounds, streamed music, CD audio tracks (\ref audio.h) |
| `JO_COMPILE_WITH_AUDIO_DRIVER_MODULE` | 0 | The 68000 runs a sound driver: glides, tones, IMA ADPCM (needs the audio module) |
| `JO_COMPILE_WITH_AUDIO_TRACKER_MODULE` | 0 | MOD and XM songs converted by `jo_tracker.py`: jo_audio_play_song() (turns the sound driver on) |
| `JO_COMPILE_WITH_AUDIO_DSP_MODULE` | 0 | The DSP of the SCSP adds a reverberation: jo_audio_set_reverb(), the usual rooms in jo_audio_reverb_presets (the last 16 KB of the sound RAM) |
| `JO_COMPILE_WITH_VIDEO_MODULE` | 0 | Sega FILM (CPK) videos (\ref video.h) |
| `JO_COMPILE_WITH_3D_MODULE` | 0 | 3D meshes, matrices, camera, models, lights, glows, water, transparency, bump mapping (\ref 3d.h, \ref model.h) |
| `JO_COMPILE_WITH_3D_FOG_MODULE` | 0 | The fog of the 3D polygons: jo_3d_set_fog() (needs the 3D module) |
| `JO_COMPILE_WITH_3D_CEL_SHADING_MODULE` | 0 | The light in bands and the outlines of the objects: jo_3d_set_light_bands(), jo_3d_draw_outline() (needs the 3D module) |
| `JO_COMPILE_WITH_3D_SMOOTH_LIGHT_MODULE` | 0 | The light at the vertices of a mesh: jo_3d_set_mesh_smooth_light() (needs the 3D module) |
| `JO_COMPILE_WITH_3D_STEREO_MODULE` | 0 | Stereoscopy for anaglyph glasses (\ref stereo.h, needs the 3D module) |
| `JO_COMPILE_WITH_EFFECTS_MODULE` | 0 | Special effects: particles, flash, fade, shake (\ref effects.h) |
| `JO_COMPILE_WITH_STORYBOARD_MODULE` | 0 | Storyboard animations (\ref storyboard.h) |
| `JO_COMPILE_WITH_TATE_MODULE` | 0 | The vertical screen, the TV on its side: jo_tate_set() (\ref tate.h) |
| `JO_COMPILE_WITH_PROFILER_MODULE` | 0 | The time of the CPUs and of the VDP1 in each frame (\ref profile.h) |
| `JO_COMPILE_WITH_LOG_MODULE` | 0 | jo_log(): log lines, the last ones on the error screens (\ref log.h); off: jo_log() makes no code |
| `JO_COMPILE_WITH_SGL_MODULE` | 0 | The names of the SGL (slPutPolygon(), slSynch(), PDATA...) for a game written with it (\ref sgl.h, sample `demo - SGL names`) |
| `JO_LOG_TO_EMULATOR` | 0 | 1: the log lines also in the log console of the Kronos emulator, with its development cartridge |
| `JO_COMPILE_WITH_KEYBOARD_SUPPORT` | 0 | The Saturn keyboard (\ref keyboard.h) |
| `JO_COMPILE_WITH_CONSOLE_SUPPORT` | 0 | The debug console (\ref console.h): turns the keyboard and jo_printf() on |

The modules that change the drawing of the polygons (fog, cel shading, smooth light, stereoscopy, TATE) add no code and
no test to the normal paths when they are off.

### The screen and the frames

| Option | Default | Description |
|--------|---------|-------------|
| `JO_NTSC` | 1 | 1: NTSC (60 Hz), 0: PAL (50 Hz) |
| `JO_SCREEN_WIDTH` | 320 | Width of the screen at the start: 320, 352, 640 or 704 (jo_core_set_screen_resolution() while the game runs) |
| `JO_SCREEN_HEIGHT` | 240 (256 in PAL) | Height of the screen at the start: 224, 240, 256 in PAL; 448, 480, 512 in PAL: interlace |
| `JO_FRAMERATE` | 1 | The game runs every n VBLANK (1: 60 FPS, 2: 30 FPS, 3: 20 FPS) |
| `JO_FRAMERATE_DYNAMIC` | 0 | 1: the game runs as soon as a frame is done (up to 60 FPS), its movements follow the time of the frames |
| `JO_DEBUG` | 1 | The checks of the engine, the error screen (press START to continue), the memory tools; 0 for the release |

### The memory and the limits

| Option | Default | Description |
|--------|---------|-------------|
| `JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC` | 393216 | The pool of jo_malloc() in the high work RAM; the engine adds all the high work RAM left after the program (\ref memory_guide) |
| `JO_LOW_WORK_RAM_FOR_MALLOC` | 0 | 1: the low work RAM (1 MB, unused by default) goes to jo_malloc(), after the high work RAM |
| `JO_COMPILE_WITH_LOW_WORK_RAM_CODE` | 0 | 1: the functions marked `JO_LOW_WORK_RAM_CODE` (loadings, menus) run in the low work RAM, their place goes to jo_malloc() |
| `JO_VDP1_MAX_COMMANDS` | 1000 | Sprites and polygons drawn in a frame (about 110 bytes each with the slave CPU, 40 without) |
| `JO_3D_MAX_VERTICES` | 2048 | Points of a mesh drawn by the master CPU (16 bytes each) |
| `JO_3D_SLAVE_MAX_VERTICES` | 1024 | Points of a mesh drawn by the slave CPU |
| `JO_3D_SLAVE_MAX_COMMANDS` | `JO_VDP1_MAX_COMMANDS` - 40 | VDP1 commands of the slave CPU in a frame (34 bytes each) |
| `JO_3D_MAX_POLYGON_INDEXES` | 1024 | Copies of the vertex indexes (jo_3d_set_polygon_indexes()): a power of 2, up to 65536 |
| `JO_MAX_SPRITE` | 255 | Sprites and textures loaded at the same time |
| `JO_MAX_FILE_IN_IMAGE_PACK` | 32 | Images of an image pack |
| `JO_MAP_MAX_LAYER` | 8 | Layers of the maps (\ref map.h) |
| `JO_MAX_SPRITE_ANIM` | 16 | Sprite animations at the same time |
| `JO_MAX_FS_BACKGROUND_JOBS` | 1 | Files read in the background at the same time (jo_fs_read_file_async()) |
| `JO_FS_MAX_FILES` | 256 | Files of a folder of the CD (20 bytes each): the files after it are not found |

### Settings given to the compiler

A few settings of the engine have no option of their own: give them to the compiler in the makefile
(`CCFLAGS += -DNAME=value`, before the include).

| Setting | Default | Description |
|---------|---------|-------------|
| `JO_VIDEO_BUFFER_SIZE` | 102400 | Bytes of the movie kept in the work RAM while it plays (\ref video.h) |
| `JO_AUDIO_DRIVER_IMA_MAX_RATE` | 48000 | The 68000 decodes the IMA ADPCM up to this rate (samples per second of all the channels), the SH-2 beyond |
| `JO_PROFILE_SAMPLING_BIN_SIZE` | 16 | Bytes of code per counter of the program counter sampling: 2 for a counter per instruction (\ref profile.h) |
| `JO_PROFILE_SAMPLING_BINS` | 16384 | Counters per histogram of the program counter sampling |

### The CD

| Option | Default | Description |
|--------|---------|-------------|
| `JO_GAME_TITLE`, `JO_GAME_VERSION`, `JO_GAME_RELEASE_DATE`, `JO_GAME_MAKER_ID`, `JO_GAME_PRODUCT_NUMBER` | `JO ENGINE`, `V1.000`... | Game information written in the IP.BIN (the boot header of the CD) |
| `JO_GAME_PERIPHERALS` | `J` | The peripherals of the game in the IP.BIN: J pad, A analog, M mouse, K keyboard, S wheel, T multitap, G gun, W RAM cartridge, E 3D pad... |
| `JO_CD_SECTOR_SIZE` | 2352 | 2352: one image of the whole CD (`game.bin`, what the burning tools, the emulators and the SAROO read); 2048: `game.iso` and the audio files |
| `JO_CD_AUDIO_DIR` | `.` | The folder of the CD audio tracks (WAV, 44100 Hz, 16 bits, stereo): in alphabetical order, the tracks 2, 3... |

The files of the `cd` folder are the file system of the CD: 12 characters at most per name (8.3, the build warns about a
longer one), the case ignored. A `cd.sort` file next to the makefile (`./cd/NAME weight` per line) orders the files on
the disc: the files read one after the other are next to each other, the drive doesn't seek between them.

### Compatibility

| Option | Default | Description |
|--------|---------|-------------|
| `JO_PSEUDO_SATURN_KAI_SUPPORT` | 0 | 1: the RAM cartridge module off (the cartridge port holds a Pseudo Saturn Kai cartridge) |
| `JO_COMPATIBILITY_NBG1_BITMAP_AT_INIT` | 0 | 1: the NBG1 bitmap (256 KB of the VDP2 VRAM) allocated by jo_core_init(), as the old versions; else at its first use |

The options removed are ignored (a makefile that still sets them builds the same program): the modules of the backup
memory, of the serial link, of the Video CD card, of the software renderer, of the levels, of the pseudo mode 7 (always
compiled now), and `JO_COMPILE_WITH_FAST_BUT_LESS_ACCURATE_MATH`.

Modules
-------

### Core
| Header | Content |
|--------|---------|
| \ref jo.h | Main header: the only one to include |
| \ref core.h | Initialization, main loop, callbacks, error handler |
| \ref conf.h | Engine configuration (limits, sizes) |
| \ref types.h | Common types (positions, sizes, images, etc) |
| \ref malloc.h | Dynamic memory allocation (jo_malloc(), jo_free()) |
| \ref list.h | Linked list |
| \ref time.h | Ticks, elapsed time and delta time |
| \ref tools.h | Utilities (printf, strings, endianness, etc) |
| \ref math.h | Fixed point numbers, trigonometry, random numbers, vectors and matrices |
| \ref sega_saturn.h | Sega Saturn hardware: registers, addresses, memory map |
| \ref dsp.h | SCU DSP programs (the third processor) |

### Graphics
| Header | Content |
|--------|---------|
| \ref sprites.h | Sprites (VDP1): loading, drawing, scaling, rotation |
| \ref sprite_animator.h | Sprite animations |
| \ref image.h | Image definition and conversion tools |
| \ref tga.h | Truevision Targa (TGA) loader |
| \ref palette.h | 8 bits palettes |
| \ref colors.h | Standard colors |
| \ref vdp2.h | Backgrounds (VDP2): NBG0 to NBG3, RBG0 rotation, line scroll, mosaic, etc |
| \ref background.h | Background helpers |
| \ref vdp2_malloc.h | VDP2 memory allocation |
| \ref vdp1_command_pipeline.h | VDP1 command table, windows, wireframe |
| \ref map.h | Maps of sprites |
| \ref tilemap.h | Maps of tiles made with the Tiled editor, on a scroll screen of the VDP2 (\ref tilemap) |
| \ref tate.h | The vertical screen, the TV on its side (\ref tate) |
| \ref mode7.h | Mode 7 floor |
| \ref 3d.h | 3D meshes, camera, free camera and orbit camera, matrices, texture subdivision, reflection in a floor, slave CPU rendering |
| \ref model.h | 3D models (.JOM files, see \ref model_format) made by `Compiler/COMMON/jo_model.py`, skeletons and poses |
| \ref light.h | Point lights on the static meshes (their gouraud tables): lamps switched, flickering, moving, with shadows, added to the textures or multiplied by pixel (\ref lighting_guide) |
| \ref glow.h | Glows: the halo of light around a lamp (VDP2 layers or the transparency layer), its reflection in a floor |
| \ref light_trails.h | Light trails: the ribbon left behind a moving light |
| \ref box_shadow.h | The shadow of an object on flat ground, hard or soft |
| \ref bump.h | Bump mapping: the relief of a texture lit by the light of the 3D (.JBM materials made by `jo_bump.py`) |
| \ref render_to_image.h | The VDP1 draws into an image: a monitor, a rear-view mirror, a live reflection |
| \ref smooth_camera.h | A view that turns at 60 images per second with the 3D at 30, 20 or 15 |
| \ref transparency.h | Real transparency of the 3D polygons and of the sprites |
| \ref stereo.h | Stereoscopy for anaglyph glasses (`JO_COMPILE_WITH_3D_STEREO_MODULE`) |
| \ref water.h | The sea and its waves, the objects on and under the water |
| \ref sun.h | The sun and its lens flare |
| \ref software_renderer.h | Triangle based software renderer |
| \ref voxel.h | Voxel landscape renderer |
| \ref effects.h | Special effects: particles, flash, fade, shake |
| \ref storyboard.h | Storyboard animations (movements, rotations) |
| \ref font.h | Bitmap fonts |
| \ref video.h | Video player (Sega FILM/CPK) |

### Input, sound and storage
| Header | Content |
|--------|---------|
| \ref input.h | Gamepads, analog pads, mouse, multitap |
| \ref keyboard.h | Keyboard |
| \ref smpc.h | System Management & Peripheral Control |
| \ref audio.h | PCM sounds and CD audio tracks |
| \ref fs.h | CD file system |
| \ref backup.h | Saves (internal memory, cartridge or external device) |
| \ref serial.h | Serial link (Taisen cable) |
| \ref vcd_card.h | VCD card (work in progress) |

### Levels (with the file system)
| Header | Content |
|--------|---------|
| \ref level.h | Levels (.JOL files, see \ref level_format), written by `Compiler/COMMON/jo_level` |
| \ref level_format.h | The sections of a level file |
| \ref scene.h | The scene of a level: its models, its lamps, the reflection in its floor and its collisions loaded and drawn from the file (\ref scene_guide) |
| \ref lamp.h | The lamps of a level: baked or point lights, with their halo and what they do (flicker, pulse, color) |
| \ref cell.h | Cells and portals: the rooms of an inside level, the visibility |
| \ref entity.h | Entities: doors, explosives, triggers, actors (animated models), enemies |
| \ref path.h | The ways through a level for the enemies (\ref path) |
| \ref decal.h | Marks on the walls: impacts, scorch marks, splashes |
| \ref particle.h | Debris and particles that fly and fall |
| \ref weapon.h | Weapons of the player |
| \ref vehicle.h | Vehicles driven by the player |

### Tools
| Header | Content |
|--------|---------|
| \ref console.h | Debug console |
| \ref hitbox.h | Hitboxes and collisions |
| \ref physics.h | Basic physics |
| \ref profile.h | Profiler: the time of the CPUs and of the VDP1 in each frame |
| \ref log.h | Log lines: the last ones on the error screens, the log console of an emulator |

File formats
------------

| Page | Content |
|------|---------|
| \ref model_format | 3D models (.JOM): points, polygons, materials, textures, vertex colors, groups, skeletons and animations |
| \ref level_format | Levels (.JOL): the sections of a level file (terrain, cells and portals, entities, weapons, vehicles, etc) |
| \ref sprite_pack_format | Sprite packs (.JSP) of 16 colors textures with their anchors, and palette files (.JPL) |
| \ref tilemap | Maps of tiles (.JTM) made with the Tiled editor and `jo_tiled.py` |

Guides
------

| Page | Content |
|------|---------|
| \ref texture_perspective_guide | The textures drawn without perspective by the VDP1: what the engine corrects by itself, the settings of a texture, their cost, the size of the quads |
| \ref lighting_guide | The ways to light a game and what each one costs: baked light, color lookup tables, the VDP2, point lights, why the lights that move are used sparingly, glows and shadows |
| \ref scene_guide | The scene of a level: models, lamps, reflection and collisions from a JOL file, how to make the level |
| \ref water_guide | The sea and its waves, the objects on and under the water, the sun and its lens flare (\ref water.h, \ref sun.h) |
| \ref porting_guide | Porting a game from another console or a PC: the order of the work, the traps, the functions that replace the usual calls, a 3D racing game made of triangles and UV |
| \ref memory_guide | The memory of a game: the size of the engine, the low work RAM, the tables, a program too big |
| \ref performance_guide | The settings of the VDP1 on by default (high speed shrink, flat gouraud) and the code in the low work RAM |
| \ref coordinates_3d_guide | The axes of the 3D (Y down, Z into the screen), its units, the angles and the matrices |
| \ref depth_sorting_guide | The draw order of the 3D without depth buffer: the sort keys of the materials, the depth biases (of the game, of the slave CPU, of the reflection, of the instances of a scene), finding a wrong order |
| \ref streaming_guide | Streams, frame buffer and the 2 CPUs on one work |
| \ref cells_gameplay | Walking, marks, echoes, aim and debris in a level of cells |
| \ref tate | The vertical screen (TATE) |
| \ref vdp2_memory_guide | The banks of the VRAM of the VDP2 used by the engine, the blocks of the game, the modes of the color RAM |
| \ref api_index | Every function, macro and type of the engine on one line (generated by `tools/make_api_index.py`): search it before writing a function |

The sources of these pages are in the `Documentation` folder: every Markdown file there is a page of this documentation
(give its first title a label, `# Title {#label}`, to link it from here with `\ref label`). `level_format.md` is
generated from the schema of `Compiler/COMMON/jo_level`.

Samples
-------

The `Samples` folder contains about 65 demos (sprites, 3D, 3D models, lights, lights by pixel and baked lights, environment mapping, chrome, bump mapping,
stereoscopy, cel shading, VDP2 planes, tile maps, mode 7, audio, reverberation, tracker music, video, backup, gamepads, mouse,
keyboard, a first person shooter, C++, etc). They are the best way to learn how
to use each module.

Tools
-----

The Python scripts of `Compiler/COMMON` prepare the assets of a game:

- `jo_model.py`: converts a Wavefront OBJ model (and its textures) into a .JOM file (\ref model_format)
- `jo_gltf.py`: the glTF 2.0 models (.glb, .gltf exported by Blender) with their skeletons, called by `jo_model.py`
- `jo_mesh.py`: writes the .JOM file of a model built by a program in Python (no OBJ file)
- `jo_bump.py`: the bump mapping materials (.JBM) from an image of the colors and an image of the heights (\ref bump.h)
- `jo_pixel_light.py`: the tables of the point lights by pixel (.JPX) from the textures of the models (\ref lighting_guide)
- `jo_sprite_pack.py`: the sprite packs (.JSP) and palette files (.JPL) (\ref sprite_pack_format)
- `jo_tiled.py`: the maps of the Tiled editor (.tmx) into tile maps (.JTM) (\ref tilemap)
- `jo_tracker.py`: the MOD and XM songs into .JOT files for jo_audio_play_song() (\ref audio.h)
- `jo_level`: writes, reads and checks .JOL level files (\ref level_format)
- `jo_map_report.py`: the memory of a game read in its game.map (program, jo_malloc(), engine work area, biggest functions and data, what grew since another build)
- `jo_lz.py`: compresses a file for jo_lz_decompress(); with `-f`, jo_fs_read_file() reads it decompressed (\ref tools.h)
- `scudsp_asm.py` and `scsp_dsp_asm.py`: assemblers of the SCU DSP and of the SCSP DSP

The scripts of `tools` check a game: `slow_calls.py game.elf` lists its functions that call the slow routines of libgcc
(float or double, a division or a shift by a variable count). `pcprof_report.py` reports the instructions where the
CPUs spend their time (the sampling of the profiler, \ref profile.h). `make_api_index.py` writes \ref api_index.
