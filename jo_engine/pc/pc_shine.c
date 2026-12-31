/** @file pc_shine.c
 *  @brief The mirrors of the engine (jo_3d_set_mesh_environment()), without their facets (the setting `reflections`)
 *
 *  On the Saturn a polygon shows one piece of the picture that is reflected: the one its normal looks at. Here each of its corners has a
 *  normal, the mean of those of the polygons around it, and so a place in the picture. The card draws all that is between them.
 */
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

#define ONE             65536.0f
#define CREASE          0.60f       // of the cosine between two polygons: less is an edge, that stays sharp
#define MESHES          64
#define LINKS           1024
#define NORMAL_BYTES    12          // of a jo_3d_polygon, then the 4 numbers of its corners
#define POLYGON_BYTES   20
#define POINT_BYTES     12
#define SIDE_UNIT       8           // of the width of a tile, and of its address

/* jo_3d_polygon_data: its pointers are those of this computer, its numbers are those of the Saturn */
typedef struct { const unsigned char *points; unsigned int point_count; const unsigned char *polygons; unsigned int polygon_count; } mesh_data;
typedef struct { const unsigned char *polygons; unsigned int points, count, sum; float (*normals)[4][3]; unsigned int used; } smoothed;

static smoothed         meshes[MESHES];
static unsigned int     uses = 0;
static bool             shines = false;
static const void       *shining[4];
static pc_shine         shine;

static unsigned int     sum_of(const unsigned char *from, size_t bytes, unsigned int sum)
{
    for (size_t i = 0; i < bytes; i += 4)
        sum = (sum ^ *(const unsigned int *)(from + i)) * 0x01000193u;
    return sum;
}

static void             numbers_of(const unsigned char *from, float to[3])
{
    for (int k = 0; k < 3; ++k)
        to[k] = (float)(int)pc_get32(from + k * 4) / ONE;
}

static float            dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void             smooth_normals(smoothed *s, const unsigned char *points)
{
    static int          first[LINKS];
    int * const         next = malloc(s->count * 4 * sizeof(*next));

    s->normals = realloc(s->normals, s->count * sizeof(*s->normals));
    if (next == NULL || s->normals == NULL)
        exit(1);
    memset(first, -1, sizeof(first));
#define POINT_OF(CORNER)    (points + (size_t)(pc_get16(s->polygons + (size_t)(CORNER) / 4 * POLYGON_BYTES + NORMAL_BYTES + (CORNER) % 4 * 2) % s->points) * POINT_BYTES)
    for (int i = 0; i < (int)s->count * 4; ++i)
    {
        const unsigned int link = sum_of(POINT_OF(i), POINT_BYTES, 0) % LINKS;

        next[i] = first[link];
        first[link] = i;
    }
    for (int i = 0; i < (int)s->count * 4; ++i)
    {
        float           mine[3], other[3], all[3] = {0, 0, 0}, length;
        int             last = -1;

        numbers_of(s->polygons + i / 4 * POLYGON_BYTES, mine);
        for (int j = first[sum_of(POINT_OF(i), POINT_BYTES, 0) % LINKS]; j >= 0; j = next[j])
        {
            if (j / 4 == last || memcmp(POINT_OF(j), POINT_OF(i), POINT_BYTES) != 0)
                continue;
            last = j / 4;           // (a triangle has the same corner twice)
            numbers_of(s->polygons + j / 4 * POLYGON_BYTES, other);
            for (int k = 0; dot(mine, other) > CREASE && k < 3; ++k)
                all[k] += other[k];
        }
        length = sqrtf(dot(all, all));
        for (int k = 0; k < 3; ++k)
            s->normals[i / 4][i % 4][k] = length > 0 ? all[k] / length : mine[k];
    }
#undef POINT_OF
    free(next);
}

static const smoothed   *smoothed_of(const mesh_data *m)
{
    const unsigned int  points = pc_get32(&m->point_count), count = pc_get32(&m->polygon_count);
    smoothed            *s = &meshes[0];
    unsigned int        sum;

    for (int i = 0; i < MESHES; ++i)
    {
        if (meshes[i].polygons == m->polygons && meshes[i].count == count)
        {
            s = &meshes[i];
            break;
        }
        s = meshes[i].used < s->used ? &meshes[i] : s;
    }
    if (s->polygons == m->polygons && s->count == count && s->used == uses)
        return s;
    sum = sum_of(m->polygons, (size_t)count * POLYGON_BYTES, sum_of(m->points, (size_t)points * POINT_BYTES, points));
    if (s->polygons != m->polygons || s->count != count || s->sum != sum)
    {
        s->polygons = m->polygons, s->count = count, s->points = points, s->sum = sum;
        smooth_normals(s, m->points);
    }
    s->used = uses;
    return s;
}

_Bool                   __jo_pc_shine(const void *mesh, unsigned int index, const int axes[2][3], const void *const corners[4], unsigned int address, int tiles, unsigned int step, unsigned int size)
{
    static const void   *last_mesh = NULL;
    static unsigned int last_index = 0;
    const mesh_data * const m = mesh;
    const smoothed      *s;
    float               ways[2][3];

    shines = false;
    if (!pc_set.reflections || !pc_set.precise_3d || !pc_card_there() || pc_get32(&m->point_count) == 0 || index >= pc_get32(&m->polygon_count))
        return false;
    if (mesh != last_mesh || index <= last_index || uses == 0)  // (the mesh is drawn again: it can have changed. Its first
        ++uses;                                                 // polygons can be back faces, not seen here)
    last_mesh = mesh, last_index = index;
    s = smoothed_of(m);
    for (int i = 0; i < 2; ++i)
        numbers_of((const unsigned char *)axes[i], ways[i]);
    shine = (pc_shine){.address = address * SIDE_UNIT, .tiles = tiles, .step = (int)step * SIDE_UNIT, .width = (int)(size >> 8 & 63) * SIDE_UNIT, .height = (int)(size & 255)};
    for (int k = 0; k < 4; ++k)
    {
        shining[k] = corners[k];
        shine.u[k] = (dot(s->normals[index][k], ways[0]) + 1) / 2 * (float)(shine.width * tiles);
        shine.v[k] = (dot(s->normals[index][k], ways[1]) + 1) / 2 * (float)(shine.height * tiles);
    }
    return shines = shine.width > 0 && shine.height > 0;
}

void                    __jo_pc_shine_end(void) { shines = false; }

void                    pc_shine_corners(const unsigned char * const vertices[4], _Bool *shiny, pc_shine *to)
{
    if (!shines)
        return;
    *to = shine;
    for (int k = 0; k < 4; ++k)
    {
        int             i = 0;

        while (i < 4 && shining[i] != vertices[k])
            ++i;
        if (i == 4)             // (a part of the polygon, cut by the engine)
            return;
        to->u[k] = shine.u[i], to->v[k] = shine.v[i];
    }
    *shiny = true;
}
