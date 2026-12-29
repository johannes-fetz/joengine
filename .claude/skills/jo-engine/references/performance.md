# Performance on the Saturn with the Jo Engine

The budget of a frame: 16.7 ms at 60 images per second (NTSC), 33.3 ms at 30. The master CPU, the slave CPU and the
VDP1 work at the same time: the slowest of the three sets the frame rate. Measure them (see `diagnose.md`) before
changing anything.

Costs of common calls on the CPU (measured in Mednafen, release build; a frame at 60 images per second is about 447 000
cycles of a CPU at 26.8 MHz, 894 000 at 30):

**A real console is slower than Mednafen**, measured on a PAL console:

| Work | Time on the console, against Mednafen |
|---|---|
| Pure computing (64 bits products, tables, branches: a ray tracer), 1 CPU | + 27 % (92 700 rays per second, not 117 550) |
| The same with the 2 CPUs | + 28 % (172 350, not 220 850) |
| The frame of an ordinary demo (3D points, commands of the VDP1, tables) | + 10 to 15 % |
| Reading the fast work RAM without the cache | + 1 % |

The second CPU gives the same gain on both (1.85). So 78 % of the speed of Mednafen is the case to plan for: a work of 26 ms
in Mednafen fills a frame of 33 ms on a console. Give the times of a game from a console.

**The slave CPU waits longer for the memory** than the master one (they share one bus, the slave asks for it at each access). Cycles on a
PAL console, the other CPU quiet, then writing without a stop:

| Access | Master | Slave | Master, the slave writes | Slave, the master writes |
|---|---|---|---|---|
| 32 bits written to the fast work RAM | 4.0 | 6.8 | 8.4 | 9.6 |
| A line of the cache read from the fast work RAM | 9.2 | 20.2 | 19.6 | 23.1 |
| A line of the cache read from the slow work RAM | 60 | 69 | 69 | 76 |
| 32 bits written to the slow work RAM | 14 | 20 | 19 | 23 |
| 32 bits written to the VRAM of the VDP2 | 8.3 | 10.5 | 10.3 | 11.9 |

What is in the cache or in registers costs the same. Mednafen shows 5.9 and 12.1 for the first 2 lines of the slave: a job of the slave CPU
full of cache misses is much longer on a console.

The cause, instruction by instruction (cycles on a PAL console and in Mednafen 1.29.0, each case alone in a loop):

| Instructions | Console | Mednafen |
|---|---|---|
| A product and its result at once: `dmuls.l` or `mul.l`, then `sts` | 7 | 4 |
| The same with 2 other instructions between them | 7 | 6 |
| The same with 4 | 8 | 8 |
| A product of 16 bits: `muls.w`, `sts` | 4 | 2 |
| `jo_fixed_mult()`: `dmuls.l`, 2 `sts`, `xtrct` | 11 | 6 |
| 3 products added (`dmuls.l`, `sts mach`, `add`) | 24 | 13 |
| `mac.l`, operands in the cache | 4 | 2 |
| An instruction out of the cache (fast work RAM) | 1.9 | 1 (1.9 with the product number below) |
| A division of the unit, or a division with 30 instructions in the meantime | 43 to 44 | 42.5 |
| 32 bits read from the VRAM of the VDP1, of the VDP2 | 46, 46 | 29, 41 |
| 32 bits written to the VRAM of the VDP1, of the VDP2 | 12, 7 | 12, 6 |
| Loads, stores, branches, calls, slow work RAM | the same | + 0 to 4 % on the console |

- **Read the result of a product 3 instructions later**: they are free when they only use registers (a load costs a cycle,
  another product waits). The compiler does not do it: most results are read at once. In a hot loop, start the product, do
  something else, then read it.
- **A sum of products: `mac.l`** (`jo_fixed_dot()`): 4 cycles for each one, not 8.
- **A hot loop shorter than the cache** (4 KB, its data included): a code that does not fit costs twice as much. An unrolled
  loop or a big inlined function can lose on a console what it wins in Mednafen.
- **Never read the VRAM**: keep a copy in the work RAM.

**In a 3D game, the code out of the cache costs more than the products** (3 demos, both CPUs, Mednafen corrected with the
cycles above: it finds the ray tracer 2.5 % too fast instead of 28 %):

| Added to the work of the CPUs | |
|---|---|
| The code read again in the cache | + 10 to 23 % |
| The products | + 2 to 6 % |

- **Mednafen counts the code out of the cache for a few discs only**, by their product number:
  `JO_GAME_PRODUCT_NUMBER = T-37401G` in the makefile turns it on. The CPU time of a 3D demo was then 3 % under the corrected
  one, instead of 21 %. For the tests only: take it out of the game that is published.
- **Each object costs about 0.15 ms by itself** (0.1 ms in Mednafen): the test of its box, its matrix, its vertices, its
  polygons are about 4 KB of code, read again for each one. When both CPUs work, a line of 16 bytes takes 15 to 29 cycles.
  A few big meshes, not many small ones.
- **One kind of work on all the objects, then the next one**: `scene.h` tests all the boxes, then draws what is seen (1 %
  less work for the CPUs in a level of 20 pieces than a test and a draw for each one). The same for the enemies of a game:
  all the thinking, then all the drawing.
- **The RAM of the cache (2 KB) for the loops of the 3D loses**: + 4 to 15 % with them in it, + 18 % with half of the cache
  only. `-Os` and `-O2` give the same speed on the engine; the order of the functions in the program changes nothing.

| Call | Cycles (about) |
|---|---|
| `jo_sprite_draw3D()` (no rotation) | 400 |
| `jo_sprite_draw3D_and_rotate()` | 600 |
| `jo_printf()` of a line of 35 characters with 4 numbers | 2 000 (the formatting: 1 500) |
| `jo_3d_draw_billboard()`, `jo_3d_draw_standing_sprite()` | 600 |
| `jo_3d_draw_sprite()` | 1 600 |
| `jo_3d_push_matrix()`, translate, rotate, `jo_3d_pop_matrix()` | 700 |
| `jo_3d_mesh_draw()` of a cube (6 quads, 24 points) | 6 300 |
| the same cube as 6 `jo_3d_draw()` (`jo_3d_draw_array()`) | 10 800 |

The VDP1 draws in parallel: its time is the pixels of the sprites and polygons (below).

## The SH-2 CPUs

About 28 MHz, one instruction per cycle when the data is in the cache. No FPU, no barrel shifter, 16 registers.

| Operation | Cost | Instead |
|---|---|---|
| `float` / `double` operation | tens to hundreds of cycles (libgcc emulation) | `jo_fixed`, `jo_angle`; the link warns about each function that uses float |
| `a / b`, `a % b` with `b` variable | a routine of tens of cycles | an inverse computed once; `jo_fixed_div()`; `jo_fixed_div_start()` + `jo_fixed_div_result()`: the divider unit computes while the CPU works |
| `x << n`, `x >> n` with `n` variable | a routine call | a constant shift, a table, a multiplication, `x += x` in a loop |
| `x >> k` on a signed value, k from 6 to 15 or 20 to 30 | a routine call (k from 1 to 5: an instruction for each bit) | an unsigned shift on a value known positive, `jo_shift_right8()`, a multiplication |
| `(long long)a * b`, a and b of 32 bits | one instruction (`dmuls.l`) | the way to multiply two 16.16 numbers without overflow |
| the same, a or b taken from a 64 bits value | 3 multiplications | cast it to `int` first |
| 64 bits division | a long routine | avoid it; rescale the operands |
| Function call with more than 4 arguments | the others go through the stack | pass a pointer to a structure, or inline the function |
| Read from the slow work RAM | about twice a read from the fast one | the data read at each frame in the fast work RAM |
| Read through the cache-through address | a bus access each time | read through the cache when the data doesn't change during the read |

Other rules:

- **The cache is 4 KB per CPU** (lines of 16 bytes). A loop and its data that fit in it run much faster: small tables,
  structures of arrays for the data of a loop, no big lookup table read at random.
- **Writes are write-through without allocation**: each write goes to the bus. Writing a structure on the stack and
  reading it back right away costs cache misses; keep the hot values in local variables (registers).
- **Code size matters**: a big function inlined in several places fills the cache. The engine is compiled with `-O2` and
  link time optimization; don't force inlining of big functions.
- **16.16 overflows**: `x * y` of two 16.16 values overflows 32 bits from about 180 x 180 (units); squares of distances
  from about 180 too. Do these products in 64 bits (`(long long)`), or in smaller units.
- **The compiler can bring back a slow routine by itself** (a division it thinks equivalent, a multiplication changed into
  a shift by a variable). Look at the warnings of the link and run `python3 tools/slow_calls.py game.elf`: the functions
  that call `__sdivsi3`, `__udivsi3`, `__ashrsi3`, `__ashiftrt_r4_*`, `__divdi3`... each one is a slow path.
  `JO_OPAQUE()` (`math.h`) stops the compiler from changing a value it doesn't need to change.

## The two CPUs

- The master CPU runs the game and the engine; the slave CPU waits for jobs: `jo_core_exec_on_slave(callback)` gives it
  one, `jo_core_wait_for_slave()` waits for all of them. Give it about half of the work of a frame (draw half of the
  models, the physics of the objects, the particles), measured, not guessed: the gain comes from the balance.
- **Each CPU has its own cache**: the data written by one CPU is not seen by the other through its cache. The engine
  purges the cache of the slave CPU at the start of its jobs, and the cache of the master CPU in
  `jo_core_wait_for_slave()`: the results of a job are read after it. A value shared while both CPUs run (a flag, a
  counter) is read through its cache-through address (`JO_CACHE_THROUGH()`, `sega_saturn.h`). Read the comments of
  `core.h` before sharing data.
- The slave CPU has a small stack: no big local arrays in its jobs.
- **What to give to the slave CPU**: a computation whose code and data stay in its cache (a miss costs it twice the one of the master CPU),
  the data read together in the same lines of 16 bytes. The long runs of writes (a picture, a table) are for the master CPU. No loop on a
  shared value without `jo_cpu_pause()`: it takes the bus from the other CPU.
- The 3D of the engine can draw on the slave CPU (the `jo_3d_slave_*()` functions): the commands of both CPUs are sorted
  together.

## Memory

| Memory | Size | Use |
|---|---|---|
| Fast work RAM (high, 0x06000000) | 1 MB | the program, the engine, `jo_malloc()` first: the data read at each frame |
| Slow work RAM (low, 0x00200000) | 1 MB | `jo_malloc()` when the fast one is full: data read rarely, loading buffers |
| VDP1 VRAM | 512 KB | the textures of the sprites and polygons, the gouraud tables, the command table |
| VDP2 VRAM | 512 KB | the backgrounds (cells, maps, bitmaps) |
| Sound RAM | 512 KB | the sounds kept resident (`jo_audio_make_resident()`), the sound program |

- `jo_malloc()` gives the fast work RAM first. A model drawn at each frame and loaded late can land in the slow RAM:
  `jo_3d_model_use_fast_memory()` moves its points and polygons.
- No allocation in the frame loop; load a level, allocate everything, free everything when it is left, in the reverse
  order. Check that the free memory comes back after a few loads (`jo_memory_usage_percent()`,
  `jo_memory_fragmentation()`).
- The sprites and textures are a stack: `jo_sprite_free_from()` frees from an id. Load what changes (the level) last.
- `JO_COMPILE_WITH_LOW_WORK_RAM_CODE = 1` and `JO_LOW_WORK_RAM_CODE` on the functions called rarely (loading, menus)
  give their fast RAM to `jo_malloc()` (see `Documentation/performance.md`).
- **The VRAM is slow for the CPU** while the VDPs draw: don't read it back (keep a copy in RAM), group the writes, write
  the VDP2 VRAM in the VBLANK or only what changed.

## The DMA

`jo_dma_copy()` and `jo_dma_copy_async()` use the controller of the CPU that calls them; the engine sends the commands of the VDP1 and its big
copies with the DMA of the SCU. From the fast work RAM to the VRAM of the VDP2, measured on a PAL console:

| Copy by the SCU | Time |
|---|---|
| 32 KB, 4 KB, 1 KB, 64 bytes in the VBLANK | 661, 89, 27, 9 us |
| A list of 84 parts of 364 bytes (30 KB): about 2 us more for each part | 800 us |
| A list of 84 parts of 4 bytes | 190 us |
| 4 KB while the image is displayed | 958 us: 10 times longer |
| 4 to 32 bytes at each HBLANK (direct mode, levels 1 and 2 together too) | 1 % of the CPU at most |

A game that writes the registers of the SCU DMA by itself (`sega_saturn.h`): **a console freezes, its reset button too, in cases that every
emulator shows right**:

- a list (indirect mode) that is not on a multiple of its size rounded up to a power of 2;
- a list or registers written again before the end. Between 2 parts, the status shows the level waiting, no longer in operation: test it with
  `JO_SCU_DMA_STATUS_BUSY()`, that reads both bits. A list of 30 KB otherwise looks finished after 40 us instead of 800;
- the level 0 is used by the engine. Around the writes of a CPU in the memory of the VDP1 or of the VDP2, out of the functions of the
  engine: `jo_vdp2_begin_access()`, `jo_vdp2_end_access()`.

## Loadings

- **Reading the CD is most of a loading**: measured in Mednafen, about 216 KB per second through `fs.h`, 91 % of the
  loading of a level of 600 KB. Compress the data files (`python3 Compiler/COMMON/jo_lz.py -f IN OUT`, or
  `jo_lz.compress_file()` at the end of the build of the assets): `jo_fs_read_file()` and `jo_fs_open()` read them
  decompressed, the CPU decompressing about 1 MB per second. Measured: textures of 16 colors 33 to 47 % of their size,
  tables of a terrain 28 %, sparse layers of the VDP2 12 %; the level loaded in 1.9 s instead of 3.1 s. PCM sounds don't
  compress (104 %): 8 bits samples halve them.
- Measure before and after: `jo_fs_get_read_stats()` (the time spent reading, the bytes, the files) and
  `jo_core_get_vblank_count()` around the whole loading (the decompression and the conversions are outside the reads).
- The files on the disc in the order of their reading (`cd.sort`). A pack needed later in the level (its boss) read with
  the level and kept in the slow RAM (`jo_malloc_set_slow_memory_first()`): no read during the game.

## The VDP1 (sprites and polygons)

- **Its time is the pixels it walks**: the whole quad, its transparent pixels, the pixels hidden by the next polygons and
  the pixels out of the screen. A sprite or a polygon twice as big costs 4 times more.
- A polygon is drawn in lines from its edge A-D to its edge B-C: a thin long quad, or a quad seen on its edge, costs
  about the square of its length.
- **Half transparency reads the frame buffer**: slow, and stripes where lines overlap. For big surfaces, use the screen
  doors (mesh: every other pixel) or the transparency layer of the engine (`transparency.h`).
- **Textures far away**: `jo_3d_set_texture_mipmaps()` (reduced copies), `jo_3d_set_high_speed_shrink()` (on by default
  for the 3D). Fewer texels read = faster.
- **Gouraud costs a little**: a polygon with 4 equal gouraud colors is drawn without it by default
  (`jo_3d_set_uniform_gouraud_skipped()`).
- The command table has a size (`JO_VDP1_MAX_COMMANDS`): a scene with too many polygons loses the last ones.
- **A turning effect** (a swirl, a rotor, a needle): one sprite turned by the VDP1 (`jo_sprite_draw3D_and_rotate()`,
  `jo_sprite_draw_4p_fixed()`) costs one texture. A frame per angle only when the pixel art must stay sharp under a light
  that doesn't turn with it. An object with a symmetry repeats: a gear of N teeth with N / k holes or spokes looks the same
  after k teeth, so k times the steps of a tooth are enough frames, and the gears of the same tooth step that mesh share
  the frame index (each one turns by the same part of a tooth per frame).
- **The VDP1 doesn't draw while its VRAM is written.** A picture of 320 x 224 in 32768 colors (143 KB) copied by
  `jo_sprite_replace()` takes about a VBLANK. At `JO_FRAMERATE = 1` the frame buffers change at each VBLANK: the drawing
  is cut, the bottom of the image is black. From 2, or with `JO_FRAMERATE_DYNAMIC = 1`, the image waits for the end of the
  drawing. So: the textures loaded before the scene, small copies (16 colors: 4 times less), or `jo_core_set_framerate(2)`
  for that scene. A video doesn't need it: its images are copied by the SCU DMA, much faster.
- Mednafen counts the VDP1 time well for the pixels on the screen; a real console also pays for the pixels walked out of
  the screen and for the texture lines skipped: keep a margin.

## The VDP2 (backgrounds)

- Up to 4 scrolling planes (NBG0 to NBG3) and 1 or 2 rotating planes (RBG0, the floor or the sky of a 3D view), with
  their priorities, color calculation (transparency between layers) and windows: **free for the CPU and the VDP1**.
- Use them for every background, the HUD made of text or tiles, a sky, a floor seen in perspective (`background.h`).
- The VRAM banks are shared by the layers: a layer that needs a bank already taken is not shown. The engine allocates
  them (`vdp2_malloc.h`): read the remarks of the functions when a layer doesn't show.
- **Sprites mixed by the VDP2**: palette sprites (`jo_sprite_set_palette_code()`) with a priority of their own, mixed
  alone (`jo_vdp2_blend_sprites_of_priority()`, `jo_vdp2_set_sprite_blend_ratios()`): one mix per pixel when the image is
  shown, free, where the half transparency of the VDP1 reads the frame buffer.
- **The extended color calculation** (`JO_VDP2_BLEND_EXTENDED`) doesn't mix the third image when it is a palette image
  in color RAM mode 1 or 2 (the ratios 4:0:0 of the VDP2 manual): the 2 images above it are mixed without it, so an
  effect between them looks flat and opaque. Don't draw the effect where it covers the other mixed layer (a mask
  computed when the level loads).
- Some calls display their layer when they set it (`jo_vdp2_set_nbg1_8bits_bitmap()`; `jo_vdp2_set_nbg2_8bits_image()`
  and `jo_vdp2_set_nbg3_8bits_image()` with `enabled` true): to load behind a loading screen, set the layers hidden
  (`enabled` false, `jo_set_displayed_screens()` after the bitmap) and show them when everything is ready.
- **A rotation screen with a depth for each pixel** (RBG0): the VDP2 textures the pixels, the CPUs only write the depths. A table
  that never changes costs nothing (a ball, a tunnel: the matrix moves). A table that changes: a depth for each column or
  for 2 pixels before one for each pixel, and a color added in the depth instead of a second screen for a light.
- **A bank of depths read for each pixel has no time left for a CPU or a DMA** while the image is displayed: 20 KB take a
  whole image on a console (nothing to see in an emulator). Copy in the VBLANK (10 KB are fine), or write in another bank.
- **A DMA of the SCU at each HBLANK** slows the 2 CPUs: 1 % at most for 32 bytes per line, 25 % for 320, 63 % for 640 (measured on a
  console).
- **In step with the sprites**: in a frame callback of `jo_core_run()`, what the VDP2 shows changes with the image of
  the VDP1 of the frame (the CPUs are up to 3 frames ahead of it): the scroll and the zoom, the screens displayed
  (`jo_set_displayed_screens()`) with their VRAM cycles, the windows (a line window table per frame), the color offsets
  (`jo_effect_flash()`, `jo_effect_fade()`, `jo_effect_tint()`), the colors of `jo_palette_set_colors()` and the text of
  `jo_printf()`. No frames to count in a game: fade to black and hide the screens in the same frame, open a window with
  the first frame of a level. What is written in the VRAM (an image, a map, a bitmap) and `palette->data[k]` are at
  once: load a screen hidden by an earlier frame, animate the palettes with `jo_palette_set_colors()`. Before
  `jo_core_run()` and in a VBLANK callback: at the next VBLANK.

## Frame rate

- `JO_FRAMERATE = n` in the makefile: the game runs every n VBLANK. A frame that takes longer delays the next one: aim at
  a frame rate the game holds in its heaviest scene. `JO_FRAMERATE_DYNAMIC = 1`: as soon as a frame is ready.
- `jo_core_get_fps()`, `jo_core_get_late_frame_count()` on the screen while developing.
- A regulator of the level of detail driven by the frame time hides the gains and the losses: freeze it to measure.
