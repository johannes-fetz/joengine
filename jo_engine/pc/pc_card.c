/** @file pc_card.c
 *  @brief What the graphics card draws, prepared: the commands of the VDP1 as triangles (the setting `drawing`)
 *
 *  The card (sdl/pc_sdl_card.c) draws the frame of the VDP1 with many dots for one of the Saturn, and puts it with the screens of the
 *  VDP2, which the processor still makes (pc_vdp2.c). The processor draws the frame too, as the Saturn has it: the games read it.
 *  A card that can't: all is drawn by the processor, as before.
 */
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

static pc_card_vertex   *vertices = NULL;
static pc_card_command  *commands = NULL;
static pc_card_batch    *batches = NULL;
static int              made_count = 0;
static int              vertex_count, vertex_room = 0, command_count, command_room = 0, batch_count, batch_room = 0;

static void             *grown(void *array, int count, int *room, size_t size)
{
    if (count <= *room)
        return array;
    *room = count * 2;
    array = realloc(array, (size_t)*room * size);
    if (array == NULL)
        exit(1);
    return array;
}

static float            smooth(float from, float to, float v)
{
    const float         t = (v - from) / (to - from);

    return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t);
}

/*
** What lights the 3D: the lamps the game gives to jo, and the lights it draws (a halo, a flame: half transparent, or in the dots of
** a mesh). The strongest ones only, those near each other as one
*/
#define CANDIDATES      128
#define DEPTH_UNIT      128.0f          // of a depth of a polygon, in a place of jo (see DEPTH_BITS)
#define GIVEN_REACH     6.0f            // how far a lamp lights: so many times its halo
#define DRAWN_REACH     12.0f
#define GIVEN_PART      0.5f            // (the lamps of light.h already light the corners of the models)
#define NEAR            2.0f            // two lights are one: closer than so many times their size
#define LEAST_STRENGTH  0.02f
#define LARGEST         0.5f            // of the height of the screen: a bigger one is a veil on all the picture
typedef struct { float place[3], size, color[3], strength, reach; int view; } light;      // reach: so many times its size
static light            given[CANDIDATES], found[CANDIDATES];
static int              made_view;              // less than 0: not in the 3D
static bool             night;
static int              given_count = 0, found_count;
static pc_card_lights   lights = {.focal = 160}, parts[PC_VIEWS];     // of the view that is looked at; of each one of a split screen
static int              part_count = 1, part_views[PC_VIEWS], part_view = -1;                // -1: the whole screen

static struct { bool given, light_known; float sun[3], light[3]; } of_view[PC_VIEWS + 1];      // by the game, in this frame, in each window and in any one

extern int              __jo_vdp1_current_window;       // (of the engine: in the order of the Saturn)
extern _Bool            __jo_vdp1_windows_apart;

static int              window_now(void) { return (int)pc_get32(&__jo_vdp1_current_window) & (PC_VIEWS - 1); }

void                    __jo_pc_sun(int x, int y, int z)
{
    const float         v[3] = {(float)x, (float)y, (float)z}, length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    for (int w = window_now();; w = PC_VIEWS)
    {
        for (int k = 0; k < 3; ++k)
            of_view[w].sun[k] = length > 0 ? v[k] / length : 0;
        of_view[w].given = length > 0;
        if (w == PC_VIEWS)
            return;
    }
}

/* The matrices of a frame, and how many vertices each one has turned */
#define TURNS           64
#define SAME_TURN       0.002f
#define ONE             65536.0f
typedef struct { float axes[3][3]; int vertices, view; } turn;
static turn             turns[TURNS];
static int              turn_count = 0;

void                    __jo_pc_drawn_with(const int *matrix, const void *points, int count)
{
    const unsigned char * const from = (const unsigned char *)matrix;
    turn                t = {.vertices = count, .view = window_now()};
    int                 i = 0;

    pc_between_drawn_with(matrix, points, count, (int)pc_get32(&__jo_vdp1_current_window));
    for (int k = 0; k < 9; ++k)
        t.axes[k / 3][k % 3] = (float)(int)pc_get32(from + k * 4) / ONE;
    for (; i < turn_count; ++i)
    {
        float           most = 0;

        for (int k = 0; k < 9; ++k)
            most = fmaxf(most, fabsf(turns[i].axes[k / 3][k % 3] - t.axes[k / 3][k % 3]));
        if (most < SAME_TURN && (turns[i].view == t.view || !__jo_vdp1_windows_apart))
            break;
    }
    if (i < turn_count)
        turns[i].vertices += count;
    else if (turn_count < TURNS)
        turns[turn_count++] = t;
}

void                    __jo_pc_looks_from(const int *matrix) { pc_between_looks_from(matrix); }

/* The axes of the world in each view (the last one: the whole screen). The game's own when it says them, else those that most of the
   first frame is drawn with; then they follow the camera: something big that comes near, turned its own way, doesn't take their place */
#define ITS_AXES        0.1f        // from where they should be, by how the camera was turning
#define ITS_AXES_NOW    0.01f       // by how it has turned
static struct { turn now; float motion[3][3]; bool known; } worlds[PC_VIEWS + 1];
static const float      no_turn[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

static float            turned_from(const turn *a, const turn *b)
{
    float               most = 0;

    for (int k = 0; k < 9; ++k)
        most = fmaxf(most, fabsf(a->axes[k / 3][k % 3] - b->axes[k / 3][k % 3]));
    return most;
}

static const turn       *turn_near(const turn *to, float most, int view)
{
    const turn          *best = NULL;

    for (int i = 0; i < turn_count; ++i)
        if ((view < 0 || turns[i].view == view) && turned_from(&turns[i], to) < most)
            most = turned_from(&turns[i], to), best = &turns[i];
    return best;
}

static const turn       *most_used_turn(int view)
{
    const turn          *best = NULL;

    for (int i = 0; i < turn_count; ++i)
        if ((view < 0 || turns[i].view == view) && (best == NULL || turns[i].vertices > best->vertices))
            best = &turns[i];
    return best;
}

static turn             turned_by(const turn *from, const float motion[3][3])
{
    turn                out = *from;

    for (int i = 0; i < 9; ++i)
        out.axes[i / 3][i % 3] = from->axes[i / 3][0] * motion[0][i % 3] + from->axes[i / 3][1] * motion[1][i % 3] + from->axes[i / 3][2] * motion[2][i % 3];
    return out;
}

static const turn       *camera(void)
{
    const int           slot = part_view < 0 ? PC_VIEWS : part_view;
    static turn         found;
    const turn          *near;
    float               axes[4][3];

    if (most_used_turn(part_view) == NULL)
        return NULL;
    if (pc_between_camera(part_view, axes))
    {
        memcpy(found.axes, axes, sizeof(found.axes));
        return &found;
    }
    if (!worlds[slot].known)
        return most_used_turn(part_view);
    found = turned_by(&worlds[slot].now, worlds[slot].motion);
    near = turn_near(&found, ITS_AXES, part_view);
    return near != NULL ? near : &found;
}

/* How the camera has really turned is known now. together: the frame goes on from the one before */
static void             follow_worlds(bool together)
{
    for (int slot = 0; slot <= PC_VIEWS; ++slot)
    {
        const int       view = slot == PC_VIEWS ? -1 : slot;
        const turn      *near;

        if (most_used_turn(view) == NULL)
            continue;
        if (together && worlds[slot].known)
        {
            pc_between_turned(slot % PC_VIEWS, worlds[slot].motion);
            worlds[slot].now = turned_by(&worlds[slot].now, worlds[slot].motion);
            near = turn_near(&worlds[slot].now, ITS_AXES_NOW, view);
        }
        else
        {
            near = most_used_turn(view);
            memcpy(worlds[slot].motion, no_turn, sizeof(no_turn));
            worlds[slot].known = true;
        }
        if (near != NULL)
            worlds[slot].now = *near;
    }
}

void                    __jo_pc_game_light(int x, int y, int z)
{
    if (x == 0 && y == 0 && z == 0)
        return;
    for (int w = window_now();; w = PC_VIEWS)
    {
        if (!of_view[w].light_known)
            of_view[w].light[0] = (float)x / ONE, of_view[w].light[1] = (float)y / ONE, of_view[w].light[2] = (float)z / ONE;
        of_view[w].light_known = true;
        if (w == PC_VIEWS)
            return;
    }
}

/*
** The sun: outside, by day. The one of the game (its shadows, the picture of its sky, its light), else a place in the sky of its world
*/
#define DARK_SKY        0.15f       // no sun under it
#define DAY_SKY         0.32f       // all of it
#define DAY_STEP        0.05f       // from a frame to the next: it doesn't go out at once
#define LOWEST_SUN      0.30f       // over the ground: a lower one makes shadows without an end
#define SUN_EAST        0.45f
#define SUN_UP          0.75f
#define SUN_NORTH       -0.48f
#define IN_FRONT        0.2f        // of the eye: the sun can be seen, or nearly
#define MAP_AHEAD       0.9f        // the middle of what the shadows are cast on, in parts of its size
#define MAP_SIZE        2.2f        // half of its side, in parts of the mean distance of what is seen
#define MAP_DEEP        4.0f        // how far from it something still casts one, the same

/* Something of the view that is looked at, by where it can draw */
static bool             is_of_part(const int in[4])
{
    return part_view < 0 || (in[0] < lights.in[2] && in[2] > lights.in[0] && in[1] < lights.in[3] && in[3] > lights.in[1]);
}

static float            mean_distance(void)
{
    double              sum = 0, all = 0;

    for (int i = 0; i + 3 < vertex_count; i += 4)
    {
        const pc_card_vertex *q = &vertices[i];

        if (q->z <= 1 || !(commands[(int)q->command].texture[2] >> 16 & PC_CARD_SOLID) || !is_of_part(commands[(int)q->command].in))
            continue;
        const double    size = sqrt(fabs((q[3].x - q[0].x) * (q[2].y - q[1].y) - (q[3].y - q[0].y) * (q[2].x - q[1].x)));

        sum += size * log(q->z);
        all += size;
    }
    return all > 0 ? (float)exp(sum / all) : 0;
}

static void             cross(const float a[3], const float b[3], float to[3])
{
    for (int k = 0; k < 3; ++k)
        to[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
}

/* The sun of the sky: in its picture, or a sprite of the game. Once seen where it stays, its place in the world is known */
#define STAYS           0.03f       // between 2 frames, in the world: else it is a flash, a shot
#define FOR_FRAMES      5
static float            painted[3], maybe[3], sprite_sun[2];
static bool             painted_known = false, sprite_seen = false;
static int              maybe_frames = 0;

void                    __jo_pc_sun_seen(int x, int y)
{
    sprite_sun[0] = (float)x, sprite_sun[1] = (float)y;
    sprite_seen = true;
}

static void             look_for_painted_sun(const turn *of)
{
    float               x = sprite_sun[0], y = sprite_sun[1], v[3], length, moved = 0;

    if (of == NULL || lights.focal <= 0 || !(sprite_seen || pc_vdp2_painted_sun(&x, &y)))
    {
        maybe_frames = 0;
        return;
    }
    sprite_seen = false;
    v[0] = (x - lights.middle[0]) / lights.focal, v[1] = (y - lights.middle[1]) / lights.focal;
    length = sqrtf(v[0] * v[0] + v[1] * v[1] + 1);
    for (int k = 0; k < 3; ++k)
    {
        const float     way = (v[0] * of->axes[k][0] + v[1] * of->axes[k][1] + of->axes[k][2]) / length;

        moved = fmaxf(moved, fabsf(way - maybe[k]));
        maybe[k] = way;
    }
    maybe_frames = moved < STAYS ? maybe_frames + 1 : 0;
    if (maybe_frames < FOR_FRAMES || maybe[1] > 0)      // (under the ground)
        return;
    memcpy(painted, maybe, sizeof(painted));
    painted_known = true;
}

/* Once a frame, for all the views */
static void             find_day(void)
{
    const float         sky = pc_vdp2_sky(), wanted = !pc_set.sunlight || night ? 0 : smooth(DARK_SKY, DAY_SKY, sky);
    static bool         first = true;

    lights.day += wanted > lights.day + DAY_STEP && !first ? DAY_STEP : wanted < lights.day - DAY_STEP ? -DAY_STEP : wanted - lights.day;
    first = first && sky <= 0;
}

#define HAZE_FAR        9.0f        // times the mean distance: 2 thirds of the way to the color of the sky
#define HAZE_STEP       0.04f       // from a frame to the next: it doesn't beat with what comes in the picture

static void             find_haze(void)
{
    static float        far = 0;
    const float         mean = mean_distance();

    far = far <= 0 ? mean : mean > 0 ? far + (mean - far) * HAZE_STEP : far;
    pc_vdp2_far_color(lights.haze);
    lights.haze[3] = far > 0 ? 1 / (far * HAZE_FAR) : 0;
}

static void             find_sun(void)
{
    const int           mine = part_view < 0 ? PC_VIEWS : part_view;
    const bool          own = of_view[mine].given;
    const turn * const  of = camera();
    float               length, height, axes[3][3], size;

    if (part_view < 0)
        look_for_painted_sun(of);
    if (own)
        memcpy(lights.sun, of_view[mine].sun, sizeof(lights.sun));
    else if (of != NULL && painted_known)
        for (int k = 0; k < 3; ++k)
            lights.sun[k] = painted[0] * of->axes[0][k] + painted[1] * of->axes[1][k] + painted[2] * of->axes[2][k];
    else if (of_view[mine].light_known)
        memcpy(lights.sun, of_view[mine].light, sizeof(lights.sun));
    else if (of != NULL)
        for (int k = 0; k < 3; ++k)
            lights.sun[k] = SUN_EAST * of->axes[0][k] - SUN_UP * of->axes[1][k] + SUN_NORTH * of->axes[2][k];
    height = of != NULL ? -lights.sun[0] * of->axes[1][0] - lights.sun[1] * of->axes[1][1] - lights.sun[2] * of->axes[1][2] : 1;
    for (int k = 0; of != NULL && height < LOWEST_SUN && k < 3; ++k)
        lights.sun[k] -= of->axes[1][k] * (LOWEST_SUN - height);
    length = sqrtf(lights.sun[0] * lights.sun[0] + lights.sun[1] * lights.sun[1] + lights.sun[2] * lights.sun[2]);
    size = mean_distance() * MAP_SIZE;
    lights.spot[2] = 0;
    if (!own && painted_known && of != NULL && part_view < 0)
    {
        float           way[3];

        for (int k = 0; k < 3; ++k)
            way[k] = painted[0] * of->axes[0][k] + painted[1] * of->axes[1][k] + painted[2] * of->axes[2][k];
        lights.spot[2] = way[2] > IN_FRONT ? 1 : 0;
        lights.spot[0] = (way[0] / fmaxf(way[2], IN_FRONT) * lights.focal + lights.middle[0]) / (float)pc_mode.width;
        lights.spot[1] = (way[1] / fmaxf(way[2], IN_FRONT) * lights.focal + lights.middle[1]) / (float)pc_mode.height;
    }
    if (length <= 0 || size <= 0)
    {
        lights.day = 0;
        return;
    }
    for (int k = 0; k < 3; ++k)
        axes[2][k] = lights.sun[k] /= length;
    cross(fabsf(axes[2][1]) < 0.9f ? (const float [3]){0, 1, 0} : (const float [3]){1, 0, 0}, axes[2], axes[0]);
    length = sqrtf(axes[0][0] * axes[0][0] + axes[0][1] * axes[0][1] + axes[0][2] * axes[0][2]);
    for (int k = 0; k < 3; ++k)
        axes[0][k] /= length;
    cross(axes[2], axes[0], axes[1]);
    for (int i = 0; i < 3; ++i)
    {
        const float     reach = i == 2 ? -size * MAP_DEEP / MAP_SIZE : size;    // (the nearest to the sun: the smallest depth)

        for (int k = 0; k < 3; ++k)
            lights.sun_map[i][k] = axes[i][k] / reach;
        lights.sun_map[i][3] = -axes[i][2] * size * MAP_AHEAD / reach;
    }
}

void                    __jo_pc_projection(int distance)
{
    lights.focal = (float)distance / 65536;
}

void                    __jo_pc_lamp(const int place[3], int radius, int r, int g, int b, int intensity)
{
    const unsigned char * const from = (const unsigned char *)place;
    const float         color[3] = {(float)r / 255, (float)g / 255, (float)b / 255};
    light               *l;

    if (given_count == CANDIDATES || intensity <= 0)
        return;
    l = &given[given_count++];
    l->view = window_now();
    l->size = (float)radius * 65536 / DEPTH_UNIT;
    l->reach = GIVEN_REACH;
    l->strength = GIVEN_PART * (float)intensity / 256;
    for (int k = 0; k < 3; ++k)
    {
        l->place[k] = (float)(int)pc_get32(from + k * 4) / DEPTH_UNIT;
        l->color[k] = color[k];
    }
}

static float            distance_between(const light *a, const light *b)
{
    const float         x = a->place[0] - b->place[0], y = a->place[1] - b->place[1], z = a->place[2] - b->place[2];

    return sqrtf(x * x + y * y + z * z);
}

static void             add_light(const light *l)
{
    for (int i = 0; i < found_count; ++i)
        if ((l->view == found[i].view || !__jo_vdp1_windows_apart) && (l->place[2] <= 0) == (found[i].place[2] <= 0) && distance_between(l, &found[i]) < NEAR * (l->size + found[i].size) / 2)
        {
            light * const f = &found[i];
            const float   part = l->strength * l->size / (l->strength * l->size + f->strength * f->size);

            for (int k = 0; k < 3; ++k)
            {
                f->place[k] += (l->place[k] - f->place[k]) * part;
                f->color[k] += (l->color[k] - f->color[k]) * part;
            }
            f->size = l->size > f->size ? l->size : f->size;
            f->strength = l->strength > f->strength ? l->strength : f->strength;
            return;
        }
    if (found_count < CANDIDATES)
        found[found_count++] = *l;
}

/* Does a polygon of the 3D give light? A half transparent one can be glass, or water: see draw_fragment in sdl/pc_sdl_card.c. One in
   the dots of a mesh can be smoke, or a shadow. middle: of the view, in its coordinates */
/* Smoke, dust, spray: grey, and as bright everywhere. A halo or a flame has a color, or goes dark toward its sides */
#define GREY            0.4f
#define EVEN            0.6f
#define CLOUD           0.1f        // of its dots are alone: they stand for less and less smoke, see pc_solid_scattered()

static bool             is_dull(const float color[3], float even)
{
    const float         most = fmaxf(color[0], fmaxf(color[1], color[2])), least = fminf(color[0], fminf(color[1], color[2]));

    return even > EVEN && most - least < GREY * most;
}

static void             look_for_light(const pc_vdp1_command *c, pc_card_kind kind, const float x[4], const float y[4], const float z[4], const float middle[2])
{
    light               l = {.reach = DRAWN_REACH, .view = made_view < 0 ? made_view : made_view & (PC_VIEWS - 1)};
    float               part = 1, even = 0, wide, high, most, least, middle_z = (z[0] + z[1] + z[2] + z[3]) / 4;

    if ((c->ctrl & 15) == 4 && !(c->pmod & 4))      // (one color all over: a glass, a panel)
        return;
    if ((c->ctrl & 15) == 4)
        for (int k = 0; k < 3; ++k)
            l.color[k] = (float)(c->colr >> (5 * k) & 31) / 31;
    else if (!pc_solid_mean(c, l.color, &part, &even))
        return;
    if (is_dull(l.color, even))
        return;
    if (c->pmod & 4)
        for (int i = 0; i < 4; ++i)
        {
            const unsigned int g = pc_get16(PC_VDP1_VRAM + ((c->grda * 8u + (unsigned int)i * 2) & (PC_VDP1_VRAM_SIZE - 1)));

            for (int k = 0; k < 3; ++k)
                l.color[k] += (float)((int)(g >> (5 * k) & 31) - 16) / 31 / 4;
        }
    for (int k = 0; k < 3; ++k)
        l.color[k] = l.color[k] < 0 ? 0 : l.color[k] > 1 ? 1 : l.color[k];
    most = fmaxf(l.color[0], fmaxf(l.color[1], l.color[2]));
    least = fminf(l.color[0], fminf(l.color[1], l.color[2]));
    if (most <= 0)
        return;
    l.strength = most;
    l.strength *= smooth(kind == PC_CARD_VEIL ? 0.3f : 0.5f, kind == PC_CARD_VEIL ? 0.6f : 0.8f, most) * fmaxf(smooth(0.4f, 0.7f, (most - least) / most), kind == PC_CARD_VEIL ? smooth(0.85f, 1, most) : 0);
    wide = hypotf(x[0] + x[3] - x[1] - x[2], y[0] + y[3] - y[1] - y[2]) / 2;
    high = hypotf(x[0] + x[1] - x[2] - x[3], y[0] + y[1] - y[2] - y[3]) / 2;
    if (l.strength < LEAST_STRENGTH || wide > LARGEST * (float)pc_mode.height || high > LARGEST * (float)pc_mode.height)
        return;
    if (middle_z <= 0)                  // (a sprite)
        middle_z = 1;
    l.size = (wide + high) / 4 * sqrtf(sqrtf(part)) * middle_z / lights.focal;
    l.place[0] = ((x[0] + x[1] + x[2] + x[3]) / 4 - middle[0]) * middle_z / lights.focal;
    l.place[1] = ((y[0] + y[1] + y[2] + y[3]) / 4 - middle[1]) * middle_z / lights.focal;
    l.place[2] = z[0] > 0 ? middle_z : 0;
    add_light(&l);
}

/* The lamps of light.h: the engine lights the corners of the polygons with them, whatever is between. Their shadows are made here, for the
   ones that light the most of what is seen */
#define MOST_BULBS      64
#define BULB_NEAR       0.03f       // of its reach
#define VIEW_UNIT       512.0f      // of a place of the view, in a unit of the engine
#define BULB_FULL       65280.0f    // 256 x 255
static pc_card_bulb     bulbs[MOST_BULBS];      // in the world (units)
static int              bulb_count = 0;

void                    __jo_pc_point_lights_start(void) { bulb_count = 0; }

void                    __jo_pc_point_light(const int *place, int radius, int power)
{
    if (bulb_count == MOST_BULBS || radius <= 0 || power < 0)
        return;
    for (int k = 0; k < 3; ++k)
        bulbs[bulb_count].place[k] = (float)(int)pc_get32((const unsigned char *)place + k * 4) / 65536.0f;
    bulbs[bulb_count].reach = (float)radius;
    bulbs[bulb_count++].part = fminf((float)power / BULB_FULL, 1);
}

static bool             is_seen_here(const light *l) { return part_view < 0 || l->view == part_view; }

static float            lights_seen(const pc_card_bulb *b)
{
    const float         way = sqrtf(b->place[0] * b->place[0] + b->place[1] * b->place[1] + (b->place[2] - b->reach) * (b->place[2] - b->reach));

    return b->part * b->reach / (way + b->reach / 2);
}

static int              lights_more(const void *a, const void *b)
{
    const float         x = lights_seen(a), y = lights_seen(b);

    return x < y ? 1 : x > y ? -1 : 0;
}

static void             choose_bulbs(void)
{
    pc_card_bulb        all[MOST_BULBS + CANDIDATES];
    bool                known[CANDIDATES] = {false};    // a halo around a lamp of the engine
    float               axes[4][3], least;
    int                 count = 0;

    lights.bulb_count = 0;
    if (!pc_set.lights || pc_no_light)
        return;
    for (int i = 0; i < bulb_count && pc_between_camera(part_view, axes); ++i)
    {
        pc_card_bulb * const b = &all[count];

        *b = bulbs[i];
        for (int k = 0; k < 3; ++k)
            b->place[k] = (bulbs[i].place[0] * axes[0][k] + bulbs[i].place[1] * axes[1][k] + bulbs[i].place[2] * axes[2][k] + axes[3][k]) * VIEW_UNIT;
        b->reach *= VIEW_UNIT;
        b->inside = b->reach * BULB_NEAR;
        for (int k = 0; k < given_count; ++k)
            if (is_seen_here(&given[k]) && hypotf(hypotf(given[k].place[0] - b->place[0], given[k].place[1] - b->place[1]), given[k].place[2] - b->place[2]) < given[k].size)
            {
                known[k] = true;
                b->inside = fmaxf(b->inside, given[k].size);
            }
        count += b->part > 0 && b->place[2] > -b->reach;
    }
    for (int i = 0; i < given_count; ++i)       // (the light of its walls is in their colors: what moves has no shadow in it)
        if (!known[i] && is_seen_here(&given[i]))
        {
            all[count] = (pc_card_bulb){{given[i].place[0], given[i].place[1], given[i].place[2]}, given[i].size * given[i].reach, given[i].size, fminf(given[i].strength, 1)};
            count += all[count].place[2] > -all[count].reach;
        }
    qsort(all, (size_t)count, sizeof(*all), lights_more);
    least = count > PC_BULBS ? lights_seen(&all[PC_BULBS]) : 0;
    lights.bulb_count = count < PC_BULBS ? count : PC_BULBS;
    for (int i = 0; i < lights.bulb_count; ++i)     // (not at once, when another one takes its place)
    {
        lights.bulbs[i] = all[i];
        lights.bulbs[i].part *= least > 0 ? smooth(1, 1.3f, lights_seen(&all[i]) / least) : 1;
    }
}

/* How much of the screen it lights */
static float            seen(const light *l)
{
    return l->strength * l->size / ((l->place[2] > 0 ? l->place[2] : 1) + l->size);
}

static int              stronger(const void *a, const void *b)
{
    const float         x = seen(a), y = seen(b);

    return x < y ? 1 : x > y ? -1 : 0;
}

/* Is a light drawn the one of a lamp the game has given? On the screen */
static bool             same_light(const light *lamp, const light *drawn)
{
    const float         z = drawn->place[2] > 0 ? drawn->place[2] : 1;

    if (lamp->place[2] <= 0)
        return false;
    return hypotf(lamp->place[0] / lamp->place[2] - drawn->place[0] / z, lamp->place[1] / lamp->place[2] - drawn->place[1] / z) <
           lamp->size / lamp->place[2] + drawn->size / z;
}

static void             choose_lights(void)
{
    static light        all[2 * CANDIDATES];
    int                 count = 0;

    for (int i = 0; i < given_count; ++i)
        if (is_seen_here(&given[i]))
            all[count++] = given[i];
    for (int i = 0; i < found_count; ++i)
    {
        bool            known = !is_seen_here(&found[i]);

        for (int k = 0; k < given_count; ++k)
            known = known || (is_seen_here(&given[k]) && same_light(&given[k], &found[i]));
        if (!known)
            all[count++] = found[i];
    }
    qsort(all, (size_t)count, sizeof(*all), stronger);
    lights.count = count < PC_LAMPS ? count : PC_LAMPS;
    for (int i = 0; i < lights.count; ++i)
    {
        pc_card_lamp * const to = &lights.lamps[i];

        to->reach = all[i].size * all[i].reach;
        for (int k = 0; k < 3; ++k)
        {
            to->place[k] = all[i].place[k];
            to->color[k] = all[i].color[k] * all[i].strength;
        }
    }
}

int                     pc_between_count = 0, pc_between_wanted = 0;
float                   pc_between_parts[PC_MOST_BETWEEN];

/* The windows of the 3D, each with its camera: see pc_between_look() */
typedef struct { bool drawn; float left, top, right, bottom, middle[2]; int polygons, all; } view;      // polygons: more than the other places it is said to have. all: with these
static view             windows[PC_VIEWS], old_windows[PC_VIEWS];       // of the engine
static view             views[PC_VIEWS];                                // of a split screen, or the whole one
static float            old_focal = 160;
static const view       *here_in = &views[0];

static void             look_at(int number)
{
    here_in = &views[number];
    memcpy(lights.middle, here_in->middle, sizeof(lights.middle));
    pc_between_look(number);
}

_Bool                   pc_card_has_3d = false;
#define MIRROR_FRAMES   3           // (the frame that is drawn, the ones that wait)
static int              mirror_left = 0;

void                    __jo_pc_mirror(void) { mirror_left = MIRROR_FRAMES; }

static int              facet_count = 0;        // see note_facet()
static int              wall_count = 0, halo_count = 0, wave_count = 0;
static struct { float sum; int count; } shades;     // see measure_shade()

static bool             of_bytes = false;

static bool             places_gone = false;    // those of the textures in the picture of pc_atlas.c, of the frame before

void                    pc_card_begin(_Bool bytes)
{
    of_bytes = bytes;
    places_gone = pc_atlas_start();
    lights.water[3] = 0;
    pc_card_has_3d = false;
    night = pc_vdp2_night();
    found_count = 0;
    shades.sum = 0;
    shades.count = 0;
    facet_count = wave_count = wall_count = halo_count = 0;
    memset(windows, 0, sizeof(windows));
    pc_facets_start();
    vertex_count = command_count = batch_count = made_count = 0;
}

/* The card draws all the commands of a kind that follow each other at once */
static bool             in_layer = false;       // the command is one of pc_layer

/* A place of the layer on the screen */
#define LAYER_RIGHT     511         // the last dot of the frame buffer
static int              on_screen(int v, float from)
{
    return in_layer ? (int)floorf(((float)v - from) * pc_layer.bigger + 0.5f) : v;
}

static void             add_command(const pc_vdp1_command *c, pc_card_kind kind, unsigned int flags, float rim, pc_rectangle in, pc_rectangle user)
{
    if (in_layer && pc_mode.side > 0 && in.right >= LAYER_RIGHT)
        in.right += pc_mode.side;
    in = (pc_rectangle){on_screen(in.left, pc_layer.x0), on_screen(in.top, pc_layer.y0), on_screen(in.right + 1, pc_layer.x0) - 1, on_screen(in.bottom + 1, pc_layer.y0) - 1};
    user = (pc_rectangle){on_screen(user.left, pc_layer.x0), on_screen(user.top, pc_layer.y0), on_screen(user.right + 1, pc_layer.x0) - 1, on_screen(user.bottom + 1, pc_layer.y0) - 1};
    commands = grown(commands, command_count + 1, &command_room, sizeof(*commands));
    commands[command_count++] = (pc_card_command){{c->srca * 8u, (c->size >> 8 & 63u) * 8 | (c->size & 255u) << 16, c->pmod | flags << 16, c->colr},
                                                  {in.left, in.top, in.right + 1, in.bottom + 1}, {user.left, user.top, user.right + 1, user.bottom + 1}, (int)(rim * 255), 0, 0, 0};
    if (batch_count > 0 && batches[batch_count - 1].kind == kind && batches[batch_count - 1].seen == pc_seen_by(c->pmod) && batches[batch_count - 1].layer == in_layer)
        return;
    batches = grown(batches, batch_count + 1, &batch_room, sizeof(*batches));
    batches[batch_count++] = (pc_card_batch){kind, vertex_count / 4, 0, pc_seen_by(c->pmod), in_layer};
}

typedef struct { float x, y, z, u, v, shade[3]; } corner;

static float            between(const float v[4], float s, float t)
{
    return (v[0] * (1 - t) + v[1] * t) * (1 - s) + (v[3] * (1 - t) + v[2] * t) * s;
}

/* What the vertices were made from, to make them again a little before (pc_between.c) */
typedef struct { corner q[4]; pc_card_kind kind; int parts, command; float wider, middle[2]; unsigned int objects[4]; int vertices[4]; bool layer, stays; int batch, was; float far, went[2]; int window, view; } made;     // was, far, went: of a sprite (find_sprites())
static made             *all_made = NULL;
static int              made_room = 0;
static float            made_middle[2];
static unsigned int     made_objects[4];
static int              made_vertices[4];
static bool             making_again = false;

static int              made_command;
static const int        old_seen = 0;           // (not with the glasses)

static int              making_command(void) { return making_again ? made_command : command_count - 1; }

#define MOST_PARTS      8
/* A quad cut in parts x parts, each drawn as 2 triangles: 2 triangles alone don't put the texture where the VDP1 does. In the space:
   x and y are multiplied by z here, and divided by it by the card */
static void             add_quad(const corner q[4], int parts, float wider)
{
    pc_card_vertex      p[(MOST_PARTS + 1) * (MOST_PARTS + 1)];
    const int           row = parts + 1;
    float               middle_x = 0, middle_y = 0, of[8][4];

    if (pc_between_wanted > 0 && !making_again)
    {
        all_made = grown(all_made, made_count + 1, &made_room, sizeof(*all_made));
        all_made[made_count] = (made){{q[0], q[1], q[2], q[3]}, batches[batch_count - 1].kind, parts, command_count - 1, wider, {made_middle[0], made_middle[1]}, {0}, {0}, in_layer, false, batch_count - 1, -1, 0, {0, 0}, made_view, 0};
        memcpy(all_made[made_count].vertices, made_vertices, sizeof(made_vertices));
        memcpy(all_made[made_count++].objects, made_objects, sizeof(made_objects));
    }
    for (int k = 0; k < 4; ++k)
    {
        const float     all[8] = {q[k].x * q[k].z, q[k].y * q[k].z, q[k].z, q[k].u, q[k].v, q[k].shade[0], q[k].shade[1], q[k].shade[2]};

        for (int i = 0; i < 8; ++i)
            of[i][k] = all[i];
        middle_x += q[k].x / 4;
        middle_y += q[k].y / 4;
    }
    for (int i = 0; i < row * row; ++i)
    {
        const float     down = (float)(i / row) / (float)parts, across = (float)(i % row) / (float)parts;
        const bool      edge = i / row == 0 || i / row == parts || i % row == 0 || i % row == parts;
        const float     z = between(of[2], down, across);
        float           x = between(of[0], down, across) / z, y = between(of[1], down, across) / z;

        if (edge && wider > 0)
        {
            x += x > middle_x ? wider : -wider;
            y += y > middle_y ? wider : -wider;
        }
        if (in_layer)
            x = (x - pc_layer.x0) * pc_layer.bigger, y = (y - pc_layer.y0) * pc_layer.bigger;
        p[i] = (pc_card_vertex){x, y, z, between(of[3], down, across), between(of[4], down, across),
                                {between(of[5], down, across), between(of[6], down, across), between(of[7], down, across)}, (float)making_command()};
    }
    vertices = grown(vertices, vertex_count + parts * parts * 4, &vertex_room, sizeof(*vertices));
    for (int i = 0; i < parts * parts; ++i)
    {
        const int       at = i / parts * row + i % parts;

        vertices[vertex_count++] = p[at];
        vertices[vertex_count++] = p[at + 1];
        vertices[vertex_count++] = p[at + row];
        vertices[vertex_count++] = p[at + row + 1];
    }
    if (!making_again)
        batches[batch_count - 1].quads += parts * parts;
}

/* The halos, the smoke. Their distance isn't known: the halo of a lamp is as far as it, another one is where the same picture was */
typedef struct { corner q[4]; unsigned int texture[2]; bool layer, placed; float went[2]; } sprite;      // went: since the frame before. placed: is_placed()
static sprite           *old_sprites = NULL;
static int              old_sprite_count = 0;
#define MOST_SPRITES    512
#define SPRITE_WAY      0.1f        // of the screen, between two frames
#define SPRITE_SIZE     0.3f        // how much bigger or smaller

static bool             is_sprite(const made *m)
{
    return m->objects[0] == 0 && (m->layer || m->kind != PC_CARD_REPLACE || !pc_card_has_3d) && (commands[m->command].texture[2] >> 16 & PC_CARD_TEXTURED);
}

/* A sprite that the game has put in its world: how far it is is known, not what carries it (a tree stays there, the halo of a car goes with it) */
static bool             is_placed(const made *m)
{
    return m->objects[0] == PC_OF_CAMERA && m->vertices[0] < 0 && m->q[0].z > 0 && (commands[m->command].texture[2] >> 16 & PC_CARD_TEXTURED);
}

/* The dots of the layer aren't those of the screen */
static void             sprite_on_screen(const made *m, corner to[4])
{
    memcpy(to, m->q, sizeof(m->q));
    for (int k = 0; m->layer && k < 4; ++k)
        to[k].x = (to[k].x - pc_layer.x0) * pc_layer.bigger, to[k].y = (to[k].y - pc_layer.y0) * pc_layer.bigger;
}

static void             middle_and_size(const corner q[4], float to[3])
{
    to[0] = (q[0].x + q[1].x + q[2].x + q[3].x) / 4, to[1] = (q[0].y + q[1].y + q[2].y + q[3].y) / 4;
    to[2] = hypotf(q[2].x - q[0].x, q[2].y - q[0].y);
}

static void             keep_sprites(void)
{
    static int          room = 0;

    old_sprite_count = 0;
    old_sprites = grown(old_sprites, MOST_SPRITES, &room, sizeof(*old_sprites));
    for (int i = 0; i < made_count && old_sprite_count < MOST_SPRITES; ++i)
        if (is_sprite(&all_made[i]) || is_placed(&all_made[i]))
        {
            sprite * const to = &old_sprites[old_sprite_count++];

            sprite_on_screen(&all_made[i], to->q);
            memcpy(to->texture, commands[all_made[i].command].texture, sizeof(to->texture));
            to->layer = all_made[i].layer;
            to->placed = is_placed(&all_made[i]);
            memcpy(to->went, all_made[i].went, sizeof(to->went));
        }
}

static bool             same_picture(const made *m, const unsigned int texture[2], bool layer)
{
    return m->layer == layer && memcmp(commands[m->command].texture, texture, 2 * sizeof(*texture)) == 0;
}

/* Where the middle of a sprite as far as that was, a part of the way back */
static void             move_middle(const float here[2], float far, float part, float to[2])
{
    float               p[3] = {(here[0] - lights.middle[0]) / lights.focal * far, (here[1] - lights.middle[1]) / lights.focal * far, far};

    pc_between_move(PC_OF_CAMERA, -1, part, p);
    for (int k = 0; k < 2; ++k)
        to[k] = p[k] / p[2] * lights.focal + lights.middle[k];
}

/* Of a whole screen, one for all. Of a split one, a sprite is of the window where it is */
static void             find_views(void)
{
    if (pc_between_split())
        memcpy(views, windows, sizeof(views));
    else
    {
        memset(views, 0, sizeof(views));
        views[0] = (view){true, 0, 0, (float)pc_mode.width, (float)pc_mode.height, {lights.middle[0], lights.middle[1]}, 0, 0};
    }
    for (int i = 0; i < made_count; ++i)
    {
        made * const    m = &all_made[i];
        float           at[3];

        pc_between_settle(m->objects, m->vertices);
        m->view = pc_between_split() ? m->window : 0;
        middle_and_size(m->q, at);
        for (int k = 0; k < PC_VIEWS && m->view < 0; ++k)
            if (views[k].drawn && at[0] >= views[k].left && at[0] < views[k].right && at[1] >= views[k].top && at[1] < views[k].bottom)
                m->view = k;
        m->view = m->view < 0 ? 0 : m->view;
    }
}

static float            lamp_distance(const float here[3])
{
    for (int k = 0; k < lights.count; ++k)
    {
        const float * const at = lights.lamps[k].place;

        if (at[2] > 0 && hypotf(at[0] / at[2] * lights.focal + lights.middle[0] - here[0], at[1] / at[2] * lights.focal + lights.middle[1] - here[1]) < here[2] * SPRITE_SIZE)
            return at[2];
    }
    return 0;
}

/* The sprites of an animation: another picture, near where the last one was going */
#define ANIMATION_WAY   0.03f       // of the screen
#define SAME_DOT        0.5f

static float            apart_from(const sprite *old, const float here[3], const float expected[2], float there[3])
{
    middle_and_size(old->q, there);
    return fminf(hypotf(there[0] - expected[0], there[1] - expected[1]), hypotf(there[0] + old->went[0] - here[0], there[1] + old->went[1] - here[1]));
}

static void             find_sprites(void)
{
    const float         mean = mean_distance();
    int                 count = 0;

    for (int i = 0; i < made_count && count < MOST_SPRITES; ++i)
    {
        made * const    m = &all_made[i];
        corner          seen[4];
        float           here[3], there[3], expected[2], best = SPRITE_WAY * (float)pc_mode.width, near = pc_card_has_3d ? 0 : ANIMATION_WAY * (float)pc_mode.width;
        int             animated = -1;
        bool            stays = false;

        if (!is_sprite(m))
            continue;
        ++count;
        look_at(m->view);
        sprite_on_screen(m, seen);
        middle_and_size(seen, here);
        m->far = lamp_distance(here);
        if (m->far > 0)
            continue;
        if (m->layer)
            m->far = mean;
        move_middle(here, fmaxf(mean, 1), 1, expected);
        for (int k = 0; k < old_sprite_count; ++k)
        {
            float       apart;

            if (old_sprites[k].placed)
                continue;
            apart = apart_from(&old_sprites[k], here, expected, there);
            stays = stays || (!pc_card_has_3d && hypotf(there[0] - here[0], there[1] - here[1]) + fabsf(there[2] - here[2]) < SAME_DOT);
            if (!same_picture(m, old_sprites[k].texture, old_sprites[k].layer))
            {
                if (apart < near && fabsf(there[2] - here[2]) < SPRITE_SIZE * here[2])
                    near = apart, animated = k;
                continue;
            }
            if (apart < best && fabsf(there[2] - here[2]) < SPRITE_SIZE * here[2])
                best = apart, m->was = k;
        }
        if (stays)
            m->was = -1;
        else if (m->was >= 0 || animated >= 0)
        {
            middle_and_size(old_sprites[m->was >= 0 ? m->was : animated].q, there);
            m->went[0] = here[0] - there[0], m->went[1] = here[1] - there[1];
        }
    }
}

/* A placed sprite that isn't where the camera alone would have it (whatever its picture was: a flame has several) is carried: it goes from
   where the same picture was, one that no other sprite explains */
#define CARRIED_DOTS    1.5f

static void             find_carried(void)
{
    static bool         taken[MOST_SPRITES];
    corner              seen[4];
    float               here[3], there[3], expected[2];

    memset(taken, 0, sizeof(taken));
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < made_count; ++i)
        {
            made * const m = &all_made[i];
            float       best = pass == 0 ? CARRIED_DOTS : SPRITE_WAY * (float)pc_mode.width;
            int         found = -1;

            if (!is_placed(m) || m->stays)
                continue;
            look_at(m->view);
            sprite_on_screen(m, seen);
            middle_and_size(seen, here);
            move_middle(here, m->q[0].z, 1, expected);
            for (int k = 0; k < old_sprite_count; ++k)
            {
                float   apart;

                if (!old_sprites[k].placed || taken[k] || old_sprites[k].layer != m->layer || (pass > 0 && !same_picture(m, old_sprites[k].texture, m->layer)))
                    continue;
                apart = apart_from(&old_sprites[k], here, expected, there);
                if (pass == 0)
                    apart = hypotf(there[0] - expected[0], there[1] - expected[1]);
                if (apart < best && fabsf(there[2] - here[2]) < SPRITE_SIZE * here[2])
                    best = apart, found = k;
            }
            if (found < 0)
                continue;
            taken[found] = true;
            middle_and_size(old_sprites[found].q, there);
            m->went[0] = here[0] - there[0], m->went[1] = here[1] - there[1];
            m->stays = pass == 0;
            m->was = pass == 0 ? -1 : found;
        }
}

static void             move_sprite(const made *m, float part, corner q[4])
{
    const float         bigger = m->layer ? pc_layer.bigger : 1;
    corner              seen[4];
    float               here[3], there[2];

    sprite_on_screen(m, seen);
    middle_and_size(seen, here);
    if (m->was < 0 && m->far > 0)
        move_middle(here, m->far, part, there);
    else
        there[0] = here[0] - m->went[0] * part, there[1] = here[1] - m->went[1] * part;
    for (int k = 0; k < 4; ++k)
    {
        const corner * const was = &old_sprites[m->was < 0 ? 0 : m->was].q[k];

        q[k].x += (m->was >= 0 ? (was->x - seen[k].x) * part : there[0] - here[0]) / bigger;
        q[k].y += (m->was >= 0 ? (was->y - seen[k].y) * part : there[1] - here[1]) / bigger;
    }
}

/* The corners of a polygon a part of the way to the frame before (or to the next one) */
static void             move_corners(const made *m, float part, corner q[4])
{
    const float         focal = m->layer ? lights.focal / pc_layer.bigger : lights.focal;

    /* (a game can move the middle of its view, or its angle: a road that goes up and down, a zoom) */
    const float         much = fabsf(part), focal_here = part > 0 ? focal : focal * old_focal / lights.focal;
    const float         focal_there = focal_here + (part > 0 ? old_focal - lights.focal : lights.focal - old_focal) * much * focal / lights.focal;
    const int           window = m->window < 0 ? 0 : m->window;
    const view * const  now_in = part > 0 ? &windows[window] : &old_windows[window], * const then_in = part > 0 ? &old_windows[window] : &windows[window];
    const bool          known = m->window >= 0 && now_in->drawn && then_in->drawn && !m->layer;
    float               middle[2];

    for (int k = 0; k < 2; ++k)
        middle[k] = m->middle[k] + (known ? (then_in->middle[k] - now_in->middle[k]) * much : 0);
    look_at(m->view);
    memcpy(q, m->q, sizeof(m->q));
    if (m->objects[0] == 0 && (m->was >= 0 || m->far > 0 || m->went[0] != 0 || m->went[1] != 0))
        move_sprite(m, part, q);
    if (part > 0 && m->was >= 0 && m->objects[0] == PC_OF_CAMERA)
    {
        move_sprite(m, part, q);
        return;
    }
    for (int k = 0; k < 4 && m->objects[k] != 0; ++k)
    {
        float           p[3] = {(q[k].x - m->middle[0]) / focal_here * q[k].z, (q[k].y - m->middle[1]) / focal_here * q[k].z, q[k].z};

        pc_between_move(m->objects[k], m->vertices[k], part, p);
        q[k].x = p[0] / p[2] * focal_there + middle[0];
        q[k].y = p[1] / p[2] * focal_there + middle[1];
        q[k].z = m->objects[k] == PC_OF_SKY ? q[k].z : p[2];
    }
}

static void             add_moved(const made *m, float part)
{
    corner              q[4];

    bool                cut = false;

    pc_between_go_behind(true);
    move_corners(m, part, q);
    pc_between_go_behind(false);
    for (int k = 0; k < 4; ++k)
        cut = cut || q[k].z <= 0;
    in_layer = m->layer;
    add_quad(q, m->parts, cut ? 0 : m->wider);
}

static bool             of_scenery(const made *m)
{
    return m->objects[0] != 0 && m->objects[0] != PC_OF_SKY && pc_between_stays(m->objects[0]) && pc_between_stays(m->objects[2]);
}

/* The dots between two polygons, less than 0 when one is on the other */
static float            dots_apart(const corner a[4], const corner b[4])
{
    float               most = -1e9f;

    for (int side = 0; side < 8; ++side)
    {
        const corner    *of = side < 4 ? a : b, *from = &of[side & 3], *to = &of[(side + 1) & 3];
        const float     x = to->y - from->y, y = from->x - to->x, size = sqrtf(x * x + y * y);
        float           a_most = -1e9f, b_most = -1e9f, a_least = 1e9f, b_least = 1e9f;

        if (size < 0.01f)
            continue;
        for (int k = 0; k < 4; ++k)
        {
            const float one = (a[k].x * x + a[k].y * y) / size, two = (b[k].x * x + b[k].y * y) / size;

            a_most = fmaxf(a_most, one), a_least = fminf(a_least, one);
            b_most = fmaxf(b_most, two), b_least = fminf(b_least, two);
        }
        most = fmaxf(most, fmaxf(a_least - b_most, b_least - a_most));
    }
    return most;
}

/* The middle of what a polygon has on another one */
#define MOST_CORNERS    12
static bool             middle_on(const corner a[4], const corner b[4], float at[2])
{
    float               p[MOST_CORNERS][2], to[MOST_CORNERS][2], turn = 0;
    int                 count = 4, kept;

    for (int k = 0; k < 4; ++k)
    {
        p[k][0] = a[k].x, p[k][1] = a[k].y;
        turn += b[k].x * b[(k + 1) & 3].y - b[(k + 1) & 3].x * b[k].y;
    }
    for (int side = 0; side < 4; ++side)
    {
        const corner    *from = &b[side], *until = &b[(side + 1) & 3];

        kept = 0;
        for (int k = 0; k < count; ++k)
        {
            const float * const here = p[k], * const next = p[(k + 1) % count];
            const float in = ((until->x - from->x) * (here[1] - from->y) - (until->y - from->y) * (here[0] - from->x)) * turn;
            const float then = ((until->x - from->x) * (next[1] - from->y) - (until->y - from->y) * (next[0] - from->x)) * turn;

            if (in >= 0 && kept < MOST_CORNERS)
                to[kept][0] = here[0], to[kept++][1] = here[1];
            if ((in >= 0) != (then >= 0) && kept < MOST_CORNERS)
                to[kept][0] = here[0] + (next[0] - here[0]) * in / (in - then), to[kept][1] = here[1] + (next[1] - here[1]) * in / (in - then), ++kept;
        }
        memcpy(p, to, sizeof(p));
        count = kept;
    }
    at[0] = at[1] = 0;
    for (int k = 0; k < count; ++k)
        at[0] += p[k][0] / (float)count, at[1] += p[k][1] / (float)count;
    return count > 0;
}

/* How far the plane of a polygon is at a place of the screen (0: not known) */
static float            distance_at(const corner q[4], const float at[2])
{
    const float         ax = q[1].x - q[0].x, ay = q[1].y - q[0].y, bx = q[2].x - q[0].x, by = q[2].y - q[0].y, size = ax * by - ay * bx;
    const float         x = at[0] - q[0].x, y = at[1] - q[0].y;
    const float         one = (x * by - y * bx) / size, two = (ax * y - ay * x) / size;
    const float         inverse = 1 / q[0].z + (1 / q[1].z - 1 / q[0].z) * one + (1 / q[2].z - 1 / q[0].z) * two;

    return fabsf(size) < 1 || inverse <= 0 ? 0 : 1 / inverse;
}

/* The order of the next frame is right for its own places. Between the two, a piece of the ground that came after a car without
   being on it can be under it: it is drawn before it then */
#define KNOWN_ORDER     (-3.0f)     // dots of one polygon on another: the frame itself says which one is in front
#define LEAST_CLOSER    1.0f
#define SAME_DISTANCE   0.995f
#define FLAT_DISTANCE   0.92f       // of a shadow: it is on the ground, or a little under it
#define MOST_MOVING     1024
typedef struct { corner q[4]; float left, top, right, bottom; int view; } place;
static int              *order = NULL;
static place            places[MOST_MOVING];
static int              moving[MOST_MOVING], moving_count = 0;

static place            place_between(const made *m, float part)
{
    place               to = {.left = 1e9f, .top = 1e9f, .right = -1e9f, .bottom = -1e9f, .view = m->view};

    move_corners(m, part, to.q);
    for (int k = 0; k < 4; ++k)
    {
        to.left = fminf(to.left, to.q[k].x), to.right = fmaxf(to.right, to.q[k].x);
        to.top = fminf(to.top, to.q[k].y), to.bottom = fmaxf(to.bottom, to.q[k].y);
    }
    return to;
}

static bool             now_under(const made *ground, const place *here, const made *thing, const place *there)
{
    const float         before = dots_apart(ground->q, thing->q), after = dots_apart(here->q, there->q);
    float               at[2], far, near;

    if (before < KNOWN_ORDER || after >= 0 || after > before - LEAST_CLOSER || !middle_on(here->q, there->q, at))
        return false;
    far = distance_at(here->q, at), near = distance_at(there->q, at);
    return far > 0 && near > 0 && far >= near * (thing->kind == PC_CARD_REPLACE ? SAME_DISTANCE : FLAT_DISTANCE);
}

static void             find_order(float part)
{
    static int          order_room = 0;
    int                 count = 0;

    order = grown(order, made_count, &order_room, sizeof(*order));
    for (int i = 0; i < made_count; ++i)
    {
        const made      *m = &all_made[i];
        int             to = i;

        order[i] = i;
        if (m->layer || m->objects[0] == 0 || m->objects[0] == PC_OF_SKY)
            continue;
        if (!of_scenery(m))
        {
            if (count < MOST_MOVING)
                places[count] = place_between(m, part), moving[count++] = i;
            continue;
        }
        if (count > 0 && m->kind == PC_CARD_REPLACE)
        {
            const place here = place_between(m, part);

            for (int k = 0; k < count && to == i; ++k)
                if (here.left < places[k].right && here.right > places[k].left && here.top < places[k].bottom && here.bottom > places[k].top &&
                    now_under(m, &here, &all_made[moving[k]], &places[k]))
                    for (to = 0; order[to] != moving[k]; ++to)
                        ;
        }
        for (int k = to; k < i && to != i; ++k)
            if (all_made[order[k]].layer || dots_apart(all_made[order[k]].q, m->q) < KNOWN_ORDER)
                to = i;
        memmove(&order[to + 1], &order[to], (size_t)(i - to) * sizeof(*order));
        order[to] = i;
    }
    moving_count = count;
}

/* Something that moves is past the sides, and this comes after it: it can hide it */
static bool             hides_past_sides(int number, float part, const pc_rectangle *seen)
{
    const place         here = place_between(&all_made[number], part);

    for (int k = 0; k < moving_count && moving[k] < number; ++k)
        if ((places[k].left < (float)seen->left || places[k].right > (float)seen->right || places[k].top < (float)seen->top || places[k].bottom > (float)seen->bottom) &&
            here.left < places[k].right && here.right > places[k].left && here.top < places[k].bottom && here.bottom > places[k].top)
            return true;
    return false;
}

/* The scenery of the frame before, to be drawn under the next one: what has just left the screen is seen between them */
static made             *old_made = NULL;
static pc_card_command  *old_commands = NULL;
static int              old_count = 0, old_room = 0, old_command_count = 0, old_command_room = 0;

static void             keep_scenery(void)
{
    int                 last = -1;

    old_made = grown(old_made, made_count, &old_room, sizeof(*old_made));
    old_commands = grown(old_commands, command_count, &old_command_room, sizeof(*old_commands));
    old_count = old_command_count = 0;
    for (int i = 0; i < made_count; ++i)
    {
        const made      *m = &all_made[i];

        if (m->objects[0] == 0 || m->objects[0] == PC_OF_SKY || m->layer || m->kind != PC_CARD_REPLACE)
            continue;
        if (m->command != last)
        {
            old_commands[old_command_count] = commands[m->command];
            if (commands[m->command].tiles == 0)        // (its place can have another one; a fine one of the project keeps its own)
                old_commands[old_command_count].texture[2] &= ~((unsigned int)(PC_CARD_DECODED | PC_CARD_NUMBERED) << 16);
            ++old_command_count;
        }
        last = m->command;
        old_made[old_count] = *m;
        old_made[old_count++].command = old_command_count - 1;
    }
}

/* What the next frame shows of the world, seen from between: beyond its sides it doesn't know what is there */
static pc_rectangle     still_seen(int number, float part)
{
    const float         z = fmaxf(mean_distance(), 1);
    float               x[4], y[4];

    look_at(number);
    for (int k = 0; k < 4; ++k)
    {
        float           p[3] = {((k & 1 ? here_in->right : here_in->left) - lights.middle[0]) / lights.focal * z, ((k & 2 ? here_in->bottom : here_in->top) - lights.middle[1]) / lights.focal * z, z};

        pc_between_move(PC_OF_CAMERA, -1, part, p);
        x[k] = p[0] / p[2] * lights.focal + lights.middle[0];
        y[k] = p[1] / p[2] * lights.focal + lights.middle[1];
    }
    return (pc_rectangle){(int)ceilf(fmaxf(x[0], x[2])), (int)ceilf(fmaxf(y[0], y[1])), (int)floorf(fminf(x[1], x[3])), (int)floorf(fminf(y[2], y[3]))};
}

/* The surface of a water too: its waves are at the same place of the world */
#define DEPTHS          512.0f      // of a polygon, in a unit of the engine
static float            old_water_time = 0;

static void             water_between(pc_card_lights *l, float part)
{
    float               map[3][4], time = old_water_time - l->water_time;

    for (int i = 0; i < 12; ++i)
        map[i / 4][i % 4] = i < 8 ? l->water_across[i / 4][i % 4] : i % 4 == 3 ? -l->water[3] : l->water[i % 4];
    for (int i = 0; i < 9; ++i)
        map[i / 3][i % 3] /= DEPTHS;
    pc_between_map(part, map);
    for (int i = 0; i < 9; ++i)
        map[i / 3][i % 3] *= DEPTHS;
    memcpy(l->water_across, map, sizeof(l->water_across));
    for (int k = 0; k < 4; ++k)
        l->water[k] = k == 3 ? -map[2][3] : map[2][k];
    l->water_time += (time > 0.5f ? time - 1 : time) * part;
}

/* The lamps and the sun, as they are seen from between */
static pc_card_lights   lights_between(const pc_card_lights *of, float part)
{
    pc_card_lights      l = *of;
    float               spot[3] = {(l.spot[0] * (float)pc_mode.width - l.middle[0]) / l.focal, (l.spot[1] * (float)pc_mode.height - l.middle[1]) / l.focal, 1}, length;

    pc_between_sky(part, l.sky);
    for (int i = 0; i < l.count; ++i)
        if (l.lamps[i].place[2] > 0)
            pc_between_move(PC_OF_CAMERA, -1, part, l.lamps[i].place);
    for (int i = 0; i < l.bulb_count; ++i)
        pc_between_move(PC_OF_CAMERA, -1, part, l.bulbs[i].place);
    if (l.spot[2] > 0)
    {
        pc_between_move(PC_OF_SKY, -1, part, spot);
        l.spot[0] = (spot[0] / spot[2] * l.focal + l.middle[0]) / (float)pc_mode.width;
        l.spot[1] = (spot[1] / spot[2] * l.focal + l.middle[1]) / (float)pc_mode.height;
    }
    pc_between_map(part, l.sun_map);
    if (l.water[3] > 0)
        water_between(&l, part);
    length = sqrtf(l.sun_map[2][0] * l.sun_map[2][0] + l.sun_map[2][1] * l.sun_map[2][1] + l.sun_map[2][2] * l.sun_map[2][2]);
    for (int k = 0; length > 0 && k < 3; ++k)
        l.sun[k] = -l.sun_map[2][k] / length;           // (the way the depths of the picture of the sun go)
    return l;
}

static bool             is_whole_in(const place *at, const pc_rectangle *seen)
{
    return at->left >= (float)seen->left && at->right <= (float)seen->right && at->top >= (float)seen->top && at->bottom <= (float)seen->bottom;
}

/* What the frame before has past the sides of the next one. A polygon of the next one is cut there only when one of them is before it:
   else it goes on, with its own light */
#define MOST_PAST       1024
#define NEARER          0.97f
static struct { place at; int view; } past_sides[MOST_PAST];
static int              past_count = 0;

static void             find_past_sides(float part, const pc_rectangle *seen)
{
    past_count = 0;
    for (int i = 0; i < old_count && past_count < MOST_PAST; ++i)
    {
        const place     at = place_between(&old_made[i], part - 1);

        if (is_whole_in(&at, &seen[old_made[i].view]) || at.right < 0 || at.left > (float)pc_mode.width || at.bottom < 0 || at.top > (float)pc_mode.height)
            continue;
        past_sides[past_count].at = at;
        past_sides[past_count++].view = old_made[i].view;
    }
}

static bool             goes_on(int number, float part, const pc_rectangle *seen)
{
    const place         here = place_between(&all_made[number], part);
    float               at[2], near, far;

    if (is_whole_in(&here, seen))
        return true;
    if (past_count == MOST_PAST)
        return false;
    for (int k = 0; k < past_count; ++k)
    {
        const place * const other = &past_sides[k].at;

        if (past_sides[k].view != all_made[number].view || here.left >= other->right || here.right <= other->left || here.top >= other->bottom || here.bottom <= other->top ||
            !middle_on(here.q, other->q, at))
            continue;
        near = distance_at(other->q, at), far = distance_at(here.q, at);
        if (near > 0 && far > 0 && near < far * NEARER)
            return false;
    }
    return true;
}

/* A wall right beside the camera goes out of the screen before what is behind it, or is cut elsewhere: the next frame hasn't got all of
   it any more, and it would be seen through. Drawn after the last thing that it hides: if the next frame has it, it comes over it */
#define MOST_LEAVING    1024
static struct { int number, after; place at; } leaving[MOST_LEAVING];
static int              leaving_count = 0;

/* What the game draws over things that are nearer (a weapon in the hand): always in front */
#define NUMBERS         65536
static unsigned int     in_front[NUMBERS], in_front_now = 0;

static bool             nearer_than(const place *a, const place *b)
{
    float               at[2], near, far;

    if (a->view != b->view || b->left >= a->right || b->right <= a->left || b->top >= a->bottom || b->bottom <= a->top || !middle_on(b->q, a->q, at))
        return false;
    near = distance_at(a->q, at), far = distance_at(b->q, at);
    return near > 0 && far > 0 && near < far * NEARER;
}

static bool             can_be_hidden(const made *m) { return !m->layer && m->objects[0] != 0 && m->objects[0] != PC_OF_SKY; }

static bool             covers_nearer(int k, const place *there)
{
    for (int i = 0; i < k; ++i)
        if (can_be_hidden(&all_made[order[i]]) && of_scenery(&all_made[order[i]]) && nearer_than(&there[i], &there[k]))
            return true;
    return false;
}

/* It comes after all the scenery of its view */
static void             find_in_front(const place *there)
{
    ++in_front_now;
    for (int v = 0; v < PC_VIEWS; ++v)
    {
        int             first = made_count;
        bool            any = false;

        for (int k = made_count - 1; k >= 0 && !(all_made[order[k]].view == v && can_be_hidden(&all_made[order[k]]) && of_scenery(&all_made[order[k]])); --k)
            first = k;
        for (int k = first; k < made_count && !any; ++k)
            any = all_made[order[k]].view == v && can_be_hidden(&all_made[order[k]]) && covers_nearer(k, there);
        for (int k = first; k < made_count && any; ++k)
            if (all_made[order[k]].view == v && all_made[order[k]].objects[0] < NUMBERS)
                in_front[all_made[order[k]].objects[0]] = in_front_now;
    }
}

/* What the next frame has too, whole and at the same place, doesn't have to be drawn again: found by its points */
#define LINKS           4096
#define SAME_CORNER     1.5f        // dots
static int              links[LINKS], *next_link = NULL;

static unsigned int     link_of(const made *m)
{
    return (unsigned int)((size_t)pc_between_point(m->objects[0], m->vertices[0]) / 4 * 31 + (size_t)pc_between_point(m->objects[2], m->vertices[2]) / 4) % LINKS;
}

static void             link_all(void)
{
    static int          room = 0;

    next_link = grown(next_link, made_count, &room, sizeof(*next_link));
    memset(links, -1, sizeof(links));
    for (int k = 0; k < made_count; ++k)
    {
        const unsigned int at = link_of(&all_made[order[k]]);

        next_link[k] = links[at];
        links[at] = k;
    }
}

static bool             is_still_drawn(const made *old, const place *at, const place *there)
{
    for (int k = links[link_of(old)]; k >= 0; k = next_link[k])
    {
        const made * const m = &all_made[order[k]];
        bool            same = can_be_hidden(m) && m->view == old->view;

        for (int i = 0; i < 4 && same; ++i)
            same = fabsf(there[k].q[i].x - at->q[i].x) < SAME_CORNER && fabsf(there[k].q[i].y - at->q[i].y) < SAME_CORNER;
        if (same)
            return true;
    }
    return false;
}

static void             find_leaving(float part)
{
    static place        *there = NULL;
    static int          room = 0;

    leaving_count = 0;
    there = grown(there, made_count, &room, sizeof(*there));
    for (int k = 0; k < made_count; ++k)
        if (can_be_hidden(&all_made[order[k]]))
            there[k] = place_between(&all_made[order[k]], part);
    find_in_front(there);
    link_all();
    for (int i = 0; i < old_count && leaving_count < MOST_LEAVING; ++i)
    {
        const view * const in = &views[old_made[i].view];
        place           at;
        int             after = -1;

        if (!of_scenery(&old_made[i]))
            continue;
        at = place_between(&old_made[i], part - 1);
        if (at.right <= in->left || at.left >= in->right || at.bottom <= in->top || at.top >= in->bottom || is_still_drawn(&old_made[i], &at, there))
            continue;
        for (int k = made_count - 1; k >= 0 && after < 0; --k)
        {
            const made  *m = &all_made[order[k]];

            if (can_be_hidden(m) && (m->objects[0] >= NUMBERS || in_front[m->objects[0]] != in_front_now) && nearer_than(&at, &there[k]))
                after = k;
        }
        for (int k = 0; k < leaving_count; ++k)     // (and after another one, that it hid)
            if (leaving[k].after > after && nearer_than(&at, &leaving[k].at))
                after = leaving[k].after;
        if (after >= 0)
        {
            leaving[leaving_count].number = i;
            leaving[leaving_count].at = at;
            leaving[leaving_count++].after = after;
        }
    }
}

/* Under all: what the next frame has past its own sides. In a corner of the screen, or on a wall right beside the camera, neither of the
   two frames may be whole */
static int              add_past_sides(float part, const pc_rectangle *seen, pc_card_command *to, int first, int room)
{
    int                 count = 0;

    for (int i = 0; i < made_count && count < room; ++i)
    {
        place           at;

        if (all_made[i].layer || all_made[i].kind != PC_CARD_REPLACE || !of_scenery(&all_made[i]))
            continue;
        at = place_between(&all_made[i], part);
        if (at.right < 0 || at.left > (float)pc_mode.width || at.bottom < 0 || at.top > (float)pc_mode.height || is_whole_in(&at, &seen[all_made[i].view]))
            continue;
        to[count] = commands[all_made[i].command];
        made_command = first + count++;
        add_moved(&all_made[i], part);
    }
    return count;
}

/* The frame a part of the way back to the one before: the same commands, their corners elsewhere. drawn: the batches of the frame,
   kept; its own commands come after those of the scenery before */
static void             draw_between(int number, float part)
{
    static pc_card_batch *all_batches = NULL;
    static pc_card_command *all_commands = NULL;
    static int          batches_room = 0, commands_room = 0;
    const bool          with_old = old_command_count + command_count <= PC_CARD_COMMANDS;
    const int           under = with_old ? old_command_count : 0;
    const int           vertices_before = vertex_count;
    pc_rectangle        seen_then[PC_VIEWS] = {{0}};        // (by the distances of the frame: before its vertices are made again)
    pc_card_lights      seen_by[PC_VIEWS];
    bool                erases = true;      // the first commands: the engine empties the frame buffer with a polygon
    int                 count = 0, first, past = 0;

    for (int k = 0; k < PC_VIEWS; ++k)
        if (views[k].drawn)
            seen_then[k] = still_seen(k, part);
    find_past_sides(part, seen_then);
    all_batches = grown(all_batches, made_count + 1 + 2 * MOST_LEAVING, &batches_room, sizeof(*all_batches));
    all_commands = grown(all_commands, PC_CARD_COMMANDS, &commands_room, sizeof(*all_commands));
    memcpy(all_commands, old_commands, (size_t)under * sizeof(*all_commands));
    memcpy(all_commands + under, commands, (size_t)command_count * sizeof(*all_commands));
    for (int i = 0; i < part_count; ++i)
    {
        look_at(pc_between_split() ? part_views[i] : 0);
        seen_by[i] = lights_between(&parts[i], part);
    }
    making_again = true;
    vertex_count = 0;
    if (under > 0)
        past = add_past_sides(part, seen_then, all_commands + under + command_count, under + command_count, PC_CARD_COMMANDS - under - command_count);
    for (int i = 0; under > 0 && i < old_count; ++i)
    {
        if (!pc_between_sways(old_made[i].objects[0]) && !of_scenery(&old_made[i]))
            continue;
        made_command = old_made[i].command;
        add_moved(&old_made[i], part - 1);
    }
    first = vertex_count / 4;
    if (first > 0)
        all_batches[count++] = (pc_card_batch){PC_CARD_REPLACE, 0, first, old_seen, false, true};
    find_order(part);
    leaving_count = 0;
    if (under > 0)
        find_leaving(part);
    for (int at = 0, last = -1; at < made_count; ++at)
    {
        const int       i = order[at];

        if (all_made[i].batch != last)
            all_batches[count] = batches[all_made[i].batch], all_batches[count].first = vertex_count / 4, all_batches[count++].quads = 0;
        last = all_made[i].batch;
        all_batches[count - 1].quads += all_made[i].parts * all_made[i].parts;
        made_command = under + all_made[i].command;
        erases = erases && all_made[i].objects[0] == 0;
        if (erases && first > 0 && !all_made[i].layer && all_commands[made_command].texture[3] == 0 && !(all_commands[made_command].texture[2] >> 16 & PC_CARD_TEXTURED))
            all_commands[made_command].in[2] = all_commands[made_command].in[0];        // (it would erase the scenery before too)
        if (first > 0 && !all_made[i].layer && all_made[i].objects[0] != PC_OF_SKY && all_made[i].objects[0] != 0 && pc_between_stays(all_made[i].objects[0]) && !goes_on(i, part, &seen_then[all_made[i].view]) && !hides_past_sides(i, part, &seen_then[all_made[i].view]))
        {
            const pc_rectangle * const seen = &seen_then[all_made[i].view];
            int * const in = all_commands[made_command].in;

            in[0] = in[0] > seen->left ? in[0] : seen->left;
            in[1] = in[1] > seen->top ? in[1] : seen->top;
            in[2] = in[2] < seen->right ? in[2] : seen->right;
            in[3] = in[3] < seen->bottom ? in[3] : seen->bottom;
        }
        add_moved(&all_made[i], part);
        for (int k = 0; k < leaving_count; ++k)
        {
            const made * const old = &old_made[leaving[k].number];

            if (leaving[k].after != at)
                continue;
            all_batches[count++] = (pc_card_batch){PC_CARD_REPLACE, vertex_count / 4, old->parts * old->parts, old_seen, false, true};
            made_command = old->command;
            add_moved(old, part - 1);
            last = -1;
        }
    }
    making_again = false;
    pc_card_draw(number, &(pc_card_list){vertices, all_commands, all_batches, vertex_count, under + command_count + past, count, seen_by, part_count, of_bytes});
    vertex_count = vertices_before;
}

/* The corners on the right and at the bottom are at the end of their dot: a polygon of the Saturn has its last dots too */
static float            end_of_dot(float v, float middle)
{
    return v > middle ? v + 1 : v < middle ? v : v + 0.5f;
}

static void             add_line(const corner *a, const corner *b)
{
    const bool          flat = abs((int)(b->x - a->x)) >= abs((int)(b->y - a->y));
    corner              q[4] = {*a, *b, *b, *a};

    if (flat)
    {
        const float     middle = (a->x + b->x) / 2;

        for (int k = 0; k < 4; ++k)
            q[k].x = a->x == b->x ? q[k].x + (k == 1 || k == 2) : end_of_dot(q[k].x, middle), q[k].y += k >= 2;      // (the same: a dot)
    }
    else
    {
        const float     middle = (a->y + b->y) / 2;

        for (int k = 0; k < 4; ++k)
            q[k].y = end_of_dot(q[k].y, middle), q[k].x += k >= 2;
    }
    add_quad(q, 1, 0);
}

/* The shadows that the game draws on the ground: a black shape, or a picture that is all dark. The side of theirs is soft: a part of a
   polygon, or enough texels for them not to be seen */
#define DARK            0.12f
#define PENUMBRA        0.30f       // of the side of a polygon
#define PENUMBRA_TEXELS 2.5f

static bool             is_shade(const pc_vdp1_command *c)
{
    const unsigned int  color = pc_vdp1_shown(c->colr);
    float               most, seen[3], part, even;

    if ((c->ctrl & 15) == 4)
        return !(c->pmod & 4) && (c->colr & 0x8000) && (float)(color >> 16 & 255) < DARK * 255 && (float)(color >> 8 & 255) < DARK * 255 && (float)(color & 255) < DARK * 255;
    pc_solid_rim(c, &most);
    if (most >= DARK)
        return false;
    pc_solid_mean(c, seen, &part, &even);       // (its colors can be in the palette)
    return seen[0] < DARK && seen[1] < DARK && seen[2] < DARK;
}

static void             measure_shade(const pc_vdp1_command *c, const float x[4], const float y[4], const float z[4])
{
    const float         across_x = x[2] - x[0], across_y = y[2] - y[0], other_x = x[3] - x[1], other_y = y[3] - y[1];
    const float         side = sqrtf(fabsf(across_x * other_y - across_y * other_x) / 2) * (z[0] + z[1] + z[2] + z[3]) / 4;
    const float         texels = sqrtf((float)((c->size >> 8 & 63) * 8 * (c->size & 255)));

    shades.sum += side * ((c->ctrl & 15) == 4 ? PENUMBRA : PENUMBRA_TEXELS / texels);
    ++shades.count;
}

static pc_card_kind     kind_of(const pc_vdp1_command *c)
{
    const unsigned int  mode = c->pmod >> 3 & 7;
    const bool          textured = (c->ctrl & 15) < 4, numbers = textured ? mode == 0 || (mode >= 2 && mode <= 4) : !(c->colr & 0x8000);

    if (c->pmod & 0x8000)
        return PC_CARD_MARK;
    if ((c->pmod & 0x103) == 0x100 && pc_set.smooth_mesh)
        return PC_CARD_VEIL;
    if ((c->pmod & 3) == 1)
        return PC_CARD_SHADOW;
    return (c->pmod & 3) == 3 && !numbers ? PC_CARD_HALF : PC_CARD_REPLACE;
}

#define BENT_PARTS      4           // of a quad of the screen that isn't a parallelogram
#define SOLID_PARTS     2
#define GOURAUD         4           // of PMOD

/* The polygons that hide, and the halos that they can */
typedef struct { float x[4], y[4], z[4]; int command; } wall;
typedef struct { float x, y, z, size; int command; } halo;
static wall             *walls = NULL;
static halo             *halos = NULL;
static int              wall_room = 0, halo_room = 0;

static float            depth_of(const wall *w, float x, float y)       // 0: it isn't there
{
    static const int    corners[2][3] = {{0, 1, 2}, {0, 2, 3}};

    for (int t = 0; t < 2; ++t)
    {
        const int       a = corners[t][0], b = corners[t][1], c = corners[t][2];
        const float     all = (w->x[b] - w->x[a]) * (w->y[c] - w->y[a]) - (w->x[c] - w->x[a]) * (w->y[b] - w->y[a]);
        const float     to_b = ((x - w->x[a]) * (w->y[c] - w->y[a]) - (w->x[c] - w->x[a]) * (y - w->y[a])) / (all != 0 ? all : 1);
        const float     to_c = ((w->x[b] - w->x[a]) * (y - w->y[a]) - (x - w->x[a]) * (w->y[b] - w->y[a])) / (all != 0 ? all : 1);

        if (all != 0 && to_b >= 0 && to_c >= 0 && to_b + to_c <= 1)
            return 1 / ((1 - to_b - to_c) / w->z[a] + to_b / w->z[b] + to_c / w->z[c]);
    }
    return 0;
}

/* A game brings a halo nearer for it to be over the thing that shines, then it can be over a wall too, far away. Hidden when, in its
   middle and around, something is nearer by more than its radius */
#define AROUND          0.25f       // of its size

static bool             is_hidden(const halo *h, float x, float y)
{
    const float         radius = h->size / 2 * h->z / lights.focal;

    for (const wall *w = walls; w < walls + wall_count && w->command < h->command; ++w)
    {
        const float     far = depth_of(w, x, y);

        if (far > 0 && far < h->z - radius)
            return true;
    }
    return false;
}

static void             hide_halos(void)
{
    for (const halo *h = halos; h < halos + halo_count; ++h)
    {
        const float     beside = h->size * AROUND;
        int * const     in = commands[h->command].in;

        if (is_hidden(h, h->x, h->y) && is_hidden(h, h->x - beside, h->y) && is_hidden(h, h->x + beside, h->y) && is_hidden(h, h->x, h->y - beside) && is_hidden(h, h->x, h->y + beside))
            in[2] = in[0];
    }
}

/* What pc_facets.c is given: its number there, where its vertices are, and the color that isn't in its shades */
typedef struct { int number, vertex, parts, command, made; float color[3]; } noted;
static noted            *facets = NULL;
static int              facet_room = 0;

static void             note_facet(const pc_vdp1_command *c, const corner p[4])
{
    const unsigned int  mode = c->pmod >> 3 & 7;
    const bool          textured = (c->ctrl & 15) < 4;
    float               x[4], y[4], z[4], color[4][3];
    noted               *n;

    if (!pc_set.smooth_colors || in_layer || (textured ? mode != 1 && mode < 5 : !(c->colr & 0x8000)))
        return;
    facets = grown(facets, facet_count + 1, &facet_room, sizeof(*facets));
    n = &facets[facet_count++];
    *n = (noted){0, vertex_count, SOLID_PARTS, command_count - 1, pc_between_wanted > 0 ? made_count : -1, {0, 0, 0}};
    for (int i = 0; !textured && i < 3; ++i)
        n->color[i] = (float)(c->colr >> (5 * i) & 31);
    for (int k = 0; k < 4; ++k)
    {
        x[k] = p[k].x, y[k] = p[k].y, z[k] = p[k].z;
        for (int i = 0; i < 3; ++i)
            color[k][i] = n->color[i] + p[k].shade[i];
    }
    n->number = pc_facets_add(x, y, z, lights.middle, lights.focal, color, textured);
}

/* The shades of the corners of a polygon that is already cut in parts */
static void             give_shades(int vertex, int parts, int number, const float shade[4][3])
{
    float               of[3][4];

    for (int i = 0; i < 12; ++i)
        of[i / 4][i % 4] = shade[i % 4][i / 4];
    for (int i = 0; i < parts * parts * 4; ++i)
    {
        const int       part = i / 4, row = part / parts + (i >> 1 & 1), column = part % parts + (i & 1);

        for (int k = 0; k < 3; ++k)
            vertices[vertex + i].shade[k] = between(of[k], (float)row / (float)parts, (float)column / (float)parts);
    }
    for (int i = 0; number >= 0 && i < 12; ++i)
        all_made[number].q[i % 4].shade[i / 4] = of[i / 4][i % 4];
}

static void             smooth_facets(void)
{
    float               color[4][3];

    for (const noted *n = facets; n < facets + facet_count; ++n)
    {
        if (!pc_facets_smooth(n->number, color))
            continue;
        commands[n->command].texture[2] |= GOURAUD;
        for (int i = 0; i < 12; ++i)
            color[i % 4][i / 4] -= n->color[i / 4];
        give_shades(n->vertex, n->parts, n->made, color);
    }
}

/* The surface of a water: the engine makes the light of half of its rows in a frame, the same point has 2 of them. Their mean, for both */
typedef struct { int vertex, made, next[4]; corner q[4]; } wave;
#define WAVE_LINKS      4096
#define SAME_POINT      0.05f       // dots
static wave             *waves = NULL;
static int              wave_room = 0;

static void             note_wave(const corner q[4])
{
    waves = grown(waves, wave_count + 1, &wave_room, sizeof(*waves));
    waves[wave_count] = (wave){.vertex = vertex_count, .made = pc_between_wanted > 0 ? made_count : -1};
    memcpy(waves[wave_count++].q, q, sizeof(waves->q));
}

static unsigned int     link_of_point(const corner *p)
{
    return ((unsigned int)(int)floorf(p->x) * 73u + (unsigned int)(int)floorf(p->y) * 1031u) % WAVE_LINKS;
}

static bool             is_same_point(const corner *a, const corner *b)
{
    return fabsf(a->x - b->x) < SAME_POINT && fabsf(a->y - b->y) < SAME_POINT && fabsf(a->z / b->z - 1) < 0.001f;
}

static void             smooth_waves(void)
{
    static int          first[WAVE_LINKS];
    float               mean[4][3];

    memset(first, -1, sizeof(first));
    for (int i = 0; i < wave_count * 4; ++i)
    {
        const unsigned int at = link_of_point(&waves[i / 4].q[i % 4]);

        waves[i / 4].next[i % 4] = first[at];
        first[at] = i;
    }
    for (int i = 0; i < wave_count; ++i)
    {
        const wave * const w = &waves[i];

        for (int k = 0; k < 4; ++k)
        {
            float       count = 0;

            mean[k][0] = mean[k][1] = mean[k][2] = 0;
            for (int j = first[link_of_point(&w->q[k])]; j >= 0; j = waves[j / 4].next[j % 4])
                if (is_same_point(&waves[j / 4].q[j % 4], &w->q[k]))
                {
                    for (int c = 0; c < 3; ++c)
                        mean[k][c] += waves[j / 4].q[j % 4].shade[c];
                    ++count;
                }
            for (int c = 0; c < 3; ++c)
                mean[k][c] /= count > 0 ? count : 1;
        }
        give_shades(w->vertex, SOLID_PARTS, w->made, mean);
    }
}

static int              middle_of(const int q[4][2], int k) { return (q[0][k] + q[1][k] + q[2][k] + q[3][k] + 2) / 4; }


/* The place of a window: the one of most of its polygons (a gauge can be drawn with it, elsewhere) */
static void             note_view(view *w, pc_rectangle in)
{
    const view          here = {true, (float)in.left, (float)in.top, (float)in.right + 1, (float)in.bottom + 1, {made_middle[0], made_middle[1]}, 1, w->all + 1};
    const bool          same = w->drawn && w->left == here.left && w->top == here.top && w->right == here.right && w->bottom == here.bottom;

    ++w->all;
    if (same)
        ++w->polygons;
    else if (w->polygons <= 1)
        *w = here;
    else
        --w->polygons;
}

/* The letter of the font of the engine that a sprite is (jo_font_create_printf()), 0: none. lit: one of its dots */
/* What the shaders are told of a letter: its code, the other color of its font (pc_font_second), if it has shades, its weight, then where our
   shapes go in it, in parts of a dot (0: at the same place) */
#define SECOND_AT       8
#define SHADED_AT       10
#define WEIGHT_AT       11
#define DOT_BITS        12          // of the place of a dot of the sprite
#define PLACE_PART      16
#define PLACE_MIDDLE    128
#define SIZE_PART       128

static int              eighth(float value, int part, int middle)
{
    const int           n = (int)(value * (float)part + 0.5f + (float)middle);

    return n < 0 ? 0 : n > 255 ? 255 : n;
}

/* A letter of a font of the game */
static int              letter_of_game(const pc_vdp1_command *c, int *lit, int *place)
{
    int                 letter, seen[2] = {-1, -1};
    const pc_font * const f = pc_font_of_sprite(c, &letter);
    const int           width = (c->size >> 8 & 63) * 8, height = c->size & 255;
    unsigned short      color;
    bool                shaded = false;

    if (f == NULL || !f->good || f->letters[letter] == 0)
        return 0;
    for (int y = 1; y < height; ++y)
        shaded |= f->rows[y] != f->rows[0];
    for (int n = 0; n < width * height; ++n)
        if (pc_vdp1_texel(c, n % width, n / width, &color))
        {
            const int   k = f->seconds != PC_FONT_ALONE && color == f->second_color;

            seen[k] = seen[k] < 0 ? n : seen[k];
        }
    if (seen[0] < 0)
        return 0;
    *lit = seen[0] | (seen[1] < 0 ? 0 : seen[1]) << DOT_BITS;
    *place = eighth(f->left, PLACE_PART, PLACE_MIDDLE) | eighth(f->top, PLACE_PART, PLACE_MIDDLE) << 8 | eighth(f->across, SIZE_PART, 0) << 16 | eighth(f->down, SIZE_PART, 0) << 24;
    return f->letters[letter] | (seen[1] < 0 ? 0 : (int)f->seconds) << SECOND_AT | shaded << SHADED_AT | f->weights[f->letters[letter]] << WEIGHT_AT;
}

static int              letter_of(const pc_vdp1_command *c, int *lit)
{
    unsigned char       dots[PC_GLYPH] = {0};
    unsigned short      color, first = 0;

    if (c->size != (PC_GLYPH / 8 << 8 | PC_GLYPH))
        return 0;
    *lit = -1;
    for (int n = 0; n < PC_GLYPH * PC_GLYPH; ++n)
        if (pc_vdp1_texel(c, n % PC_GLYPH, n / PC_GLYPH, &color))
        {
            if (*lit < 0)
                *lit = n, first = color;
            if (color != first)
                return 0;
            dots[n / PC_GLYPH] |= (unsigned char)(0x80 >> n % PC_GLYPH);
        }
    for (int letter = PC_FIRST_GLYPH; *lit >= 0 && letter <= PC_LAST_GLYPH; ++letter)
        if (memcmp(dots, pc_glyph(letter), PC_GLYPH) == 0)
            return letter;
    return 0;
}

/* The foot of a letter goes under its 8 dots, the top of a tall one over them */
#define LETTER_OVER     0.25f       // of its height

static void             make_taller(corner p[4])
{
    for (int k = 0; k < 2; ++k)
    {
        const corner    a = p[k], d = p[3 - k];

        p[k].x += (a.x - d.x) * LETTER_OVER, p[k].y += (a.y - d.y) * LETTER_OVER, p[k].v += (a.v - d.v) * LETTER_OVER;
        p[3 - k].x += (d.x - a.x) * LETTER_OVER, p[3 - k].y += (d.y - a.y) * LETTER_OVER, p[3 - k].v += (d.v - a.v) * LETTER_OVER;
    }
}

/* Whether the fine texture of the project has no more than some texels for each dot of the picture: seen from afar, the one of the game does */
#define MOST_TEXELS     2.0f        // for a dot

static bool             is_near(const float x[4], const float y[4], const pc_atlas_place *fine)
{
    int                 samples;
    const float         dots = (float)pc_vdp2_scale(&samples), across = fmaxf(hypotf(x[1] - x[0], y[1] - y[0]), hypotf(x[2] - x[3], y[2] - y[3]));
    const float         down = fmaxf(hypotf(x[3] - x[0], y[3] - y[0]), hypotf(x[2] - x[1], y[2] - y[1]));

    return (float)fine->width <= across * dots * MOST_TEXELS || (float)fine->height <= down * dots * MOST_TEXELS;
}

/* A command that draws. q: its corners on the screen, A B C D (a line: A and B). in: where it can draw */
void                    pc_card_add(const pc_vdp1_command *c, const int q[4][2], pc_rectangle in, pc_rectangle user, int origin_x, int origin_y, bool layer)
{
    const int           type = c->ctrl & 15;
    const pc_card_kind  asked = kind_of(c);
    pc_card_kind        kind = asked;
    float               rim = 0;
    bool                shade, water = false;
    float               under = 0;
    const float         width = (float)((c->size >> 8 & 63) * 8), height = (float)(c->size & 255);
    corner              p[4];
    bool                dull = false, cloud = false, of_rgb;
    int                 letter = 0, lit = 0, place = 0, place_x, place_y;
    pc_vdp1_thin        thin;
    pc_atlas_place      fine = {0, 0, 0, 0, 0};
    bool                finer = false;
    float               x[4], y[4], z[4], middle_x, middle_y, wider = 0;
    const bool          line = type >= 5;
    pc_shine            shine;
    const bool          solid = (pc_set.precise_3d || pc_set.wireframe) && (type == 2 || type == 4) && pc_solid_corners(c, x, y, z, &wider);

    const bool          wire = pc_set.wireframe && (solid || pc_solid_sprite_far(c) > 0), textured = type < 4 && !wire;
    const bool          shiny = solid && textured && pc_solid_shine(c, &shine);

    if (textured && (width == 0 || height == 0))
        return;
    if (in.left > in.right || in.top > in.bottom)
        return;
    in_layer = layer;
    pc_card_has_3d |= solid;
    memset(made_objects, 0, sizeof(made_objects));
    made_view = -1;
    if (solid)
    {
        pc_solid_objects(c, made_objects, made_vertices);
        const int       window = pc_solid_window(c, made_middle);

        if (!in_layer)      // (the middle of the window of the layer is in the dots of the layer)
            memcpy(lights.middle, made_middle, sizeof(lights.middle));
        for (int k = 0; k < 4; ++k)     // (a corner where it is cut goes with the others)
            for (int i = 0; i < 4 && made_objects[k] == PC_OF_CAMERA; ++i)
                made_objects[k] = made_objects[i];
        for (int k = 0; pc_between_wanted > 0 && k < 4; ++k)
            pc_between_seen(made_objects[k]);
        if (pc_between_wanted > 0)
            pc_between_corners(made_objects, made_vertices);
        made_view = window;
        water = pc_set.water && !wire && !pc_no_light && kind == PC_CARD_REPLACE && pc_between_water(made_objects[0], lights.water, lights.water_across);
        under = pc_set.water && !wire && !pc_no_light ? pc_between_under_water(made_objects[0]) : 0;
        if (pc_between_wanted <= 0)
            memset(made_objects, 0, sizeof(made_objects));
    }
    if (textured && (kind == PC_CARD_HALF || kind == PC_CARD_VEIL))
    {
        float           color[3], part, even, most;

        dull = pc_solid_mean(c, color, &part, &even) && is_dull(color, even);
        rim = !dull && pc_set.smooth_textures && pc_set.smooth_mesh ? pc_solid_rim(c, &most) : 0;
        cloud = dull && !solid && !in_layer && pc_set.smooth_textures && pc_set.smooth_mesh && pc_solid_scattered(c) > CLOUD;
        if (rim > 0 || cloud)       // (half transparent, it can't be less and less)
            kind = PC_CARD_VEIL;
    }
    shade = solid && kind == PC_CARD_VEIL && pc_set.soft_shadows && !in_layer && !pc_no_light && is_shade(c);
    if (shade)
        measure_shade(c, x, y, z);
    if (pc_set.smooth_text && kind == PC_CARD_REPLACE && textured && !solid && !in_layer)
        letter = letter_of(c, &lit);
    if (pc_set.smooth_text && kind == PC_CARD_REPLACE && textured && !solid && !in_layer && letter == 0)
        letter = letter_of_game(c, &lit, &place);
    add_command(c, kind, (wire ? PC_CARD_WIRE : 0) | (letter != 0 ? PC_CARD_LETTER : 0) | (mirror_left > 0 && pc_set.reflections && solid && textured && kind == PC_CARD_VEIL ? PC_CARD_POLISHED : 0) | (shiny ? PC_CARD_SHINY : 0) | (water ? PC_CARD_WATER : 0) | (under > 0 ? PC_CARD_UNDER : 0) | (dull ? PC_CARD_DULL : 0) | (cloud ? PC_CARD_CLOUD : 0) | (rim > 0 ? PC_CARD_FADES : 0) | (shade ? PC_CARD_SHADE : 0) | (textured ? PC_CARD_TEXTURED : 0) | (solid ? PC_CARD_SOLID : 0) | (pc_set.smooth_textures ? solid || in_layer ? PC_CARD_SMOOTH : PC_CARD_ROUNDED : 0), rim, in, user);
    commands[command_count - 1].under = (int)(under * ONE);
    if (textured && letter == 0 && !shiny && !of_bytes && pc_atlas_has(c, &place_x, &place_y, &of_rgb, &fine))
    {
        finer = solid && of_rgb && fine.width > 0 && pc_set.detailed_textures && pc_set.smooth_textures && is_near(x, y, &fine);
        if (finer)
        {
            commands[command_count - 1].texture[1] = (unsigned int)fine.width | (unsigned int)fine.height << 16;
            commands[command_count - 1].tiles = (int)fine.light;
            place_x = fine.x;
            place_y = fine.y;
        }
        commands[command_count - 1].texture[2] |= (unsigned int)(of_rgb ? PC_CARD_DECODED : PC_CARD_NUMBERED) << 16;
        commands[command_count - 1].step = place_x | place_y << 16;
    }
    if (letter != 0)
    {
        commands[command_count - 1].tiles = letter;
        commands[command_count - 1].step = lit;
        commands[command_count - 1].rim = place;
    }
    if (shiny)
    {
        pc_card_command * const to = &commands[command_count - 1];

        to->texture[0] = shine.address;
        to->texture[1] = (unsigned int)shine.width | (unsigned int)shine.height << 16;
        to->tiles = shine.tiles;
        to->step = shine.step;
    }
    if (pc_set.sunlight && !wire && !solid && !in_layer && type < 3 && middle_of(q, 1) < pc_mode.height * 2 / 3 && pc_solid_is_sun(c))
    {
        __jo_pc_sun_seen(middle_of(q, 0), middle_of(q, 1));
        for (int k = 0; k < 4; ++k)
            made_objects[k] = PC_OF_SKY;
        made_middle[0] = lights.middle[0], made_middle[1] = lights.middle[1];
    }
    if (made_view >= 0 && !in_layer)
        note_view(&windows[made_view], in);
    if (pc_set.lights && !pc_no_light && !in_layer && textured + (type == 4) > 0 && (asked == PC_CARD_HALF || asked == PC_CARD_VEIL))
    {
        for (int k = 0; !solid && k < 4; ++k)
            x[k] = (float)q[k][0], y[k] = (float)q[k][1], z[k] = 0;
        look_for_light(c, asked, x, y, z, (const float [2]){lights.middle[0] - (float)(solid ? origin_x : 0), lights.middle[1] - (float)(solid ? origin_y : 0)});
    }
    const bool          is_thin = !solid && !line && pc_vdp1_is_thin((const int (*)[2])q, &thin);

    middle_x = (float)(q[0][0] + q[1][0] + q[2][0] + q[3][0]) / 4;
    middle_y = (float)(q[0][1] + q[1][1] + q[2][1] + q[3][1]) / 4;
    for (int k = 0; k < 4; ++k)
    {
        const bool      right = k == 1 || k == 2, bottom = k >= 2;
        const unsigned int g = (c->pmod & 4) ? pc_get16(PC_VDP1_VRAM + ((c->grda * 8u + (unsigned int)k * 2) & (PC_VDP1_VRAM_SIZE - 1))) : 0x4210;

        p[k] = (corner){(float)q[k][0], (float)q[k][1], 1, (right != ((c->ctrl & 0x10) != 0)) ? width : 0, (bottom != ((c->ctrl & 0x20) != 0)) ? height : 0,
                        {(float)(g & 31) - 16, (float)(g >> 5 & 31) - 16, (float)(g >> 10 & 31) - 16}};
        if (finer)
            p[k].u *= (float)fine.width / width, p[k].v *= (float)fine.height / height;
        if (wire)
            p[k].u = right, p[k].v = bottom;
        if (shiny)
            p[k].u = shine.u[k], p[k].v = shine.v[k];
        if (solid)
            p[k].x = x[k] + (float)origin_x, p[k].y = y[k] + (float)origin_y, p[k].z = z[k];
        else if (is_thin && thin.along_x)
            p[k].x = thin.is_dot ? p[k].x + right : end_of_dot(p[k].x, middle_x), p[k].y += thin.other_side[k];
        else if (is_thin)
            p[k].x += thin.other_side[k], p[k].y = end_of_dot(p[k].y, middle_y);
        else if (!line)
            p[k].x = end_of_dot(p[k].x, middle_x), p[k].y = end_of_dot(p[k].y, middle_y);
    }
    if (letter != 0)
        make_taller(p);
    if (solid && kind == PC_CARD_REPLACE && !wire)
    {
        if (water && (c->pmod & GOURAUD))
            note_wave(p);
        else
            note_facet(c, p);
        walls = grown(walls, wall_count + 1, &wall_room, sizeof(*walls));
        walls[wall_count++] = (wall){{p[0].x, p[1].x, p[2].x, p[3].x}, {p[0].y, p[1].y, p[2].y, p[3].y}, {p[0].z, p[1].z, p[2].z, p[3].z}, command_count - 1};
    }
    if (!solid && !in_layer && (kind == PC_CARD_VEIL || kind == PC_CARD_HALF) && pc_solid_sprite_far(c) > 0)
    {
        halos = grown(halos, halo_count + 1, &halo_room, sizeof(*halos));
        halos[halo_count++] = (halo){middle_x, middle_y, pc_solid_sprite_far(c), hypotf((float)(q[2][0] - q[0][0]), (float)(q[2][1] - q[0][1])), command_count - 1};
    }
    if (type == 6)
        add_line(&p[0], &p[1]);
    else if (line)
        for (int k = 0; k < 4; ++k)
            add_line(&p[k], &p[(k + 1) & 3]);
    else if (solid)
        add_quad(p, SOLID_PARTS, kind == PC_CARD_REPLACE && !wire ? in_layer ? wider / pc_layer.bigger : wider : 0);
    else
        add_quad(p, q[0][0] + q[2][0] == q[1][0] + q[3][0] && q[0][1] + q[2][1] == q[1][1] + q[3][1] ? 1 : BENT_PARTS, 0);
}

/* The view of the world is the one of most of the polygons: a weapon, a gauge can have its own */
static void             find_middle(void)
{
    const view          *most = NULL;

    for (const view *w = windows; w < windows + PC_VIEWS; ++w)
        if (w->drawn && (most == NULL || w->all > most->all))
            most = w;
    if (most != NULL)
        memcpy(lights.middle, most->middle, sizeof(lights.middle));
}

#define WATER_TURN      3600u       // pictures: the ripples of a water start again

/* What lights each view of a split screen, in the places of this view: or all of them, for one view */
static void             light_part(int view, pc_card_lights *to)
{
    const float         day = lights.day;

    part_view = view;
    memcpy(lights.in, (const int [4]){0, 0, pc_mode.width, pc_mode.height}, sizeof(lights.in));
    if (view >= 0)
    {
        memcpy(lights.in, (const int [4]){(int)windows[view].left, (int)windows[view].top, (int)windows[view].right, (int)windows[view].bottom}, sizeof(lights.in));
        memcpy(lights.middle, windows[view].middle, sizeof(lights.middle));
    }
    choose_bulbs();
    choose_lights();
    find_sun();
    *to = lights;
    lights.day = day;           // (none where there is no 3D)
    part_view = -1;
}

static void             find_parts(void)
{
    part_count = 0;
    for (int w = 0; __jo_vdp1_windows_apart && !pc_no_light && w < PC_VIEWS; ++w)
        if (windows[w].drawn)
        {
            part_views[part_count] = w;
            light_part(w, &parts[part_count++]);
        }
    if (part_count == 0)
        light_part(-1, &parts[part_count++]);
    find_middle();
    given_count = 0;
    memset(of_view, 0, sizeof(of_view));
}

static void             note_pose(int number, float part)
{
    float               pose[4][3];
    const int           scene = pc_between_pose(part, pose);

    pc_card_pose(number, scene, pose);
}

void                    pc_card_end(int frame)
{
    bool                together;

    mirror_left -= mirror_left > 0;
    if (places_gone)
        old_count = 0;
    find_middle();
    find_day();
    find_haze();
    lights.water_time = (float)(pc_vblanks % WATER_TURN) / (float)WATER_TURN;
    hide_halos();
    lights.penumbra = shades.count > 0 ? shades.sum / (float)shades.count : 0;
    find_parts();
    smooth_facets();
    smooth_waves();
    pc_card_draw(frame, &(pc_card_list){vertices, commands, batches, vertex_count, command_count, batch_count, parts, part_count, of_bytes});
    together = pc_between_match();
    follow_worlds(together);
    turn_count = 0;
    pc_between_count = together && !pc_no_light ? pc_between_wanted : 0;
    note_pose(frame, 0);
    if (pc_between_count > 0)
    {
        find_views();
        find_sprites();
        find_carried();
    }
    for (int i = 0; i < pc_between_count; ++i)
    {
        const float     part = 1 - pc_between_parts[i];

        draw_between(PC_FIRST_BETWEEN + i, part);
        note_pose(PC_FIRST_BETWEEN + i, part);
    }
    if (pc_between_wanted > 0)
    {
        keep_scenery();
        keep_sprites();
        memcpy(old_windows, windows, sizeof(old_windows));
        old_focal = lights.focal;
        old_water_time = lights.water_time;
    }
}
