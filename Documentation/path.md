# Jo Engine ways through a level {#path}

An enemy that hunts the player in a level of rooms goes through the doorways: `jo/path.h` finds the shortest way from a position to another through points that the game gives, the 2 sides of each doorway between 2 rooms. The guards of `Samples/demo - first person shooter` use it.

## The points and the walls

The game gives the points on the floor and a function that tells if nothing is between 2 points (`jo_line_clear_function`, also used by `jo_entities_auto_aim()`): the walls of the cells (`jo_cells_is_line_clear()`), and its own obstacles (`jo_vector_fixed_direction()` gives the direction and the distance of the ray for its own tests):

```c
static bool         is_way_clear(const jo_pos3D_fixed * const a, const jo_pos3D_fixed * const b)
{
    return (jo_cells_is_line_clear(a, b) && !my_glass_between(a, b));
}

/* at the loading of the level: the 2 sides of each doorway, 40 units from its middle */
jo_path_build(points, count, true, WAIST_HEIGHT, STEP, is_way_clear);
```

- `pairs` true: the points `2k` and `2k + 1` are the 2 sides of a doorway, always joined (its door between them), and a position in the room of one of them sees both.
- `height`: the rays go at this height over the floor (the waist: over the furniture).
- `step`: the room of each point is found with `jo_cells_find()` (a level without cells: the rays toward the nearest points).
- The lengths between the points that see each other are computed once: a ray for each pair (13 doorways, 26 points: 325 rays, about 0.2 s at the loading). Up to `JO_PATH_MAX_POINTS` points.

## The way

```c
jo_pos3D_fixed      next;

if (!jo_path_next_point(&enemy_position, &player_position, &next))
    /* no way: the game chooses another one */;
/* walk toward next */
```

The next point is the position itself when nothing is between them. Else it is the first point of the shortest way (Dijkstra on the points). Each end gets rays only toward the nearest points of its room (`JO_PATH_ROOM_RAYS`): a ray through a level of cells costs 0.4 to 0.7 ms. The rays from the position to go to are kept for the next calls while it doesn't move (all the enemies hunt the player: once for them all).

## An enemy that walks: jo_path_follower

```c
typedef struct
{
    jo_path_follower    path;
    ...
}                       guard;

/* when it spawns */
jo_path_follower_reset(&g->path);

/* each frame */
if (!jo_path_follow(&g->path, &e->position, &to, elapsed_ms, &x, &z))
{
    /* no way found: another way of the game, kept as its way */
    my_other_way(&x, &z);
    g->path.x = x;
    g->path.z = z;
}
```

`jo_path_follow()` keeps the way of an enemy `JO_PATH_PERIOD` milliseconds while the position it goes to doesn't move and its next point is not reached, and computes `JO_PATH_BUDGET` ways per frame at most: the player seen by all the enemies in the same frame doesn't make a frame of 75 ms. The others keep their next point one more frame.

## Distance

`jo_distance_2d_approx(dx, dz)` (`jo/math.h`): the length on the floor without a square root, the longest axis plus 3/8 of the other one (within 6 %).
