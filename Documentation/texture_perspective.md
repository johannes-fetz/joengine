The perspective of the textures {#texture_perspective_guide}
===============================

The VDP1 maps a texture on a quad without perspective: it walks the 4 edges at a constant step. On a quad far deeper at
one end than at the other (a road ahead, a wall the camera drives along, a facade next to the player) the texture slides:
the lines of a window, of bricks, of a road marking bend, the texture fans out, and it moves when the camera turns. This
page says what the engine does about it by itself, what a game can set, what each setting costs, and how to choose.

## 1. What the engine does without any setting

| Case | What the engine does | Memory |
|------|----------------------|--------|
| A polygon spread in depth along the lines of its texture | Drawn in 2 to 16 bands of its lines (`jo_3d_set_texture_bands()`, on for the textures of the models) | None: a band of a texture is a texture |
| A polygon near the camera whose texture would slide more than 4 pixels (up to 12 when the CPUs miss time, see section 3) | Drawn in 2 x 2 parts, in 4 x 4 parts over 4 times that slide, each part with its tile of the texture. The tiles are made the first time a polygon needs them, in a cache in the VRAM left after the sprites: in parts from the next frame | The cache: up to 48 textures and 128 KB, given back when a sprite needs the room |
| A polygon through the near plane | Cut, each part with its piece of the texture | The same tiles |
| A polygon far away | Drawn as one: nothing to correct | None |

So a model without any setting is right in most places. What is left to the game:

- a texture the camera is often near to (walls, facades, the ground, a road): keep its tiles for good, no frame without
  them and no time spent making them while the game runs (section 2);
- a texture whose width is not a multiple of 16 has no tiles (of 32 for the 4 x 4 parts): **the widths of the textures
  of the scenery are multiples of 32**. Without tiles the texture is drawn whole next to the camera, stretched, and the
  game shows no error: `jo_mesh.write()` stops on a material drawn in parts whose texture has no tiles
  (`check_tiles()`), `jo_model.py` prints a warning;
- when the VRAM is full of sprites the cache has no room: check `jo_sprite_usage_percent()` after the loading of the
  biggest level.

## 2. The settings of a texture

One setting per texture (per material in a model: the converter writes it in the JOM file, the engine applies it when
the model is loaded). Nothing is set per polygon, and nothing in a JOL level: a level names models.

| MTL (`jo_model.py`) | `jo_mesh.py` | Function | What it does | VRAM | Use it for |
|---|---|---|---|---|---|
| (nothing) | (nothing) | | Section 1 | The cache | Objects, props, vehicles, what is rarely next to the camera |
| `jo_subdivision 1` | `SUBDIVISION` | `jo_3d_set_texture_subdivision()` | The tiles are made when the model loads and kept | About twice the texture | Walls, facades, grounds, roads: all that the camera comes near to |
| `jo_subdivision 3` | `SUBDIVISION_FINE` | `jo_3d_set_texture_subdivision_fine()` | Finer tiles too | More | A ground or a wall magnified next to the camera |
| `jo_subdivision 2` | `SUBDIVISION_NEAR` | `jo_3d_set_texture_subdivision_near_only()` | The same correction, the parts of a polygon sorted with the whole polygon | About twice the texture | A model of small quads already in the right order (a lamp against a ceiling) |
| `jo_subdivision_error N` | | `jo_3d_set_texture_subdivision_error()` | The slide in pixels over which a polygon is cut (default: 4 to 12, with the load of the CPUs) | | A fixed slide for a texture: less for a pattern of straight lines always near the camera, more for a texture without lines |
| | | `jo_3d_set_texture_subdivision_depth()` | Parts only nearer than a depth | | A ground: the parts cost CPU time for little far away |
| | | `jo_3d_set_texture_grid()` | A big quad whose texture repeats, drawn as a grid of cells | About twice the texture | Floors and roads made of a few big quads |
| `--grid` (option) | | | The same grid cut when the model is converted | None | The faces of an OBJ whose UV repeat |
| `jo_mipmaps 1` | `MIPMAPS` | `jo_3d_set_texture_mipmaps()` | Smaller copies drawn far away | A third of the texture | Every texture seen far: less VDP1 time, less flicker |

## 3. What it costs

- **CPU**: a quad drawn in 2 x 2 parts is 4 commands and 5 points more to project, in 4 x 4: 16 commands. Only the
  polygons near the camera are cut. Measured on a city of facades of 8 m (66 views):
  the same time for the scene with the facades cut for the perspective and without (18.0 ms on the master CPU both ways,
  1 command more per frame on average). The parts are not what makes a frame slow.
- **The load of the CPUs**: the slide allowed is 4 pixels when the frame is computed in time, and grows by half pixels up to
  8 when little time is left, up to 12 when the frame is late, then back. 2 polygons or 2 parts next to each other put their common points at the same place whatever
  their cuts, and these points move with the slide allowed: the texture glides, it never jumps and its lines have no notch.
- **The commands of the frame**: over a budget (3/5 of `JO_VDP1_MAX_COMMANDS` at least, more when the last frames left room
  in the table), the polygons are not cut any more. The ones that stay
  cut are the nearest ones: a depth adjusted at each frame (smaller after a frame that hit that limit, bigger again after
  30 frames without), the same polygons from a frame to the next. A game that hits the limit at each frame loses the
  correction farther away first; with more polygons than that, raise `JO_VDP1_MAX_COMMANDS` in its makefile.
- **VDP1**: the parts cover the same pixels as the quad. No more fill time.
- **VRAM**: the tiles kept (`jo_subdivision 1`) take about twice their texture. 16 colors textures (`jo_lut 1`) take a
  quarter of the room of the RGB ones: their tiles too.
- **What is slow is the opposite**: a model cut in many small quads when it was made (to avoid the parts) has all its
  points transformed at each frame, far away too, where nothing had to be cut.

Never turn a correction off to save time without the profiler before and after (\ref profile.h) and a look at the
nearest view of the game.

## 4. The size of the quads

- **Scenery the camera comes near to** (a street, a corridor, a circuit): quads of 2 to 8 m with `jo_subdivision 1`.
  The engine cuts the near ones, the far ones stay whole: the fewest points to transform.
- **A model cut by hand in small quads** may use `jo_subdivision 2`: its texture is corrected too, its polygons keep the
  order they have when they are drawn whole.
- **No long thin quads** next to the camera (a curb of 20 m by 20 cm): the bands and the parts follow the texture, not
  the shape; cut them along their length when the model is made.
- **Quads, not triangles**: a triangle squeezes its texture in its third corner, no setting corrects it.
- **A ground**: `jo_subdivision 3` next to the camera or `jo_3d_set_texture_grid()` on big quads, `jo_mipmaps 1` always,
  and no thin lines in its texture (they flicker far away).

## 5. Check

1. Go to the nearest place of the game to each kind of wall and turn the camera: the lines of the textures stay
   straight, nothing moves on a wall when the camera turns.
2. Look at the picture of the console (Mednafen without a filter that smooths or enlarges the picture: a filter draws
   wavy outlines of its own).
3. The sort is checked by the converter and by `jo_mesh.write()` (`jo_model.py --check-sort MODEL.JOM` for another file), the generators of scenery through
   `jo_mesh.write()` for the perspective.
4. The profiler before and after each change of a setting; `jo_core_get_late_frame_count()` over a lap or a walk.
