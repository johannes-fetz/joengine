/** @file pc_effects.c
 *  @brief The light, on the picture of the VDP1 once it is drawn: the shadows in the corners (the setting soft_shadows), and what
 *         shines around the bright parts (the setting glow)
 *
 *  Both only look at what jo's 3D has drawn, which has a depth (pc_solid.c): the texts and the 2D stay as they are.
 */
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

/*
** The holes between two polygons, thinner than a dot of the Saturn (which has none: its polygons are a dot wider): a dot where nothing
** is drawn, with the same surface on both sides, gets their color
*/
#define SAME_SURFACE    0.4f        // two depths no more apart than that
typedef struct { pc_vdp1_pixel *at, as; } mended;
typedef struct { mended *all; int count, room; } mend_list;
static mend_list        mends[PC_MOST_PARTS];

static unsigned int     half_way(unsigned int a, unsigned int b)
{
    return (a & b) + (((a ^ b) & 0xFEFEFE) >> 1);
}

static bool             mend_from(const pc_vdp1_pixel *a, const pc_vdp1_pixel *b, pc_vdp1_pixel *to)
{
    if (a->depth <= 0 || b->depth <= 0 || !(a->pixel & b->pixel & 0x8000) || fabsf(a->depth / b->depth - 1) > SAME_SURFACE)
        return false;
    *to = *a;
    to->exact = half_way(a->exact, b->exact);
    return true;
}

static void             look_for_holes(int part, int parts, const void *data)
{
    static const signed char ways[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
    const pc_vdp1_frame * const f = data;
    const int           s = f->scale, width = pc_mode.width * s, height = pc_mode.height * s;
    mend_list * const   list = &mends[part];

    list->count = 0;
    for (int y = height * part / parts; y < height * (part + 1) / parts; ++y)
        for (int x = s; x < width - s && y >= s && y < height - s; ++x)
        {
            pc_vdp1_pixel * const at = &f->dots[y * f->stride + x];
            mended      m = {.at = at};
            bool        good = false;

            if (at->pixel != 0 || at->depth > 0)
                continue;
            for (int k = 0; k < 4 && !good; ++k)
            {
                const int by = ways[k][1] * f->stride + ways[k][0];

                if (at[by * s].depth <= 0 && at[-by * s].depth <= 0 && at[by].depth <= 0 && at[-by].depth <= 0)
                    continue;
                for (int r = 1; r <= s && !good; ++r)
                    good = mend_from(&at[by * r], &at[-by * r], &m.as) || (r < s && (mend_from(&at[by * r], &at[-by * (r + 1)], &m.as) || mend_from(&at[by * (r + 1)], &at[-by * r], &m.as)));
            }
            if (!good)
                continue;
            if (list->count == list->room)
            {
                list->room = list->room == 0 ? 1024 : list->room * 2;
                list->all = realloc(list->all, (size_t)list->room * sizeof(*list->all));
                if (list->all == NULL)
                    exit(1);
            }
            list->all[list->count++] = m;
        }
}

static void             mend_holes(const pc_vdp1_frame *f)
{
    for (int i = 0; i < PC_MOST_PARTS; ++i)
        mends[i].count = 0;
    pc_parallel(look_for_holes, f);
    for (int i = 0; i < PC_MOST_PARTS; ++i)
        for (int k = 0; k < mends[i].count; ++k)
            *mends[i].all[k].at = mends[i].all[k].as;
}

/*
** The shadows. 1 / depth changes evenly over a flat surface: between two dots on each side of one, it is in the middle. More than
** that: they are nearer, the dot is in a hollow, where less light comes
*/
#define PAIRS           4
#define ROUNDS          2
#define DARKEST         0.55f
#define FULL_SHADOW     22.0f       // times the hollow, by the distance it is measured at
#define TOO_FAR         0.12f       // a hollow as deep is something else in front
#define LEAST_HOLLOW    0.004f
#define OF_SLOPE        0.25f       // a surface that goes away: the joint of two polygons nearly in line isn't a corner

static void             shadows(int part, int parts, const void *data)
{
    static const signed char around[PAIRS][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
    pc_vdp1_frame * const f = (pc_vdp1_frame *)data;
    const int           s = f->scale, step = s > 1 ? s / 2 : 1, width = pc_mode.width * s, height = pc_mode.height * s;
    const int           reach[ROUNDS] = {2 * s, 5 * s};

    for (int y = (height / step * part / parts) * step; y < (height / step * (part + 1) / parts) * step; y += step)
        for (int x = 0; x + step <= width; x += step)
        {
            pc_vdp1_pixel * const at = &f->dots[y * f->stride + x];
            float       hollow = 0, dark;

            if (at->depth <= 0)
                continue;
            for (int r = 0; r < ROUNDS; ++r)        // (straight ones near, the others farther)
                for (int k = r * PAIRS / ROUNDS; k < (r + 1) * PAIRS / ROUNDS; ++k)
                {
                    const int   dx = around[k][0] * reach[r], dy = around[k][1] * reach[r];
                    float       a, b, deep;

                    if (x < reach[r] || y < reach[r] || x + reach[r] >= width || y + reach[r] >= height)
                        continue;
                    a = at[dy * f->stride + dx].depth;
                    b = at[-dy * f->stride - dx].depth;
                    if (a <= 0 || b <= 0)
                        continue;
                    a = at->depth / a;
                    b = at->depth / b;
                    deep = (a + b) * 0.5f - 1;
                    if (deep >= TOO_FAR)
                        continue;
                    deep = deep * (1 - deep / TOO_FAR) - LEAST_HOLLOW - OF_SLOPE * (a > b ? a - b : b - a);
                    if (deep > 0)
                        hollow += deep;
                }
            dark = hollow * FULL_SHADOW / PAIRS;
            if (dark <= 0.02f)
                continue;
            dark = 256 * (1 - (dark > 1 ? 1 : dark) * DARKEST);
            for (int j = 0; j < step; ++j)
                for (int i = 0; i < step; ++i)
                {
                    pc_vdp1_pixel * const to = &at[j * f->stride + i];
                    const unsigned int  c = to->exact, d = (unsigned int)dark;

                    if (to->depth > 0)
                        to->exact = ((c >> 16 & 255) * d >> 8) << 16 | ((c >> 8 & 255) * d >> 8) << 8 | (c & 255) * d >> 8;
                }
        }
}

/*
** The glow: what is over a level, blurred, and added to all the picture (pc_vdp2.c)
*/
#define LEVEL           176         // of 255
#define LOOKED          2           // dots, both ways, for a point of the glow
#define STRENGTH        0.55f
static float            bright[PC_GLOW_HEIGHT][PC_GLOW_WIDTH][3], turned[PC_GLOW_WIDTH][PC_GLOW_HEIGHT][3];
unsigned char           pc_glow[PC_GLOW_HEIGHT][PC_GLOW_WIDTH][4];
bool                    pc_glows = false;

static void             find_bright(int part, int parts, const void *data)
{
    const pc_vdp1_frame * const f = data;
    const int           s = f->scale * 2, wide = pc_mode.width / 2, high = pc_mode.height / 2;

    for (int y = high * part / parts; y < high * (part + 1) / parts; ++y)
        for (int x = 0; x < wide; ++x)
        {
            unsigned int sum[3] = {0, 0, 0};

            /* (enough of them: the blur does the rest) */
            for (int i = 0; i < LOOKED * LOOKED; ++i)
            {
                const pc_vdp1_pixel * const p = &f->dots[(y * s + (2 * (i / LOOKED) + 1) * s / (2 * LOOKED)) * f->stride + x * s + (2 * (i % LOOKED) + 1) * s / (2 * LOOKED)];
                const int   r = p->exact >> 16 & 255, g = p->exact >> 8 & 255, b = p->exact & 255;
                const int   most = r > g ? (r > b ? r : b) : g > b ? g : b, level = p->shines ? LEVEL - 40 : LEVEL;

                if ((p->depth <= 0 && !p->shines) || most <= level)
                    continue;
                sum[0] += (unsigned int)(r * (most - level) / most);
                sum[1] += (unsigned int)(g * (most - level) / most);
                sum[2] += (unsigned int)(b * (most - level) / most);
            }
            for (int k = 0; k < 3; ++k)
                bright[y][x][k] = (float)sum[k] / (LOOKED * LOOKED);
        }
}

/* An even blur 3 times: nearly the one of a lens. A sum that moves: as fast for any width */
#define BLURS           3
static void             blur_line(float (*line)[3], int n, int radius)
{
    float               copy[PC_GLOW_WIDTH + PC_GLOW_HEIGHT];

    for (int k = 0; k < 3 * BLURS; ++k)
    {
        const int       c = k % 3;
        float           sum = 0;

        for (int i = 0; i < n; ++i)
            copy[i] = line[i][c];
        for (int i = 0; i < radius && i < n; ++i)
            sum += copy[i];
        for (int i = 0; i < n; ++i)
        {
            sum += (i + radius < n ? copy[i + radius] : 0) - (i - radius - 1 >= 0 ? copy[i - radius - 1] : 0);
            line[i][c] = sum / (float)(2 * radius + 1);
        }
    }
}

#define RADIUS          5

static void             blur_across(int part, int parts, const void *unused)
{
    const int           wide = pc_mode.width / 2, high = pc_mode.height / 2;

    (void)unused;
    for (int y = high * part / parts; y < high * (part + 1) / parts; ++y)
    {
        blur_line(bright[y], wide, RADIUS);
        for (int x = 0; x < wide; ++x)
            memcpy(turned[x][y], bright[y][x], sizeof(turned[x][y]));
    }
}

static void             blur_down(int part, int parts, const void *unused)
{
    const int           wide = pc_mode.width / 2, high = pc_mode.height / 2;

    (void)unused;
    for (int x = wide * part / parts; x < wide * (part + 1) / parts; ++x)
    {
        blur_line(turned[x], high, RADIUS);
        for (int y = 0; y < high; ++y)
            for (int k = 0; k < 3; ++k)
            {
                const float v = turned[x][y][k] * STRENGTH * 4;

                pc_glow[y][x][k] = (unsigned char)(v > 255 ? 255 : v);
            }
    }
}

void                    pc_effects(pc_vdp1_frame *f)
{
    const bool          can = !f->on_card && !f->bytes && !f->dense && !f->turned && !pc_mode.fine && !pc_mode.interlace;

    if (can && pc_set.precise_3d && !pc_set.wireframe)
        mend_holes(f);
    if (can && pc_set.soft_shadows && !pc_no_light && !pc_set.wireframe)
        pc_parallel(shadows, f);
    pc_glows = can && pc_set.glow && !pc_no_light && !pc_set.wireframe;
    if (!pc_glows)
        return;
    pc_parallel(find_bright, f);
    pc_parallel(blur_across, NULL);
    pc_parallel(blur_down, NULL);
}
