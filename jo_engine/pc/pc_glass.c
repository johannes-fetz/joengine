/** @file pc_glass.c
 *  @brief What moves in the menu: a slab of glass that comes from the side, a light along its edge, the bar of what is chosen that slides
 *
 *  Triangles with colors, in places (PC_MENU_DOWN_TO of them from the top of the menu to its bottom). Nothing of a system nor of SDL here:
 *  pc_sdl_glass.c draws them, and blurs what is behind the glass.
 */
#include <math.h>
#include "pc_internal.h"

#define CORNERS         2048
static pc_corner        corners[CORNERS];
static pc_glass_part    parts[PC_GLASS_PARTS];
static int              used, parts_used;

/* Milliseconds to do two thirds of the way */
#define SLAB_TIME       75.0f
#define BAR_TIME        45.0f
#define PICTURE_TIME    90.0f
#define LONGEST_STEP    50.0f       // (a picture that came late: no jump)
static pc_menu_shape    seen;                   // as it is now: on its way to the one that is wanted
static float            opened, moving, pictured, light;        // 0 to 1. light: the chosen row, just arrived
static double           last = -1, started, turned;             // milliseconds: the step before, the menu opened, another page
static int              page, chosen;

static float            toward(float from, float to, float time, float part_of) { return from + (to - from) * (1 - expf(-time / part_of)); }

static unsigned int     with_alpha(unsigned int color, float alpha)
{
    return (color & 0xFFFFFFu) | (unsigned int)(fminf(fmaxf(alpha, 0), 1) * 255 + 0.5f) << 24;
}

static unsigned int     between(unsigned int a, unsigned int b, float part)
{
    unsigned int        out = 0;

    for (int k = 0; k < 32; k += 8)
        out |= (unsigned int)((float)(a >> k & 255) * (1 - part) + (float)(b >> k & 255) * part + 0.5f) << k;
    return out;
}

static _Bool            is_dark(unsigned int color) { return (color >> 16 & 255) * 2 + (color >> 8 & 255) * 5 + (color & 255) < 4 * 255; }

void                    pc_glass_close(void) { last = -1; }

void                    pc_glass_step(const pc_menu_shape *wanted)
{
    const double        now = pc_milliseconds();
    pc_menu_shape       next;
    const float         time = last < 0 ? 0 : fminf((float)(now - last), LONGEST_STEP);

    if (last < 0)
    {
        seen = *wanted;
        opened = moving = light = 0;
        pictured = wanted->has_picture;
        page = wanted->page;
        chosen = wanted->chosen;
        started = turned = now;
    }
    last = now;
    if (page != wanted->page)
        turned = now;
    if (page != wanted->page || chosen != wanted->chosen)
        light = 0;
    page = wanted->page;
    chosen = wanted->chosen;
    next = *wanted;
    opened = toward(opened, 1, time, SLAB_TIME);
    light = toward(light, 1, time, BAR_TIME);
    moving = toward(moving, wanted->still ? 0 : 1, time, PICTURE_TIME);
    pictured = toward(pictured, wanted->has_picture, time, PICTURE_TIME);
    next.above = toward(seen.above, wanted->above, time, SLAB_TIME);
    next.below = toward(seen.below, wanted->below, time, SLAB_TIME);
    next.bar_left = toward(seen.bar_left, wanted->bar_left, time, BAR_TIME);
    next.bar_top = toward(seen.bar_top, wanted->bar_top, time, BAR_TIME);
    next.bar_width = toward(seen.bar_width, wanted->bar_width, time, BAR_TIME);
    next.bar_height = toward(seen.bar_height, wanted->bar_height, time, BAR_TIME);
    seen = next;
}

float                   pc_glass_aside(void) { return last < 0 ? 0 : (seen.above + seen.below) / 4 * opened; }

float                   pc_glass_picture_seen(void) { return pictured; }

/* The game waits, its picture comes slowly nearer and goes back */
#define DRIFT           0.05f
#define DRIFT_TIME      32000.0     // there and back

float                   pc_glass_nearer(void)
{
    return last < 0 ? 1 : 1 + DRIFT * moving * (0.5f - 0.5f * cosf((float)(fmod(last - started, DRIFT_TIME) / DRIFT_TIME * 2 * M_PI)));
}

/* The texts come one after the other */
#define ROW_AFTER       28.0f       // milliseconds
#define ROW_TIME        70.0f
#define ROW_FROM        30          // places on the left
#define CHOSEN_AHEAD    8

void                    pc_glass_strip(int n, _Bool is_chosen, float *aside, float *alpha)
{
    const float         since = (float)(last - turned) - ROW_AFTER * (float)n, there = since <= 0 ? 0 : 1 - expf(-since / ROW_TIME);

    *aside = -ROW_FROM * (1 - there) + (is_chosen && !seen.still ? CHOSEN_AHEAD * light : 0);
    *alpha = there;
}

/*
** The triangles
*/
static void             start_part(pc_glass_look look)
{
    parts[parts_used++] = (pc_glass_part){look, used, 0};
}

/* a b on the top, c d under them */
static void             quad(pc_corner a, pc_corner b, pc_corner c, pc_corner d)
{
    const pc_corner     six[] = {a, b, c, b, d, c};

    for (int i = 0; used + 6 <= CORNERS && i < 6; ++i)
        corners[used + i] = six[i];
    if (used + 6 <= CORNERS)
    {
        used += 6;
        parts[parts_used - 1].count += 6;
    }
}

static pc_corner        corner(float x, float y, unsigned int color) { return (pc_corner){x, y, 0, 0, color}; }

static void             soft_spot(float x, float y, float half_width, float half_height, unsigned int color)
{
    quad((pc_corner){x - half_width, y - half_height, 0, 0, color}, (pc_corner){x + half_width, y - half_height, 1, 0, color},
         (pc_corner){x - half_width, y + half_height, 0, 1, color}, (pc_corner){x + half_width, y + half_height, 1, 1, color});
}

/* across, down: the places of the window. side: where the slab ends at the height y */
static float            across, down, gone;

static float            side(float y) { return seen.above + (seen.below - seen.above) * y / down - gone; }

#define BLUR_DARKER     0xFFC4C4C4u // behind a dark glass
#define TINT_ABOVE      0.60f
#define TINT_BELOW      0.80f
#define SHADE           0.50f       // beside it, on the picture
#define SHADE_WIDTH     210

static void             make_slab(void)
{
    const unsigned int  behind = is_dark(pc_menu_colors.panel) ? BLUR_DARKER : 0xFFFFFFFFu;
    const unsigned int  above = with_alpha(pc_menu_colors.panel, TINT_ABOVE), below = with_alpha(pc_menu_colors.panel, TINT_BELOW);

    start_part(PC_GLASS_FLAT);
    quad(corner(side(0), 0, with_alpha(0, SHADE)), corner(side(0) + SHADE_WIDTH, 0, 0), corner(side(down), down, with_alpha(0, SHADE)), corner(side(down) + SHADE_WIDTH, down, 0));
    start_part(PC_GLASS_BLUR);
    quad((pc_corner){-gone, 0, 0, 0, behind}, (pc_corner){side(0), 0, side(0) / across, 0, behind}, (pc_corner){-gone, down, 0, 1, behind},
         (pc_corner){side(down), down, side(down) / across, 1, behind});
    start_part(PC_GLASS_FLAT);
    quad(corner(-gone, 0, above), corner(side(0), 0, above), corner(-gone, down, below), corner(side(down), down, below));
}

/* The bright edge, and the light that goes down along it */
#define EDGE_WIDTH      3.0f
#define EDGE_STEPS      32
#define EDGE_GLOW       16
#define EDGE_LIGHT      0.45f       // of the glow, where the light is
#define EDGE_FAINT      0.10f
#define LIGHT_TIME      4200.0      // milliseconds from one to the next
#define LIGHT_GOES      0.55f       // of it
#define LIGHT_HALF      0.13f       // of the height
#define PALER           0.45f       // than the accent

static void             make_edge(float soft)
{
    const unsigned int  color = between(pc_menu_colors.accent, 0xFFFFFFFFu, PALER);
    const float         at = (float)(fmod(last - started, LIGHT_TIME) / LIGHT_TIME) / LIGHT_GOES * (1 + 6 * LIGHT_HALF) - 3 * LIGHT_HALF;

    start_part(PC_GLASS_FLAT);
    for (int i = 0; i < EDGE_STEPS; ++i)
    {
        float           x[2], y[2];
        unsigned int    line[2], glow[2];

        for (int k = 0; k < 2; ++k)
        {
            const float part = (float)(i + k) / EDGE_STEPS, from_light = (part - at) / LIGHT_HALF, lit = expf(-from_light * from_light);

            y[k] = part * down;
            x[k] = side(y[k]);
            line[k] = between(color, 0xFFFFFFFFu, lit);
            glow[k] = with_alpha(color, EDGE_FAINT + EDGE_LIGHT * lit);
        }
        quad(corner(x[0] + EDGE_WIDTH, y[0], glow[0]), corner(x[0] + EDGE_WIDTH + EDGE_GLOW, y[0], with_alpha(color, 0)), corner(x[1] + EDGE_WIDTH, y[1], glow[1]),
             corner(x[1] + EDGE_WIDTH + EDGE_GLOW, y[1], with_alpha(color, 0)));
        quad(corner(x[0] - soft, y[0], with_alpha(line[0], 0)), corner(x[0], y[0], line[0]), corner(x[1] - soft, y[1], with_alpha(line[1], 0)), corner(x[1], y[1], line[1]));
        quad(corner(x[0], y[0], line[0]), corner(x[0] + EDGE_WIDTH, y[0], line[0]), corner(x[1], y[1], line[1]), corner(x[1] + EDGE_WIDTH, y[1], line[1]));
        quad(corner(x[0] + EDGE_WIDTH, y[0], line[0]), corner(x[0] + EDGE_WIDTH + soft, y[0], with_alpha(line[0], 0)), corner(x[1] + EDGE_WIDTH, y[1], line[1]),
             corner(x[1] + EDGE_WIDTH + soft, y[1], with_alpha(line[1], 0)));
    }
}

/* Of what is chosen. It is solid under a text that only the accent lets be read */
#define FADES_EARLY     0.60f
#define FADES_LATE      0.92f
#define START_WIDTH     3
#define START_GLOW      20
#define START_TIME      2600.0      // milliseconds
#define SHEEN_TIME      3600.0
#define SHEEN_GOES      0.45f
#define SHEEN_WIDTH     30
#define SHEEN_SLANT     8
#define SHEEN           0.40f

static void             make_bar(float shift)
{
    const unsigned int  color = pc_menu_colors.accent, pale = between(color, 0xFFFFFFFFu, 0.8f);
    const float         left = seen.bar_left - gone, top = seen.bar_top + shift, bottom = top + seen.bar_height, right = left + seen.bar_width;
    const float         middle = left + seen.bar_width * (pc_menu_colors.ink == pc_menu_colors.text ? FADES_EARLY : FADES_LATE);
    const float         beats = 0.35f + 0.15f * sinf((float)(fmod(last - started, START_TIME) / START_TIME * 2 * M_PI));
    const float         part = (float)(fmod(last - started, SHEEN_TIME) / SHEEN_TIME) / SHEEN_GOES;
    const float         x = left + (seen.bar_width - SHEEN_WIDTH - SHEEN_SLANT) * part, bright = part < 1 ? SHEEN * sinf(part * (float)M_PI) : 0;

    start_part(PC_GLASS_FLAT);
    quad(corner(left, top, color), corner(middle, top, color), corner(left, bottom, color), corner(middle, bottom, color));
    quad(corner(middle, top, color), corner(right, top, with_alpha(color, 0)), corner(middle, bottom, color), corner(right, bottom, with_alpha(color, 0)));
    quad(corner(left, top, pale), corner(left + START_WIDTH, top, pale), corner(left, bottom, pale), corner(left + START_WIDTH, bottom, pale));
    quad(corner(left + START_WIDTH, top, with_alpha(pale, beats)), corner(left + START_WIDTH + START_GLOW, top, with_alpha(pale, 0)),
         corner(left + START_WIDTH, bottom, with_alpha(pale, beats)), corner(left + START_WIDTH + START_GLOW, bottom, with_alpha(pale, 0)));
    for (int half = 0; bright > 0 && half < 2; ++half)
    {
        const float     from = x + SHEEN_WIDTH / 2.0f * (float)half, to = from + SHEEN_WIDTH / 2.0f;
        const unsigned int a = with_alpha(0xFFFFFFu, half == 0 ? 0 : bright), b = with_alpha(0xFFFFFFu, half == 0 ? bright : 0);

        quad(corner(from + SHEEN_SLANT, top, a), corner(to + SHEEN_SLANT, top, b), corner(from, bottom, a), corner(to, bottom, b));
    }
}

/* Specks of light that rise over the picture, and a glow behind the title */
#define SPECKS          9
#define SPECK_TIME      9000.0
#define SPECK_UP        190
#define SPECK_LIGHT     0.60f
#define TITLE_LIGHT     0.30f

static void             make_spots(float shift)
{
    const unsigned int  color = between(pc_menu_colors.accent, 0xFFFFFFFFu, 0.75f);

    start_part(PC_GLASS_SOFT);
    if (is_dark(pc_menu_colors.panel))
        soft_spot(seen.title_x - gone, seen.title_y + shift, seen.title_width * 0.8f, seen.title_height, with_alpha(pc_menu_colors.accent, TITLE_LIGHT * opened));
    for (int i = 0; i < SPECKS; ++i)
    {
        const float     part = (float)fmod((last - started) / (SPECK_TIME * (1 + 0.13 * (i % 5))) + 0.37 * i, 1), size = 2 + (float)(i % 3);
        const float     y = down * (0.72f + 0.05f * (float)(i % 6)) - SPECK_UP * part;
        const float     from = side(y) + EDGE_WIDTH + EDGE_GLOW, x = from + (across - from) * ((float)((i * 5) % SPECKS) + 0.5f) / SPECKS + 6 * sinf(part * 7 + (float)i);

        soft_spot(x, y, size, size, with_alpha(color, SPECK_LIGHT * moving * sinf(part * (float)M_PI)));
    }
}

const pc_corner         *pc_glass_make(float places_across, float places_down, float dot, float shift, const pc_glass_part **made, int *count)
{
    used = parts_used = 0;
    across = places_across;
    down = places_down;
    gone = (1 - opened) * (fmaxf(seen.above, seen.below) + EDGE_GLOW);
    make_slab();
    make_edge(dot);
    make_spots(shift);
    make_bar(shift);
    *made = parts;
    *count = parts_used;
    return corners;
}
