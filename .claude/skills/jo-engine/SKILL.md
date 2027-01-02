---
name: jo-engine
description: Writing, porting or optimizing a Sega Saturn game in C with the Jo Engine. Use the engine API instead of rewriting functions, follow the performance rules of the Saturn (SH-2 without FPU, VDP1, VDP2, 2 CPUs), build 3D models without glitches, convert the assets with the engine tools, and find what slows a game down.
---

# Jo Engine (Sega Saturn)

The Saturn: 2 SH-2 CPUs at 28 MHz without FPU and without barrel shifter (4 KB of cache each), 1 MB of fast work RAM
and 1 MB of slow work RAM, the VDP1 (sprites and polygons, no z-buffer, its own 512 KB of VRAM) and the VDP2 (up to 5
background layers, 512 KB of VRAM). A game written as for a PC is often 10 to 100 times too slow on it. The engine hides
most of the hardware; use it, and follow its rules.

## Workflow

1. **Find before writing.** Search `Documentation/api_index.md` (every function, macro and type of the engine, one line
   each) and the header in `jo_engine/jo/` for what you need. Read the comment of the function in its header: it gives
   the units, the limits and the cost. Look at the sample of the feature in `Samples/`.
2. **Write the game code with the rules below** (fixed point, no allocation per frame, the work shared by the 2 CPUs).
3. **Convert the assets with the tools of the engine** (`references/assets.md`), never by hand.
4. **Build and fix every warning**, including the warnings of the link (a float, a slow routine of libgcc).
5. **Run it in Mednafen** and **measure** with the profiler before and after a change (`references/diagnose.md`). It is
   too fast: on pure computing, a real console has about 78 % of its speed (28 % more time), because it counts too little for
   the products and nothing for the code out of the cache. A frame that must hold on a console leaves a quarter of its time
   free in Mednafen. For the tests only, `JO_GAME_PRODUCT_NUMBER = T-37401G` in the makefile: Mednafen then counts the code
   out of the cache, the biggest part of the difference in a 3D game.
6. A feature that any game could use belongs in the engine (`jo_engine/`, documented in its header), not in the game.
7. **Then test on a console**, or say that it was not done: the emulators show neither its freezes nor most of its wrong
   pictures (`Documentation/emulators_and_console.md`).
8. **After any change of the engine itself, check its PC version**: `python Compiler/COMMON/jo_pc.py --test` (see "The PC
   version" below). The change is not finished before it passes.

## Rules that decide the frame rate

- **No `float` or `double`.** Emulated by libgcc: tens to hundreds of cycles per operation. Use `jo_fixed` (16.16) and
  `jo_angle` (65536 = one turn). Constants: `JO_FLOAT_TO_FIXED(0.5f)`, `JO_DEG_TO_ANGLE(90)` (computed by the compiler).
  The link warns about each function that still uses float: fix them all.
- **No division or modulo by a variable in a loop.** Compute an inverse once, divide by a constant power of 2, or use
  the divider unit: `jo_fixed_div()`, `jo_fixed_div_start()` then `jo_fixed_div_result()` (it computes in parallel).
- **No shift by a variable count** (`x << n`, `1 << k`): a routine call. Constants, tables, multiplications.
- **Fixed point products**: `jo_fixed_mult()` (11 cycles on a console, 6 in Mednafen) or `(long long)a * b`; a sum of products
  in memory: `jo_fixed_dot()` (4 cycles for each product). A 32 bits product of two 16.16 numbers overflows from about
  180 x 180. In a hot loop in assembly, 3 instructions on registers between a product and the read of its result are free, and
  the loop with its data stays under the 4 KB of the cache: Mednafen shows neither gain.
- **Pitfalls of the compiler** (GCC 16 for the SH-2; each one calls a routine or triples a product, check the assembly of the
  hot loops):
  - a right shift of a **signed** value by 6 to 15 or 20 to 30 bits (`x >> 8`) calls a routine; by 1 to 5 it is one instruction
    for each bit, 16 to 19 and 31 are fast. `jo_shift_right8()`, or an unsigned shift when the value is positive: always inline;
  - `(long long)a * b` is one instruction with 32 bits operands. An operand taken from a 64 bits value gives 3 multiplications:
    cast it first (`(long long)(int)(a >> 16) * b`);
  - an integer division by a variable: `jo_int_div()` (the divider unit), not `/`;
  - `python3 tools/slow_calls.py game.elf` lists the functions that call the slow routines of libgcc.
- **No `jo_malloc()` / `jo_free()` in the frame loop**: allocate when a level loads, free when it is left. Check
  `jo_memory_usage_percent()` and `jo_memory_fragmentation()` after a few loads.
- **Data read at each frame in the fast work RAM** (`jo_malloc()` gives it first); `jo_3d_model_use_fast_memory()` for a
  model drawn often. Big data read rarely can go to the slow work RAM.
- **RAM short**: the slow work RAM (1 MB) goes to `jo_malloc()` only with `JO_LOW_WORK_RAM_FOR_MALLOC = 1` in the
  makefile (not when the game writes there by itself at fixed addresses). The tables of the engine are sized for a big
  3D game: `JO_VDP1_MAX_COMMANDS`, `JO_3D_MAX_VERTICES`, `JO_3D_SLAVE_MAX_VERTICES`, `JO_3D_SLAVE_MAX_COMMANDS`,
  `JO_MAX_SPRITE` make them fit the game (measure the busiest scene first: `jo_vdp1_command_count()`). `game.map` shows
  the biggest tables. The allocations of a level: `jo_arena_create()` / `jo_arena_alloc()` / `jo_arena_destroy()`.
  See `Documentation/memory.md`.
- **Both CPUs**: the master CPU runs the game, `jo_core_exec_on_slave()` gives a job to the slave CPU (draw half of the
  scene, compute the physics), `jo_core_wait_for_slave()` waits for it. A job reads the shared data without the cache of
  the other CPU: see the header (`core.h`). The slave stack is small: no big local arrays in its jobs. A work on rows
  (a picture drawn by the CPUs, a decoder, a list of items): `jo_core_split_rows()` shares it and moves the split so that
  both CPUs take the same time. A loop that waits for the other CPU: `jo_cpu_pause()` (no bus access).
  **The slave CPU pays more for the memory** on a console: 20 cycles for a line of the cache (9 for the master), 7 for a write (4).
  Give it computations whose code and data stay in its 4 KB of cache; the long runs of writes go to the master.
- **One mesh per object**: `jo_3d_mesh_draw()` or a JOM model, not quads drawn one by one with `jo_3d_draw()` or
  `jo_3d_draw_array()` (about 1.7 times slower: each call transforms and prepares on its own). An object costs about
  0.15 ms by itself on a console: gather the small ones that stay together in one mesh. A sprite facing the
  camera in 3D: `jo_3d_draw_billboard()` or `jo_3d_draw_standing_sprite()`, about a third of `jo_3d_draw_sprite()`.
- **The VDP1 time is the pixels it walks**, transparent and off-screen pixels included: small sprites and polygons,
  reduced textures far away (`jo_3d_set_texture_mipmaps()`, `jo_mipmaps 1`: also a polygon seen on its edge drawn in the
  mean color of its texture; without them, a pillar seen from the side reads its whole texture on each line), levels of
  detail, a draw distance, no half transparency on big surfaces (screen doors instead). On by default: the high speed
  shrink (`jo_3d_set_high_speed_shrink()`) and the flat gouraud drawn without gouraud
  (`jo_3d_set_uniform_gouraud_skipped()`: off for a model the game tints or lights with the point lights).
- **Don't send what is not seen**: `jo_3d_model_draw()` skips a model out of view by itself (`jo_3d_set_model_culling()`);
  test the other objects before drawing them: `jo_3d_is_bounding_sphere_seen()`, `jo_3d_is_bounding_box_seen()` (tighter
  for long or flat objects, box from `jo_3d_mesh_get_bounding_box()`), or `jo_3d_is_sphere_visible()` in view space.
  The objects smaller than a pixel on the screen are skipped by default (`jo_3d_set_min_screen_size()`, 0 for the far
  lights that must stay a dot). A draw distance: `jo_3d_set_depth_limit()`, or `jo_3d_set_auto_depth_limit(min, max)`
  that shortens it after a late frame and lengthens it slowly (the same for the views of a split screen).
- **The VDP2 draws the backgrounds for free**: scrolling planes, bitmaps, the 3D planes of `background.h`, a sky. Never a
  full screen background made of sprites.
- **3D by the VDP2 alone** (RBG0 with a depth for each pixel, column or line: a maze, a town, a tunnel, a ball): almost free
  when the table of depths never changes, else its cost is to write the table. Never write it while the VDP2 reads it: in the
  VBLANK, or in another bank. RBG1 has one depth per line only. The emulators show none of these errors: read "What a console
  does" in `Documentation/vdp2_memory.md`, and test on a console.
- **Light is baked**: the lamps of a level are computed by its generator in the colors of the corners of the polygons (no cost in
  the game); the ones that flicker, pulse or change color use color lookup tables (`lamp.h`: a few hundred words per frame). A flash
  or a mood is the color offset of the VDP2 (`jo_effect_flash()`, `jo_effect_tint()`), a halo is a glow (`glow.h`). A point light
  (`light.h`) that stays where it is costs little; one that moves is computed at each frame on every polygon in its reach: one or two
  at most, small, never for a flash. The same hall with 7 lamps: about 13 ms of each CPU per frame baked, about 29 ms with point
  lights. Read `Documentation/lighting.md` before adding a light.
- **Copies go through the engine** (`jo_dma_copy()`, `jo_dma_copy_async()`, the functions of the sprites and of the VDP2). A game that
  writes the registers of the SCU DMA by itself: its lists aligned on their size rounded up to a power of 2, and their end read with
  `JO_SCU_DMA_STATUS_BUSY()`, else a console freezes and no emulator shows it (`references/performance.md`).
- **A loading reads the CD**: compress the data files (`jo_lz.py -f`: `jo_fs_read_file()` and `jo_fs_open()` read them
  decompressed); measure with `jo_fs_get_read_stats()` and `jo_core_get_vblank_count()`.
- **A directory of the CD holds at most `JO_FS_MAX_FILES` files for the engine** (256 by default, 20 bytes of the high
  work RAM each): the files after it are not found, without an error in a release build (a game with 320 files stopped
  on a black screen at boot: its first car was after the 256th). Count the files of `cd/` after each build and set
  `JO_FS_MAX_FILES` in the makefile of the game above that count.
- **A frame rate the game holds everywhere**: `JO_FRAMERATE` in the makefile (1 = 60 images per second NTSC, 2 = 30, 3 =
  20; on a PAL console 50, 25, 16.7: a frame of 2 VBLANK is 40 ms, not 33). Check with `jo_core_get_fps()` and
  `jo_core_get_late_frame_count()`, or the line `vbl x100` of the profiler (200 with `JO_FRAMERATE = 2`: held).
- **At `JO_FRAMERATE = 1`, no big texture copied at each frame** (`jo_sprite_replace()`): the VDP1 doesn't draw while its
  VRAM is written, and it has one VBLANK to draw. On a console the bottom of the image goes black (flashes);
  Mednafen doesn't count it by default (`references/diagnose.md`). `jo_core_set_framerate(2)` for that scene, then 1.

Details and the costs: `references/performance.md`.

## Use the engine for

| Need | Engine (search the API index for the others) |
|---|---|
| Fixed point math | `jo_fixed`, `jo_fixed_mult()`, `jo_fixed_div()`, `jo_int2fixed()`, `jo_fixed2int()`, `JO_FIXED_1`; `%k` in `jo_printf()` and `jo_sprintf()` writes a `jo_fixed` (`%.2k`: 2 decimals) |
| Trigonometry | `jo_sin_angle()`, `jo_cos_angle()`, `jo_sincos_angle()`, `jo_atan2_angle()` (tables); degrees: `jo_sin()`, `jo_cos()` |
| Roots, vectors | `jo_sqrt()`, `jo_fixed_sqrt()`, `jo_fixed_log2()` (dB, octaves), `jo_vector_fixed_length()`, `jo_vector_fixed_normalize()`, `jo_vector_fixed_dot()`, `jo_vector_fixed_cross()` |
| Small helpers | `JO_MIN()`, `JO_MAX()`, `JO_CLAMP()`, `JO_ABS()`, `jo_lerp()`, `jo_random()`, `jo_random_range()` and `jo_random_seeded_range()` (min to max, no modulo), `JO_COUNT_OF()`, `jo_wrap_degrees()` and `jo_degrees_difference()` (no % 360: a division of libgcc) |
| Memory | `jo_malloc()`, `jo_free()`, `jo_memcpy()`, `jo_memset()`, `jo_dma_copy()`, `jo_dma_copy_async()`, `jo_malloc_set_slow_memory_first()` (a buffer kept for later, in the slow RAM), `jo_arena_*()` (a level), `jo_malloc_largest_free_block()`, `jo_memory_usage_percent()` |
| Lists | `jo_list_init()`, `jo_list_add()`, `jo_list_remove()`, `jo_list_foreach()` |
| Loop, errors | `jo_core_init()`, `jo_core_add_callback()`, `jo_core_run()`, `jo_core_error()` (with `JO_DEBUG`), `jo_log()` (`JO_COMPILE_WITH_LOG_MODULE = 1`: the last lines on the error screens), `jo_core_get_vblank_count()` (a time without a timer), `jo_core_run_frame()` (a game with its own main loop: a port) |
| Input | `jo_is_pad1_key_pressed()`, `jo_is_pad1_key_down()`, `jo_is_pad1_key_repeated()` (a value in a menu), `input.h` for the other ports and devices |
| 2D | `jo_sprite_add_tga()`, `jo_sprite_draw3D()`, `jo_sprite_draw3D_and_rotate()`, the sprite packs (`jo_sprite_add_pack()`: 16 colors sprites with their anchors, `jo_sprite_draw_anchored()`, `jo_sprite_draw_anchored_turned_fixed()`, `jo_sprite_draw_anchored_scaled_fixed()`), `jo_hitbox_detection()`, `map.h`, `sprite_animator.h`, `physics.h` (a platform game, in `jo_fixed`); `jo_sprite_draw_line()`, `jo_sprite_draw_polyline()`, `jo_sprite_draw_rectangle()` (lines and boxes of the VDP1) |
| Colors of sprites | `jo_sprite_set_lut()` (a palette swap: the same pixels in other colors), `jo_sprite_add_4bits_image()` and `jo_sprite_set_palette_4bits()` (16 colors sprites in sub-palettes of the color RAM), `jo_sprite_set_palette_code()`, `jo_palette_free_from()` (the palettes of a level freed when it is left, like the sprites) |
| Backgrounds | `vdp2.h`, `background.h`, `palette.h`, `tga.h`; `jo_effect_tint()` (the light of a place), `jo_vdp2_blend_sprites_of_priority()` (sprites mixed by the VDP2), `jo_vdp2_start_framebuffer()` (a bitmap drawn by the CPUs: a video, a software renderer); `tilemap.h` (maps of Tiled, `jo_tiled.py --colors16`: tiles of 16 colors, half the VRAM); `jo_vdp2_set_color_ram_mode()` (1024 colors of 24 bits: smooth gradients) |
| 3D by the VDP2 | `jo_vdp2_enable_rotation_screen()` with `jo_vdp2_set_rotation()` (a table of depths of the game, a color added for each pixel: `JO_VDP2_LONG_DEPTH()`, `jo_vdp2_set_depth_colors()`), `jo_vdp2_enable_rotation_pair()` (walls and floor: RBG0 and RBG1) (`Documentation/vdp2_memory.md`) |
| A maze, mirrors by the VDP2 | `maze.h` (`jo_maze.py`, `jo_vdp2_load_maze()`, `jo_vdp2_maze_draw()`), a walk in square cells: `grid.h`; ray traced mirrors, gold and glass: `jo_ray.py`, `jo_ray_tracing_load()` (`Documentation/ray_tracing.md`) |
| 3D | `jo_3d_load_model()`, `jo_3d_model_draw()`, `jo_3d_camera_*()`, `jo_3d_push_matrix()`, `jo_3d_translate_matrix_fixed()`, `jo_3d_rotate_matrix()`, `jo_3d_set_depth_bias()`, `jo_3d_turn_quads_inside_out()` (`JO_3D_CUBE_VERTICES()` is a room: its faces turned inside) |
| 3D looks | fog (`jo_3d_set_fog()`, `jo_3d_set_fog_curve()`), cel shading outline (`jo_3d_create_outline()`, `jo_3d_draw_outline()`), light at the vertices (`jo_3d_model_set_smooth_light()`), `jo_3d_set_tint()`, point lights (`light.h`; a light that multiplies the textures by pixel: `jo_pixel_light.py`, `jo_3d_point_lights_load_per_pixel()`, `jo_3d_point_lights_set_per_pixel()`), glows (`glow.h`), sprites that fade with the distance (`jo_3d_set_fade_distances()`), a mirror (`jo_3d_set_mirror()`), chrome or car paint reflections (`jo_3d_set_mesh_environment()` with the picture of a mirror ball, `jo_3d_set_mesh_polygon_environment()` or `jo_3d_set_mesh_all_polygons_environment()`; no facets: `jo_3d_set_mesh_environment_smooth()`; a texture kept under the reflection, a metallic paint, no polygon more: `jo_3d_model_set_varnish()`, `jo_3d_set_mesh_polygon_varnish()`; a paint almost a mirror: `jo_3d_set_mesh_environment_mirror()`, its details in a second mesh over it, its picture and its colors, mirror or thick varnish: `jo_environment.py`, many objects with one picture in their own colors: `jo_3d_model_share_mirror()` with `jo_sprite_add_lut()` (6 cars of a race on the 2 CPUs, a simpler mesh for the far ones: `Projects/demo - 3D car`); the scene reflected live in low resolution: `jo_3d_render_to_image_init()`, `jo_3d_set_mesh_environment_live()`, `jo_3d_draw_environment_reflection()` each frame with a cheaper copy of the scene), bump mapping (`bump.h`: a JBM texture made by `jo_bump.py`, `jo_bump_mesh_create()`, `jo_bump_mesh_light()` each frame), red and cyan glasses (`stereo.h`, `JO_COMPILE_WITH_3D_STEREO_MODULE = 1`: `jo_3d_stereo_enable()` after the textures are loaded, `jo_3d_stereo_draw()` with the function that draws the 3D, `jo_3d_stereo_set_depth()`, `jo_3d_stereo_set_glasses()`), a split screen (`jo_3d_select_window()`, `jo_3d_window()`, `jo_3d_set_windows_apart()`) |
| Cameras | `jo_3d_free_camera` (a walk, a fly: `jo_3d_free_camera_move_with_pad()`), `jo_3d_orbit_camera` (around a target), `jo_input_keys_axis()` (2 keys as an input) |
| A level drawn by the engine | `scene.h`: `jo_3d_scene_load(jo_level_load("X.JOL"))`, `jo_3d_scene_draw()`, `jo_3d_scene_draw_glows()`, `jo_3d_scene_draw_end()`, `jo_3d_scene_push_out()`: models, lamps, reflection and collisions from the JOL file (`Documentation/scene.md`) |
| Light, shadows | `lamp.h` (the lamps of a level, baked or not), `glow.h` (halos), `light.h` (point lights), `jo_effect_flash()`, `jo_effect_tint()`, `jo_3d_light()`, `light_trails.h` (`Documentation/lighting.md`); a shadow on the ground: **a box shadow by default** (`box_shadow.h`: `jo_3d_create_box_shadow()`, `jo_3d_box_shadow_place()`, `jo_3d_box_shadow_draw()`: 2 polygons; on a ground of the VDP2, `jo_3d_box_shadow_set_on_screens()`). Only when asked for: a soft edge (`jo_3d_create_soft_box_shadow()`), the exact outline of a model (`jo_3d_model_make_shadow()` and `jo_3d_place_shadow_matrix()`: as many polygons as its model) |
| Sprites with a light or a transparency by pixel | soft sprites (smoke, light: `jo_soft.py`, `jo_sprite_enable_soft()`, `jo_sprite_load_soft()`), an object that turns lit by pixel (`jo_normals.py`, `jo_lit_sprite_load()`, `jo_lit_sprite_light()`) |
| 3D animation | `jo_3d_model_get_pose()`, `jo_3d_pose_blend()`, `jo_3d_model_draw_pose()` (skeletons), `jo_3d_model_draw_morph()` (vertex animations); an object that turns into another one, expressions, a wave on a surface: `jo_3d_model_create_shape()` or `jo_3d_create_mesh_shape()`, then `jo_3d_mix_mesh_shapes()` at each frame (the normals and the reflections follow) |
| Levels, entities | `level.h`, `cell.h` (rooms and portals), `entity.h`, `water.h`, `light.h` |
| First person in cells | walking with gravity, sliding along the walls (`jo_cells_walker_move()`, `jo_cells_walker_fall()`), lines of sight (`jo_cells_is_line_clear()`, `jo_line_clear_function`), ways of the enemies (`path.h`: `jo_path_build()`), marks on the walls (`decal.h`), echo per room (`jo_audio_set_cell_reverbs()`), positioned sounds (`jo_audio_set_listener()`, `jo_audio_set_sound_position()`), camera view and world (`jo_3d_view_to_world()`, `jo_3d_world_to_view()`), auto aim (`jo_entities_auto_aim()`), entities shared by the 2 CPUs (`jo_entities_auto_slave_share()`). See `Documentation/cells_gameplay.md` and `Documentation/path.md` |
| Debris, particles | `particle.h`: blood, shards, caps thrown with gravity, a spin and a floor (`jo_particle_add()`, `jo_particles_update()`), drawn by the game |
| Files | `jo_fs_read_file()` (reads the files compressed by `jo_lz.py`), `jo_fs_open()` for streaming, `jo_fs_records_open()` and `jo_fs_records_read()` (records read ahead while the game runs, a frame never waits for the drive), `jo_fs_get_read_stats()` (the time of a loading); names of 12 characters at most, the case ignored, `jo_fs_read_part_async_ptr()` (a part of a pack read in the background: the chunks of an open world) |
| Sound | `jo_audio_load_wav()`, `jo_audio_load_pcm()`, `jo_audio_play_sound()`, `jo_audio_play_sound_on_channel()`, `jo_audio_set_channel_sample_rate()` (pitch), `jo_audio_random_sample_rate()` (a sound played again does not sound repeated), `jo_audio_play_music()` (a WAV streamed, PCM or IMA ADPCM), `jo_audio_set_music_volume()`, `jo_audio_play_cd_track()`, `jo_audio_stream_open()` and `jo_audio_stream_write()` (a ring of samples fed by the game: the sound of a video, voices); with `JO_COMPILE_WITH_AUDIO_DRIVER_MODULE = 1` the 68000 decodes the IMA ADPCM (`JO_AUDIO_DRIVER_IMA_MAX_RATE`); with `JO_COMPILE_WITH_AUDIO_DSP_MODULE = 1` the echo of a room: `jo_audio_set_reverb()`, `jo_audio_reverb_presets`, `jo_audio_get_reverb_response()` (dry sounds: less sound RAM) |
| Tracker music (MOD, XM) | `JO_COMPILE_WITH_AUDIO_TRACKER_MODULE = 1`: `jo_tracker.py`, `jo_audio_load_song()`, `jo_audio_play_song()`: played by the 68000 from the sound RAM, no read of the CD during the game |
| A 3D view in a texture | `render_to_image.h` (`jo_3d_render_to_image_init()`) |
| A view that turns at 60 images per second with the 3D at 30, 20 or 15 | `smooth_camera.h`: `jo_3d_smooth_camera_enable(jo_3d_smooth_camera_get_margin(turn, fields))` once, the 3D between `jo_3d_smooth_camera_begin(yaw, pitch)` and `jo_3d_smooth_camera_end()`. The turns only, not the steps; what is drawn with the 3D slides too: the gauges and texts on the VDP2. A sky that follows: `jo_3d_smooth_camera_set_background()`. Not with RBG0, the transparency layer or the render to image |
| Video | `JO_COMPILE_WITH_VIDEO_MODULE = 1`: `jo_video_open_file()` (Sega FILM, Cinepak), `jo_video_play()`, then `jo_sprite_draw3D()` of `jo_get_video_sprite()` at each frame (the id changes). At any `JO_FRAMERATE`: the images late are skipped, the sound stays on time. With a stop callback, all the sprites are freed at the end: load them again in it |
| Save | `backup.h` |
| Screen | `JO_SCREEN_WIDTH`, `JO_SCREEN_HEIGHT`, `jo_core_set_screen_resolution()`; the TV on its side: `JO_COMPILE_WITH_TATE_MODULE = 1`, `jo_tate_set()` (`Documentation/tate.md`) |
| Two consoles | `modem.h` (NetLink, Sega Saturn Modem: `jo_modem_init()`, then `jo_modem_update()` at each frame), `serial.h` |
| The game on a PC | the same sources as a program for Windows or Linux: `compile_pc_executable.bat` (`Documentation/pc.md`) |
| Profiling | `JO_COMPILE_WITH_PROFILER_MODULE = 1`, `jo_profile_begin()`, `jo_profile_end()`, `jo_profile_print()`; the hot instructions: `jo_profile_sampling_start()` with `JO_PROFILE_SAMPLING_BIN_SIZE=2`, then `tools/pcprof_report.py`; the memory of the program: `Compiler/COMMON/jo_map_report.py game.map` |

## 3D without glitches (short)

The VDP1 has no z-buffer: the engine draws the polygons from the farthest to the nearest, one depth per polygon, and
maps the whole texture on each quad. So: quads rather than triangles, no polygon laid on another one, no polygon going
through another one (its part inside the other is seen, then hidden, as the camera moves: `jo_mesh.check_crossing()`;
a generator puts and cuts its objects on the ground as it is drawn, `jo_mesh.GroundHeights` and
`jo_mesh.trim_to_ground()`), nothing hidden inside a volume, the corners in order (they orient the texture and the face), the right sort for the small parts, a
gouraud that never goes over 1.0 on light textures, the big textured quads near the camera drawn in parts (a polygon cut
by the near plane or the screen otherwise fans its texture out), the lines of the ground as bands of their own. No face
turned toward the inside of a volume (its back outside: a hole) and no face never seen (inside a part, against another
face): `jo_model.py` and `jo_mesh.write()` remove the faces never seen, the generator checks each whole object with
`jo_mesh.check_volume()`, `jo_model.py --check-hidden` checks a JOM file. The order of the polygons is
checked by the tools, from all around the model: the converter chooses the sorts, `jo_mesh.write()` refuses a model where a polygon hides
another one in front of it (`Mesh.choose_sorts()` chooses them in a generator). A model made any other way: `jo_model.py --check-sort`. A scenery is made by a Python generator (`jo_mesh.py`, its checks stop the build), never built in C; its
halos come from the faces that emit light, drawn in the additive transparency layer with masks. Details:
`references/3d.md`.

The VDP1 draws a texture without perspective on each polygon: the engine cuts the near ones in parts by itself. The walls, the ground
and the road keep `jo_subdivision 1` and texture widths multiples of 32 (`references/3d.md`, `Documentation/texture_perspective.md`).
**A setting that gives up a correction of the picture to save time** (the subdivision off, a shorter draw distance, a far model used
nearer) is a trade, not a fix: measure what it saves on the engine of today, and look at the nearest view the camera can have.

## Open world (short)

A map where the player goes anywhere (a city, a country) is cut in small chunks (32 m) from its first version and read
from the CD around the player: rings of chunks per level of detail (near, far, very far), fixed slots, one pack file
with its parts on whole sectors (`jo_fs_read_part_async_ptr()`, the parts that follow on the disc read together), one
model created per frame, the nearest first. Nothing whose size follows the size of the map in RAM or VRAM: the map can
grow 10 times. The view distance is what the frame rate leaves after the detail: short, fog on its end over the far
models only, the chunks entering inside the fog. Details: `references/open-world.md`.

## The version of the engine

`JO_ENGINE_VERSION_STRING` and `JO_ENGINE_VERSION_NUMBER` in `jo_engine/jo/core.h` (the year, then the revision),
`jo_core_get_engine_version()`, the error screens, and the text after "Jo Engine " in `game.bin`. What each version brings and breaks:
`CHANGELOG.md`.

- At the start of a work on a game, compare its version with the last one published
  (https://github.com/johannes-fetz/joengine/releases/latest). Tell the developer when a newer one exists and what it brings. Never
  update the engine of a game without being asked to.
- A glitch, a crash or a slow down that the rules here do not explain: look whether a newer version fixes it before working around it
  in the game, and say in the report which version is used and which one has the fix.
- No access to the network: say that the check was not done.

## The PC version

The Saturn and the PC share the same sources. What is only for a PC is under `#ifdef JO_PC`, or behind a macro of `jo_engine/jo/pc.h` that is
nothing on the Saturn. The hardware in software is in `jo_engine/pc`. A game has nothing to do. For a change of the engine:

- a change that must not be seen: `python Compiler/COMMON/jo_pc.py --test --before` first (it keeps the pictures), `--test` after. The
  sample of the feature too: `--test "3D water"`. A change used everywhere: `--test all`;
- new assembly, or a register used in a new way: its version in C under `#ifdef JO_PC` beside it;
- a loop that waits for the hardware: `jo_cpu_pause()` or `JO_HARDWARE_WAIT()` in it (else the test says "STUCK");
- a new use of the VDP1, of the VDP2 or of the sound chip: `jo_engine/pc` has to know it;
- a new sample or a new module: add it to `TESTED` in `jo_pc.py` when no sample there uses it;
- never correct a game or a sample for the PC: the tool has to do it.

It says nothing about the speed of the Saturn: a scene too heavy for it is smooth on a PC.

## References

- `references/performance.md`: the costs of the CPUs, of the memories, of the loadings, of the VDP1, of the VDP2 and of the DMA, and
  how to share the work between the 2 CPUs.
- `references/3d.md`: models, textures, sorts, levels of detail, terrains, transparency, checks.
- `references/open-world.md`: a map read around the player (chunks, rings, pack file), the view distance and the detail.
- `references/assets.md`: the tools of the engine (models, levels, images, sounds, compression) and the CD.
- `references/porting.md`: porting a game from another platform (C, C++, a PC engine) to the Jo Engine.
- `references/diagnose.md`: a game too slow, a crash, a glitch: what to measure and where to look.

## Keeping this skill right

This skill is in the repository of the engine (`.claude/skills/jo-engine`). A change of the engine that changes a rule
here (a new function to use, a new limit, a new warning) updates this skill in the same change. Keep it generic: rules
that apply to any game, not the history of how they were found.
