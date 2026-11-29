# Jo Engine sprite pack (JSP) and palette file (JPL) {#sprite_pack_format}

A sprite pack (`.SPR` by habit) holds the 16 colors textures of a game in one file, each with its color lookup table and its **anchor**: the pixel of the texture drawn at the position of the object (the feet of a character, the hub of a wheel, the hand that holds a weapon). The frames of an animation can then be cut to their own pixels (each frame its own size, no transparent margin for the VDP1 to walk) and still stay in place: each frame has the anchor of the same point. The engine reads a pack with `jo_sprite_add_pack()` (see `jo_engine/jo/image.h`), one texture after the other: a pack of several hundreds of KB needs no buffer of its size in the work RAM.

The writer is `Compiler/COMMON/jo_sprite_pack.py`: from images on the command line, or from a Python program that makes the assets (its `Texture`, `write_pack()` and `write_palette()`). `jo_sprite_pack.py info FILE.SPR` prints the content of a pack.

## The textures in the game

| Function | The colors of the tables | Use |
|---|---|---|
| `jo_sprite_add_pack()` | RGB colors of the Saturn | Most sprites: drawn like RGB textures (gouraud shading, half transparency, the shadow and dark filters) for a quarter of the VRAM |
| `jo_sprite_add_pack_palette()` | Indexes of a palette (1 to 255), the code of the palette added | Sprites whose colors are in the color RAM: the VDP2 shows them with its color calculations and the priority of their sprite type (lights blended with the background) |
| `jo_sprite_add_pack_bank()` | The first color is a sub-palette (0 to 127) | Color bank mode: no table in the VRAM, each texture drawn with its color code (`jo_sprite_set_palette_code()`), a head-up display over the weather layers |
| `jo_sprite_replace_pack()` | RGB colors | The pixels, the tables and the anchors put in the place of sprites of the same sizes (another player's face and colors) |
| `jo_sprite_add_pack_from_memory()` | RGB colors | A pack read beforehand (`jo_fs_read_file()`) and kept: the sprites of a boss freed and added again in the middle of a level |

The palette of the packs of palette indexes and of color banks is a palette file read by `jo_palette_load()`.

The anchor of a sprite is `jo_sprite_get_anchor_x()` and `jo_sprite_get_anchor_y()` (the height of a character above its feet), `jo_sprite_set_anchor()` sets it for a sprite added in another way. The anchored draws (`jo/sprites.h`):

| Function | Draw |
|---|---|
| `jo_sprite_draw_anchored()` | The anchor at a position, flipped horizontally around it or not |
| `jo_sprite_draw_anchored_scaled_fixed()` | Scaled around the anchor (horizontally and vertically), flipped or not |
| `jo_sprite_draw_anchored_turned_fixed()` | Turned around the anchor (a jo_angle) |
| `jo_sprite_draw_turned_fixed()` | Turned around any point of the texture (its center: half its size) |

## Rules of the format

1. The file is big endian. A pack compressed by `jo_lz.py -f` is read as it is (the engine decompresses it while reading).
2. A texture is 16 colors: 2 pixels per byte (the left pixel in the high 4 bits), the index 0 transparent. The index 15 is also the end code of the VDP1 for the 3D polygons that use the texture: keep 14 colors (the default of the writer) for a texture that may go on a polygon.
3. The width is a multiple of 8 (504 at most), the height 255 at most: the sizes of the VDP1.
4. The textures follow each other: no index, no alignment. The sprite ids of a pack follow each other in the game, in the order of the file.

## Pack

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | `magic` | char[4] | `JSP1` |
| 4 | `count` | u16 | Number of textures |
| 6 | textures | | `count` textures, one after the other |

## Texture

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | `width` | u16 | Width in pixels (a multiple of 8) |
| 2 | `height` | u16 | Height in pixels |
| 4 | `anchor_x` | i16 | Horizontal position of the anchor, from the left of the texture (may be outside of it) |
| 6 | `anchor_y` | i16 | Vertical position of the anchor, from the top of the texture (may be outside of it) |
| 8 | `colors` | u16[16] | The color lookup table: RGB 555 of the Saturn (bit 15 set, blue in the high bits), or palette indexes, or in color bank mode the sub-palette in the first entry (see the table above). The entry 0 is not drawn |
| 40 | `pixels` | u8[width × height / 2] | The pixels, row after row from the top |

## Palette file

| Offset | Field | Type | Description |
|---|---|---|---|
| 0 | `magic` | char[4] | `JPL1` |
| 4 | `count` | u16 | Number of colors (255 at most) |
| 6 | `colors` | u16[count] | The colors (RGB 555 of the Saturn): the color k is the index k + 1 of the palette (the index 0 is transparent) |

## Writing a pack

From images (PNG, TGA...): the transparent pixels by their alpha channel (or the color of the top left pixel with `--key`), the colors reduced to 14 (`--colors`), the width padded to a multiple of 8, the anchor of each image after `@` (else `--anchor center`, `bottom` or `top-left`):

```
python3 Compiler/COMMON/jo_sprite_pack.py build cd/HERO.SPR walk0.png@12,31 walk1.png@12,31 --compress
python3 Compiler/COMMON/jo_sprite_pack.py info cd/HERO.SPR
```

From a Python program:

```python
import jo_sprite_pack as JSP
tex = JSP.Texture(width, height, indices, colors, anchor_x, anchor_y)   # indices: height rows of width indexes
JSP.write_pack("cd/HERO.SPR", [tex])
JSP.write_palette("cd/HUD.PAL", [JSP.saturn_color(255, 200, 40)])
```

In the game:

```c
int hero = jo_sprite_add_pack("HERO.SPR");              /* the first texture, the others follow it */
jo_sprite_draw_anchored(hero + frame, x, y, z, facing_left, false);
jo_sprite_draw_anchored_turned_fixed(blade, jo_int2fixed(hub_x), jo_int2fixed(hub_y), jo_int2fixed(z), angle, false);
```

See the sample `Samples/demo - sprite pack`.
