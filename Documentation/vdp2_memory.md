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
