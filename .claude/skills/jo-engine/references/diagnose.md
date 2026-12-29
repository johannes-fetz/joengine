# Diagnose: too slow, crashes, glitches

Measure, then change one thing, then measure again. A change that is not measured is a guess, and on the Saturn most
guesses about speed are wrong.

## The game is too slow

1. **Read the warnings of the build**: `float or double: emulated in software` at the link (each one names the function:
   fix them all), and the compiler warnings.
2. **Find the calls of the slow routines of libgcc**: `python3 tools/slow_calls.py game.elf` lists the functions that call
   them (float or double, a division or a shift by a variable count, a 64 bits division). The engine calls a few when it
   starts or loads; the others are in the game: fix those of the functions called at each frame (the profiler tells
   which ones take time).
3. **Turn the profiler on**: `JO_COMPILE_WITH_PROFILER_MODULE = 1` in the makefile, `jo_profile_print(x, y)` in the
   drawing callback. It shows per frame (average and maximum):
   - the master CPU (callbacks), the time it waits for the slave CPU, the slave CPU busy, the wait for the VBLANK;
   - the VDP1: drawing time, commands, polygons drawn and tested, vertices, an estimate of the pixels walked;
   - your own measures: `jo_profile_begin(JO_PROFILE_USER(0))` / `jo_profile_end(...)`, named with
     `jo_profile_set_name()`.
   The profiler costs some CPU itself: compare measures made with it, turn it off for the release.
4. **Find who limits the frame**:
   - **the master CPU is full and the slave waits**: move work to the slave CPU (`jo_core_exec_on_slave()`), remove
     float, divisions and allocations from the loops, draw fewer polygons (culling, levels of detail, draw distance);
   - **the master waits for the slave**: give less to the slave, or split its job better;
   - **the CPUs wait for the VDP1** (`JO_PROFILE_VDP1_WAIT`, a long VDP1 draw): fewer pixels: smaller sprites and
     polygons, no half transparency on big surfaces, reduced textures far away (`jo_3d_set_texture_mipmaps()`), nothing
     drawn out of the screen, backgrounds on the VDP2;
   - **the master waits for the VBLANK most of the frame**: there is time left; the frame rate is set by `JO_FRAMERATE`.
5. **Count before optimizing**: polygons per frame by category (scenery, characters, effects), sprites, the late frames
   (`jo_core_get_late_frame_count()`). Optimize the biggest one.
6. **A loading too long**: `jo_fs_get_read_stats()` and `jo_core_get_vblank_count()` around it; reading the CD is
   usually most of it: compress the files (`performance.md`, the loadings).
7. **The slave CPU longer than expected on a console**: its cache misses cost twice those of the master CPU (`performance.md`).
8. **Check in Mednafen, then on a console.** Mednafen is too fast: a console takes up to 28 % more CPU time (the products,
   the code out of the cache: `performance.md`), so 2 versions with more or fewer products compare wrongly. It also pays
   for the VDP1 pixels walked out of the screen. A frame rate that holds in Mednafen with less than a quarter of the time
   free can be lost on a console.

## The game crashes or shows an error

- **Build with `JO_DEBUG = 1`**: the engine checks its arguments and shows an error screen with the function and the
  message (`jo_core_error()`), traps the writes through a NULL pointer of the master CPU, and shows the CPU exceptions
  (the address of the instruction, the registers) instead of freezing.
- **Out of memory** (`jo_malloc()` returns NULL, "Out of memory" on the screen): print `jo_memory_usage_percent()` at
  each loading; free what the previous level used; smaller data; `jo_3d_model_use_fast_memory()` only for what is drawn
  often.
- **"Too many sprites"**: `JO_MAX_SPRITE` in the makefile (each texture, each set of gouraud tables of a model is a
  sprite).
- **"Sprite n not added (last one: m)"**: a sprite id used after `jo_sprite_free_from()` freed it (an id kept from the
  previous level or menu), or a pack that failed to load: take the ids again after each loading.
- **A crash later after a loading**: a buffer written past its end, a stack too small on the slave CPU (big local
  arrays in a job), data written in the low work RAM used by the engine (see `JO_LOW_WORK_RAM_FREE`).
- **A freeze**: an infinite wait (a CD read that never ends, a loop on a flag written by the other CPU read through the
  cache: read it with `JO_CACHE_THROUGH()`).
- **A freeze on a console only, its reset button too**: the bus is blocked, look at the DMA of the SCU started by the game first (a list not
  aligned, a list or registers written before the end: `performance.md`, the DMA). The engine 2026.15 and older
  waited wrongly for the lists of some copies in the VDP2: look for a newer one.
- **To find what freezes a console**: a test program that writes the number of each test in the backup memory (`backup.h`) before it
  starts it. After the freeze, power off, power on: it knows which one froze and goes on with the next one. Repeat a test hundreds of
  times, as the game does it: some freezes come after a while. In a game: the color offset of the VDP2 changed before each step, the color
  of the frozen picture tells the last one.

## Glitches

- 3D: see `3d.md` (the sorts, the orientation of the faces, `jo_model.py --check-sort`).
- **Wrong colors on a texture of 16 colors**: its color table overwritten in the VDP1 VRAM (a game that writes gouraud
  tables or colors by itself, see `jo_3d_set_unique_gouraud_tables()`), or its index 15 used (an end code).
- **A layer of the VDP2 not shown**: its VRAM bank taken by another layer (the remarks of the function in `vdp2.h`),
  no access slot for its map or its cells in the cycle patterns of their banks (registers CYCA0L to CYCB1U of a save
  state: a layer of 256 colors needs a pattern name read and 2 character reads), its priority under another layer, or
  the layer not enabled.
- **A black screen from the start, even the text**: an error of `JO_DEBUG` (`jo_core_error()`) hidden by a fade to black
  (`jo_effect_fade()`) set before it. Read `__jo_last_error` in a save state: its address in `game.map`, the work RAM of
  Mednafen stored by words of 16 bits in little endian (swap each pair of bytes).
- **Right in Mednafen, wrong on a console**: the table of the known cases first, `Documentation/emulators_and_console.md`.
- **Black flashes, or the bottom of the sprites missing, on a console and not in Mednafen** (`JO_FRAMERATE = 1`): a big
  copy in the VDP1 VRAM while it draws (`performance.md`, the VDP1). Mednafen counts these writes only for the games of a
  list, found by their product number (flag `VDP1RWDRAWSLOWDOWN` in its source `ss/db`): put one of these numbers in
  `JO_GAME_PRODUCT_NUMBER` of a test build to see the flashes there, never in a release. They stop at `JO_FRAMERATE = 2`.
- **A sprite cut or squeezed**: its width not a multiple of 8, or a texture bigger than the VDP1 allows.
- **A level seen half loaded before its opening**: a call that displays its layer when it sets it (`performance.md`,
  the VDP2), or a screen loaded in the frame that hides it (its VRAM is written at once, the screen hidden with the image
  of the frame): hide it in an earlier frame, show the layers when everything is loaded.
- **A flash, a text, a color or a screen a frame or two before the sprites**: changed out of a frame of `jo_core_run()`
  (before it or in a VBLANK callback: at the next VBLANK), or written directly (`palette->data[k]`, the VRAM): see
  `performance.md` (in step with the sprites).
- **A screen of the VDP2 right in the emulator, wrong on a console** (`Documentation/vdp2_memory.md`):
  - the same cell everywhere, or a screen that disappears: the maps in A0 and B0, or in A1 and B1 (RBG1 has its own in B1);
  - the image cut along a diagonal when the camera moves, and a CPU time of a whole frame: a table written while the VDP2 reads
    its bank. Copy it in the VBLANK;
  - RBG1 in vertical stripes or not displayed: its depths in the color RAM. Put them in the VRAM;
  - RBG1 flat where RBG0 has a relief: it has one depth per line;
  - the left of the image wrong: a copy at the HBLANK too long.
- **A mixed effect flat or opaque**: the extended color calculation over a palette layer (`performance.md`, the VDP2).
- Look at the data before the code: the VDP1 command table of a save state at the place of the glitch tells which
  polygon is drawn, with which texture and where.

## Check what the player sees and hears

- **Film the emulator** to check an animation frame by frame (a fall, a bounce, a swirl, a flash):
  `mednafen -qtrecord out.mov -qtrecord.vcodec png game.cue`, then `ffmpeg -i out.mov frames/f_%04d.png` (60 or 50
  images per second: check the region).
- **Record the sound**: `mednafen -soundrecord out.wav game.cue`, then find each sound in it by correlation with its WAV:
  when it starts, how loud, cut or not by another one, the delay of a streamed music.

## Before shipping a change

- Build without warning, `JO_DEBUG = 1` without error screen, then `JO_DEBUG = 0`.
- A change of the engine: `python Compiler/COMMON/jo_pc.py --test` (the PC version).
- The heaviest scene at the target frame rate, without late frames.
- Memory after several loadings back at its value after the first one.
