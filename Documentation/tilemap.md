# Jo Engine tile maps made with Tiled (JTM) {#tilemap}

[Tiled](https://www.mapeditor.org) is a free map editor for maps of tiles ([its documentation](https://doc.mapeditor.org)). The engine shows a map of Tiled on a scroll screen of the VDP2: the screen holds a window of 512 x 512 pixels around the camera, and `jo_tilemap_move_layer()` writes in it only the columns and the rows of tiles that come into view. The VDP2 displays and scrolls the screen by itself: a map can be thousands of tiles wide, for the cost of a few dozen words written per tile scrolled. The sample `Samples/demo - tiled map` shows a parallax of the 4 normal scroll screens of the VDP2, made with Tiled.

## From Tiled to the game

1. In Tiled: **File > New > New Map**, orientation **Orthogonal**, tiles of **8 x 8** or **16 x 16** pixels (the size of the map and of its tilesets).
2. Add a tileset (**New Tileset**, "Based on Tileset Image"): a PNG of tiles of the same size. Embedded in the map or saved in its own `.tsx` file: both are read.
3. Draw the tile layers. Flipped and rotated tiles (**X**, **Y**, **Z** keys of Tiled) are fine: the converter writes them as new tiles.
4. For the collisions, give a tile a custom property (Tileset editor, **Tile Properties**): `attribute` (int, 0 to 255), or `solid` (bool) for the attribute 1. The game reads them with `jo_tilemap_get_attribute()`.
5. Save the map as `.tmx` (the layer format of **Map > Map Properties > Tile Layer Format**: CSV, Base64 uncompressed, zlib or gzip; zstd with `pip install zstandard`).
6. Convert it into the folder `cd` of the game:

```
python3 Compiler/COMMON/jo_tiled.py level.tmx cd/LEVEL.JTM
python3 Compiler/COMMON/jo_tiled.py level.tmx cd/BACK.JTM --layers back,far   (only these layers, in this order)
python3 Compiler/COMMON/jo_tiled.py level.tmx cd/LEVEL.JTM --colors16         (tiles of 16 colors, see below)
python3 Compiler/COMMON/jo_tiled.py info cd/LEVEL.JTM                          (the content of a file)
```

The converter needs Python 3 and Pillow (`pip install pillow`).

## In the game

```c
static jo_tilemap       level;
static jo_tilemap_layer front;

void            my_camera(void)
{
    jo_tilemap_move_layer(&front, camera_x, camera_y);
}

void            jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_tilemap_load("LEVEL.JTM", &level);
    jo_tilemap_show_layer(&level, jo_tilemap_find_layer(&level, "front"), JO_NBG1_SCREEN, false, &front);
    jo_core_add_callback(my_camera);
    jo_core_run();
}
```

| Function | Use |
|---|---|
| `jo_tilemap_load()` | Read a `.JTM` file of the CD (it stays in the work RAM: its layers, for the collisions) |
| `jo_tilemap_load_from_memory()` | A `.JTM` file already in memory |
| `jo_tilemap_show_layer()` | Show a layer on NBG0, NBG1, NBG2 or NBG3: its tiles copied in the VRAM, the window written around the camera (0, 0); `repeat`: the map again out of it (a background without end) |
| `jo_tilemap_move_layer()` | Move the camera of a layer (in a callback of `jo_core_run()`: the screen scrolls with the image of the frame) |
| `jo_tilemap_get_tile()`, `jo_tilemap_get_attribute()` | The tile and the attribute at a point of a layer (pixels) |
| `jo_tilemap_set_tile()`, `jo_tilemap_set_attribute()` | Change them (an animated tile, a door that opens, a block broken): the screen shows the tile at once |
| `jo_tilemap_hide_layer()` | Hide a layer: its screen hidden, its tiles and its map freed in the VRAM (a level left; the palette: `jo_palette_free_from()`) |
| `jo_tilemap_find_layer()` | A layer by its name in Tiled |
| `jo_tilemap_free()` | Free the file loaded |

## The screens and the parallax

- **NBG1, NBG2, NBG3**: always (NBG1 then loses its bitmap: the drawing functions of NBG1). **NBG0**: only in a game without `jo_printf()` (`JO_COMPILE_WITH_PRINTF_MODULE = 0`): NBG0 holds its text.
- **4 planes at once** in 256 colors: the tiles of each screen go in their own bank of the VRAM (A for NBG0 and NBG1, B0 for NBG2, B1 for NBG3), so the VDP2 reads them all in its access slots. The rotation screen RBG0 is not supported: it takes 2 banks for itself.
- **The order of the planes**: `jo_core_set_screens_order(JO_NBG0_SCREEN, JO_SPRITE_SCREEN, JO_NBG2_SCREEN, JO_NBG3_SCREEN, JO_NBG1_SCREEN)` (the first in front).
- **A parallax**: the same camera divided for the planes further away (`camera_x >> 1`, `camera_x >> 2`).
- **Bands of lines at their own speed** (clouds, a sea): NBG1 scrolls each line on its own. `jo_vdp2_enable_nbg1_line_scroll_xy()` once, then each frame `jo_vdp2_set_nbg1_line_scroll_bands()` with the bands (lines, speed at their top and at their end, a part of the camera: `JO_FIXED_1 / 8`). For any other table, `jo_vdp2_next_nbg1_line_scroll_xy()` gives the one of the frame to fill (16.16 values: the x and the y of the image shown on each line). The map of NBG1 must then be written whole: a map repeated whose width in tiles is a power of 2 that divides the window (64 tiles of 8 x 8, 32 tiles of 16 x 16) is written once by `jo_tilemap_show_layer()`, any line can show any part of it. Keep an object that must stay whole (the sun) in one band.
- **A sky gradient** behind everything: `jo_color_gradient()` fills a color per line from a few stops, `jo_set_background_line_colors()` shows them.

## Tiles of 16 colors

With `--colors16`, each tile uses one of 16 palettes of 15 colors (the index 0 of each one is transparent), like the
tiles of most 2D games of the console:

- **Half the VRAM**: a tile of 8 x 8 takes 32 bytes instead of 64 (4096 tiles of 8 x 8 or 1024 of 16 x 16 in a bank).
- **Half the reads of the VDP2**: a screen of 16 colors takes one read of its cells instead of 2, more room for the other
  screens in the same bank.
- **The same code in the game**: the file says it, `jo_tilemap_show_layer()` sets the screen in 16 colors.

The converter shares the palettes between the tiles: each tile goes in the palette that grows the least. A tile of more
than 15 colors is reduced to 15, and when 16 palettes are not enough, the colors of all the tiles are reduced step by
step (it prints what it did). Draw the tileset with this in mind: a few groups of 15 colors (the stone, the grass, the
sky...), each tile in one group.

## Limits

- Tiles of 8 x 8 or 16 x 16 pixels, square, orthogonal maps.
- 256 colors: one palette of 255 colors for a map (the index 0 is transparent); more colors are reduced by the converter. 16 colors: 16 palettes of 15 colors. Each map takes a palette of 256 colors of the color RAM (8 palettes, see \ref vdp2_memory_guide).
- The tiles of a map fit in a bank of the VRAM (128 KB): 2048 tiles of 8 x 8, 512 tiles of 16 x 16 in 256 colors, twice more in 16 colors (the converter checks it).
- A map is 65535 x 65535 tiles at most; its file (2 bytes per tile and per layer, 1 more with the attributes) stays in the work RAM.
- The window is 512 x 512 pixels: screens of 320 or 352 pixels (not the high resolution modes of 640 and 704 pixels).

## The JTM format

Big endian. The tile 0 is empty (transparent): its index in the layers means no tile.

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | `magic` | char[4] | `JTM1` |
| 4 | `tile_size` | u8 | 8 or 16 |
| 5 | `layer_count` | u8 | Layers |
| 6 | `flags` | u16 | 1: some layers have attributes, 2: tiles of 16 colors |
| 8 | `width` | u16 | Tiles |
| 10 | `height` | u16 | Tiles |
| 12 | `tile_count` | u16 | Tiles, the empty tile 0 included |
| 14 | `color_count` | u16 | Colors (1 to 255; 16 colors: the color 16 x P + I is the index I of the palette P of a tile) |
| 16 | `colors` | u32 | Offset of the colors: `color_count` x u16 (Saturn RGB 555 with the bit 15), the colors 1 to `color_count` |
| 20 | `tiles` | u32 | Offset of the tiles: `tile_count` x `tile_size` x `tile_size` bytes (color indexes). Each tile is its 8 x 8 cells of the VDP2, 64 bytes each, rows of 8 pixels; a tile of 16 x 16: top left, top right, bottom left, bottom right. 16 colors: cells of 32 bytes, 2 pixels in a byte (the left one in the high bits) |
| 24 | `layers` | u32 | Offset of the layer records (`layer_count` x 32 bytes) |
| 28 | `size` | u32 | File size |
| 32 | `background` | u16 | The background color of the map in Tiled (Saturn RGB 555, 0: none) |
| 34 | | 2 bytes | Reserved |
| 36 | `tile_palettes` | u32 | 16 colors: offset of the palette of each tile (`tile_count` x u8, 0 to 15); else 0 |
| 40 | | 8 bytes | Reserved |

Layer record (32 bytes):

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | `name` | char[16] | Name in Tiled, 0 terminated |
| 16 | `tiles` | u32 | Offset of the tiles of the layer: `width` x `height` x u16, row after row |
| 20 | `attributes` | u32 | Offset of the attributes: `width` x `height` x u8, 0: the layer has none |
| 24 | | 8 bytes | Reserved |
