# The memory of a game {#memory_guide}

The Saturn has 2 MB of work RAM in two parts, and the engine does not use them the same way:

| Memory | Size | Used for |
|---|---|---|
| High work RAM (0x06000000) | 1 MB | the program, its static data, the tables of the engine, `jo_malloc()`, the stacks |
| Low work RAM (0x00200000) | 1 MB | **nothing by default**: given to `jo_malloc()` only when the game asks for it (see below) |
| RAM cartridge | 1 or 4 MB | `jo_malloc()`, with `JO_COMPILE_WITH_RAM_CARD_MODULE = 1` and the cartridge in the console |
| VDP1 VRAM, VDP2 VRAM, sound RAM | 512 KB each | textures, backgrounds, sounds (not counted here) |

`jo_malloc()` takes the high work RAM first (the faster one), then the other zones in their order. The engine gives it
the pool of `JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC` **and** all the high work RAM left after the program and before the
stack: a smaller pool does not give the game more memory, it only lets a bigger program fit ("Program too big").

## The size of the engine

Measured on a program that only starts the engine, or draws one mesh for the 3D lines (release, `JO_DEBUG = 0`, no
asset, engine of December 2026), in the high work RAM. The program is loaded at 0x06004000 and the stack starts at
0x060FBC00: 991 KB for the program, its data and `jo_malloc()`.

| Configuration | Code (size of the program) | Tables of the engine | Left for `jo_malloc()` |
|---|---|---|---|
| `JO_MINIMAL = 1` (2D, one CPU) | 19 KB | 65 KB | 907 KB |
| `JO_MINIMAL = 1` with `JO_DEBUG = 1` | 24 KB | 65 KB | 902 KB |
| Default modules (2D, both CPUs, CD, `jo_printf()`) | 27 KB | 107 KB | 857 KB |
| 3D module, a mesh drawn by the master CPU | 69 KB | 143 KB | 779 KB |
| 3D module, meshes drawn by both CPUs | 70 KB | 192 KB | 729 KB |

- The **tables** are the static data of the engine: the VDP1 frames (36 KB per 1000 commands, twice with the slave
  CPU), the sort and DMA tables of the VDP1, the sprite tables, the CD buffers. The 3D tables are linked only when the
  game draws in 3D: the points of the master CPU (32 KB), and when the slave CPU draws, its points (16 KB) and its
  commands (32 KB).
- The **pool** of `JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC` (384 KB by default) is not counted in the tables: it is part of what
  `jo_malloc()` gets.
- The functions the game doesn't call are not linked: the code grows with what the game uses (a big 3D game with sound,
  video and effects: about 250 KB of tables).
- The **low work RAM** (1 MB) is not in these numbers: it is free (see below).
- These sizes follow the settings of section 2: a game that draws less can make the tables smaller.

## 1. Use the low work RAM: `JO_LOW_WORK_RAM_FOR_MALLOC = 1`

By default, 1 MB of the console stays unused: the engine never writes in the low work RAM, because a game may use it by
itself at fixed addresses. Most games should give it to `jo_malloc()`:

```makefile
JO_LOW_WORK_RAM_FOR_MALLOC = 1
```

- `jo_malloc()` still takes the high work RAM first; the low work RAM is used when it is full.
- With `JO_COMPILE_WITH_LOW_WORK_RAM_CODE = 1`, the functions of the engine put there are skipped.
- A game that already calls `jo_add_memory_zone()` on the low work RAM keeps working: the part already given is
  skipped.
- **Don't turn it on** if the game reads or writes the low work RAM by itself at fixed addresses (a buffer at
  0x00200000...): `jo_malloc()` would give the same bytes.
- The low work RAM is slower than the high work RAM: put there what the CPUs read seldom (sounds copied into the sound
  RAM, files kept to be decompressed later). `jo_malloc_set_slow_memory_first(true)` before such allocations, `false`
  after.
- The SCU DMA can't read the low work RAM. The engine takes care of it for its own buffers (render to image,
  transparency); `jo_dma_copy()` (the DMA of the CPU) reads it.

## 2. The tables of the engine (high work RAM)

The engine reserves fixed tables for the most it can draw in a frame. Their default sizes are made for a big 3D game;
a game that draws less can make them smaller in its makefile (before the include of `jo_engine_makefile`):

| Setting | Default | Bytes each | Default size | What it limits |
|---|---|---|---|---|
| `JO_VDP1_MAX_COMMANDS` | 1000 | about 110 with the slave CPU, 40 without | about 110 KB / 40 KB | sprites and polygons drawn in a frame (`jo_vdp1_command_count()` tells how many the last frame had). Up to 2500: over 1000 the command tables take the start of the memory of the textures (64 KB less for 2000) |
| `JO_3D_MAX_VERTICES` | 2048 | 16 | 32 KB | points of a mesh drawn by the master CPU (an error in `JO_DEBUG` beyond) |
| `JO_3D_SLAVE_MAX_VERTICES` | 1024 | 16 | 16 KB | points of a mesh drawn by the slave CPU |
| `JO_3D_SLAVE_MAX_COMMANDS` | `JO_VDP1_MAX_COMMANDS` - 40 | 34 | 32 KB | commands drawn by the slave CPU in a frame (`jo_3d_slave_get_command_count()`) |
| `JO_MAX_SPRITE` | 255 | about 32 | 8 KB | sprites and textures loaded at the same time |
| `JO_MAX_FS_BACKGROUND_JOBS`, `JO_MAP_MAX_LAYER`, `JO_MAX_SPRITE_ANIM`, `JO_MAX_FILE_IN_IMAGE_PACK` | | | small | |

Example: a 3D game with both CPUs, sound and video. With `JO_3D_MAX_VERTICES = 1024`, `JO_3D_SLAVE_MAX_VERTICES = 512`
and `JO_3D_SLAVE_MAX_COMMANDS = 500`, its static data go from 685 KB to 644 KB: 40 KB more for `jo_malloc()`.

Measure before lowering a limit: run the busiest scene of the game and read `jo_vdp1_command_count()` and
`jo_3d_slave_get_command_count()` (with a margin: the commands beyond the limit are not drawn).

Other ways to save memory:

- **The modules**: only the ones the game needs (`JO_COMPILE_WITH_xxx_MODULE = 1`, or `JO_MINIMAL = 1` then the
  needed ones). The functions the game doesn't call are not linked.
- **`JO_DEBUG = 0`** for the release: no checks, no messages, a smaller program.
- **`JO_COMPILE_WITH_LOW_WORK_RAM_CODE = 1`**: the functions read seldom (loading, creation, menus) run in the low work
  RAM; mark the game's own with `JO_LOW_WORK_RAM_CODE`.
- **The data**: compressed files (`jo_lz.py`) read when a level starts and freed when it ends; the 16 colors textures
  (`jo_sprite_add_pack()`); the models loaded in one block (`jo_3d_create_model_in_place()`).

## 3. See what takes the memory

- **`game.map`** (written by each build, next to `game.elf`): the sections of the program with their addresses and
  sizes. The static data are the lines `.bss.NAME` and `.data.NAME` (the size on the same line or the next one): the
  biggest ones say which table to make smaller. `__bend` is the end of the static data; the work tables of the engine
  (the VDP1 frames, the 3D points) are in the section `JO_WORK`, from `__jo_work_start` to `__jo_work_end`. The free high
  work RAM between them and before the stack (0x060FBC00) goes to `jo_malloc()`.
- **While the game runs**: `jo_memory_usage_percent()`, `jo_malloc_largest_free_block(JO_MALLOC_HIGH_WORK_RAM)` (the
  biggest block left in the high work RAM, `JO_MALLOC_SLOW_MEMORY` for the others), `jo_malloc_walk()` (each block; the
  code that asked for it with `JO_DEBUG` and `JO_CORE_WATCHDOG`).

## 4. A program too big for the high work RAM

The link stops with "Program too big" when the program, its static data and the work tables of the engine reach the
stack (0x060FBC00). A smaller `JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC` only hides it: the game links, but `jo_malloc()` gets
what the program doesn't leave, and the code keeps growing into it. In this order:

1. **Measure**: `python3 Compiler/COMMON/jo_map_report.py game.map` gives the code, the data, the pool of `jo_malloc()`,
   the engine work area and what is left, then the biggest functions and data (`--compare old/game.map`: what grew).
   The biggest come first.
2. **Make the program smaller**: the modules the game needs only, `JO_DEBUG = 0` for the release, the tables of the
   engine sized for the game (section 2).
3. **Move the code read seldom to the low work RAM**: `JO_COMPILE_WITH_LOW_WORK_RAM_CODE = 1` and `JO_LOW_WORK_RAM_CODE`
   on the functions of the loadings, of the creation of the objects, of the menus, of the options. Their place in the
   high work RAM goes to `jo_malloc()`. Not the code of each frame: an instruction read from the low work RAM takes about
   twice the time (the 4 KB cache of the CPU only keeps small loops).
4. **The data out of the program**: the big tables written in the source (levels, texts, animations) as compressed files
   (`jo_lz.py -f`) read when they are needed and freed after, rather than constants linked in the program.

### The code of a part of the game, read from the CD (an overlay)

The engine doesn't load code from the CD. A game whose parts are big and played one at a time (a level, a mini-game, a
cut scene) can do it by itself: the code of a part is read into the RAM when it starts, and its place is given back
when it ends. Two ways:

- **At a fixed address** (the `OVERLAY` command of the linker): the parts are linked in the program at the same
  address, in a zone reserved for the biggest one; `objcopy` writes each part in its own file. The loader only reads the
  file of a part into the zone. No relocation, the calls are direct; but the zone stays reserved, the size of the
  biggest part.
- **Relocatable** (a module): the part is linked twice against the program, at 2 addresses; the words that differ are
  the addresses to fix. The loader allocates a block (`jo_malloc_aligned()`), reads the module (`jo_fs_open()`,
  `jo_fs_read_exact()`), clears its `.bss`, adds the address of the block to the words to fix. The program calls it
  through a table of function pointers at its start. Its block goes back to `jo_malloc()` after the part.

The rules of both:

- **`jo_cpu_cache_purge()`** after the code is written in the RAM, before calling it: the cache of the CPU may still
  hold the old instructions at these addresses. A job of the slave CPU in a part is safe: the slave CPU purges its cache
  before each job.
- **A part never frees its own code** while it runs: it returns, then the program frees it.
- **The part and the program from the same build**: a part calls the functions of the program at their addresses. Keep
  the end of the code (`__etext`) and of the static data (`__bend`) of the program in the file of the part, and refuse
  a part that doesn't match.
- **With LTO** (`-flto`), the functions of the program that a part calls must stay global: list them with `EXTERN()` in
  a linker script given **before** the objects on the link line, or LTO makes them local and the part doesn't link.
- **The reading time**: compress the file of a part (`jo_lz.py -f`, read decompressed by `jo_fs_read_file()`) and read
  it while a loading screen is shown.

## 5. A file built into the program: `#embed`

`#embed` puts the bytes of a file in an array of the program, at the compilation. No tool and no generated header
(`bin2c`, `xxd -i`), the file is the source:

```c
static const unsigned char font[] = {
#embed "font.bin"
};
```

It works in C (`gnu99`, the option of the engine) and in C++ (`gnu++17`): GCC 16 accepts it before C23 and C++26 as an
extension (a warning with `-pedantic` only). The program is the same, byte for byte, as with a
generated array, and the compilation faster. The path is searched from the directory of the source, then in the `-I`
directories.

The bytes are part of the program: read from the CD at the boot with it, then **in the high work RAM for the whole
game**, taken from `jo_malloc()` (a picture of 230 KB: 230 KB less for the game). A loading from them costs only the
decoding (`jo_sprite_add_tga_from_stream()`: 5 vblanks for a TGA of 320 x 240, 57 vblanks read from the CD), but the
CD time is paid at the boot. So `#embed` for small data needed all the time (a font, palettes, tables, small sprites,
a DSP program); the big ones (backgrounds, levels, sounds) stay files of the CD read when they are needed (section 4).
