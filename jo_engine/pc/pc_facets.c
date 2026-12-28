/** @file pc_facets.c
 *  @brief The light on what is round: a polygon that the game has given one shade all over takes, at each corner, the mean of those that
 *         meet there, if they nearly face the same way. An edge stays an edge (any system)
 */
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

#define PLACES          (1 << 14)   // of the table of the corners: a power of 2
#define SAME_WAY        0.72f       // the cosine of the angle between two polygons of the same surface: 44 degrees
#define SAME_SHADE      9.0f        // of 31: more apart than that, it is painted so
#define SAME_COLOR      10.0f

/* color: what is added to a texture, or the color itself of a polygon without one. even: one all over */
typedef struct { float x[4], y[4], z[4], normal[3], size, color[4][3]; bool textured, even; int next[4]; } facet;
static facet            *facets = NULL;
static int              facet_count = 0, facet_room = 0;
static int              first_at[PLACES];       // the first corner of each place of the table: facet * 4 + corner + 1

void                    pc_facets_start(void)
{
    facet_count = 0;
    memset(first_at, 0, sizeof(first_at));
}

static unsigned int     place_of(float x, float y, float z)
{
    unsigned int        bits[3];

    memcpy(bits, (const float [3]){x, y, z}, sizeof(bits));
    bits[0] = (bits[0] * 0x9E3779B1u) ^ (bits[1] * 0x85EBCA77u) ^ (bits[2] * 0xC2B2AE3Du);
    return (bits[0] ^ bits[0] >> 15) & (PLACES - 1);
}

/* x, y: from the middle of the screen, focal: its distance, in dots. Returns its number */
int                     pc_facets_add(const float x[4], const float y[4], const float z[4], const float middle[2], float focal, const float color[4][3], _Bool textured)
{
    facet               *f;
    float               in[4][3], a[3], b[3], length;

    if (facet_count == facet_room)
    {
        facet_room = facet_room == 0 ? 1024 : facet_room * 2;
        facets = realloc(facets, (size_t)facet_room * sizeof(*facets));
        if (facets == NULL)
            exit(1);
    }
    f = &facets[facet_count];
    memcpy(f->x, x, sizeof(f->x));
    memcpy(f->y, y, sizeof(f->y));
    memcpy(f->z, z, sizeof(f->z));
    memcpy(f->color, color, sizeof(f->color));
    f->textured = textured;
    f->even = true;
    for (int k = 0; k < 4; ++k)
    {
        const unsigned int place = place_of(x[k], y[k], z[k]);

        in[k][0] = (x[k] - middle[0]) * z[k] / focal;
        in[k][1] = (y[k] - middle[1]) * z[k] / focal;
        in[k][2] = z[k];
        f->even = f->even && memcmp(color[k], color[0], sizeof(color[0])) == 0;
        f->next[k] = first_at[place];
        first_at[place] = facet_count * 4 + k + 1;
    }
    for (int i = 0; i < 3; ++i)         // (its diagonals: a triangle is a quad with two corners at the same place)
        a[i] = in[2][i] - in[0][i], b[i] = in[3][i] - in[1][i];
    for (int i = 0; i < 3; ++i)
        f->normal[i] = a[(i + 1) % 3] * b[(i + 2) % 3] - a[(i + 2) % 3] * b[(i + 1) % 3];
    length = sqrtf(f->normal[0] * f->normal[0] + f->normal[1] * f->normal[1] + f->normal[2] * f->normal[2]);
    f->size = length;
    for (int i = 0; length > 0 && i < 3; ++i)
        f->normal[i] /= length;
    return facet_count++;
}

/* The color of each corner of a facet, once they are all there. false: it stays as it is */
_Bool                   pc_facets_smooth(int number, float color[4][3])
{
    const facet * const f = &facets[number];
    const float         most = f->textured ? SAME_SHADE : SAME_COLOR;
    bool                changed = false;

    if (!f->even || f->size <= 0)
        return false;
    for (int k = 0; k < 4; ++k)
    {
        float           sum[3] = {0, 0, 0}, all = 0;

        for (int at = first_at[place_of(f->x[k], f->y[k], f->z[k])]; at != 0; at = facets[(at - 1) / 4].next[(at - 1) % 4])
        {
            const facet * const o = &facets[(at - 1) / 4];
            const int   j = (at - 1) % 4;
            const float same = o->normal[0] * f->normal[0] + o->normal[1] * f->normal[1] + o->normal[2] * f->normal[2];

            if (o->x[j] != f->x[k] || o->y[j] != f->y[k] || o->z[j] != f->z[k] || o->textured != f->textured || same < SAME_WAY ||
                fabsf(o->color[j][0] - f->color[k][0]) > most || fabsf(o->color[j][1] - f->color[k][1]) > most || fabsf(o->color[j][2] - f->color[k][2]) > most)
                continue;
            for (int i = 0; i < 3; ++i)
                sum[i] += o->color[j][i] * o->size;
            all += o->size;
        }
        for (int i = 0; i < 3; ++i)
        {
            color[k][i] = all > 0 ? sum[i] / all : f->color[k][i];
            changed |= color[k][i] != f->color[k][i];
        }
    }
    return changed;
}
