# The memory of the VDP2 {#vdp2_memory_guide}

The VDP2 has 512 KB of VRAM in 4 banks of 128 KB, and a color RAM of 4 KB. The engine places each kind of data in a
bank by itself (`jo_vdp2_malloc()`): a game rarely has to think about it, but a full bank, a screen that shows garbage,
or a screen that stays empty often come from here.

## The banks

| Bank | Address | Used by the engine for |
|---|---|---|
| A0 | 0x25E00000 | the bitmap of NBG1 (`jo_vdp2_set_nbg1_8bits_bitmap()`, the drawing functions of NBG1: 512 x 256 pixels, in 32768 colors it goes on over A1), the bitmap of NBG0, the cells of NBG0 and NBG1 in tiles (`jo_tilemap_show_layer()`), the cells of the rotation screen RBG0 (its 2 planes: 128 KB, an image of 512 x 256 pixels in 256 colors or of 256 x 256 in 32768 colors), the tables of line scroll |
| A1 | 0x25E20000 | the tables of the rotation screen RBG0 (its coefficients, then its parameters), the back color in its last 2 bytes |
| B0 | 0x25E40000 | the maps of NBG1 and of RBG0, the cells of NBG2 in tiles; and, when RBG0 is not displayed, the blocks that don't fit in B1 or in A0 |
| B1 | 0x25E60000 | the font (8 KB) and the map (8 KB) of `jo_printf()`, the maps and the cells of NBG0, NBG2 and NBG3, the tables of line colors, the blocks of the game (`JO_VDP2_RAM_USER`) |

- **Why the screens are spread over the banks**: for each pixel, the VDP2 reads each bank 4 times (the access slots
  T0 to T3, 8 with the CPU). A screen of 256 colors in cells takes a read of its map and 2 reads of its cells: the 4
  normal screens in tiles fit only when their cells are in different banks (A for NBG0 and NBG1, B0 for NBG2, B1 for
  NBG3). The engine computes the access slots from the screens displayed: a screen without a slot is not displayed.
- **The accesses of the CPUs and of the DMA during the display** take the slots left free, T4 to T7 most often. A slot has to be free in the 2
  halves of a bank (A0 and A1, B0 and B1): in front of a read of the other half, a console loses a part of the writes of 32 bits, up to a
  word out of 3, and the old picture stays in small dots (measured). The emulators do not show it. The VDP2 manual also asks for a free slot
  before it (chapter 3). The engine only keeps the slots that follow the 2 rules; a program that writes the cycle patterns itself (CYCA0L to
  CYCB1U) has to do the same, or to write in the VBLANK.
- **Cells of 16 colors** (`jo_tiled.py --colors16`) take one read instead of 2, and half the VRAM: more room for the other
  screens.
- **The rotation screen RBG0** reads its banks alone: while it is displayed, B0 takes no block of the other banks.
- **The high resolution modes** (640 and 704 pixels) have no slot beyond T3: a screen that would read a bank more than 4
  times is not displayed.

- **The maps are read in 2 banks at most**: A0 or B0, and A1 or B1, the map of RBG0 included. On a console, a map in a
  third bank shows garbage (the same letter on the whole line of a text), the emulators show it right. The text of
  `jo_printf()` has its map in B1: no other map in A1. With `JO_DEBUG`, the engine stops on this error.
- **A reduction reads more**: a screen of cells reduced to 1/2 reads its map and its cells 2 times each.

## What a console does, and the emulators don't show

An emulator displays the right picture in each of these cases. Rules for a game that sets the depths of RBG0 and RBG1 itself:

- **The maps**: 2 banks at most (see above). The map of RBG1 is always in B1: RBG0 has its map in A0, or it is a bitmap.
- **A bank of depths read for each pixel has no time left for the CPUs or a DMA** while the image is displayed: a copy of 20 KB takes the
  whole image, the CPU waits, and the image is cut along a diagonal. Write in the VBLANK, or in a bank that the VDP2 does not read
  (`jo_vdp2_rotation_show_depth_bank()`). `jo_vdp2_set_pair_columns()` copies its table in the VBLANK.
- **RBG1 has only one depth per line**, the one of the first pixel, even with a table for each pixel: a floor, a ceiling, lights on a flat
  floor. RBG0 has one for each pixel at the same time, in the same bank.
- **Depths in the color RAM** (its second half, 1024 words): for each pixel of RBG0 only. RBG1 can't use them: the depths of a line are read in
  the VRAM.
- **The depths of a line loaded in the color RAM at each HBLANK** by a DMA of the SCU (started by the HBLANK, from the high work RAM, no code per
  line): 160 depths of 16 bits per line (one for 2 pixels) are right. With 320, the copy goes on in the image and the first 40 pixels are
  wrong. Its cost, measured on a console: a work of the CPU is 25 % slower with 160 depths, 63 % with 320.
- **A light for each pixel**: the color of the long depths (`JO_VDP2_LONG_DEPTH()`), one of 128 colors added to the pixel. It follows the shapes
  because it is in the depth. RBG1 added to RBG0 can't do it.

A wall and a floor, 2 ways: RBG0 alone, with the parameters B where A has no depth (`JO_VDP2_ROTATION_B_WITHOUT_DEPTH`), keeps the normal
screens, but the edges of the walls are in the table: a depth for each pixel. RBG0 and RBG1 take the 4 banks, but the edges come from the
texture: a depth for each column is enough (10 KB).

## A screen filled by the game

`jo_vdp2_malloc_bank()` keeps a whole bank for the game, at the start. Then:

- `jo_vdp2_enable_rotation_screen()` and `jo_vdp2_set_rotation()`: RBG0 with a table of depths of the game, 2 textures or 2
  matrices (a ball, a round tunnel, faces without perspective): 3D without the VDP1 and without work per pixel for the CPUs;
- `jo_vdp2_set_screen_cells()`, `jo_vdp2_set_screen_bitmap()`: a map and cells, or a bitmap, in NBG0 to NBG3;
- `jo_vdp2_set_line_positions()`, `jo_vdp2_set_column_scroll()`: a position and a zoom for each line, a scroll for each column
  of 8 pixels (NBG0). `jo_vdp2_move_printf_to_nbg2()` leaves NBG0 to the game.

The tables that change are copied and applied with the image of the frame; the depths of the game that change need 5 tables, one per frame that waits.

## Depths with a color, cells of 16 colors

- `long_depths` (`jo_vdp2_rotation_screen`): the depths have 32 bits, twice the memory, and 7 of these bits are a color of
  the line color screen under the pixel of RBG0. With `JO_VDP2_BLEND_ADD`, it is a mist by pixel.
- `colors16`: a map of cells of 16 colors. A bank holds 4096 cells, 512 x 512 pixels, and each cell takes one of the 16
  groups of 15 colors of the palette.
- The index of the depth of the first pixel of the screen must stay in the bank: when a table covers only a part of the
  screen, keep its place before it (`Samples/demo - VDP2 ray tracing`).

## A texture of 2048 x 2048 pixels, the image of the VDP1 turned

- `map_pages = 16`: 4 x 4 pages (128 KB of map, a whole bank), a texture of 2048 x 2048 pixels that does not repeat. The cells
  are shared: 4096 cells of 16 colors (128 KB) chosen by a tool to paint all of it.
- `jo_vdp2_enable_frame_buffer_rotation()`: the VDP2 turns and zooms the whole image of the VDP1, at 50 or 60 images per second
  even if the 3D is slower. RBG0 must be displayed: its parameters A are used.
- `depths_in_2_banks`: the long depths take A0 and A1, 65536 of them: a depth and a color for each pixel of a big part of the screen
  (`Samples/demo - VDP2 ray tracing`). `jo_vdp2_set_depth_colors()` gives the colors: a mist and a light by pixel, without noise.
- `jo_vdp2_change_rotation_b()`: other values of the parameters B from a line of the screen, for a second object under the first
  one.

## 2 rotation screens: RBG0 and RBG1

`jo_vdp2_enable_rotation_pair()` shows 2 planes that turn, one in front of the other (`Samples/demo - VDP2 maze`: the walls on
RBG0, the floor and the ceiling on RBG1). They take the 4 banks:

| Bank | Holds |
|---|---|
| A0 | the picture of RBG0: 512 x 256 pixels of 256 colors, repeated |
| A1 | the depths (allocated by the function) |
| B0 | the cells of RBG1 |
| B1 | the pages of RBG1, the rotation parameters |

- No normal screen is displayed with them: no `jo_printf()` (`jo_font_create_printf()` makes the same text with sprites), no
  bitmap.
- RBG0 has a depth for each column (with its color to add), RBG1 one for each line. The VDP2 reads the depths of a line only in the
  VRAM, not in the color RAM (the emulators display both).
- The VDP2 reads the bank of the depths for each pixel: a CPU or a DMA that writes in it waits for the whole image. The engine copies
  the depths of RBG0 in the VBLANK of their image (10 KB).
- RBG0 is a bitmap because its map can't be in A1: the map of RBG1 is always in B1, and the VDP2 doesn't read maps in both.

### A maze

`jo_vdp2_load_maze()` and `jo_vdp2_maze_draw()` (`jo/maze.h`) use the 2 screens for corridors and rooms made of square cells: the 2 CPUs find
the wall of each column of the screen, the VDP2 draws the walls, the floor and the ceiling. About 4 ms per frame, nothing for the VDP1.

- The file is made by `Compiler/COMMON/jo_maze.py`: a text with the walls and the lamps, a picture for the walls, one for the floor.
- `jo_grid_move_with_pad()` (`jo/grid.h`) walks in it, stopped by the walls; `jo_grid_start()` starts a tour of its corridors.
- `jo_vdp2_maze_draw_sprite()` draws a monster or an object, cut by the walls in front of it. `jo_vdp2_maze_get_distance()`: what a shot hits.
- `jo_vdp2_set_depth_light()`: the color of the lamps on the walls. They dance at no cost: 128 colors.
- The game can change `cells` (a door that opens) and `light`: the walls follow at once, the floor keeps the light of its map.

## Blocks of the game

```c
unsigned short *table = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_USER, 4096);
...
jo_vdp2_free(table);
```

`jo_vdp2_malloc()` returns `JO_NULL` when the banks are full (with `JO_DEBUG`, an error message too). The blocks of the
game go in B1 first, then in B0.

## The color RAM

The color RAM (0x25F00000) holds the colors of the palettes: the sprites of 16 and 256 colors, the scroll screens of 16
and 256 colors, the 3D polygons in palette colors, the colors of `jo_printf()`.

| Mode (`jo_vdp2_set_color_ram_mode()`) | Colors | Palettes of 256 colors (`jo_create_palette()`) |
|---|---|---|
| `JO_VDP2_COLOR_RAM_2048` (by default) | 2048 of 15 bits | 8 (7 with `jo_printf()`, that keeps the first one) |
| `JO_VDP2_COLOR_RAM_1024` | 1024 of 15 bits | 4 (3 with `jo_printf()`) |
| `JO_VDP2_COLOR_RAM_1024_24_BITS` | 1024 of 24 bits | 4 (3 with `jo_printf()`); colors written with `jo_palette_set_color_24_bits()` |

- `JO_VDP2_COLOR_RAM_1024`: with `JO_VDP2_BLEND_EXTENDED`, 3 screens of palette colors are mixed together (in the other
  modes, the third one is not). The blur (`jo_vdp2_enable_blur()`) takes this mode while it is enabled.
- `JO_VDP2_COLOR_RAM_1024_24_BITS`: smooth gradients (a sky, a fog, a fade) without the steps of the colors of 15 bits.
  Load the palettes first: the functions of `jo_palette` write colors of 15 bits.
- A map of tiles (`jo_tilemap_load()`) takes one palette; a map of 16 colors keeps its 16 palettes of 16 colors in it.
- `jo_palette_free_from()` frees the last palettes (a level left): their place is given again.

## Soft sprites: a transparency for each pixel

A soft sprite (`jo/sprites.h`) is a picture whose pixels have their own transparency, 8 levels: smoke, clouds, the air around a
planet, the light and the edge of a ball of glass, a shadow with soft edges. The VDP2 mixes each pixel with the screens behind it,
without a grid of points.

1. `python3 Compiler/COMMON/jo_soft.py cd/SMOKE.SFT smoke.png` converts a picture with its alpha (a program in Python can call
   `jo_soft.write(path, light, alpha)`: the light added, the part of the background hidden).
2. `jo_sprite_enable_soft()` once, then `sprite = jo_sprite_load_soft("SMOKE.SFT", &palette)`.
3. Any function that draws a sprite: `jo_sprite_draw3D()`, a scale, 4 points for a shadow on the ground.

- The VDP1 writes the pixels as they are: 2 bytes per pixel of its VRAM, the time of an opaque sprite. The CPUs do nothing.
- The VDP2 mixes a pixel of the sprites with the screens, not with another sprite: 2 soft sprites one over the other, only the first
  one is seen. A soft sprite over a model of polygons hides it.
- It takes a palette of 256 colors, and the blend mode of the VDP2 (by ratios): not with the additive sprites or the glows.
- Not in the 640 and 704 pixels modes (8 bits per pixel in the frame buffer).

## A light by pixel on an object that turns: a lit sprite

The object turns and the lights are free: the pixels of its sides (a sprite of
the VDP1) are directions of its surface, 2045 of them, and the color RAM has the light of each direction.

1. A program renders the sides of the object: for each pixel its normal, how much light goes in its hollows, its cover
   (the edges are soft). `jo_normals.write(path, sides, place)` (`Compiler/COMMON/jo_normals.py`): the place around the object, reflected by gold,
   chrome, jade..., is computed there for each direction.
2. `jo_lit_sprite_load()`, then at each frame `jo_lit_sprite_light()` (a material, up to 3 lights that move) and `jo_lit_sprite_show()` (the side): a
   sprite for any function that draws one, several times if needed.

- 2 lights: 7 to 12 ms on each CPU (measured in Mednafen), whatever the number and the size of the sprites.
- A side of 144 x 176 pixels: 18 to 23 KB in RAM. An object that is the same after half a turn needs half of the sides (`turn=.5`).
- All the colors are taken: the background is in RGB (`jo_vdp2_set_nbg1_image()`), the other sprites too. The colors 2046 and 2047 are not used (the
  shadow of the VDP2, the end code of the VDP1).
