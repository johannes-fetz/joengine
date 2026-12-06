# Jo Engine: walking, marks, echoes, aim and debris in a level of cells {#cells_gameplay}

Helpers for a first person game in a level of cells (`jo/cell.h`), taken from `Samples/demo - first person shooter`. The ways of the enemies through the doorways are in `path.md`.

## Walking: jo_cells_walker

```c
static jo_cells_walker  walker = {.radius = 20, .step = 24};

/* the obstacles of the game (the walls of the cells are tested before) */
static bool             is_free(const jo_cells_walker * const w, const jo_fixed x, const jo_fixed z)
{
    return (!jo_entities_is_blocked_at(x, w->position.y, z, w->radius, EYE_HEIGHT, JO_NULL));
}

/* each frame */
jo_cells_walker_move(&walker, dx, dz, is_free);
jo_cells_walker_fall(&walker, 900, 700, 60);
```

- `jo_cells_walker_move()`: the whole move, else the half, the quarter, the eighth of it (`JO_CELLS_MOVE_HALVINGS`: the edge of a cell, the top of stairs), else along X then along Z (he slides along the walls). Inside a solid (landed on an entity), he walks out but not through the walls. No move while he falls.
- `jo_cells_walker_fall()`: he stands on the floor of his cell, follows it down a step (stairs, a slope: no jump on each step) and falls when it is lower (a hole), up to the fastest fall.
- `is_free` can be `JO_NULL` (the walls only). It gets the walker: a door that starts to close on him in the doorway lets him leave it.

## Marks on the walls: jo/decal.h

```c
jo_decals_create(sprite_id, JO_FIXED_1 * 4, 24, gouraud_table);   /* 24 marks of 4 units */

/* a bullet hit a wall: jo_cells_ray_hit() gave t and the normal */
hit = origin + dir * t + normal;        /* a little in front of the wall */
jo_decal_add(&hit, &normal);

/* after jo_cells_draw() */
jo_decals_draw(60);                     /* sorted 60 units nearer than the walls */
```

The marks stay (the oldest one is replaced) and are drawn in one mesh, one draw per cell seen, with the depth bias, the window and the light of the lamps of the cell: a draw of a 3D sprite costs about 85 microseconds, 2 ms per frame for 24 separate marks. A neutral gouraud table (`jo_3d_add_gouraud_tables()`) lets the lamps tint them. Marks on something that moves (a door) are drawn by the game. `jo_decals_clear()` for a new level.

## The echo of the rooms

With `JO_COMPILE_WITH_AUDIO_DSP_MODULE = 1`:

```c
static const jo_audio_reverb    echoes[] = {{850, 60, 100, 100} /* tiles */, {350, 25, 127, 70} /* steel */};
static const unsigned char      cell_echoes[] = {0, 0, 1};          /* the echo of each cell of the level */

jo_audio_set_cell_reverbs(echoes, cell_echoes, 3);                  /* after jo_cells_load() */

/* each frame */
jo_audio_update_cell_reverb(player_x, player_y, player_z, 32);
```

The reverberation of the DSP changes when the player enters a cell of another echo. The cells after the table (the doors) keep the echo of the room he comes from. The sounds go to it by their field `reverb`.

## Lines of sight and positioned sounds

- `jo_cells_is_line_clear(a, b)`: no wall of the cells between 2 points. `jo_vector_fixed_direction()` gives the direction and the distance of the ray for the tests of the game (doors, panes of glass).
- `jo_audio_set_listener(x, z, yaw)` and `jo_audio_set_sound_position(sound, x, z, volume, range)`: the volume lower with the distance, the pan on the side of the listener. `jo_audio_play_sound_on_next_channel()`: the shots of a burst in turn on a group of channels.

## From the camera to the world: jo_3d_view_to_world()

A point given in the view of the camera (x to the right, y down, z forward, in world units) put back in the level, and the reverse. The camera is at `eye`, turned by `yaw` (degrees, 0 looks along +Z, positive toward +X) and `pitch` (positive looks down):

```c
/* the muzzle of the gun: 6 units right, 4 down, 20 forward of the eye */
jo_pos3D_fixed  m = {jo_int2fixed(6), jo_int2fixed(4), jo_int2fixed(20)}, muzzle;
jo_3d_view_to_world(&eye, yaw, pitch, &m, &muzzle);

/* where a target is on the screen: view.x / view.z and view.y / view.z */
jo_pos3D_fixed  view;
jo_3d_world_to_view(&eye, yaw, pitch, &target, &view);
```

With `eye` = `JO_NULL` only the direction is turned: the direction of a shot aimed at a point of the screen, the direction of a target seen from the camera. Uses: the weapon and the hand drawn in front of the camera, the start of a bullet, a lock on a target, a crosshair that follows the stick.

## The auto aim: jo_entities_auto_aim()

The shot of the player is turned toward the target nearest to its line, relative to the size of the target: in front of him, within its width and its height plus their margins, not hidden by a wall. The game gives which classes can be targets and their shape now:

```c
static bool     is_enemy(const jo_entity * const e)
{
    return (e->cls == &guard_class);
}

static bool     enemy_target(const jo_entity * const e, jo_auto_aim_target * const t)
{
    const guard *g = (const guard *)e->data;

    if (g->dead)
        return (false);
    t->radius = 12;                         /* half his width on the ground */
    t->top = g->crouched ? 40 : 64;         /* his height now */
    t->margin_side = t->margin_height = 10; /* the tolerance */
    t->aim_height = t->top * 3 / 4;         /* the chest */
    t->keep_aim = false;                    /* true: a shot that already hits it is not turned (a barrel) */
    return (true);
}

/* each shot: dir is turned toward the target found */
jo_entities_auto_aim(&eye, &dir, 2000, is_enemy, enemy_target, jo_cells_is_line_clear);
```

The list of the targets is kept between the shots and built again when the entities change (`JO_AUTO_AIM_MAX_TARGETS`). About 30 candidates per shot, a division each. `is_clear` can test the doors and the panes of glass of the game too.

## The share of the entities between the 2 CPUs

With `JO_COMPILE_WITH_DUAL_CPU_MODULE = 1`, the slave draws a part of the entities while the master draws the cells. `jo_entities_auto_slave_share()` gives this part (out of 1024) for the frame, measured on the previous frames:

```c
share = jo_entities_auto_slave_share();
/* the slave draws the entities from share, the master the others */
```

The slave gets more entities while it waits (`jo_core_slave_idle_time()`), fewer when the master waits for it (`jo_core_master_wait_time()`) and the cells are already all on one CPU (`jo_cells_get_share()`). From `JO_ENTITIES_SLAVE_SHARE_MIN` to `JO_ENTITIES_SLAVE_SHARE_MAX`, by steps of `JO_ENTITIES_SLAVE_SHARE_STEP`.

## Debris with gravity: jo/particle.h

Blood, shards of glass, a cap that flies off: small things thrown with a speed, that fall, turn, land on a floor and stay there a while. The game owns the table and draws them:

```c
static jo_particle  shard_array[24];
static jo_particles shards = {.particles = shard_array, .count = 24, .gravity = 600, .landed_pitch = 90};

jo_particle         *p = jo_particle_add(&shards);  /* the oldest one is replaced when all are used */
p->position = hit;
p->speed.y = -jo_int2fixed(150);                    /* units per second, y down */
p->floor = floor_y;                                 /* JO_PARTICLE_NO_FLOOR: falls until its life ends */
p->spin_yaw = 400;                                  /* degrees per second */
p->life = 1500;                                     /* ms */
shards.landed_life = 8000;                          /* how long it stays on the floor */

/* each frame */
jo_particles_update(&shards, elapsed_ms);
for (k = 0; k < 24; ++k)
    if (jo_particle_is_alive(&shard_array[k]))
        draw_shard(&shard_array[k]);                /* position, yaw, pitch, data */
```

On the floor it stops, takes `landed_pitch` (90: flat on the floor, `JO_PARTICLE_KEEP_PITCH`: as it was) and lives `landed_life` ms more. `data` points to what the game needs (the model, the entity it came from). `jo_particles_clear()` for a new level.
