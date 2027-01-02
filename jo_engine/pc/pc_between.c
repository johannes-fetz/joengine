/** @file pc_between.c
 *  @brief The pictures between two frames of a game (the setting `smooth_motion`): a game of 30 images a second seen at 60
 *
 *  The next frame is drawn while the last one is shown, as on the Saturn: both are known. Each object of the next one is found
 *  again in the last one (the same vertices, drawn with another matrix), and so how it has moved. Its polygons are put back a part
 *  of the way: a picture that the game hasn't made, and nothing is shown later than without it.
 */
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

#define OBJECTS         PC_OF_CAMERA    // (a number of 16 bits; 0: not known)
#define ONE             65536.0f
#define DEPTHS          512.0f          // of a polygon, in a unit of jo
typedef struct { float turn[3][3], to[3]; } way;
typedef struct { const void *points; int count; float axes[4][3]; unsigned int serial; way back, forth; bool goes; bool moves, comes, bends; int kept; float was[4][3]; int window, camera, from, from_count; float steps[2][3]; bool has_steps, slid, stays, under, listed; const void *water; int world[2]; } object;
static object           objects[OBJECTS];
static unsigned int     last_object = 0, serial = 1;
/* The vertices themselves, for the objects whose points change (a shadow, a sea, an animation): a ring, big enough for 3 frames */
#define KEPT            (1 << 18)
#define POINT_BYTES     12
static unsigned char    kept[KEPT][POINT_BYTES];
static int              was_kept[KEPT];     // where each of them was kept for the frame before (-1: it wasn't drawn)
static int              last_kept = 0, next_vertex = 0;
typedef struct { unsigned short *of; int count, room; } list;
static list             now, before;
/* One for each view of a split screen, else the first one for all */
static way              cameras[PC_VIEWS], cameras_forth[PC_VIEWS];
static bool             split = false;
static int              looked = 0;             // the view that is asked about

/* The cameras that the game gives to the engine, for 2 frames at least (0: none) */
#define ASKED           256
static float            asked[ASKED][4][3];
static int              last_asked = 0;
static bool             asks = false;           // for what is drawn now
#define WHOLE           PC_VIEWS        // all the windows together
static float            seen_from[WHOLE + 1][4][3];    // in the frame before
static bool             was_seen[WHOLE + 1];

static void             axes_of(const void *matrix, float axes[4][3])
{
    for (int k = 0; k < 12; ++k)
        axes[k / 3][k % 3] = (float)(int)pc_get32((const unsigned char *)matrix + k * 4) / ONE;
}

void                    pc_between_looks_from(const void *matrix)
{
    last_asked = last_asked % (ASKED - 1) + 1;
    axes_of(matrix, asked[last_asked]);
    asks = true;
}

static const void       *drawing_water = NULL;
static bool             drawing_under = false;

static int              water_at[2];

void                    __jo_pc_water(const void *grid, int x, int z)
{
    drawing_water = grid;
    water_at[0] = x, water_at[1] = z;
}

void                    __jo_pc_under_water(_Bool on) { drawing_under = on; }

static float            size_of(const object *o)
{
    return sqrtf(o->axes[1][0] * o->axes[1][0] + o->axes[1][1] * o->axes[1][1] + o->axes[1][2] * o->axes[1][2]);
}

/* The surface of a water: the way down in the view (the axis Y of its mesh), and how far under the eye it is when it is calm. across: the
   axes X and Z the same way, and what is added to a place of the view along them for its place in the world */
_Bool                   pc_between_water(unsigned int number, float down[4], float across[2][4])
{
    float               size;

    if (number == 0 || number >= OBJECTS || objects[number].water == NULL)
        return false;
    size = size_of(&objects[number]);
    for (int k = 0; k < 3; ++k)
        down[k] = size > 0 ? objects[number].axes[1][k] / size : 0;
    for (int i = 0; i < 2; ++i)
    {
        across[i][3] = (float)objects[number].world[i];
        for (int k = 0; k < 3; ++k)
        {
            across[i][k] = size > 0 ? objects[number].axes[i * 2][k] / size : 0;
            across[i][3] -= across[i][k] * objects[number].axes[3][k];
        }
    }
    down[3] = down[0] * objects[number].axes[3][0] + down[1] * objects[number].axes[3][1] + down[2] * objects[number].axes[3][2];
    return true;
}

/* Something under it: 0 when it isn't, else how much smaller the engine draws it (nearer to the eye by as much: the same picture) */
float                   pc_between_under_water(unsigned int number)
{
    return number > 0 && number < OBJECTS && objects[number].under ? size_of(&objects[number]) : 0;
}

unsigned int            pc_between_object(void) { return last_object; }
unsigned int            pc_between_frame(void) { return serial; }
int                     pc_between_vertex(void) { return next_vertex++; }

void                    pc_between_drawn_with(const void *matrix, const void *points, int count, int window)
{
    object              *o;

    last_object = last_object % (OBJECTS - 1) + 1;
    o = &objects[last_object];
    o->points = points;
    o->count = count;
    o->window = window;
    o->serial = 0;
    o->moves = o->bends = o->goes = o->has_steps = o->slid = o->stays = o->listed = false;
    if (count > KEPT || !pc_set.smooth_motion)
        o->kept = -1;
    else
    {
        last_kept = last_kept + count > KEPT ? 0 : last_kept;
        o->kept = last_kept;
        memcpy(kept[last_kept], points, (size_t)count * POINT_BYTES);
        last_kept += count;
    }
    o->water = drawing_water;
    o->world[0] = water_at[0], o->world[1] = water_at[1];
    o->under = drawing_under;
    next_vertex = 0;
    o->camera = asks ? last_asked : 0;
    axes_of(matrix, o->axes);
}

_Bool                   pc_between_split(void) { return split; }
void                    pc_between_look(int view) { looked = view; }

/* Which vertex it is, the same one from a frame to the next: 0 when it isn't known */
const void              *pc_between_point(unsigned int number, int vertex)
{
    return number > 0 && number < OBJECTS && vertex >= 0 && vertex < objects[number].count ? (const char *)objects[number].points + vertex * POINT_BYTES : NULL;
}

static int              view_of(const object *o) { return split ? o->window & (PC_VIEWS - 1) : 0; }

/* An object of the frame that is given to the card */
void                    pc_between_seen(unsigned int number)
{
    if (number == 0 || number >= OBJECTS || objects[number].serial == serial)
        return;
    if (now.count == now.room)
    {
        now.room = now.room == 0 ? 256 : now.room * 2;
        now.of = realloc(now.of, (size_t)now.room * sizeof(*now.of));
        if (now.of == NULL)
            exit(1);
    }
    objects[number].serial = serial;
    now.of[now.count++] = (unsigned short)number;
}

static void             point_of(const unsigned char *at, float to[3])
{
    for (int k = 0; k < 3; ++k)
        to[k] = (float)(int)pc_get32(at + k * 4) / ONE;
}

/* The corners of a polygon: the 2 steps from one point to the next ones, when it is one of a grid */
void                    pc_between_corners(const unsigned int of[4], const int vertices[4])
{
    float               p[4][3];

    if (of[0] == 0 || of[0] >= OBJECTS || (objects[of[0]].has_steps && objects[of[2] < OBJECTS ? of[2] : 0].has_steps))
        return;
    for (int k = 0; k < 4; ++k)
    {
        const object    *o = &objects[of[k] < OBJECTS ? of[k] : 0];

        if (of[k] == 0 || of[k] >= OBJECTS || o->kept < 0 || vertices[k] < 0 || vertices[k] >= o->count || memcmp(o->axes, objects[of[0]].axes, sizeof(o->axes)) != 0)
            return;
        point_of(kept[o->kept + vertices[k]], p[k]);
    }
    for (int k = 0; k < 4; ++k)
    {
        object * const  o = &objects[of[k]];

        for (int i = 0; i < 3 && !o->has_steps; ++i)
            o->steps[0][i] = p[1][i] - p[0][i], o->steps[1][i] = p[3][i] - p[0][i];
        o->has_steps = true;
    }
}

/* From where an object is to where it was */
static bool             way_back(const object *is, const object *was, way *to)
{
    const float         (*m)[3] = is->axes;
    float               inverse[3][3], size;

    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            inverse[k][i] = m[(i + 1) % 3][(k + 1) % 3] * m[(i + 2) % 3][(k + 2) % 3] - m[(i + 1) % 3][(k + 2) % 3] * m[(i + 2) % 3][(k + 1) % 3];
    size = m[0][0] * inverse[0][0] + m[0][1] * inverse[1][0] + m[0][2] * inverse[2][0];
    if (fabsf(size) < 1e-6f)
        return false;
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            to->turn[i][k] = (inverse[i][0] * was->axes[0][k] + inverse[i][1] * was->axes[1][k] + inverse[i][2] * was->axes[2][k]) / size;
    for (int k = 0; k < 3; ++k)
        to->to[k] = was->axes[3][k] - m[3][0] * to->turn[0][k] - m[3][1] * to->turn[1][k] - m[3][2] * to->turn[2][k];
    return true;
}

static void             moved(const way *by, const float p[3], float to[3])
{
    for (int k = 0; k < 3; ++k)
        to[k] = p[0] * by->turn[0][k] + p[1] * by->turn[1][k] + p[2] * by->turn[2][k] + by->to[k];
}

static float            turned_apart(const way *a, const way *b)
{
    float               most = 0;

    for (int k = 0; k < 9; ++k)
        most = fmaxf(most, fabsf(a->turn[k / 3][k % 3] - b->turn[k / 3][k % 3]));
    return most;
}

static float            length(const float a[3], const float b[3])
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static int              by_points(const void *a, const void *b)
{
    const object        *x = &objects[*(const unsigned short *)a], *y = &objects[*(const unsigned short *)b];

    if (view_of(x) != view_of(y))
        return view_of(x) - view_of(y);
    if (x->points != y->points)
        return x->points < y->points ? -1 : 1;
    return x->count != y->count ? x->count - y->count : (int)*(const unsigned short *)a - (int)*(const unsigned short *)b;
}

static bool             same_as(unsigned int a, unsigned int b)
{
    return objects[a].points == objects[b].points && objects[a].count == objects[b].count && view_of(&objects[a]) == view_of(&objects[b]);
}

static bool             same_points(int i, int k) { return same_as(now.of[i], before.of[k]); }

/* How far it goes by itself, for its distance */
static float            length_after(const object *o, const float expected[3])
{
    const float         none[3] = {0, 0, 0};
    float               there[3];

    moved(&o->back, o->axes[3], there);
    return length(there, expected) / (length(o->axes[3], none) + 1);
}

/* The camera: most of what is drawn doesn't move, and so goes back the same way */
#define VOTES           400
#define SAME_TURN       0.004f
#define SAME_PLACE      0.01f       // of its distance
#define LEAST_VOTES     0.25f       // of the vertices
#define LEAST_ASKED     0.05f       // of the vertices: the camera of the engine is the one of the scenery, even when most of what is drawn follows it
#define MOST_TURN       0.45f       // between two frames: more is another view

static bool             inverse_of(const way *of, way *to)
{
    object              is = {.axes = {{0}}}, was = {.axes = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}};

    memcpy(is.axes, of->turn, sizeof(of->turn));
    memcpy(is.axes[3], of->to, sizeof(of->to));
    return way_back(&is, &was, to);
}

/* Whether two ways are the same one for an object */
static bool             go_together(const way *a, const way *b, const object *o)
{
    const float         none[3] = {0, 0, 0};
    float               here[3], there[3];

    if (turned_apart(a, b) > SAME_TURN)
        return false;
    moved(a, o->axes[3], here);
    moved(b, o->axes[3], there);
    return length(here, there) <= SAME_PLACE * (length(o->axes[3], none) + 1);
}

extern _Bool            __jo_vdp1_windows_apart;        // (of the engine)

/* A split screen: the things of one of the windows of the 3D don't follow the camera of the other one */
static bool             has_two_cameras(const way *ways, const object * const *of, const int *votes, int count, int all)
{
    for (int window = 0; window < PC_VIEWS; ++window)
    {
        int             there = 0, follow = 0, best = 0;

        for (int i = 0; i < count; ++i)
        {
            if ((of[i]->window & (PC_VIEWS - 1)) != window)
                continue;
            there += of[i]->count;
            follow += go_together(&cameras[0], &ways[i], of[i]) ? of[i]->count : 0;
            best = votes[i] > best ? votes[i] : best;
        }
        if ((float)there > LEAST_VOTES / 2 * (float)all && (float)follow < LEAST_VOTES * (float)there && (float)best > LEAST_VOTES * (float)there)
            return true;
    }
    return false;
}

static bool             is_a_turn(int view)
{
    if (!inverse_of(&cameras[view], &cameras_forth[view]))
        return false;
    for (int k = 0; k < 3; ++k)
        if (cameras[view].turn[k][k] < 1 - MOST_TURN * MOST_TURN / 2)
            return false;
    return true;
}

static bool             is_drawn_in(int window)
{
    for (int i = 0; i < now.count; ++i)
        if ((objects[now.of[i]].window & (PC_VIEWS - 1)) == window)
            return true;
    return false;
}

/* The one of the engine that most of a view was drawn after, 0: none */
static int              asked_for(int slot)
{
    static int          drawn[ASKED];
    int                 best = 0;

    memset(drawn, 0, sizeof(drawn));
    for (int i = 0; i < now.count; ++i)
        if (slot == WHOLE || (objects[now.of[i]].window & (PC_VIEWS - 1)) == slot)
            drawn[objects[now.of[i]].camera] += objects[now.of[i]].count;
    for (int i = 1; i < ASKED; ++i)
        best = drawn[i] > 0 && (best == 0 || drawn[i] > drawn[best]) ? i : best;
    return best;
}

/* The axes of the world in a view (-1: the whole screen), and its place. false: the game hasn't said */
_Bool                   pc_between_camera(int view, float axes[4][3])
{
    const int           number = now.count > 0 ? asked_for(view < 0 ? WHOLE : view) : asks && view < 0 ? last_asked : 0;

    if (number == 0)
        return false;
    memcpy(axes, asked[number], sizeof(asked[number]));
    return true;
}

/* From this frame to the one before */
static bool             find_asked(int view, way *to)
{
    const int           slot = split ? view : WHOLE, number = asked_for(slot);
    object              is = {.axes = {{0}}}, was = {.axes = {{0}}};

    if (number == 0 || !was_seen[slot])
        return false;
    memcpy(is.axes, asked[number], sizeof(is.axes));
    memcpy(was.axes, seen_from[slot], sizeof(was.axes));
    return way_back(&is, &was, to);
}

static void             keep_asked(void)
{
    for (int slot = 0; slot <= WHOLE; ++slot)
    {
        const int       number = asked_for(slot);

        was_seen[slot] = number > 0;
        memcpy(seen_from[slot], asked[number], sizeof(seen_from[slot]));
    }
}

static bool             in_one_another(const object *a, const object *b)
{
    const char          *x = a->points, *y = b->points;

    return x < y + b->count * POINT_BYTES && y < x + a->count * POINT_BYTES && (x - y) % POINT_BYTES == 0;
}

/* Something of the view goes with that camera: a piece of it, even drawn with more or fewer points */
static bool             has_followed(int view, const way *camera)
{
    int                 all = 0, along = 0;

    for (int i = 0; i < now.count; ++i)
    {
        const object * const o = &objects[now.of[i]];
        bool            follows = false;
        way             one;

        if (view_of(o) != view)
            continue;
        for (int k = 0; k < before.count && !follows; ++k)
        {
            const object * const w = &objects[before.of[k]];

            follows = in_one_another(o, w) && view_of(w) == view && way_back(o, w, &one) && go_together(&one, camera, o);
        }
        all += o->count;
        along += follows ? o->count : 0;
    }
    return along > 0 && (float)along >= LEAST_ASKED * (float)all;
}

/* How far two ways are one from the other, for a thing at its distance */
static float            ways_apart(const way *a, const way *b, const object *o)
{
    const float         none[3] = {0, 0, 0};
    float               here[3], there[3];

    moved(a, o->axes[3], here);
    moved(b, o->axes[3], there);
    return turned_apart(a, b) + length(here, there) / (length(o->axes[3], none) + 1);
}

/* They agree for both things: a piece of the ground whose middle is far away would go with a car right before the camera, not the car with
   it. Something that turns very slowly (a big wheel) has the votes of the scenery too: of those, the closest to all the others */
typedef struct { const way *ways; const int *votes; const float *apart; const object * const *of; int count; } vote;

static bool             agree(const vote *v, int i, int k) { return go_together(&v->ways[i], &v->ways[k], v->of[k]) && go_together(&v->ways[i], &v->ways[k], v->of[i]); }

/* with: only those that agree with that one (-1: any) */
static int              most_voted(const vote *v, int with)
{
    int                 best = -1;

    for (int i = 0; i < v->count; ++i)
        if ((with < 0 || agree(v, i, with)) && (best < 0 || v->votes[i] > v->votes[best] || (v->votes[i] == v->votes[best] && v->apart[i] < v->apart[best])))
            best = i;
    return best;
}

/* A car right before the camera can have more points than the scenery that is seen. The camera goes on as in the frame before: of two that
   have enough votes, it is that one (not with far fewer votes: the frame before can have been wrong) */
#define OUTVOTED        2
#define GOES_ON         0.5f        // closer than the other one, of a whole change
#define LEAST_WAY       0.01f
static way              cameras_before[PC_VIEWS];
static bool             had_camera[PC_VIEWS];

/* 0: the same speed and the same turn. 2: nothing in common */
static float            changed(const way *from, const way *to)
{
    const way           still = {.turn = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

    return length(from->to, to->to) / (length(from->to, still.to) + length(to->to, still.to) + LEAST_WAY) +
           turned_apart(from, to) / (turned_apart(from, &still) + turned_apart(to, &still) + LEAST_WAY);
}

static int              find_going_on(const vote *v, int view, int best, int all)
{
    float               least = had_camera[view] ? changed(&cameras_before[view], &v->ways[best]) - GOES_ON : 0;
    int                 found = -1;

    for (int i = 0; i < v->count && had_camera[view]; ++i)
        if ((float)v->votes[i] >= LEAST_VOTES * (float)all && v->votes[i] * OUTVOTED >= v->votes[best] && changed(&cameras_before[view], &v->ways[i]) < least)
            found = i, least = changed(&cameras_before[view], &v->ways[i]);
    return found < 0 ? best : most_voted(v, found);
}

static bool             find_camera(int view)
{
    static way          ways[VOTES];
    static const object *of[VOTES];
    static int          votes[VOTES];
    static float        apart[VOTES];
    int                 count = 0, all = 0, best;
    way                 from;
    vote                v = {ways, votes, apart, of, 0};

    for (int i = 0, k = 0; i < now.count && count < VOTES; ++i)
    {
        while (k < before.count && by_points(&before.of[k], &now.of[i]) < 0 && !same_points(i, k))
            ++k;
        if (k == before.count)
            break;
        if (view_of(&objects[now.of[i]]) != view || !same_points(i, k) || (i > 0 && same_as(now.of[i - 1], now.of[i])) || (i > 0 && same_points(i - 1, k)) ||
            (k + 1 < before.count && same_points(i, k + 1)) || (i + 1 < now.count && same_points(i + 1, k)))
            continue;                   // (several ones: which is which isn't known yet)
        of[count] = &objects[now.of[i]];
        if (way_back(of[count], &objects[before.of[k]], &ways[count]))
            ++count;
    }
    v.count = count;
    for (int i = 0; i < count; ++i)
    {
        votes[i] = 0;
        apart[i] = 0;
        all += of[i]->count;
        for (int k = 0; k < count; ++k)
            if (agree(&v, i, k))
            {
                votes[i] += of[k]->count;
                apart[i] += ways_apart(&ways[i], &ways[k], of[k]) * (float)of[k]->count;
            }
    }
    if (find_asked(view, &from) && has_followed(view, &from))
    {
        cameras[view] = from;
        return is_a_turn(view);
    }
    best = most_voted(&v, -1);
    if (best < 0 || (float)votes[best] < LEAST_VOTES * (float)all)
        return false;
    cameras[view] = ways[find_going_on(&v, view, best, all)];
    return (split || !__jo_vdp1_windows_apart || !has_two_cameras(ways, of, votes, count, all)) && is_a_turn(view);
}

static void             sort_both(void)
{
    qsort(now.of, (size_t)now.count, sizeof(*now.of), by_points);
    qsort(before.of, (size_t)before.count, sizeof(*before.of), by_points);
}

static bool             find_each_camera(void)
{
    int                 drawn = 0;

    split = true;
    sort_both();
    for (int window = 0; window < PC_VIEWS; ++window)
        if (is_drawn_in(window) && (++drawn, !find_camera(window)))
            return false;
    return drawn > 1;
}

/* One for each window, or one for all */
static bool             find_cameras(void)
{
    if (__jo_vdp1_windows_apart && find_each_camera())
        return true;
    split = false;
    sort_both();
    return find_camera(0);
}

#define FARTHEST        0.5f        // an object farther than that from where it was expected is another one

/* The vertices of an object that are in one of the frame before: false when none is */
static bool             vertices_in(const object *o, const object *w)
{
    const long          first = ((const char *)w->points - (const char *)o->points) / POINT_BYTES;
    bool                any = false;

    if (o->kept < 0 || w->kept < 0)
        return false;
    for (int i = first > 0 ? (int)first : 0; i < o->count && i - first < w->count; ++i)
        was_kept[o->kept + i] = w->kept + (int)(i - first), any = true;
    return any;
}

static void             was_with(object *o, const object *w, const way *back)
{
    o->back = *back;
    memcpy(o->was, w->axes, sizeof(o->was));
    o->from = w->kept, o->from_count = w->kept < 0 ? 0 : w->count;
}

/* The points that aren't at the same place in the object itself */
static bool             is_bent(const object *o)
{
    for (int i = 0; i < o->count; ++i)
        if (was_kept[o->kept + i] >= 0 && memcmp(kept[o->kept + i], kept[was_kept[o->kept + i]], POINT_BYTES) != 0)
            return true;
    return false;
}

/* The points of the objects that bend, as they were in the frame before: found by what they are, and their places in its view */
#define OLD_LINKS       (1 << 16)
#define MOST_LINKS      64          // (the same place many times: the points that aren't used)
#define LISTED          0.05f       // of the points, found with another number: the game has written a list again
static int              old_first[OLD_LINKS], old_next[KEPT];
static unsigned int     old_linked[OLD_LINKS], old_noted[KEPT], old_serial = 0;
static float            old_places[KEPT][3];

static bool             same_point(int a, int b) { return memcmp(kept[a], kept[b], POINT_BYTES) == 0; }

static unsigned int     link_of_point(int at)
{
    const unsigned int  mixed = pc_get32(kept[at]) * 0x9E3779B1u ^ pc_get32(kept[at] + 4) * 0x85EBCA77u ^ pc_get32(kept[at] + 8) * 0xC2B2AE3Du;

    return (mixed ^ mixed >> 15) % OLD_LINKS;
}

static int              first_old(int at)
{
    const unsigned int  link = link_of_point(at);

    return old_linked[link] == old_serial ? old_first[link] : -1;
}

static void             note_old(const object *o)
{
    for (int at = o->from; at < o->from + o->from_count; ++at)
    {
        const unsigned int link = link_of_point(at);
        float           p[3];

        if (old_noted[at] == old_serial)
            continue;
        old_noted[at] = old_serial;
        old_next[at] = old_linked[link] == old_serial ? old_first[link] : -1;
        old_first[link] = at;
        old_linked[link] = old_serial;
        point_of(kept[at], p);
        for (int i = 0; i < 3; ++i)
            old_places[at][i] = p[0] * o->was[0][i] + p[1] * o->was[1][i] + p[2] * o->was[2][i] + o->was[3][i];
    }
}

/* Its points have other numbers than before, or there are more or fewer of them */
static bool             is_listed(const object *o)
{
    int                 others = 0;

    for (int i = 0; i < o->count; ++i)
    {
        const int       is = o->kept + i;

        if (was_kept[is] >= 0 && same_point(is, was_kept[is]))
            continue;
        for (int at = first_old(is), left = MOST_LINKS; at >= 0 && left > 0; at = old_next[at], --left)
            if (at >= o->from && at < o->from + o->from_count && same_point(is, at))
            {
                ++others;
                break;
            }
    }
    return o->count != o->from_count || (float)others > LISTED * (float)o->count;
}

/* A grid that follows the camera goes from one of its steps to another one: each of its points takes the place of its neighbour, and
   none has moved. What a wave does, across the grid, isn't looked at */
#define MOST_STEPS      8
#define OFF_STEP        0.1f        // of a step: more is a real move

static bool             has_slid(const object *o, const way *camera)
{
    const float         (*e)[3] = o->steps;
    way                 to_was;
    int                 across = 0, u, v, first[2] = {0, 0};
    float               most = 0, area;
    bool                known = false;
    object              seen = {.axes = {{0}}}, was = {.axes = {{0}}};

    if (!o->has_steps)
        return false;
    for (int k = 0; k < 3; ++k)
    {
        const int       a = (k + 1) % 3, b = (k + 2) % 3;
        const float     size = fabsf(e[0][a] * e[1][b] - e[0][b] * e[1][a]);

        if (size > most)
            most = size, across = k;
    }
    u = (across + 1) % 3, v = (across + 2) % 3;
    area = e[0][u] * e[1][v] - e[0][v] * e[1][u];
    memcpy(was.axes, o->was, sizeof(was.axes));
    for (int k = 0; k < 3; ++k)
        seen.axes[k][k] = 1;
    if (most <= 0 || !way_back(&was, &seen, &to_was))
        return false;
    for (int i = 0; i < o->count; ++i)
    {
        float           p[3], there[3], is[3], x, y, much[2];

        if (was_kept[o->kept + i] < 0)
            continue;
        point_of(kept[o->kept + i], p);
        for (int k = 0; k < 3; ++k)
            there[k] = p[0] * o->axes[0][k] + p[1] * o->axes[1][k] + p[2] * o->axes[2][k] + o->axes[3][k];
        moved(camera, there, is);
        moved(&to_was, is, there);
        point_of(kept[was_kept[o->kept + i]], p);
        x = there[u] - p[u], y = there[v] - p[v];
        much[0] = (x * e[1][v] - y * e[1][u]) / area;
        much[1] = (y * e[0][u] - x * e[0][v]) / area;
        for (int k = 0; k < 2; ++k)
        {
            const float whole = roundf(much[k]);

            if (fabsf(much[k] - whole) > OFF_STEP || fabsf(whole) > MOST_STEPS || (known && (int)whole != first[k]))
                return false;
            first[k] = (int)whole;
        }
        known = true;
    }
    return first[0] != 0 || first[1] != 0;
}

static bool             has_stayed(const object *o, const object *w)
{
    way                 one;

    return way_back(o, w, &one) && go_together(&one, &cameras[view_of(o)], o);
}

/* An object drawn by parts that change (the rows of a sea that are seen): in the parts of the frame before */
static bool             find_in_parts(object *o, const float expected[3])
{
    const object        *found = NULL;
    const float         none[3] = {0, 0, 0};
    way                 one;
    int                 missing = 0;

    if (o->kept < 0)
        return false;
    for (int k = 0; k < before.count; ++k)
    {
        const object    *w = &objects[before.of[k]];

        if (o->stays && !has_stayed(o, w))
            continue;
        if (view_of(o) != view_of(w) || !in_one_another(o, w) || (found != NULL && memcmp(w->axes, found->axes, sizeof(w->axes)) != 0))
            continue;
        if (found == NULL && (!way_back(o, w, &one) || length(expected, w->axes[3]) > FARTHEST * (length(o->axes[3], none) + 1)))
            continue;
        if (!vertices_in(o, w))
            continue;
        if (found == NULL)
            was_with(o, w, &one), found = w;
        else if (w->count > o->from_count)
            o->from = w->kept, o->from_count = w->count;
    }
    for (int i = 0; i < o->count; ++i)
        missing += was_kept[o->kept + i] < 0;
    o->bends = found != NULL && is_bent(o);
    return found != NULL && missing == 0;
}

#define NOT_A_NEIGHBOUR 0.5f        // of the way to the nearest one of the same piece

/* How far something can have gone by itself: less than to the same piece beside it, that hasn't moved */
static float            longest_way(const object *o, const float expected[3])
{
    float               nearest = FLT_MAX;

    for (int k = 0; k < before.count; ++k)
        if (objects[before.of[k]].stays && view_of(&objects[before.of[k]]) == view_of(o) && in_one_another(o, &objects[before.of[k]]))
            nearest = fminf(nearest, length(expected, objects[before.of[k]].axes[3]));
    return nearest * NOT_A_NEIGHBOUR;
}

/* The same piece drawn many times (a corridor): the ones that are where they were. Another one of the new frame has just come, and isn't one
   of them that has moved */
/* A piece can be drawn by parts, the ones that are seen: the same points, more or fewer of them */
static void             find_staying(void)
{
    for (int i = 0; i < now.count; ++i)
    {
        object * const  o = &objects[now.of[i]];

        for (int k = 0; k < before.count; ++k)
        {
            object * const w = &objects[before.of[k]];

            if ((!o->stays || !w->stays) && in_one_another(o, w) && view_of(o) == view_of(w) && has_stayed(o, w))
                o->stays = w->stays = true;
        }
    }
}

/* A water: each point of its grids has a place in the world that never changes, only its height does. The grids follow the camera, are drawn
   by parts, and take the place of one another: a point is found again by its place */
#define PLACES          4096
typedef struct { int x, z, kept, next; unsigned short object; } floating;
static floating         *floats = NULL;
static int              float_count = 0, float_room = 0, float_links[PLACES];

static unsigned int     link_of_place(int x, int z)
{
    return (((unsigned int)x >> 16) * 73u + ((unsigned int)z >> 16) * 1031u) % PLACES;
}

static int              in_the_world(const object *o, int at, int axis)
{
    return (int)((unsigned int)o->world[axis] << 16) + (int)pc_get32(kept[at] + axis * 8);
}

static void             note_floats(void)
{
    float_count = 0;
    memset(float_links, -1, sizeof(float_links));
    for (int k = 0; k < before.count; ++k)
    {
        const object * const w = &objects[before.of[k]];

        for (int i = 0; w->water != NULL && w->kept >= 0 && i < w->count; ++i)
        {
            const int   x = in_the_world(w, w->kept + i, 0), z = in_the_world(w, w->kept + i, 1);
            const unsigned int link = link_of_place(x, z);

            if (float_count == float_room)
            {
                float_room = float_room == 0 ? PLACES : float_room * 2;
                floats = realloc(floats, (size_t)float_room * sizeof(*floats));
                if (floats == NULL)
                    exit(1);
            }
            floats[float_count] = (floating){x, z, w->kept + i, float_links[link], before.of[k]};
            float_links[link] = float_count++;
        }
    }
}

static const floating   *find_float(int x, int z, const void *water)
{
    const floating      *found = NULL;

    for (int i = float_links[link_of_place(x, z)]; i >= 0; i = floats[i].next)
        if (floats[i].x == x && floats[i].z == z)
        {
            found = &floats[i];
            if (objects[found->object].water == water)
                break;
        }
    return found;
}

/* A point as an object of the frame before would have had it */
static int              keep_point(const object *w, int x, int z, const unsigned char *height)
{
    if (last_kept == KEPT)
        last_kept = 0;
    pc_put32(kept[last_kept], (unsigned int)x - ((unsigned int)w->world[0] << 16));
    memcpy(kept[last_kept] + 4, height, 4);
    pc_put32(kept[last_kept] + 8, (unsigned int)z - ((unsigned int)w->world[1] << 16));
    return last_kept++;
}

static bool             has_flowed(object *o, const way *camera)
{
    const object        *was = NULL;

    if (o->water == NULL || o->kept < 0 || float_count == 0)
        return false;
    for (int k = 0; k < before.count && (was == NULL || was->water != o->water); ++k)
    {
        const object * const w = &objects[before.of[k]];

        if (w->water != NULL && w->kept >= 0 && view_of(w) == view_of(o) && (was == NULL || w->water == o->water))
            was = w;
    }
    if (was == NULL)
        return false;
    was_with(o, was, camera);
    for (int i = 0; i < o->count; ++i)
    {
        const int       x = in_the_world(o, o->kept + i, 0), z = in_the_world(o, o->kept + i, 1);
        const floating * const f = find_float(x, z, o->water);

        if (f != NULL && memcmp(objects[f->object].axes, was->axes, sizeof(was->axes)) == 0)
            was_kept[o->kept + i] = f->kept;
        else
            was_kept[o->kept + i] = keep_point(was, x, z, kept[f != NULL ? f->kept : o->kept + i] + 4);
    }
    o->bends = true;
    o->comes = false;
    return true;
}

static way              posed = {.turn = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
static int              scene = 1;

/* One way, then another one */
static way              then(const way *first, const way *second)
{
    way                 out;

    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k)
            out.turn[i][k] = first->turn[i][0] * second->turn[0][k] + first->turn[i][1] * second->turn[1][k] + first->turn[i][2] * second->turn[2][k];
    moved(second, first->to, out.to);
    return out;
}

static void             keep_pose(bool good)
{
    if (good && !split)
        posed = then(&cameras[0], &posed);
    else
    {
        posed = (way){.turn = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        ++scene;
    }
}

int                     pc_between_pose(float part, float to[4][3])
{
    way                 there = posed, back, forth;

    for (int i = 0; i < 9; ++i)
        forth.turn[i / 3][i % 3] = (i % 4 == 0 ? 1 - part : 0) + cameras[0].turn[i / 3][i % 3] * part;
    for (int k = 0; k < 3; ++k)
        forth.to[k] = cameras[0].to[k] * part;
    if (part > 0 && inverse_of(&forth, &back))
        there = then(&back, &posed);
    memcpy(to, &there, sizeof(there));
    return scene;
}

_Bool                   pc_between_poses(const float from[4][3], const float to[4][3], float path[4][3])
{
    way                 here, there, back, all;

    memcpy(&here, from, sizeof(here));
    memcpy(&there, to, sizeof(there));
    if (!inverse_of(&there, &back))
        return false;
    all = then(&here, &back);
    memcpy(path, &all, sizeof(all));
    return true;
}

/* All the objects of the frame have been seen. false: nothing between it and the one before (another scene) */
#define TURN_PART       0.1f
#define LEAST_TRACE     2.2f        // of a turn: less is more than 53 degrees, a straight line between the two isn't a turn any more

bool                    pc_between_match(void)
{
    const list          was = before;
    bool                good;

    if (now.count == 0 && before.count == 0)        // (nothing in 3D: the sprites move, and there is no camera)
    {
        split = false;
        cameras[0] = cameras_forth[0] = (way){.turn = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        ++serial;
        return true;
    }
    good = now.count > 0 && before.count > 0 && find_cameras();
    for (int view = 0; view < PC_VIEWS; ++view)
    {
        cameras_before[view] = cameras[view];
        had_camera[view] = good && (split || view == 0);
    }
    ++old_serial;
    for (int k = 0; k < before.count; ++k)
        objects[before.of[k]].stays = false;        // (it was, for the frame before it)
    if (good)
        find_staying();
    if (good)
        note_floats();
    for (int i = 0, first = 0; good && i < now.count; ++i)
    {
        object * const  o = &objects[now.of[i]];
        float           expected[3], best = FARTHEST;
        object          *found = NULL;
        const float     none[3] = {0, 0, 0};

        while (first < before.count && !same_points(i, first) && by_points(&before.of[first], &now.of[i]) < 0)
            ++first;
        const way * const camera = &cameras[view_of(o)];

        o->back = *camera;
        o->comes = first == before.count || !same_points(i, first);
        moved(camera, o->axes[3], expected);
        for (int k = 0; o->kept >= 0 && k < o->count; ++k)
            was_kept[o->kept + k] = -1;
        if (has_flowed(o, camera))
            continue;
        const float     longest = o->stays ? FLT_MAX : longest_way(o, expected);

        for (int k = first; k < before.count && same_points(i, k); ++k)
        {
            object * const w = &objects[before.of[k]];
            way         one;
            float       apart;

            if (!way_back(o, w, &one))
                break;
            if (o->stays ? !has_stayed(o, w) : w->stays || length(expected, w->axes[3]) > longest)
                continue;
            /* (where it is says it; how it is turned, only between two at the same place: a wheel turns fast) */
            apart = fminf(length(expected, w->axes[3]), length(o->axes[3], w->axes[3])) / (length(o->axes[3], none) + 1) + TURN_PART * turned_apart(&one, camera);
            if (one.turn[0][0] + one.turn[1][1] + one.turn[2][2] < LEAST_TRACE)
                one = (way){.turn = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, .to = {w->axes[3][0] - o->axes[3][0], w->axes[3][1] - o->axes[3][1], w->axes[3][2] - o->axes[3][2]}};
            if (apart < best)
            {
                best = apart;
                found = w;
                was_with(o, w, &one);
                o->bends = vertices_in(o, w) && is_bent(o);
            }
        }
        if (o->comes || (o->stays && found == NULL))
            o->comes = !find_in_parts(o, expected);
        o->slid = o->bends && has_slid(o, camera);
        if (o->slid)
        {
            o->back = *camera;
            o->moves = false;
            continue;
        }
        if (o->bends && o->water == NULL)
        {
            note_old(o);
            o->listed = is_listed(o);
        }
        if (found != NULL && !o->moves)
            found->goes = inverse_of(&o->back, &found->forth);
        if (best < FARTHEST && turned_apart(&o->back, camera) + length_after(o, expected) > SAME_TURN)
        {
            o->moves = true;
            for (int k = first; k < before.count && same_points(i, k); ++k)
                objects[before.of[k]].moves = !objects[before.of[k]].stays;
        }
    }
    keep_asked();
    keep_pose(good);
    before = now;
    now = was;
    now.count = 0;
    ++serial;
    return good;
}

/* How the axes of the view have turned since the frame before */
void                    pc_between_turned(int view, float turn[3][3])
{
    memcpy(turn, cameras_forth[split ? view : 0].turn, sizeof(cameras_forth[0].turn));
}

/* The screens of the VDP2 are still those of the frame before: from between the two, where a direction is in them */
void                    pc_between_sky(float part, float turn[3][4])
{
    for (int i = 0; i < 3; ++i)
    {
        for (int k = 0; k < 3; ++k)
            turn[i][k] = split ? (float)(i == k) : (i == k ? part : 0) + cameras[0].turn[i][k] * (1 - part);
        turn[i][3] = 1;
    }
}

_Bool                   pc_between_stays(unsigned int number)
{
    return number == PC_OF_CAMERA || (number > 0 && number < OBJECTS && !objects[number].moves && !objects[number].bends);
}

/* What a map of the view of the next frame (each line: 3 factors and what is added) is for the view between the two */
void                    pc_between_map(float part, float map[3][4])
{
    way                 there, back;

    for (int i = 0; i < 9; ++i)
        there.turn[i / 3][i % 3] = (i % 4 == 0 ? 1 - part : 0) + cameras[looked].turn[i / 3][i % 3] * part;
    for (int k = 0; k < 3; ++k)
        there.to[k] = cameras[looked].to[k] * part;
    if (!inverse_of(&there, &back))
        return;
    for (int i = 0; i < 3; ++i)
    {
        const float     line[3] = {map[i][0], map[i][1], map[i][2]};

        for (int k = 0; k < 3; ++k)
        {
            map[i][k] = back.turn[k][0] * line[0] + back.turn[k][1] * line[1] + back.turn[k][2] * line[2];
            map[i][3] += line[k] * back.to[k] * DEPTHS;
        }
    }
}

/* It stays at its place, but its points move (a sea) */
_Bool                   pc_between_sways(unsigned int number)
{
    return number > 0 && number < OBJECTS && !objects[number].moves && objects[number].bends;
}

/* A list that the game writes again (the sprites that stand in the 3D, sorted; only what is in the view): a polygon has the number of another
   one. It is found by its 4 points if they are the same, else where it should be, with its shape */
#define JUMP            1.0f        // of its size: farther is somewhere else
#define FOUND_AGAIN     0.25f
#define LOST            4.0f
#define SAME_SHAPE      0.1f

static void             expected_in(const object *o, const int vertices[4], float here[4][3], float expected[4][3])
{
    for (int k = 0; k < 4; ++k)
    {
        float           p[3];

        point_of(kept[o->kept + vertices[k]], p);
        for (int i = 0; i < 3; ++i)
            here[k][i] = p[0] * o->axes[0][i] + p[1] * o->axes[1][i] + p[2] * o->axes[2][i] + o->axes[3][i];
        moved(&cameras[view_of(o)], here[k], expected[k]);
    }
}

/* first: where the lowest of its vertices would have been kept. enough: farther, it doesn't matter how much */
static float            apart_from_old(const int vertices[4], int first, const float expected[4][3], float enough)
{
    float               most = 0;

    for (int k = 0; k < 4 && most < enough; ++k)
        most = fmaxf(most, length(old_places[first + vertices[k]], expected[k]));
    return most;
}

/* Its 4 sides and its 2 diagonals */
static bool             has_shape(const int vertices[4], int first, const float here[4][3], float size)
{
    for (int i = 0; i < 4; ++i)
        for (int k = i + 1; k < 4; ++k)
            if (fabsf(length(here[i], here[k]) - length(old_places[first + vertices[i]], old_places[first + vertices[k]])) > SAME_SHAPE * size)
                return false;
    return true;
}

static bool             has_points(const object *o, const int vertices[4], int first)
{
    for (int k = 0; k < 4; ++k)
        if (!same_point(o->kept + vertices[k], first + vertices[k]))
            return false;
    return true;
}

static bool             is_in(const object *o, const int vertices[4], int first)
{
    for (int k = 0; k < 4; ++k)
        if (first + vertices[k] < o->from || first + vertices[k] >= o->from + o->from_count)
            return false;
    return true;
}

/* -1: nowhere */
static int              find_points(const object *o, const int vertices[4])
{
    const int           is = o->kept + vertices[0];

    if (same_point(is, o->kept + vertices[1]) && same_point(is, o->kept + vertices[2]))     // (a polygon that isn't used)
        return -1;
    for (int at = first_old(is), left = MOST_LINKS; at >= 0 && left > 0; at = old_next[at], --left)
        if (is_in(o, vertices, at - vertices[0]) && has_points(o, vertices, at - vertices[0]))
            return at - vertices[0];
    return -1;
}

/* The nearest to a place. shaped: only one with its shape */
static int              find_place(const object *o, const int vertices[4], const float here[4][3], const float place[4][3], bool shaped, float size, float *best)
{
    int                 lowest = vertices[0], highest = vertices[0], found = -1;

    for (int k = 1; k < 4; ++k)
        lowest = vertices[k] < lowest ? vertices[k] : lowest, highest = vertices[k] > highest ? vertices[k] : highest;
    for (int at = o->from - lowest; at + highest < o->from + o->from_count; ++at)
    {
        const float     there = apart_from_old(vertices, at, place, *best);

        if (there < *best && (!shaped || has_shape(vertices, at, here, size)))
            *best = there, found = at;
    }
    return found;
}

static void             was_at(const object *o, const int vertices[4], int first)
{
    for (int k = 0; k < 4; ++k)
        was_kept[o->kept + vertices[k]] = first < 0 ? -1 : first + vertices[k];
}

void                    pc_between_settle(const unsigned int of[4], const int vertices[4])
{
    const object        *o = &objects[of[0] < OBJECTS ? of[0] : 0];
    float               here[4][3], expected[4][3], size, apart = FLT_MAX, best;
    int                 first, found;
    bool                known = true, shaped;

    if (of[0] == 0 || of[0] >= OBJECTS || !o->bends || o->slid || o->water != NULL || o->kept < 0)
        return;
    for (int k = 0; k < 4; ++k)
        if (of[k] != of[0] || vertices[k] < 0 || vertices[k] >= o->count)
            return;
    first = was_kept[o->kept + vertices[0]] - vertices[0];
    for (int k = 0; k < 4; ++k)
        known = known && was_kept[o->kept + vertices[k]] >= 0 && was_kept[o->kept + vertices[k]] - vertices[k] == first;
    if (known && has_points(o, vertices, first))
        return;
    if (o->listed && (found = find_points(o, vertices)) >= 0)
    {
        was_at(o, vertices, found);
        return;
    }
    expected_in(o, vertices, here, expected);
    size = fmaxf(length(expected[0], expected[2]), length(expected[1], expected[3]));
    if (known)
        apart = apart_from_old(vertices, first, expected, FLT_MAX);
    shaped = known && has_shape(vertices, first, here, size);
    if (!o->listed && apart <= JUMP * size)
        return;
    best = o->listed && !shaped ? JUMP * size : apart;
    found = find_place(o, vertices, here, expected, o->listed, size, &best);
    if (found >= 0 && best <= FOUND_AGAIN * size)
    {
        was_at(o, vertices, found);
        return;
    }
    /* (what goes with the camera: the arms of the player) */
    if (shaped && apart_from_old(vertices, first, here, FLT_MAX) <= FOUND_AGAIN * size)
        return;
    best = FOUND_AGAIN * size;
    if (o->listed && (found = find_place(o, vertices, here, here, true, size, &best)) >= 0)
        was_at(o, vertices, found);
    else if (o->listed ? !shaped || apart > JUMP * size : apart > LOST * size)
        was_at(o, vertices, -1);
}

#define NEAREST         0.1f        // of its distance
#define ON_THE_EYE      0.001f
static bool             behind = false;

void                    pc_between_go_behind(_Bool can) { behind = can; }

/* A place of the view (in the units of the depths) of an object, a part of the way back */
void                    pc_between_move(unsigned int number, int vertex, float part, float p[3])
{
    const way           *by = part < 0 ? (number > 0 && number < OBJECTS && objects[number].goes ? &objects[number].forth : &cameras_forth[looked]) : number > 0 && number < OBJECTS ? &objects[number].back : number >= PC_OF_CAMERA ? &cameras[looked] : NULL;
    const float         here[3] = {p[0] / DEPTHS, p[1] / DEPTHS, p[2] / DEPTHS};
    float               there[3], much;

    if (by == NULL)
        return;
    if (part > 0 && number < OBJECTS && objects[number].bends && !objects[number].slid && vertex >= 0 && vertex < objects[number].count && was_kept[objects[number].kept + vertex] >= 0)
    {
        const unsigned char *from = kept[was_kept[objects[number].kept + vertex]];
        const way       at = {.turn = {{objects[number].was[0][0], objects[number].was[0][1], objects[number].was[0][2]},
                                       {objects[number].was[1][0], objects[number].was[1][1], objects[number].was[1][2]},
                                       {objects[number].was[2][0], objects[number].was[2][1], objects[number].was[2][2]}},
                              .to = {objects[number].was[3][0], objects[number].was[3][1], objects[number].was[3][2]}};

        moved(&at, (const float [3]){(float)(int)pc_get32(from) / ONE, (float)(int)pc_get32(from + 4) / ONE, (float)(int)pc_get32(from + 8) / ONE}, there);
    }
    else
        moved(by, here, there);
    for (int k = 0; number == PC_OF_SKY && k < 3; ++k)
        there[k] -= by->to[k];
    much = fabsf(part);
    if (!behind && here[2] + (there[2] - here[2]) * much < here[2] * NEAREST)      // (it would go behind the eye)
        much = (1 - NEAREST) * here[2] / (here[2] - there[2]);
    for (int k = 0; k < 3; ++k)
        p[k] = (here[k] + (there[k] - here[k]) * much) * DEPTHS;
    if (fabsf(p[2]) < ON_THE_EYE)
        p[2] = ON_THE_EYE;
}
