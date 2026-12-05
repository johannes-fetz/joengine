# Jo Engine vertical screen (TATE) {#tate}

The vertical shoot them up turn the TV on its side: the screen is taller than wide. With the module of the vertical screen, the game draws on the screen as the player sees it, 240 x 320 for a screen of 320 x 240 (224 x 320, 256 x 320...), and the engine turns the picture by a quarter of a turn for the TV turned to the left or to the right. The sample `Samples/demo - vertical screen` is a vertical shoot them up.

## In the makefile and the game

```
JO_COMPILE_WITH_TATE_MODULE = 1
```

```c
jo_tate_set(JO_TATE_LEFT);          /* the TV turned to the left: its top on the left (or JO_TATE_RIGHT, JO_TATE_OFF) */
w = jo_tate_get_screen_width();     /* 240: the screen as the player sees it */
h = jo_tate_get_screen_height();    /* 320 */
```

Without the module, `jo_tate_set()` does not exist and nothing of the engine is turned: no code, no test while the sprites, the text and the maps are drawn (a game without the module is the same program as before).

## What the engine turns

| Part | How |
|---|---|
| Sprites (`jo_sprite_draw3D()`, `jo_sprite_draw()`, the anchored, scaled, turned draws, the sprites on 4 points) | The position turned; the VDP1 turns the texture for free (each sprite is a distorted sprite). Centered coordinates from the center of the screen of the game, the others from its top left |
| Rectangles and polygons of the 2D (`jo_sprite_draw_rectangle()`, `jo_sprite_draw_color_4p_fixed()`), the clipping area (`jo_sprite_set_clipping_area()`) | Their corners turned |
| Text (`jo_printf()`) | The font turned in the VRAM, the columns and the lines of the screen of the game: 30 columns and 40 lines for 240 x 320 |
| Maps of tiles (`jo_tilemap_show_layer()`, `jo_tilemap_move_layer()`) | Each cell turned when the tiles are copied to the VRAM, the cells and the scroll of the screen of the game |
| 3D (`jo_3d_camera_look_at()`) | The camera turned around its view axis by a quarter of a turn |
| Sprite maps (`jo_map_draw()`) | Like the sprites |

The pad is not turned: up on the pad is up on the screen of the game.

## What the game turns itself

- The bitmaps and the scroll screens set by the game without the maps of tiles (NBG1 bitmap, `jo_vdp2_set_nbg2_8bits_image()`...): an image turned before (the converters of images do not turn them).
- The lines of the VDP2: the line scroll (`jo_vdp2_set_nbg1_line_scroll_bands()`), the colors of the back screen per line (`jo_set_background_line_colors()`) are the lines of the TV, the columns of the screen of the game.
- A 3D camera of its own (a matrix written by the game, the cells of a level): turned by `jo_3d_rotate_matrix_z()` (90 or -90 degrees, the side of the TV) after it.
- The sun of the 3D (`sun.h`): its sprites are drawn at the place of the TV.

## Change of side

`jo_tate_set()` while the game runs (an option of the game: the TV turned to the left or to the right) writes the font again and clears the text; the maps of tiles shown before are shown again by the game (`jo_tilemap_show_layer()`: their tiles turned the other way). The sample does it on C.

## Cost

A sprite is a distorted sprite instead of a normal sprite: the VDP1 draws it line by line along its height, about the same time for a sprite of the same size. The maps of tiles: one more test per cell written; the copy of the tiles to the VRAM by the CPU instead of the DMA (once per `jo_tilemap_show_layer()`). The text: the cells written one by one instead of a run.
