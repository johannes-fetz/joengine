# Lighting: the ways to light a game and what each one costs {#lighting_guide}

The Saturn has no pixel shader. A light is always one of these: a color written in the corners of a polygon (its
gouraud table), a color written in a palette or in a color lookup table, a color added by the VDP2 to a whole screen, or
a picture of light drawn over the image. The engine has all of them. They don't cost the same at all: choose the cheapest
one that gives the picture you want, and keep the lights computed at each frame for the few places where nothing else
works.

## The short version

1. **Light that never changes is baked**: computed by the tool that makes the level, kept in the colors of the corners of
   the polygons. It costs nothing while the game runs, with as many lamps and shadows as you want.
2. **Light that changes without moving** (a flame that flickers, an alarm that pulses, a lamp switched on) is baked too,
   in color lookup tables that the engine writes at each frame, or it is a point light that stays where it is: both are
   cheap.
3. **Light that moves** (a torch carried, the headlights of a car, a fireball) is a dynamic point light. It is computed
   again at each frame on every polygon in its reach: **it is the most expensive light of the engine. Use very few of
   them, small, and only where the player looks.**
4. **A flash, the light of a place, a dusk, a night**: the color offset of the VDP2. It costs nothing.
5. **The lamp itself** (its halo, its rays, its reflection in the floor, its trail) is a glow, not a light: it lights
   nothing, costs little, and does most of the picture.

The same hall of 10 m with 7 colored lamps, a floor that reflects and the halos, measured in Mednafen at 30 images per
second (33.4 ms per frame), in the 2 samples of the engine:

| | `demo - 3D dynamic lights` (point lights, 3 of them move) | `demo - 3D baked lights` (baked, tables) |
|---|---|---|
| Master CPU | 28 to 29 ms | 13 to 14.5 ms |
| Slave CPU | 30 to 30.6 ms | 12.9 to 13.1 ms |
| The lamps in it | most of the difference | 1.5 ms (43 tables written) |

Both hold 30 images per second, but the first one has no time left for a game and the second one has more than half of
each CPU free. In a profile of the first one with 4 lamps that move, the update of the lights is 55 to 59 % of the master
CPU.

## The ways, from the cheapest

| Way | For | Cost while the game runs | Header, sample |
|---|---|---|---|
| Baked light | The lamps and the sun of a level, their shadows | None | The generator of the level; `demo - 3D baked lights` |
| Baked light in color lookup tables | A baked lamp that flickers, pulses, changes color or is switched | A few hundred words written per frame, whatever the number of polygons | `lamp.h`, `jo_lut_add_light()`; `demo - 3D baked lights` |
| Color offset of the VDP2 | A flash (shot, explosion, lightning), a fade, the tint of a place | None | `jo_effect_flash()`, `jo_effect_fade()`, `jo_effect_tint()` |
| Light of the engine | The sun on the objects that move and turn (one direction for the whole scene) | A few instructions per lit polygon | `jo_3d_light()`, `jo_3d_set_mesh_light()`; `demo - 3D camera` |
| Light at the vertices | A round object without a step of light per polygon | A gouraud table per polygon drawn | `jo_3d_set_mesh_smooth_light()` (`JO_COMPILE_WITH_3D_SMOOTH_LIGHT_MODULE`) |
| Light in bands | Cel shading | As the light of the engine | `jo_3d_set_light_bands()`; `demo - 3D cel shading` |
| Tint of an object | A character or a weapon that takes the light of the lamps around it | One sample of the lights per object, then free | `jo_3d_point_lights_sample()`, `jo_3d_set_tint()`; `demo - first person shooter` |
| Fog | Distance, night, a short draw distance | A gouraud table per polygon in the fog | `jo_3d_set_fog()`; `demo - 3D fog` |
| Glow | The halo of a lamp, a neon, a window, a lens flare | Little (up to 15 on the screen, drawn by the VDP2 or in the transparency layer) | `glow.h`; `demo - 3D dynamic lights` |
| Light trail | The lights of a car at night, a missile, a sword | The pixels of its ribbon (VDP1) | `light_trails.h`; `demo - 3D racing effects` |
| Shadow of an object | A car, a crate, a character on flat ground | 1 or 2 polygons | `box_shadow.h` (on a ground of the VDP2: `jo_3d_box_shadow_set_on_screens()`) |
| Environment map | Chrome, the paint of a car, a liquid metal that changes its shape | As a texture; smooth (`jo_3d_set_mesh_environment_smooth()`): more CPU time per polygon | `jo_3d_set_mesh_environment()`, `jo_3d_mix_mesh_shapes()`; `demo - environment mapping`, `demo - 3D chrome` |
| Bump mapping | The relief of a texture under the light of the engine | The colors of a bank per polygon, not its pixels | `bump.h`; `demo - 3D bump mapping` |
| Point light that stays where it is | A lamp of a level that is not baked: switched, flickering, pulsing, with shadows | Computed once; then about 20 microseconds per polygon whose light changes | `light.h` |
| Point lights by pixel | Lamps that multiply the textures instead of being added to them: stone, wood, metal under warm and cold lamps | Nothing for the VDP1, about 0.4 ms per frame for the CPUs, 4 palettes | `jo_3d_point_lights_set_per_pixel()`; `demo - 3D per pixel lights` |
| **Point light that moves** | A torch, headlights, a fireball | **All the polygons in its reach, at each frame** | `jo_3d_point_light_set_dynamic()`; `demo - 3D dynamic lights` |

## Baked light

The tool that makes the level (a Python generator with `Compiler/COMMON/jo_mesh.py`, or `jo_model.py` from the vertex
colors of an OBJ file) computes the light of each lamp on each corner of each polygon, with the shadows of the walls and
of the pillars, and writes it in the gouraud colors of the model (the chunk `GOUR` of a JOM file). The game loads the
model and draws it: nothing is computed.

- 16 keeps the texel as it is, less darkens it, more brightens it. A channel over 31 wraps around to dark (the VDP1 adds
  without saturation): the generator keeps each corner under 31 minus the brightest texel of the texture.
- The light is at the corners only. A lamp in the middle of a big wall lights nothing (4 dark corners): build the rooms
  as cells of 1 to 2 m, with the whole texture on each cell.
- A polygon lit the same at its 4 corners is drawn without gouraud by default (the same picture, faster: see
  \ref performance_guide).
- `tools/make_hall.py` of `demo - 3D baked lights` is a complete example: the hall, the light of 7 lamps, the shadows of
  the pillars, the level.

## Baked light that changes: the color lookup tables

A texture of 16 colors is drawn through a table of 16 colors in the VRAM. Writing the table changes at once every polygon
drawn with it, however many there are. The generator gives a table of their own to the polygons lit by a lamp (one table
for each level of its light on them), and the engine writes these tables at each frame from the intensity and the color
of the lamp: the lamp flickers, pulses, changes color or goes out, and its light on the walls follows.

- The lamps of a level (section `LGHT` of a JOL file, `baked = 1`, `table_light`): `jo_3d_lamps_add_level()`,
  `jo_3d_lamps_add_model_tables()` for each model, then `jo_3d_lamps_update()` at each frame. The scene of a level does it
  all (\ref scene_guide).
- By hand: `jo_lut_add_light()` writes a table as other colors plus a light; `jo_sprite_get_lut()` and
  `jo_3d_model_material_lut()` give the table of a sprite and of a material.
- Measured in `demo - 3D baked lights`: 43 tables for 7 lamps, 1.5 ms per frame with their halos.
- The limits: a baked lamp doesn't move; the textures must have 16 colors; each level of light of each lamp is a table of
  32 bytes of VRAM (`JO_3D_LAMP_TABLE_MAX`: 96 tables).

## The color offset of the VDP2

The VDP2 adds a color to every pixel of the screens you choose, for free.

- `jo_effect_flash()`: a shot, an explosion, a lightning. **Never a point light added for a few frames**: a light that
  appears is computed on all the polygons in its reach (a muzzle flash computed this way cost about 50 ms per shot in a
  game).
- `jo_effect_tint()`: the light of a place for as long as it lasts (the orange of a dusk, the blue of the snow, a night),
  with the flash and the fade over it.
- `jo_effect_fade()`: to black and back.

## The light of the engine

`jo_3d_light(x, y, z)` after the camera gives one direction of light for the whole frame. The polygons with
`JO_3D_USE_LIGHT` (`jo_3d_set_mesh_light()`, the material option `jo_light 1`) take a level of light from their normal
when they are drawn: the objects that move and turn are lit from the right side. It is the light of the cars, of the
characters and of the props; the scenery is baked.

- `jo_3d_set_mesh_smooth_light()` and `jo_3d_model_set_smooth_light()` light a mesh at its vertices: a round shape
  without a step per polygon.
- `jo_3d_set_light_bands()`: a few flat levels (cel shading), with `jo_3d_draw_outline()`.
- `jo_3d_set_palette_light()`: the same light with palette colors, the only one in the 640 and 704 pixels modes.
- The normals are unit vectors. The engine measures the normal of a polygon the first time it is lit; a game that writes
  normals of another length in a mesh already drawn calls `jo_3d_mesh_normals_changed()`.

## The objects in the light of the lamps: a tint

An object that moves is not lit by the point lights polygon by polygon. Read the light of the lamps at its place once
(`jo_3d_point_lights_sample()`: a ray for each lamp with shadows in reach) and draw the object with this tint
(`jo_3d_set_tint()`): a character that walks under a red lamp turns red. The entities of a level do it by themselves
(`jo_entities_prepare_draw()`). Sample again only when the object or a lamp has moved.

## Point lights

`light.h`. A point light has a place, a color, a radius and a strength, all around or in a cone. It lights the static
meshes given to it (`jo_3d_point_lights_add_mesh()`, in world coordinates) through their gouraud tables, over their
baked colors. Up to `JO_MAX_POINT_LIGHTS` (8) lights and `JO_MAX_POINT_LIGHT_MESHES` (64) meshes.

**A light that stays where it is** is computed once for each corner in its reach (up to 4 times its radius), with its
shadows (`jo_3d_point_lights_set_occlusion()`: a ray to each corner). After that:

- its intensity, its color, on and off are cheap: only the gouraud tables of the polygons it lights are written again,
  about 20 microseconds per polygon (an alarm on 300 polygons: about 2 ms per frame; 0.3 to 2 ms for the lamps of a base
  of a first person game);
- the work of a frame is bounded (`jo_3d_point_lights_set_update_work()`): with many lamps that change in the same frame,
  each one follows every 2 or 3 frames and the frame rate holds;
- the meshes that are not seen cost nothing (`jo_3d_point_lights_set_mesh_seen()`; the cells of a level tell it by
  themselves);
- moving it, turning its cone or changing the detail of a mesh computes it again on all the meshes: do it when a level
  loads, not in the game.

**A light that moves at each frame** is a dynamic light: `jo_3d_point_light_set_dynamic(id, true)`, with
`jo_3d_point_light_set_shadows(id, false)` and `jo_3d_point_light_set_sampled(id, false)` (the lamps of a level:
`LGHT.moving = 1`). Nothing is kept from a frame to the next: each time it moves or changes, all the polygons in its reach
are read and written again; when it doesn't change, nothing is computed. Its shadows are off by default (see below), it has
no cone, no light in detail, and its reach stops at 2 times its radius. It is the cheapest way to move a light, far cheaper than moving a light that
is computed once, and still the most expensive light of a frame.

A moving light that needs a cone (the headlights of a car, a torch) stays an ordinary light with its shadows off and
not sampled, moved with `jo_3d_point_light_set_position()` and `jo_3d_point_light_set_spot()` at each frame: only the
polygons in its reach are computed (about 1 ms for a circuit of 500 polygons).

Its shadows: `jo_3d_point_light_set_dynamic_shadows(id, true)`, with the boxes that stop the light
(`jo_3d_point_lights_set_shadow_boxes()`). In a scene, `jo_3d_scene_set_moving_shadows(true)` does it for all the lamps that
move, with the `MBOX.occluder` boxes of the level. Each corner in the reach of the light is tested against each box in its
reach: about 0.5 ms per frame for the 4 pillars of `demo - 3D dynamic lights`, one lamp computed at each frame. The edges
are soft, as wide as a quad of a room: use it for pillars and crates wider than the quads around them.

Never move at each frame an ordinary light that has its shadows on: a ray is cast to every corner in its reach.

## Point lights by pixel: a light that multiplies

The gouraud shading of the VDP1 adds the light to the texture: 16 + 8 brightens a dark joint between 2 stones as much as the
stone. The relief of the texture fades under a lamp, the colors turn pale. A real light multiplies: a dark texel stays dark, a
white stone takes the color of the lamp. `jo_3d_point_lights_set_per_pixel(true)` does it for each pixel, with the same
lights, the same shadows and the same polygons.

How: a pixel drawn by the VDP1 is not a color but a code, 5 bits for the logarithm of its red and 5 bits for the logarithm of its
blue. The gouraud shading adds the logarithms of the light, and the sum of 2 logarithms is a product. The VDP2 makes the color
of each code from 1024 colors, for free.

1. The textures of the lit meshes have 16 colors and are embedded in the models (`jo_model.py --embed-textures`, or
   `jo_mesh.py`).
2. `python3 Compiler/COMMON/jo_pixel_light.py -o cd/LIGHT.JPX cd/WALL.JOM cd/FLOOR.JOM` makes the tables from these models (in a
   generator: `jo_pixel_light.write()`).
3. Once the models are loaded and lit: `jo_3d_point_lights_load_per_pixel("LIGHT.JPX")`, then
   `jo_3d_point_lights_set_per_pixel(true)`. It can go back to the usual light between 2 frames.

What it costs, measured in Mednafen on a tour of the hall of `demo - 3D per pixel lights` (7 lamps, 3 of them move), usual light
then by pixel: VDP1 20.7 and 21.0 ms, master CPU 22.0 and 22.4 ms. A game that doesn't use it pays nothing.

Its limits:

- **The colors.** The green of a pixel is made from its red and its blue: warm, white and cold lamps on stone, wood, metal,
  sand, snow. No green, purple or pure red lamp nor texture (`jo_pixel_light.py` warns about the textures).
- **The color RAM.** The palettes 4 to 7 are taken: 3 palettes are left to the game next to the one of `jo_printf()`. Create
  them before the tables are loaded.
- **All the lit polygons** have a texture that is in the file, without the light in detail, fog, tint nor half transparency.
  The characters, the sprites and the meshes that are not lit by the point lights stay as they are, next to it.
- The steps of the light are 1/6 of a factor of 2: a very soft light on a plain texture shows bands. A texture with a grain
  hides them.

## Dynamic lights that move: sparingly

This is where a frame is lost. The rules:

- **One or two on the screen, not seven.** Each one adds its own cost at each frame where it moves. The 3 lamps that move
  of `demo - 3D dynamic lights` computed at each frame and its 4 others took the whole frame of both CPUs; the same hall
  baked takes half of it.
- **A small radius.** The cost is the number of polygons in the box of its reach (2 times its radius, walls, floor and
  ceiling together): half the radius is about a quarter of the floor under it. A lamp of 2.5 m in a room of 10 m reaches
  most of the room.
- **Move it only when it has to.** A lamp carried by a player who stands still costs nothing.
- **Several of them: in turns.** `jo_3d_point_lights_set_dynamic_turns(3)` computes one of 3 lights that move at each
  update, the others keep their light of the last time (each light follows its place with up to 2 frames of delay, the
  cost is the same at each frame). Measured in Mednafen on the 3 lamps that move of `demo - 3D dynamic lights`, along a
  wall: master CPU 28.2 to 19.1 ms, slave CPU 28.0 to 23.4 ms. A mesh seen again gets the light of all of them at once.
- **Not for a light that only looks like it moves.** A flame, an alarm, a neon that dies, a lamp that swings a little:
  the light on the walls can pulse and flicker where it is (cheap) while its glow moves.
- **Not for a flash.** A shot, an explosion: `jo_effect_flash()`.
- **Not for the light of a car on the road.** The corners of big quads light in steps. Draw a pool of light as a texture
  on the ground, light only the faces turned toward the lamp (`jo_3d_point_light_set_grazing()`), and let the glows and
  the trails do the rest (`demo - 3D racing effects`).
- **Small polygons under it.** The light is at the corners: rooms built as cells of 1 to 2 m. Turn the light in detail
  off for these meshes (`jo_3d_point_lights_set_mesh_detail()`, `jo_3d_scene_set_light_detail()`,
  `jo_cells_set_point_light_detail()`): it is on by default, made for big polygons under lamps that don't move, and it
  costs polygons drawn in parts. In `demo - 3D dynamic lights`, leaving it on loses the frame rate.
- **Share its time with the drawing.** `jo_3d_point_lights_start_update()` before the slave CPU starts to draw, then
  `jo_3d_point_lights_update()` right after: the master CPU computes the lights while the slave CPU draws. Give more
  objects to the slave CPU (`jo_core_balance_share()`); the scene of a level does both.
- **Measure.** `JO_COMPILE_WITH_PROFILER_MODULE = 1`, `jo_profile_print()`, `jo_core_get_late_frame_count()`: add the
  lamp, look at the master CPU, at a place where the lamp is near many polygons.

When a moving light is too much, the usual trades:

| Wanted | Instead of a dynamic light |
|---|---|
| A torch in a dark place | A dark baked level, a glow on the torch, the tint of the place (`jo_effect_tint()`), one small dynamic light at most |
| A projectile that glows | A glow and a light trail; a flash where it explodes |
| Lamps that turn (a lighthouse, a siren) | A baked lamp in tables for each direction, switched in turn; a glow that turns |
| Many colored lamps | Baked, in tables if they change |
| A lamp that follows the player in a corridor | Baked lamps along the corridor that go on and off as the player passes |

## The lamp itself: glows, trails, reflections

`glow.h`: a halo is added to the image (the VDP2 adds its color: no edge, no dark outline), it lights nothing.

- `jo_3d_glow_add()` for each lamp, `jo_3d_glows_draw()` at each frame; shapes: a star, a disc, a lit rectangle, a neon
  (`jo_3d_glow_set_shape()`).
- 2 modes (`jo_3d_glows_set_mode()`): the cells of a VDP2 screen (the default; the rotation screen is hidden while the
  glows are on: for inside places), or the transparency layer (`JO_3D_GLOW_LAYER`, see `transparency.h`: placed to the
  pixel, hidden pixel by pixel behind the meshes drawn in the layer as masks).
- A wall hides the glow of a lamp behind it: `jo_3d_glows_set_occlusion()` (a few rays per frame),
  `jo_3d_glows_set_occlusion_mesh()`, or masks in the layer.
- `jo_3d_glow_add_reflection()`: its reflection in a floor. `jo_3d_floor_reflection_begin()` draws the scenery again
  under a floor that reflects (the floor drawn over it in screen doors): the pieces reflected are transformed and drawn
  twice (about 9 ms of the master CPU in the hall of a first person game), keep it for one room.
- `jo_3d_light_flicker()` gives the intensity of a flame at a time, for a glow and for a light; `jo_color_hue()` a color
  that turns.
- `light_trails.h`: the ribbon left by a light that moves. `sun.h`: the sun and its lens flare.

## Shadows

- The shadows of the scenery are baked with its light.
- The shadows of the point lights that stay where they are: `jo_3d_point_lights_set_occlusion()` (the walls of the cells:
  `jo_cells_add_point_light_meshes(true)`; the boxes of a scene: `MBOX.occluder`). They are computed once, with the light.
- The shadow of an object on the ground: `box_shadow.h` (a hard one, or a soft texture drawn half transparent).
- The shadows of the dynamic lights: `jo_3d_point_light_set_dynamic_shadows()`, off by default; boxes only (a pillar, a
  crate, a wall), not the walls of the cells.

## A checklist

1. The scenery: baked. Its lamps that change: tables.
2. The objects: the light of the engine, a tint under the lamps.
3. The lamps: a glow each, a reflection where the floor shines.
4. The flashes and the mood: the color offset of the VDP2.
5. One dynamic light if the game needs it, small, without the light in detail, measured with the profiler.
6. The level drawn by the scene of the engine (\ref scene_guide): the lamps, the tables, the halos, the reflection and
   the 2 CPUs are handled by it.
