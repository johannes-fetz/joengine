# Working with the Jo Engine (instructions for coding assistants)

The Jo Engine is a C engine for the Sega Saturn: 2 SH-2 CPUs at 28 MHz **without FPU**, no barrel shifter, 4 KB of cache
each, 2 MB of work RAM, a VDP1 that draws the sprites and polygons (no z-buffer) and a VDP2 for the backgrounds. Code
that is fine on a PC is often 10 to 100 times too slow there. Read this page before writing or porting a game with the
engine. The details are plain Markdown files that any coding assistant can read (Claude Code loads them as the skill
`jo-engine`): `.claude/skills/jo-engine/SKILL.md` and its references (`references/3d.md`: 3D without glitches,
`references/performance.md`, `references/assets.md`, `references/porting.md`, `references/open-world.md`, `references/diagnose.md`).

## 1. Use the engine, don't write it again

- **Before writing any function** (math, lists, collisions, sprites, 3D, files, sound, input, memory, strings), search
  `Documentation/api_index.md` (one line per function, macro and type of the engine, generated from the headers) and the
  header in `jo_engine/jo/`. The engine's version uses the hardware (divider unit, tables, DMA, the 2 CPUs) and is tested.
- The usual needs:

  | Need | Engine |
  |---|---|
  | Numbers with a fraction | `jo_fixed` (16.16): `jo_fixed_mult()`, `jo_fixed_div()`, `jo_int2fixed()`, `JO_FIXED_1`, `JO_FLOAT_TO_FIXED()` for constants |
  | Angles, sin, cos | `jo_angle` (65536 = 360 degrees): `jo_sin_angle()`, `jo_cos_angle()`, `jo_sincos_angle()`, `jo_atan2_angle()`; degrees: `jo_sin()`, `jo_cos()` |
  | Square root, vectors | `jo_sqrt()`, `jo_fixed_sqrt()`, `jo_vector_fixed_length()`, `jo_vector_fixed_normalize()`, `jo_vector_fixed_dot()`, `jo_vector_fixed_cross()` |
  | Min, max, clamp, interpolation | `JO_MIN()`, `JO_MAX()`, `JO_CLAMP()`, `JO_ABS()`, `jo_lerp()` |
  | Random | `jo_random()`, `jo_random_seeded()` |
  | Memory | `jo_malloc()`, `jo_free()`, `jo_memory_usage_percent()`; copies: `jo_memcpy()`, `jo_memset()`, `jo_dma_copy()`, `jo_dma_copy_async()` |
  | Lists | `jo_list_init()`, `jo_list_add()`, `jo_list_foreach()`... |
  | Main loop | `jo_core_init()`, `jo_core_add_callback()`, `jo_core_run()`; errors: `jo_core_error()` (`JO_DEBUG`) |
  | Pad | `jo_is_pad1_key_pressed()`, `jo_is_pad1_key_down()` |
  | Sprites, 2D | `jo_sprite_add_tga()`, `jo_sprite_draw3D()`; a game's 16 colors sprites with their anchors: `jo_sprite_add_pack()`, `jo_sprite_draw_anchored()`; collisions: `jo_hitbox_detection()`; a platform game: `physics.h` |
  | Backgrounds | the VDP2 planes and bitmaps (`vdp2.h`), not big sprites |
  | 3D | `jo_3d_load_model()` (`.JOM`), `jo_3d_model_draw()`, the camera (`jo_3d_camera_*`), the matrices (`jo_3d_push_matrix()`...); skip the objects out of view: `jo_3d_is_bounding_sphere_seen()`, `jo_3d_is_bounding_box_seen()` (long or flat objects, `jo_3d_mesh_get_bounding_box()`); the objects smaller than a pixel are skipped by default (`jo_3d_set_min_screen_size()`); a draw distance that follows the load: `jo_3d_set_auto_depth_limit()` |
  | A camera | walked or flown: `jo_3d_free_camera` (`jo_3d_free_camera_move_with_pad()`); around a target: `jo_3d_orbit_camera`; 2 keys as an input: `jo_input_keys_axis()`; a view that turns at each field (60 per second) with the 3D at 30 or 20: `jo_3d_smooth_camera_begin()` (`smooth_camera.h`) |
  | A room, a hall, a street | the scene of a level (`scene.h`): `jo_3d_scene_load(jo_level_load("X.JOL"))`, `jo_3d_scene_draw()`, `jo_3d_scene_push_out()`: models, lamps, reflection and collisions from the file (`Documentation/scene.md`) |
  | Light | baked in the models first; lamps of a level: `lamp.h`; a flash, a mood: `jo_effect_flash()`, `jo_effect_tint()`; halos: `glow.h`; point lights: `light.h`, multiplied by pixel: `jo_3d_point_lights_set_per_pixel()` (`Documentation/lighting.md`) |
  | Files | `jo_fs_read_file()` (reads the files compressed by `jo_lz.py` as they are) |
  | Sound | `jo_audio_play_sound()`, the CD tracks: `jo_audio_play_cd_track()`, a music streamed: `jo_audio_play_music()`, a song of a tracker: `jo_audio_play_song()` |
  | The second CPU | `jo_core_exec_on_slave()`, `jo_core_wait_for_slave()` |
  | Measures | `JO_COMPILE_WITH_PROFILER_MODULE = 1`, `jo_profile_print()` (`profile.h`) |

- **The assets go through the tools of the engine**, never a file format written by hand:
  `Compiler/COMMON/jo_tools.py` (all the converters for a user without a command line, new projects, `check FOLDER`: what is wrong
  in a project; `Documentation/tools.md`),
  `Compiler/COMMON/jo_prepare.py` (any OBJ made for the Saturn: simplified, a small texture for each polygon; `jo_tools.py` calls it),
  `Compiler/COMMON/jo_model.py` (OBJ + MTL → `.JOM` models, `--check-sort` for the glitches),
  `Compiler/COMMON/jo_mesh.py` (models built by a Python program), `Compiler/COMMON/jo_level` (levels `.JOL`),
  `Compiler/COMMON/jo_photo.py` (textures drawn as photos by a Python program: a relief, its light, its shadows),
  `Compiler/COMMON/jo_soft.py` (soft sprites `.SFT`: a transparency for each pixel, from a PNG with its alpha),
  `Compiler/COMMON/jo_normals.py` (an object that turns, lit by pixel: `jo_lit_sprite_load()`),
  `Compiler/COMMON/jo_relight.py` (a picture lit in N ways: one picture of the VDP2 and N tables of colors, a light by pixel),
  `Compiler/COMMON/jo_pixel_light.py` (the tables of the point lights by pixel, from the textures of the models),
  `Compiler/COMMON/jo_ray.py` (ray traced mirrors, gold and glass for `jo_ray_tracing_load()`, from a text: `Documentation/ray_tracing.md`),
  `Compiler/COMMON/jo_maze.py` (a maze seen in 3D for `jo_vdp2_load_maze()`: its walls, its lamps, its light, from a text and 2 pictures),
  `Compiler/COMMON/jo_sprite_pack.py` (16 colors sprites with their anchors `.SPR`, from images or a Python program),
  `Compiler/COMMON/jo_lz.py` (compression). The formats: `Documentation/model_format.md`, `Documentation/level_format.md`,
  `Documentation/sprite_pack_format.md`. A level drawn by the engine (models, lamps, collisions): `Documentation/scene.md`.
- A feature that the engine doesn't have yet but that any game could use belongs in the engine (`jo_engine/`), with its
  documentation in the header, not copied in each game.

## 2. Performance rules

- **No `float` or `double`**: they are emulated in software by libgcc. The link prints
  `warning: float or double: emulated in software...` with the function that uses them: fix each one with `jo_fixed`.
  Constants: `JO_FLOAT_TO_FIXED(1.5f)` is computed by the compiler.
- **No division or modulo by a variable in a loop** (a call of a slow routine): compute the inverse once, or use
  `jo_fixed_div()` / `jo_fixed_div_start()` + `jo_fixed_div_result()` (the divider unit, in parallel). A power of 2: a
  constant shift.
- **No shift by a variable count** (`x << n`): the SH-2 shifts by 1, 2, 8 or 16 bits only, the compiler calls a routine.
  Use a constant, a table or a multiplication. A signed value shifted right by 6 to 15 or 20 to 30 bits calls one too: an unsigned
  shift, or `jo_shift_right8()`.
- **Products of fixed point numbers**: `jo_fixed_mult()`, or `(long long)a * b` (one instruction): a 32 bits product
  overflows quickly.
- **No allocation in the frame loop**: allocate when a level is loaded, free when it is left.
- **Memory**: the low work RAM (1 MB) is unused unless the makefile has `JO_LOW_WORK_RAM_FOR_MALLOC = 1`; the tables of the
  engine follow `JO_VDP1_MAX_COMMANDS`, `JO_3D_MAX_VERTICES`, `JO_3D_SLAVE_MAX_VERTICES`, `JO_3D_SLAVE_MAX_COMMANDS`,
  `JO_MAX_SPRITE`. See `Documentation/memory.md`.
- **Loadings**: reading the CD is most of their time: compress the data files with `jo_lz.py -f` (read decompressed by
  `jo_fs_read_file()` and `jo_fs_open()`), measure with `jo_fs_get_read_stats()`.
- **The 2 CPUs**: give the slave CPU about half of the work of a frame (`jo_core_exec_on_slave()`). Its stack is small:
  no big local arrays in its jobs. On a console its cache misses cost twice those of the master CPU: work that stays in its cache.
- **The copies** go through the engine (`jo_dma_copy()`...). A game that writes the registers of the SCU DMA by itself: its lists aligned on
  their size (a power of 2), their end read with `JO_SCU_DMA_STATUS_BUSY()`, else a console freezes and no emulator shows it.
- **One mesh per object** in 3D: `jo_3d_mesh_draw()` or a `.JOM` model, not quads drawn one by one with `jo_3d_draw()`
  or `jo_3d_draw_array()` (about 1.7 times slower: each call transforms and prepares on its own). A sprite facing the
  camera: `jo_3d_draw_billboard()` or `jo_3d_draw_standing_sprite()`, about a third of `jo_3d_draw_sprite()`.
- **The VDP1 time is the pixels it walks**, the transparent and off-screen ones too: fewer and smaller polygons and
  sprites, no half transparency on big surfaces (the screen doors instead: `jo_3d_set_mesh_screen_doors()`, MTL
  `jo_screen_doors 1`), reduced copies of the far textures (`jo_3d_set_texture_mipmaps()`), levels of detail and a draw
  distance.
- **Light is baked**: the lamps of a level are computed by its generator in the colors of the corners of the polygons
  (no cost), the ones that flicker or pulse in color lookup tables (`lamp.h`: a few hundred words per frame). A point
  light (`light.h`) that stays where it is costs little; **a point light that moves is computed at each frame on every
  polygon in its reach: one or two at most, small, never for a flash** (`jo_effect_flash()`). The same hall with 7 lamps:
  about 13 ms of each CPU per frame baked, about 29 ms with point lights. See `Documentation/lighting.md`.
- **Static backgrounds on the VDP2** (planes, bitmaps, the 3D planes of `background.h`), not with sprites.
- **The VDP2 and the emulators**: a wrong place in its VRAM, or a table written while the VDP2 reads it, is right in an emulator and wrong on a
  console. Read "What a console does" in `Documentation/vdp2_memory.md` before writing the maps or the depths of a rotation screen.
- **`JO_FRAMERATE`** in the makefile: the game runs every n VBLANK (1: 60 images per second in NTSC, 2: 30, 3: 20).
  Choose the one the game holds everywhere; `jo_core_get_fps()` and `jo_core_get_late_frame_count()` tell if it does.
- **Measure before optimizing**: the profiler gives the time of each CPU and of the VDP1 per frame, the polygons and the
  pixels drawn (`JO_COMPILE_WITH_PROFILER_MODULE = 1`, `jo_profile_print()`); a guess is often wrong.

## 3. 3D without glitches

The VDP1 has no z-buffer: the engine sorts the polygons by one depth each (the painter's algorithm) and draws the whole
texture on each quad (no UV coordinates). Build the models for it:

- quads, not triangles (a triangle squeezes its texture); no polygon laid on another one (same depth: they flicker);
  nothing hidden inside a closed volume; no twisted quads;
- the order of the corners gives the orientation of the texture and the front face (clockwise on the screen);
- big faces next to small objects: cut them, or sort the small object on its nearest point (`jo_sort min` in the MTL;
  without `jo_sort`, `jo_model.py` chooses the sort of each polygon by itself);
- the gouraud doesn't saturate (a channel over 31 wraps around to dark): keep it at most 1.0 on light textures;
- a texture is drawn without perspective on each polygon: the engine cuts the near polygons in parts by itself (bands,
  tiles made in the VRAM left). Keep the tiles of what the camera comes near to (walls, facades, ground, road):
  `jo_subdivision 1` (`SUBDIVISION`), texture widths multiples of 32. `jo_subdivision 2` (`SUBDIVISION_NEAR`) turns
  this correction off: only for quads shorter than the camera is near (1 m quads for a camera 1 m away), or the lines
  of the texture bend next to the camera (the windows of a facade); `jo_mesh.write()` stops on it
  (`check_perspective()`). Never turn a correction off to save time without measuring it and looking at the nearest
  view. All the settings and their cost: `Documentation/texture_perspective.md`;
- check each model with `python3 Compiler/COMMON/jo_model.py --check-sort MODEL.JOM`;
- a scenery (a circuit, a tunnel, buildings, lamps) is made by a Python generator with `Compiler/COMMON/jo_mesh.py`,
  never built in C: its checks stop the build (overlapping quads, folded bands, the painter's sort from the cameras of
  the game, thin lines in the ground textures);
- halos and lights come from the faces that emit light (`jo_mesh.emitters()`), never placed by hand; drawn at the pixel
  in the additive transparency layer, with the walls and the vehicles as masks; the shadows on the ground
  are box shadows (`jo_3d_create_box_shadow()`, 2 polygons). The full rules: `.claude/skills/jo-engine/references/3d.md`.

## 4. Build, run, check

- Build with `compile.bat` / `compile.sh` (or `make`) in the folder of the game, the makefile includes
  `Compiler/COMMON/jo_engine_makefile`. **Fix every warning**, the link warnings too.
- `python3 tools/slow_calls.py game.elf`: the functions that call the slow routines of libgcc (float or double, a
  division or a shift by a variable count). Fix those of the game called at each frame.
- `JO_DEBUG = 1` while developing (an error screen tells what is wrong), `JO_DEBUG = 0` for the release.
- Test in an emulator (`run_with_*.bat`): Mednafen has the timings closest to the console (CPU, VDP1), the other
  emulators are often faster than a Saturn. A console still needs up to 28 % more CPU time than Mednafen: leave a quarter of the frame
  free. What only a console shows (freezes, wrong pictures): `Documentation/emulators_and_console.md`.
- The same sources make a PC program (`compile_pc_executable.bat`, `Documentation/pc.md`). After a change of the engine:
  `python Compiler/COMMON/jo_pc.py --test`; what is only for a PC goes under `#ifdef JO_PC`.
- One game per folder in `Projects/` (copy a sample of `Samples/`: one sample per feature of the engine).

## 5. The version of the engine

- The version of the engine of a game: `JO_ENGINE_VERSION_STRING` in `jo_engine/jo/core.h` (the year, then the
  revision of the engine in this year), `jo_core_get_engine_version()`, the error screens, and the text after "Jo Engine " in `game.bin`
  (`JO_ENGINE_VERSION_MARK`).
- **At the start of a work on a game, and again from time to time on a long one**, compare it with the last version
  published (https://github.com/johannes-fetz/joengine/releases/latest, or `JO_ENGINE_VERSION_NUMBER` in
  `jo_engine/jo/core.h` of the `master` branch). Tell the developer when a newer one exists and what it brings; never
  update the engine of a game without being asked to.
- **A glitch, a crash or a slow down that the rules of this page do not explain**: before working around it in the
  game, look whether a newer version fixes it (the notes of the releases, the history of the file of the engine
  involved). Say so in the report: the version used, the version that has the fix.
- A report of a bug of the engine (https://github.com/johannes-fetz/joengine/issues) gives the version.
