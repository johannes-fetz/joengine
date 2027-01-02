Porting a game to the Jo Engine {#porting_guide}
================================

A game written for another console or for a PC runs on the Saturn once its loop, its files, its graphics, its sound and
its input go through the engine, and once its arithmetic suits the CPUs of the Saturn. This guide gives the order of the
work, the traps that cost the most time, and the functions of the engine that replace the usual calls of the other
platforms.

## 1. The order of the work

1. **Build it as it is.** Put the sources in `SRCS` (`.c` and `.cpp`), replace `main()` by `jo_main()` and the loop by a
   callback (section 3). Keep the `float` at first: the game runs, slowly. The link lists every function that uses the
   float emulation (`JO_LINK_WARNINGS = 1`, the default): that list is the work to do.
2. **Make it show something.** The files through `jo_fs`, the images through the sprites, the input through the pad.
   `jo_log()` (`JO_COMPILE_WITH_LOG_MODULE = 1`) writes what the game does: the last lines are on the error screens.
3. **Replace the floats** by `jo_fixed` (16.16) and `jo_angle` (65536 per turn), the hot functions first (the
   profiler: `JO_COMPILE_WITH_PROFILER_MODULE = 1`, `jo_profile_begin()`).
4. **Fit the memory**: `python3 Compiler/COMMON/jo_map_report.py game.map` gives what the program takes in the high
   work RAM and what is left to `jo_malloc()` (\ref memory_guide).
5. **Share the work** between the 2 CPUs (`jo_core_exec_on_slave()`), then hold a frame rate (`JO_FRAMERATE`,
   `jo_core_get_late_frame_count()`).
6. **Check in Mednafen** with a real BIOS: its timings are close to a console.

## 2. The traps

| Trap | On the Saturn | What to do |
|------|---------------|------------|
| Byte order | Big endian (the SH-2). The PlayStation, the GBA, the Nintendo DS and the PCs are little endian | Convert the files at build time (the tools of the engine write big endian), or `jo_swap_endian_short()`, `jo_swap_endian_int()` while reading |
| Floats | No FPU: a `float` operation takes tens to hundreds of cycles | `jo_fixed`, `jo_fixed_mult()`, `jo_fixed_div()`, `JO_FLOAT_TO_FIXED()` for the constants |
| Fixed point | 16.16 (`JO_FIXED_1` = 65536). The PlayStation uses 4.12 (4096 = 1.0) | 4.12 to 16.16: multiply by 16 (`x * 16`, a shift of a constant) |
| Angles | `jo_angle`: 65536 per turn (`JO_ANGLE_TURN`, `JO_DEG_TO_ANGLE()`). 4096 per turn on the PlayStation | multiply by 16 |
| Divisions and shifts | No barrel shifter, a division of 32 bits takes 39 cycles: a shift or a division by a variable calls a routine | Constants, an inverse computed once, `jo_fixed_div_start()` then `jo_fixed_div_result()` |
| 3D axes | X to the right, Y down, Z into the screen (\ref coordinates_3d_guide) | Change the sign of Y of the models and of the camera of a game with Y up |
| No z-buffer | The VDP1 draws the polygons from the farthest to the nearest: one depth per polygon | Quads, no polygon laid on another one; `jo_mesh.write()` and `jo_model.py --check-sort` check the order |
| Textures | The VDP1 maps the whole texture on each quad (no UV), its width a multiple of 8 | A texture per material: a texture atlas cut into textures of their own; `jo_model.py` uses the UV only to turn the texture on the quad |
| Memory | 1 MB of fast work RAM, 1 MB of slow work RAM, 512 KB for the VDP1 (textures and commands), 512 KB for the VDP2 | \ref memory_guide; big data in files read when needed |
| 2 CPUs and their caches | Each SH-2 has its 4 KB cache: what one CPU writes, the other one may not see | `JO_SHARED()` for the data shared, `jo_cpu_cache_purge()` after code written in RAM |
| The CD | 8.3 names (12 characters), a read takes time (2x drive: about 300 KB per second, a seek 100 to 300 ms) | Names converted at build time; files compressed (`jo_lz.py -f`); data read while a loading screen is shown |
| Stack | 16 KB for the master CPU, less for the slave CPU | No big local arrays: static, or `jo_malloc()` when a level loads |

## 3. The functions of the engine

### The program and its loop

| Usual call | Jo Engine |
|------------|-----------|
| `main()` | `jo_main()`: `jo_core_init()`, the loading, `jo_core_add_callback(draw)`, `jo_core_run()` |
| `while (running) { update(); draw(); vsync(); }` | the callback of `jo_core_run()` is called once per frame; a game that keeps its own loop calls `jo_core_run_frame()` |
| `VSync()`, `SDL_Delay()`, the frame rate | `JO_FRAMERATE` in the makefile (1: 60 FPS, 2: 30 FPS), `jo_core_get_fps()` |
| A clock (`SDL_GetTicks()`, `clock()`) | `jo_core_get_vblank_count()` (1/60 s, 1/50 s in PAL) |
| `rand()`, `srand()` | `jo_random()`, or `jo_random_seeded()` and `jo_random_seeded_range()` for a sequence of its own |
| `printf()` to a console, `assert()` | `jo_log()`, `jo_printf()` on the screen, `jo_core_error()` (stops with a message, `JO_DEBUG`) |
| Threads | `jo_core_exec_on_slave()`, `jo_core_wait_for_slave()` |

### The memory and the files

| Usual call | Jo Engine |
|------------|-----------|
| `malloc()`, `free()`, `memalign()` | `jo_malloc()`, `jo_free()`, `jo_malloc_aligned()` (not in the loop of each frame) |
| `memcpy()`, `memset()` | `jo_memcpy()`, `jo_memset()`, `jo_dma_copy()` for the big copies |
| `fopen()` + `fread()` of a whole file | `jo_fs_read_file()` (a file compressed by `jo_lz.py -f` comes back decompressed) |
| A file built into the program (`bin2c`, `incbin`, `xxd -i`) | `#embed "file"` in an array, C and C++: small data only, it stays in the high work RAM (\ref memory_guide) |
| `fread()` in parts, `fseek()` forward | `jo_fs_open()`, `jo_fs_read_next_bytes()`, `jo_fs_read_exact()`, `jo_fs_seek_forward()`, `jo_fs_close()` |
| Records read while the game runs | `jo_fs_records_open()`, `jo_fs_records_read()` (\ref streaming_guide) |
| The save files | `jo_backup_save_file_contents()`, `jo_backup_load_file_contents()` (\ref backup.h) |

### 2D

| Usual call | Jo Engine |
|------------|-----------|
| Load an image, a texture | `jo_sprite_add_tga()`, `jo_sprite_add_pack()` (16 colors sprites with their anchors), `jo_sprite_add_4bits_image()` |
| Blit, draw a sprite | `jo_sprite_draw3D()`, `jo_sprite_draw3D_and_rotate()`, the sprite packs (`jo_sprite_draw_anchored()`) |
| Hardware sprites, OAM (Mega Drive, SNES, GBA, Neo Geo) | Sprites of the VDP1: no limit per line; a palette swap: `jo_sprite_set_lut()` |
| Tile maps, background layers | The scroll screens of the VDP2: `jo_tilemap_load()` (maps of the Tiled editor, `jo_tiled.py`), `jo_tilemap_show_layer()`, `jo_tilemap_move_layer()`, `jo_tilemap_set_tile()` (\ref tilemap) |
| A background image | `jo_set_background_tga()`, `jo_set_background_sprite()`, `jo_move_background()` |
| Raster effects (H-blank) | `jo_vdp2_enable_nbg1_line_scroll()`, `jo_vdp2_set_line_colors()`, `jo_vdp2_enable_line_color()` |
| Palettes | `jo_create_palette()`, `jo_palette_set_colors()`; 9 bits (Mega Drive) or 15 bits (SNES, GBA) colors: `JO_COLOR_RGB()` |
| A frame buffer drawn by the CPU (DOS, a software renderer) | `jo_vdp2_start_framebuffer()` (8 or 16 bits per pixel), `jo_core_split_rows()` to draw it with both CPUs |

### 3D

| Usual call | Jo Engine |
|------------|-----------|
| A matrix stack (`glPushMatrix()`, GTE matrices) | `jo_3d_push_matrix()`, `jo_3d_pop_matrix()`, `jo_3d_translate_matrix_fixed()`, `jo_3d_rotate_matrix_angle()`, `jo_3d_set_scale_fixed()` |
| The camera, the projection | `jo_3d_camera_set_viewpoint()`, `jo_3d_camera_set_target()`, `jo_3d_camera_look_at()`, `jo_3d_set_perspective()` |
| Draw a mesh (an ordering table, `glDrawArrays()`) | `jo_3d_mesh_draw()`, `jo_3d_model_draw()`: the engine transforms, lights, clips and sorts |
| Models (OBJ, glTF) | `jo_model.py` (OBJ, glTF with skeletons) then `jo_3d_load_model()` (\ref model_format) |
| Lights, fog | `jo_3d_light()`, `jo_3d_set_fog()` (`JO_COMPILE_WITH_3D_FOG_MODULE`) |

### Sound and input

| Usual call | Jo Engine |
|------------|-----------|
| Play a sound | `jo_audio_load_pcm()`, `jo_audio_play_sound()` |
| Music streamed from a file | `jo_audio_play_music()` (WAV, IMA ADPCM) |
| Tracker music (MOD, XM) | `jo_tracker.py`, `jo_audio_play_song()` (`JO_COMPILE_WITH_AUDIO_TRACKER_MODULE`) |
| CD audio tracks | `jo_audio_play_cd_track()` |
| Keys, buttons | `jo_is_pad1_key_pressed()` (held), `jo_is_pad1_key_down()` (just pressed); the other ports: `jo_is_input_key_pressed()` |
| Analog sticks, wheel | `jo_get_input_axis()` |

## 4. From each platform

### SGL (Saturn games of the 90s)

The fixed point (`FIXED`) and the angles (`ANGLE`) are the same as the ones of the engine: `jo_fixed` and `jo_angle`.

**Without changing the calls**: `JO_COMPILE_WITH_SGL_MODULE = 1` in the makefile. `jo/jo.h` then gives the names of the SGL too
(`slPutPolygon()`, `slTranslate()`, `slSynch()`, `slDispSprite()`, `slPrint()`, `PDATA`, `ATTRIBUTE()`...) on the functions of the
engine, without the SGL itself: the game runs on the Saturn, and on PC with `compile_pc_executable.bat`. Made first for the games
written with a version of the engine that was on the SGL (before November 2026). See `Samples/demo - SGL names`.

- `#include <jo/jo.h>` in place of the headers of the SGL. The members of the models have both names: `mesh->data.attbl[0].atrb` is
  `mesh->data.attributes[0].draw_mode`.
- All the names of the library, but two kinds listed below: matrices, models, lights, sprites, cells, bitmaps, rotation, windows,
  mixed colors, events, sounds, pads. A game that starts with `ss_main()` and `slInitSystem()` keeps them: `ss_main()` is `jo_main()`.
- The textures: the table given to `slInitSystem()`, copied by the game at `SpriteVRAM` + `CGadr` * 8 from `0x10000` (then all the memory
  of the VDP1 for the textures is the one of the game: no `jo_sprite_add()`); or `JO_NULL` and the sprites of the engine
  (`jo_sprite_add_tga()`...), the number of a texture is then the id of its sprite.
- The VDP2: the addresses of the game work as they are (cells, maps, tables). The text of `slPrint()` stays at `CGN01_RAM` and
  `NBG0_MAP`. The back color is the only one whose place is chosen by the engine.
- A main loop with `slSynch()` works as it is, in a callback too (a menu, a pause).
- `slPutPolygonX()` lights each point from its normal, the light in the space of the camera.
- The 352 and 704 pixels modes: `JO_SCREEN_WIDTH` in the makefile. The images shown when they are ready (`slDynamicFrame()`):
  the engine does it by itself from `JO_FRAMERATE = 2`, and with `JO_FRAMERATE_DYNAMIC = 1` for a game at 1 field. The sounds: `JO_COMPILE_WITH_AUDIO_MODULE = 1`, the models: `JO_COMPILE_WITH_3D_MODULE = 1`.
- The date and the language of the console: `Smpc_Status->rtc` and `slSetDateTime()`, `slSetLanguage()` and `slSetSmpcMemory()`, on
  `jo_setdate()` and `jo_set_current_language()`. On a PC they are those of the game only, never those of the computer.
- The maps of `slExtendScroll()`: `#include <jo/sgl_macro.h>` in the files that hold them, in place of `sl_macro.h` (its names are short
  words, `Set()`, `Copy()`..., `jo/jo.h` doesn't give them).
- Close, not the same: `slSetDepthTbl()` is a fog to black or to white (`JO_COMPILE_WITH_3D_FOG_MODULE = 1`), the pan of `slCDDAOn()` is
  not used, `slGetFrameData()` reads the image on the Saturn only.
- Nothing is played by `slBGMOn()`, `slSequenceOn()` and `slSoundRequest()`: their music needs the sound driver and the tone banks of
  the library. They compile and answer `FALSE`. Instead: `jo_audio_play_music()`, `jo_audio_play_song()`, a track of the CD.
- A game that reads or writes the registers and the frame buffer of the VDP1 by itself has these parts to check: to draw in an image,
  `jo_3d_render_to_image_init()` (`render_to_image.h`).
- Not there, the compiler lists them: `SetCDFunc()`, the registers of the DMA (`DMA_ScuSetPrm()`, `DMA_CpuStart()`...:
  `slDMACopy()`), and the other libraries, `GFS` (`fs.h`) and `CDC`.

| SGL | Jo Engine |
|-----|-----------|
| `slInitSystem()`, `slSynch()` | `jo_core_init()`, the callback of `jo_core_run()` |
| `slPushMatrix()`, `slPopMatrix()`, `slTranslate()`, `slRotX()`, `slRotY()`, `slRotZ()`, `slScale()` | `jo_3d_push_matrix()`, `jo_3d_pop_matrix()`, `jo_3d_translate_matrix_fixed()`, `jo_3d_rotate_matrix_angle_x()`, `jo_3d_rotate_matrix_angle_y()`, `jo_3d_rotate_matrix_angle_z()`, `jo_3d_set_scale_fixed()` |
| `slPutPolygon()` | `jo_3d_mesh_draw()` |
| `slPerspective()` | `jo_3d_set_perspective()` |
| `slSin()`, `slCos()`, `slTan()`, `slMulFX()`, `slDivFX()` | `jo_sin_angle()`, `jo_cos_angle()`, `jo_tan_angle()`, `jo_fixed_mult()`, `jo_fixed_div()` |
| `toFIXED()`, `DEGtoANG()` | `JO_FLOAT_TO_FIXED()`, `JO_DEG_TO_ANGLE()` |
| `slConvert3Dto2D()` | `jo_3d_point_to_screen()` |
| `slRotAX()` | `jo_3d_rotate_matrix_axis()` |
| `slInitBitMap()`, `slBMLine()`, `slBMBox()`, `slBMBoxFill()`, `slBMCircle()` | `jo_vdp2_set_nbg1_8bits_bitmap()`, `jo_vdp2_draw_bitmap_nbg1_8bits_line()`, `jo_vdp2_draw_bitmap_nbg1_8bits_rect()`, `jo_vdp2_fill_bitmap_nbg1_8bits_rect()`, `jo_vdp2_draw_bitmap_nbg1_8bits_circle()` |
| `slPrint()` | `jo_printf()` |
| `slSlaveFunc()`, `slCashPurge()`, `slDMACopy()` | `jo_core_exec_on_slave()`, `jo_cpu_cache_purge()`, `jo_dma_copy()` |
| `slLineColTable()`, `slLineColDisp()` | `jo_vdp2_set_line_colors()`, `jo_vdp2_enable_line_color()` |
| `slRandom()` | `jo_random()` |
| `Smpc_Status->rtc`, `slSetDateTime()` | `jo_getdate()`, `jo_setdate()` |
| `slGetLanguage()`, `slSetLanguage()` with `slSetSmpcMemory()` | `jo_get_current_language()`, `jo_set_current_language()` |

### PlayStation

- 4.12 fixed point and 4096 angles: multiply by 16; little endian files: convert them at build time.
- The ordering tables and the GTE: the engine sorts the polygons and transforms the vertices (`jo_3d_mesh_draw()`).
- TIM images: into TGA (an image editor), then `jo_sprite_add_tga()` or a sprite pack. TMD models: into OBJ (a
  modeling tool), then `jo_model.py`. VAG sounds: into WAV, then PCM.
- The PlayStation maps a part of a texture page (UV); the VDP1 the whole texture on each quad: the parts of a page used
  by the faces cut into textures of their own, before the conversion of the model.
- A 3D game (triangles, UV, colors per vertex, an ordering table): section 6.

### 2D consoles (Mega Drive, SNES, GBA, Neo Geo)

- The tiles of 8 x 8 pixels in 4 bits per pixel: the cells of the VDP2 are 8 x 8 too, the tile maps take them
  (16 colors per tile, \ref tilemap). Planar formats (SNES): into packed pixels at build time.
- The sprites: no limit per line on the VDP1, a frame is a texture of a sprite pack.
- The H-blank effects: the line scroll and the line colors of the VDP2.

### PC and DOS

- A game that draws its frame in memory: `jo_vdp2_start_framebuffer()` gives a frame buffer of the VDP2 (8 or 16 bits
  per pixel), drawn by both CPUs (`jo_core_split_rows()`).
- The files read with `fopen()`: `jo_fs_read_file()` or `jo_fs_open()`; their names in 8.3.
- The C++ games: `.cpp` in `SRCS`, compiled in C++23; the templates of the standard library (`<vector>`,
  `<algorithm>`, `std::expected`, `std::flat_map`...), no exceptions and no RTTI (see the makefile).

## 5. Debug and measure

- `jo_log()` (`JO_COMPILE_WITH_LOG_MODULE = 1`): the last lines on the error screens, also in the log console of the
  Kronos emulator with its development cartridge (`JO_LOG_TO_EMULATOR = 1`, \ref log.h). Off: no code, the calls stay.
- `JO_DEBUG = 1`: the checks of the engine, the error screen, the screen of a CPU exception (PC and PR: find them in
  `game.map`).
- `python3 Compiler/COMMON/jo_map_report.py game.map`: the memory of the program, its biggest functions and data;
  `--compare old/game.map`: what grew.
- The profiler (\ref profile.h): the time of the CPUs and of the VDP1 per frame, the hot instructions.
- The costs of the CPUs, of the VDP1 and of the VDP2: \ref performance_guide
- The version of the engine of a build: `jo_core_get_engine_version()`, on the error screens, and in `game.bin` after
  "Jo Engine " (`JO_ENGINE_VERSION_MARK`). A glitch or a bug: look first whether a newer version of the engine fixes it
## 6. A 3D game of a console with triangles and UV (a racing game)

Most 3D games of the consoles of the same years draw triangles with a piece of a texture page on each one (UV), sort
them in an ordering table and light them by the colors of their vertices. The Saturn draws quads with a whole texture
on each one, without perspective. The data of the game is converted once, by tools, so that the engine has the least
to correct while the game runs. A racing game is the hardest case: a long road ahead, walls along the car, a speed that
shows every late frame.

### The data, when the game is converted (not while it runs)

| The game has | Convert it to |
|---|---|
| 2 triangles that make a flat face | One quad: half the commands, and a texture that is not squeezed in a corner. Keep a triangle only where the shape needs it |
| A piece of a texture page per face | A texture of its own per kind of face, its width a multiple of 32 (the tiles of \ref texture_perspective_guide), repeated faces sharing one texture. Not one texture per face: the VRAM is 512 KB |
| 4 bits or 8 bits textures with their color tables | 16 colors textures with a color lookup table (`jo_lut 1`, `jo_sprite_add_4bits_image()`): a quarter of the VRAM of an RGB texture, and the colors of a texture changed at no cost (night, tunnels, damage) |
| Colors per vertex (the light of the track baked by its authors) | Gouraud tables (`jo_model.py` reads the vertex colors of an OBJ): the same baked light, no computing per frame. No channel over the texture's own color on light textures (it wraps around to dark) |
| A track in one model | Sections of 20 to 60 m, one model each, with their bounding spheres: only the sections seen are transformed (`jo_3d_is_bounding_sphere_seen()`, the cells and portals of \ref cell.h for a city or a tunnel); a level in a JOL file (\ref scene_guide) |
| Coordinates in big integers (a unit of a millimeter or less) | Meters in 16.16 (`--scale`): a product of two 16.16 numbers overflows from about 180 x 180, and the depths of the sort lose their precision on big numbers |
| Models of several levels of detail | Keep them, one model per level, and draw the one of the distance (the entities do it: \ref entity.h). Make a far one where the game has none (the cars behind, the buildings) |
| A sky dome, far mountains, a crowd | A plane of the VDP2 (\ref background.h): it costs no VDP1 time and no polygon |
| Half transparent polygons (glass, smoke, lights) | The VDP1 has one half transparency, slow on big surfaces: screen doors, or the transparency layer of the VDP2 (\ref transparency.h), glows (\ref glow.h), light trails (\ref light_trails.h) |

### The road and the walls: no distortion

- The road and the walls are what the camera is the nearest to, seen along their length: `jo_subdivision 1` on their
  materials (the engine cuts the near quads in parts for the perspective, \ref texture_perspective_guide), `jo_mipmaps 1`
  on all of them (less VDP1 time far away, no flicker).
- Quads of the road 4 to 8 m long, as wide as a lane or as the road: the engine cuts the near ones; a road already cut
  in quads of 1 m has all its points transformed, far away too.
- The markings and the curbs in the texture of the road, or as their own quads laid next to the road quads (sharing
  their points), never over them: 2 polygons at the same depth flicker (no z-buffer). The same for the shadows of the
  cars: `jo_3d_create_soft_box_shadow()` and a depth bias (`jo_3d_set_depth_bias()`).
- No hole between 2 sections: they share the points of their edge, at the same coordinates.
- The camera behind the car never goes through a wall (`jo_3d_scene_push_out()`, or its own test): a polygon through the
  near plane is cut, but a camera inside a wall shows what is behind it.
- Check each model: `python3 Compiler/COMMON/jo_model.py --check-sort MODEL.JOM`; a track made by a generator goes
  through `jo_mesh.write()` (overlaps, sort from the cameras of the game, perspective of the textures).

### The frame rate

- Choose it first and hold it everywhere: `JO_FRAMERATE = 2` (30 images per second) for most 3D racing games, 3 (20)
  for a heavy one. A frame late now and then is seen more than a lower steady rate: `jo_core_get_late_frame_count()`
  over a whole lap.
- The physics and the opponents in fixed point, at the rate of the display or a fixed step; the cars far away updated
  every other frame.
- The 2 CPUs: the slave CPU draws half of the scene (`jo_core_exec_on_slave()`, `jo_core_balance_share()`), or runs the
  physics and the opponents while the master draws.
- A draw distance with a fog of the color of the sky (`jo_3d_set_fog()`), the far sections in their lowest level of
  detail: the VDP1 time is the pixels it walks, and a long straight is many polygons one over the other.
- The lights that move (headlights, brake lights) are glows and trails, not point lights on the scenery; the light of
  the track is baked (\ref lighting_guide).
- The profiler from the first day (\ref profile.h): the time of each CPU and of the VDP1 per frame, on the heaviest
  place of the heaviest track.
- The data of a track read from the CD while the menu or the loading screen is shown, compressed (`jo_lz.py -f`); the
  music as a CD track or a streamed file, never read while a section of the track loads.
