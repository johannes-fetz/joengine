# The scene of a level: models, lamps, reflection and collisions from a JOL file {#scene_guide}

A room, a hall, a street: models placed in the world, lamps, a floor that shines, walls the player can't cross. The scene
of the engine (`jo/scene.h`) loads all of it from a level file (`.JOL`, \ref level_format) and draws it. Nothing of the
level is in the program: the game keeps its camera, its player and its rules.

Samples: `demo - 3D baked lights` (the light baked in the models, the cheap way) and `demo - 3D dynamic lights` (the same hall
lit by point lights, 3 of them moving). Their `main.c` have no line about the hall. Read \ref lighting_guide before
choosing between them: the baked hall leaves more than half of each CPU free, the other one none.

## In the game

In the makefile: `JO_COMPILE_WITH_3D_MODULE = 1` (and the file system, on by default). With halos in the transparency
layer, the frame rate is 30 images per second at most (`JO_FRAMERATE = 2`).

~~~{.c}
static jo_3d_free_camera    camera;
static int                  time;

static void                 frame(void)
{
    jo_3d_free_camera_move_with_pad(&camera, JO_INPUT_PORT1_FIRST_DEVICE);
    jo_3d_lamps_update(++time);                             // the lamps that flicker, pulse, change color
    jo_3d_scene_push_out(&camera.position, EYE_MARGIN);     // the walker out of the walls and of the pillars
    jo_3d_free_camera_look_at(&camera);
    jo_3d_scene_draw(time);                                 // the instances seen, their reflection, the lamps: both CPUs
    // ... the objects of the game, while the slave CPU still draws
    jo_3d_scene_draw_glows(&camera.position);               // the halos, hidden behind the masks
    jo_3d_scene_draw_end();                                 // waits for the slave CPU
}

void                        jo_main(void)
{
    jo_core_init(JO_COLOR_Black);
    jo_3d_transparency_init(0, JO_NBG1_SCREEN);             // the halos in the transparency layer, added to the image
    jo_3d_transparency_set_blend(JO_VDP2_BLEND_ADD, 0);
    jo_3d_glows_set_mode(JO_3D_GLOW_LAYER);
    jo_3d_glows_enable(true);
    jo_3d_scene_load(jo_level_load("HALL.JOL"));
    jo_3d_lamps_update(0);
    jo_3d_free_camera_init(&camera, WALK_SPEED);
    jo_core_add_callback(frame);
    jo_core_run();
}
~~~

| Function | What it does |
|---|---|
| `jo_3d_scene_load()` | Loads the models of the level, places its instances, adds its lamps and their tables, turns the reflection on when a floor reflects |
| `jo_3d_scene_draw()` | Draws the instances whose box is in the view, shared between the 2 CPUs (the share follows the time each CPU waited for the other, `jo_core_balance_share()`), their reflection, the lamps; computes the point lights meanwhile |
| `jo_3d_scene_draw_glows()` | Draws the halos of the lamps and the masks that hide them |
| `jo_3d_scene_draw_end()` | Waits for the slave CPU |
| `jo_3d_scene_push_out()` | Keeps a point out of the collision boxes (a walker, with its radius) |
| `jo_3d_scene_set_reflection()` | The reflection in the floors on or off |
| `jo_3d_scene_set_light_detail()` | The light in detail of the point lights on or off for all the instances (on by default in the engine: turn it off for rooms built as small cells, and with lamps that move) |
| `jo_3d_scene_set_draw_distance()` | Draws the near model of the instances (`near_model` of the level) up to a distance and the others up to a farther distance (call it after the load) |
| `jo_3d_scene_set_fade()` | Fades the far instances into the sky and the ground (the color calculation of the VDP2, their far model in the colors of a palette) up to the far distance |
| `jo_3d_scene_set_load_callback()` | Calls a function after each model loaded by `jo_3d_scene_load()`: a loading bar (draw it, then `jo_core_run_frame()`) |
| `jo_3d_scene_get_mesh()` | The mesh of an instance, to change it |
| `jo_3d_scene_clear()` | Removes the scene (the models stay loaded) |

The lamps of the scene are the lamps of the engine (`jo/lamp.h`), in the order of the level:
`jo_3d_lamp_set_position()`, `jo_3d_lamp_set_color()`, `jo_3d_lamp_set_intensity()`, `jo_3d_lamp_get_light()`,
`jo_3d_lamp_get_glow()`.

## In the level file

| Section | Gives | Fields used by the scene |
|---|---|---|
| `MODL` | The models (JOM files of the root of the CD), loaded in this order | `file`, `first_box`, `box_count` |
| `MBOX` | The boxes of the models (vertical, in the model) | `x`, `z`, `half_x`, `half_z`: a collision box; `occluder = 1`: it also stops the light of the lamps that are not baked (its shadow) |
| `INST` | The models placed in the world | `model`, `x`, `y`, `z`, `yaw`; `half_x`, `half_z`: its collision box when its model has none; `reflected`: seen in the floors that reflect; `mirror`: a floor that reflects; `mask`: not drawn, hides the halos behind it; `depth_bias`: added to the sort keys of its polygons, positive: drawn behind (the pillars under a floor, see \ref depth_sorting_guide) |
| `LGHT` | The lamps | Place, color, `radius`, `strength`, `effect` (steady, flicker, pulse, hue), its halo (`glow_radius`, `glow_intensity`), the lamp itself (`core_radius`), `reflected` (its halo in the floor), `baked` and `table_light`, `moving` |

- **One model for each piece the engine can skip or give to a CPU**: a wall, the ceiling, each pillar, the floor. A room
  in one model is always drawn whole, by one CPU.
- **What is under a floor** (pillars, the bottom of a bridge): models of their own, their instances with a positive
  `depth_bias`. Without it, a pillar under the camera is sorted on its foot, nearer than the floor over it, and drawn
  over the floor (\ref depth_sorting_guide).
- **A mirror** is a floor at the height `y` of its instance. The instances with `reflected` are drawn a second time
  under it, then the floor over them one pixel out of two. Mark the walls and the pillars, not the ceiling (too dark in a
  floor to be seen) nor the small props.
- **A mask** is a model of a few boxes around what stands in front of the lamps (3 boxes for a pillar): its polygons are
  drawn in the transparency layer only, where they erase the halos behind them pixel by pixel. A mask costs its
  polygons: keep it simple.
- **The boxes**: a pillar has 2 of them, its plinth (the collision) and its shaft with `occluder = 1` (the shadow).
  A wall has one behind it.
- Up to `JO_3D_SCENE_MAX` (64) instances, `JO_3D_LAMP_MAX` (32) lamps, `JO_3D_LAMP_TABLE_MAX` (96) tables of baked
  lamps, `JO_MAX_POINT_LIGHTS` (8) lamps that are not baked, `JO_MAX_POINT_LIGHT_MESHES` (64) meshes lit by them.

## The lamps of a level: 3 kinds

| `LGHT` | The lamp | Its light on the walls | Cost |
|---|---|---|---|
| `baked = 1`, `table_light = 0` | Its halo, its sphere | In the colors of the corners of the models, made with the level | None |
| `baked = 1`, `table_light` > 0 | Flickers, pulses, changes color, can be switched or dimmed by the game | The part that changes is in color lookup tables written at each frame | A few hundred words per frame |
| `baked = 0` | A point light (`jo/light.h`): on the instances at the origin that are not masks, with the shadows of the `occluder` boxes | Computed by the engine | Computed once, then cheap while it stays where it is |
| `baked = 0`, `moving = 1` | A point light the game moves at each frame (`jo_3d_lamp_set_position()`): no shadow, or the ones of the `occluder` boxes with `jo_3d_scene_set_moving_shadows(true)` | Computed at each frame on the polygons in its reach | **High: one or two, small** |

A lamp that is not baked lights only the instances placed at the origin without a yaw (their points are in the world).

## Making the level: a generator

The level and its models are made by a Python program with the tools of the engine, never written by hand:
`Compiler/COMMON/jo_model.py` and `jo_mesh.py` for the models, `Compiler/COMMON/jo_level` for the level. The 2 samples
have theirs (`tools/make_hall.py`): copy the one that is nearest to your game.

~~~{.py}
import jo_level

level = jo_level.Level("HALL")
level.add("MODL", records=[dict(file=level.string("WALL0.JOM"), first_box=0, box_count=1),
                           dict(file=level.string("PILLAR0.JOM"), first_box=1, box_count=2),
                           dict(file=level.string("FLOOR.JOM")),
                           dict(file=level.string("MASKS.JOM"))])
level.add("MBOX", records=[dict(x=0, z=220, half_x=240, half_z=20),
                           dict(x=-80, z=-80, half_x=28, half_z=28),
                           dict(x=-80, z=-80, half_x=20, half_z=20, occluder=1)])
level.add("INST", records=[dict(model=0, reflected=1), dict(model=1, reflected=1),
                           dict(model=2, mirror=1), dict(model=3, mask=1)])
level.add("LGHT", records=[dict(x=-184, y=-112, z=0, r=255, g=140, b=50, radius=88, strength=256,
                                effect=1, glow_radius=24, glow_intensity=220, core_radius=4,
                                baked=1, table_light=256, reflected=1)])
level.write("cd/HALL.JOL")
~~~

`python3 Compiler/COMMON/jo_level dump cd/HALL.JOL` prints a level, `check` checks it (and `jo_level.validate()` in the generator).

For baked lamps the generator also:

1. computes for each corner of each polygon the light of each lamp (with the shadows of the pillars) and writes it in the
   gouraud colors of the model, each channel kept under 31 minus the brightest texel of the texture;
2. for a lamp that changes, keeps in the gouraud what the lamp gives at its lowest, and gives to the polygons it lights a
   material of their own for each level of the rest: the material has the lamp + 1 in the high byte of its value and the
   level in its low byte, its texture of 16 colors has its own color lookup table (`MLUT`). The engine writes these
   tables (`jo_3d_lamps_add_model_tables()`, done by the scene).

`tools/make_hall.py` of `demo - 3D baked lights` does both for a hall of 4 walls, 4 pillars and 7 lamps.

## Good practice

- Bake every lamp that doesn't move; give tables to the ones that change. Keep `baked = 0` for the lamps the game must
  move, and read \ref lighting_guide first.
- Rooms as cells of 1 to 2 m with the whole texture on each cell: the light is at the corners of the polygons.
- Textures of 16 colors for everything a baked lamp that changes lights (its tables).
- Turn the light in detail off (`jo_3d_scene_set_light_detail(false)`) for such rooms with lamps that are not baked.
- One floor that reflects, in the room where it shows.
- The near plane nearer than the walker can come to a wall (`jo_3d_display_level()`, and a radius for
  `jo_3d_scene_push_out()`): a wall cut by the near plane in the middle of the screen is clipped at each frame.
- Check the frame rate where the most pieces are seen: `jo_core_get_fps()`, `jo_core_get_late_frame_count()`,
  `jo_profile_print()`.

## Without the scene

The same pieces can be used one by one: the lamps (`jo/lamp.h`: `jo_3d_lamps_add_level()`,
`jo_3d_lamps_add_model_tables()`, `jo_3d_lamps_update()`, `jo_3d_lamps_draw()`), the reflection
(`jo_3d_floor_reflection_begin()`), the share of the CPUs (`jo_core_balance_share()`), the collisions
(`jo_3d_push_out_of_box()`), the rays (`jo_3d_ray_box_hit()`). A level of rooms and portals with doors and enemies is
made of cells instead (`jo/cell.h`, \ref cells_gameplay).
