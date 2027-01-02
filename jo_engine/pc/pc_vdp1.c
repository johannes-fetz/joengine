/** @file pc_vdp1.c
 *  @brief The VDP1 in software: reads the command table jo wrote in its VRAM and draws it.
 *
 *  Drawn the way the chip does: a quad A B C D is a fan of lines, each from a point of the edge A-D to the point
 *  opposite on the edge B-C, one texture row per line. That's why its textures bend as they do, and it's kept: the
 *  game is made for that look. A second pixel is drawn at each diagonal step of a line (the chip's own anti-aliasing),
 *  so neighbouring lines leave no hole.
 *
 *  In the modes of 640 and 704 dots its pixels are bytes, numbers of color only: no gouraud, no half transparency.
 *
 *  Not done: the time the chip takes.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

#define VRAM            PC_VDP1_VRAM
#define VRAM_MASK       0x7FFFFu
#define TABLES_MASK     0x1FFFFFu   // (the command tables are after it: JO_VDP1_TABLE_A_OFFSET, jo/pc.h)

typedef pc_vdp1_command command;
typedef pc_rectangle    rectangle;

static command          command_at(unsigned int at)
{
    union { command c; unsigned short n[sizeof(command) / 2]; } read;

    for (unsigned int i = 0; i < sizeof(command) / 2; ++i)
        read.n[i] = pc_get16(VRAM + at + i * 2);
    return read.c;
}

typedef struct
{
    const command       *c;
    int                 width, height;  // of the texture; 0: none
    unsigned int        texture;
    int                 gouraud[4][3];  // red, green, blue of A, B, C, D
    int                 shaded;
    int                 fast;           // 1: the dots are written as they are, 2: half with what is there, 0: another way (plot())
    rectangle           inside;         // the clippings and the band
    unsigned short      plain;          // its color without a texture
} drawing;

/* A row of the texture, ready: a row is drawn several times in a row */
typedef struct { unsigned int exact; unsigned short color; unsigned char drawn; } dot;
static _Thread_local dot texture_row[64 * 8];

_Bool                   pc_vdp1_trace = 0;     // the commands written on the console (--trace V)
static pc_vdp1_frame    *frame;
static int              frame_lines;        // with the scale, as all the places in the frame buffer
static int              scale = 1;
static unsigned char    odd[1024 * PC_MOST_SCALE];  // whether a column or a line is an odd one of the Saturn (the mesh)
/* (each thread goes through the whole table, and draws its band of the lines only) */
static _Thread_local rectangle system_clip, user_clip, band;
static _Thread_local int origin_x, origin_y;
static _Thread_local struct { int polygons, textured, lines, clipped; } count;
static struct { int commands, unknown; } read_count;

static int              max(int a, int b) { return a > b ? a : b; }
static int              absolute(int a) { return a < 0 ? -a : a; }

static unsigned short   vram16(unsigned int at)
{
    return pc_get16(VRAM + (at & VRAM_MASK & ~1u));
}

/* A texel's color. Returns 0 when it isn't drawn */
static int              texel(const drawing *d, int u, int v, unsigned short *color)
{
    const unsigned int  pmod = d->c->pmod, i = (unsigned int)(v * d->width + u);
    const int           transparent = !(pmod & 0x40);   // SPD
    const int           end_codes = !(pmod & 0x80);     // ECD
    unsigned int        t;

    switch ((pmod >> 3) & 7)
    {
    case 0: // 16 colors, a bank
    case 1: // 16 colors, a table
        t = VRAM[(d->texture + (i >> 1)) & VRAM_MASK];
        t = (i & 1) ? t & 15 : t >> 4;
        if ((transparent && t == 0) || (end_codes && t == 15))
            return 0;
        *color = ((pmod >> 3) & 7) == 0 ? (unsigned short)((d->c->colr & 0xFFF0) | t) : vram16(d->c->colr * 8u + t * 2);
        return 1;
    case 2: // 64, 128 and 256 colors, a bank
    case 3:
    case 4:
        t = VRAM[(d->texture + i) & VRAM_MASK];
        if ((transparent && t == 0) || (end_codes && t == 255))
            return 0;
        t &= ((pmod >> 3) & 7) == 2 ? 63 : ((pmod >> 3) & 7) == 3 ? 127 : 255;
        *color = (unsigned short)((d->c->colr & (((pmod >> 3) & 7) == 2 ? 0xFFC0 : ((pmod >> 3) & 7) == 3 ? 0xFF80 : 0xFF00)) | t);
        return 1;
    default: // RGB
        t = vram16(d->texture + i * 2);
        if ((transparent && !(t & 0xC000)) || (end_codes && t == 0x7FFF))
            return 0;
        *color = (unsigned short)t;
        return 1;
    }
}

_Bool                   pc_vdp1_texel(const command *c, int u, int v, unsigned short *color)
{
    const drawing       d = {.c = c, .width = (c->size >> 8 & 63) * 8, .texture = c->srca * 8u};

    return texel(&d, u, v, color);
}

/* A color of 15 bits as the VDP2 shows it: 0xRRGGBB, the 5 bits of each at the top of 8 */
#define PART(COLOR, K)  ((int)((COLOR) >> (5 * (K)) & 31) << 3)
#define PLACE(K)        (16 - 8 * (K))
#define MOST_LIGHT      (31 << 3)

static unsigned int     shown(const unsigned short color)
{
    return (unsigned int)(PART(color, 0) << PLACE(0) | PART(color, 1) << PLACE(1) | PART(color, 2) << PLACE(2));
}

/* With the gouraud, 16.16 with 16 for no change: what the chip cuts to 5 bits is kept */
static unsigned int     shaded(const unsigned short color, const int shade[3])
{
    unsigned int        lit = 0;

    for (int k = 0; k < 3; ++k)
    {
        const int       v = PART(color, k) + ((shade[k] - (16 << 16)) >> 13);

        lit |= (unsigned int)(v < 0 ? 0 : v > MOST_LIGHT ? MOST_LIGHT : v) << PLACE(k);
    }
    return lit;
}

unsigned int            pc_vdp1_shown(unsigned short color) { return shown(color); }

static unsigned int     half(const unsigned int color)
{
    return color >> 1 & 0x7F7F7F;
}

/* A mesh pixel as a real half transparency. It takes the place of the one before, as on the chip: the dots of all the meshes
   are at the same places. Added, the edges that two polygons share would show */
#define VEIL_HALF       0x80000000u

static void             veil(pc_vdp1_pixel *to, const unsigned int color, const int priority)
{
    to->veil = VEIL_HALF | half(color);
    to->veil_priority = (unsigned char)priority;
}

/* The gouraud as the chip does it, on a number of color too: it adds to its bits all the same, and the light by pixel is made
   of that */
static unsigned short   lit_number(const unsigned short color, const int shade[3])
{
    unsigned short      lit = color & 0x8000;

    for (int k = 0; k < 3; ++k)
    {
        const int       v = ((color >> (5 * k)) & 31) + (shade[k] >> 16) - 16;

        lit |= (unsigned short)((v < 0 ? 0 : v > 31 ? 31 : v) << (5 * k));
    }
    return lit;
}

/* A dot for one eye: its colors only, the others stay those of the other eye */
void                    pc_vdp1_eye(pc_vdp1_pixel *to, unsigned int color, int seen)
{
    const unsigned int  bits = pc_seen_bits((unsigned int)seen), had = to->pixel != 0 ? to->exact : 0;
    const int           before = to->shines >> PC_SEEN_SHIFT;

    to->exact = (had & ~bits) | (color & bits);
    to->shines = (unsigned char)(to->pixel != 0 && before == 0 ? 0 : (before | seen) << PC_SEEN_SHIFT);
    to->pixel = 0x8000;
    to->depth = 0;
}

/* A pixel in the frame buffer, if nothing cuts it out: the clippings, then the mesh (one pixel in two). PMOD, the draw mode
   of the command, says how: the gouraud adds the shade's distance from 16 to each part of the color, then the pixel is
   written as it is, darkened, or mixed half and half with what's there */
static void             plot(const drawing *d, int x, int y, unsigned short color, const int shade[3])
{
    const unsigned int  pmod = d->c->pmod;
    pc_vdp1_pixel       *to;

    if (x < d->inside.left || y < d->inside.top || x > d->inside.right || y > d->inside.bottom)
        return;
    if (pmod & 0x400)   // the user's rectangle: inside it, or outside
    {
        const int inside = x >= user_clip.left && x <= user_clip.right && y >= user_clip.top && y <= user_clip.bottom;

        if (inside == ((pmod & 0x200) != 0))
            return;
    }
    const _Bool         layers = !frame->bytes && !frame->dense;
    unsigned int        exact = 0;
    int                 priority = 0;
    _Bool               smooth = pc_set.smooth_mesh && (pmod & 0x8100) == 0x100 && (pmod & 3) == 0 && layers;

    if (layers && (color & 0x8000))
        exact = d->shaded ? shaded(color, shade) : shown(color);
    if (smooth)
        smooth = pc_vdp2_sprite_color(d->shaded ? lit_number(color, shade) : color, &exact, &priority);

    if ((pmod & 0x100) && !smooth && (odd[x] ^ odd[y]))  // mesh
        return;
    to = &frame->dots[y * frame->stride + x];
    if (frame->bytes)
    {
        to->pixel = color & 255;
        return;
    }
    if (pmod & 0x8000)  // only the top bit of what's there: a mark for the VDP2 (a shadow, a window)
    {
        to->pixel |= 0x8000;
        if (layers)
            to->exact = shown(to->pixel);
        return;
    }
    if (d->shaded)
        color = lit_number(color, shade);
    if (smooth)
    {
        veil(to, exact, priority);
        return;
    }
    if (layers && (pmod & 3) == 0)
        to->veil = 0;
    switch (pmod & 3)
    {
    case 1: // shadow: what's there, half as bright
        if (to->pixel & 0x8000)
            to->pixel = (unsigned short)(((to->pixel >> 1) & 0x3DEF) | 0x8000);
        if (layers)
            to->exact = half(to->exact);
        return;
    case 2: // half luminance
        if (color & 0x8000)
            color = (unsigned short)(((color >> 1) & 0x3DEF) | 0x8000);
        exact = half(exact);
        break;
    case 3: // half transparent, over what's drawn already
        if ((to->pixel & 0x8000) && (color & 0x8000))
        {
            if (layers)
                exact = half(exact) + half(to->exact);
            color = (unsigned short)((((color & 0x7BDE) >> 1) + ((to->pixel & 0x7BDE) >> 1)) | 0x8000);
        }
        break;
    }
    if (layers && (pmod & PC_EYES))
    {
        pc_vdp1_eye(to, exact, pc_seen_by(pmod));
        return;
    }
    to->pixel = color;
    if (!layers)
        return;
    to->exact = exact;
    to->depth = 0;
    to->shines = (pmod & 3) == 3;
}

/* The corner that a diagonal step needs has the color of the dot before it */
static inline void      put_fast(const drawing *d, const int x, const int y, const unsigned short color, const unsigned int exact)
{
    pc_vdp1_pixel       *to;

    if (x < d->inside.left || y < d->inside.top || x > d->inside.right || y > d->inside.bottom)
        return;
    to = &frame->dots[y * frame->stride + x];
    if (d->fast == 2 && (to->pixel & 0x8000) && (color & 0x8000))
    {
        to->exact = half(exact) + half(to->exact);
        to->shines = 1;
        to->pixel = (unsigned short)((((color & 0x7BDE) >> 1) + ((to->pixel & 0x7BDE) >> 1)) | 0x8000);
        return;
    }
    to->pixel = color;
    to->exact = exact;
    to->depth = 0;
    to->shines = 0;
    if (d->fast == 1)
        to->veil = 0;
}

/* The dots `first` to `last` of n + 1 only can be in these limits */
static void             cut(int from, int way, int least, int most, int *first, int *last)
{
    const int           a = way > 0 ? least - from : from - most, b = way > 0 ? most - from : from - least;

    *first = max(*first, a);
    *last = b < *last ? b : *last;
}

/* A line of a quad (or of a polyline). textured: its row is ready */
static void             line(const drawing *d, int x0, int y0, int x1, int y1, bool textured, const int from[3], const int to[3])
{
    const int           dx = absolute(x1 - x0), dy = absolute(y1 - y0), n = max(dx, dy), less = dx > dy ? dy : dx;
    const int           sx = x1 < x0 ? -1 : 1, sy = y1 < y0 ? -1 : 1, flip = (d->c->ctrl >> 4) & 1;
    const bool          flat = dx > dy;
    const int           parts = 2 * (n + 1);
    int                 first = 0, last = n, shade[3], step[3], x, y, error, moved, u, rest;
    const int           u_step = 2 * d->width / parts, u_rest = 2 * d->width % parts;

    /* What's out of the screen is not gone through (a dot more each side: the corners) */
    if (flat || dx == dy)
        cut(x0, sx, d->inside.left - 1, d->inside.right + 1, &first, &last);
    if (!flat)
        cut(y0, sy, d->inside.top - 1, d->inside.bottom + 1, &first, &last);
    if (first > last || max(x0, x1) < d->inside.left || max(y0, y1) < d->inside.top || (x0 < x1 ? x0 : x1) > d->inside.right ||
        (y0 < y1 ? y0 : y1) > d->inside.bottom)
        return;
    /* Where the line is at its dot `first`: so many steps of the other side */
    moved = n > 0 ? (int)((2ll * less * first + n) / (2 * n)) : 0;
    error = (int)(2ll * less * (first + 1) - n - 2ll * n * moved);
    x = x0 + sx * (flat || dx == dy ? first : moved);
    y = y0 + sy * (flat ? moved : first);
    for (int k = 0; k < 3; ++k)
    {
        step[k] = n > 0 ? (to[k] - from[k]) / n : 0;
        shade[k] = from[k] + step[k] * first;
    }
    u = (int)((2ll * first + 1) * d->width / parts);
    rest = (int)((2ll * first + 1) * d->width % parts);
    for (int i = first; i <= last; ++i)
    {
        const dot       *t = textured ? &texture_row[flip ? d->width - 1 - u : u] : NULL;
        const bool      drawn = !textured || t->drawn;
        unsigned short  color = textured ? t->color : d->plain;
        const bool      corner = i < n && (dx == dy || error >= 0);

        if (drawn && d->fast)
        {
            unsigned int exact = textured ? t->exact : shown(d->plain);

            if (d->shaded)
            {
                exact = (color & 0x8000) ? shaded(color, shade) : 0;
                color = lit_number(color, shade);
            }
            else if (!(color & 0x8000))
                exact = 0;
            put_fast(d, x, y, color, exact);
            if (corner)
                put_fast(d, sx == sy ? x + sx : x, sx == sy ? y : y + sy, color, exact);
        }
        else if (drawn)
        {
            plot(d, x, y, color, shade);
            /* A diagonal step: its corner too. On the same side for a flat line and a steep one: between two lines of a
               polygon, one a little under 45 degrees and the next a little over, a hole is left otherwise */
            if (corner)
                plot(d, sx == sy ? x + sx : x, sx == sy ? y : y + sy, color, shade);
        }
        if (corner || flat)
            x += sx;
        if (corner || !flat)
            y += sy;
        if (dx != dy)
            error += 2 * less - (error >= 0 ? 2 * n : 0);
        for (int k = 0; k < 3; ++k)
            shade[k] += step[k];
        u += u_step;
        rest += u_rest;
        if (rest >= parts)
        {
            rest -= parts;
            ++u;
        }
    }
}

static void             read_row(const drawing *d, int v)
{
    for (int u = 0; u < d->width; ++u)
    {
        dot * const     t = &texture_row[u];

        t->drawn = (unsigned char)texel(d, u, v, &t->color);
        t->exact = t->drawn && (t->color & 0x8000) ? shown(t->color) : 0;
    }
}

static int              between(int a, int b, int i, int n)
{
    /* a to b in n steps, rounded to the nearest */
    const long long t = (long long)(b - a) * i * 2;

    return n == 0 ? a : a + (int)((t + (t < 0 ? -n : n)) / (2 * n));
}

/* A quad as the chip makes it: lines from the edge A-D to the edge B-C, one row of the texture each. Where the quad is taller
   than its texture a row is drawn many times, where it's smaller some are skipped */
static void             quad(const drawing *d, int q[4][2])
{
    int         n = 0, left = q[0][0], right = left, top = q[0][1], bottom = top, ready = -1;
    const int   flip = (d->c->ctrl >> 5) & 1;

    for (int k = 0; k < 4; ++k)
    {
        left = q[k][0] < left ? q[k][0] : left;
        right = max(right, q[k][0]);
        top = q[k][1] < top ? q[k][1] : top;
        bottom = max(bottom, q[k][1]);
    }
    if (right < 0 || bottom < 0 || left > system_clip.right || top > system_clip.bottom)
    {
        ++count.clipped;
        return;
    }
    /* As many lines as the longest step along the two edges the lines go between */
    n = max(max(absolute(q[3][0] - q[0][0]), absolute(q[3][1] - q[0][1])), max(absolute(q[2][0] - q[1][0]), absolute(q[2][1] - q[1][1])));
    count.lines += n + 1;
    if (bottom < d->inside.top || top > d->inside.bottom)
        return;
    for (int i = 0; i <= n; ++i)
    {
        const int   x0 = between(q[0][0], q[3][0], i, n), y0 = between(q[0][1], q[3][1], i, n);
        const int   x1 = between(q[1][0], q[2][0], i, n), y1 = between(q[1][1], q[2][1], i, n);
        int from[3] = {0}, to[3] = {0}, v = -1;

        if ((y0 < d->inside.top && y1 < d->inside.top) || (y0 > d->inside.bottom && y1 > d->inside.bottom))
            continue;
        for (int k = 0; d->shaded && k < 3; ++k)
        {
            from[k] = between(d->gouraud[0][k] << 16, d->gouraud[3][k] << 16, i, n);
            to[k] = between(d->gouraud[1][k] << 16, d->gouraud[2][k] << 16, i, n);
        }
        if (d->width > 0)
        {
            v = (int)(((long long)i * 2 + 1) * d->height / (2 * (n + 1)));
            v = flip ? d->height - 1 - v : v;
            if (v != ready)
                read_row(d, v);
            ready = v;
        }
        line(d, x0, y0, x1, y1, v >= 0, from, to);
    }
}

/* The corners in the frame buffer with its scale. A polygon of the Saturn has its last dots too: the corners on the right and
   at the bottom are at the end of their dot, the others at its start. So two polygons, or two sprites side by side, still touch */
static int              scaled(int v, int middle)
{
    return v * scale + (2 * v > middle ? scale - 1 : 2 * v < middle ? 0 : (scale - 1) / 2);
}

static int              between_corners(const int a[2], const int b[2]) { return absolute(b[0] - a[0]) + absolute(b[1] - a[1]); }

_Bool                   pc_vdp1_is_thin(const int q[4][2], pc_vdp1_thin *to)
{
    const int           across = between_corners(q[0], q[1]) + between_corners(q[3], q[2]), down = between_corners(q[0], q[3]) + between_corners(q[1], q[2]);
    int                 a = 0, b = 0, least[2], most[2];

    for (int i = 0; i < 4; ++i)
        for (int k = i + 1; k < 4; ++k)
            if (between_corners(q[i], q[k]) > between_corners(q[a], q[b]))
                a = i, b = k;
    for (int k = 0; k < 4; ++k)
        if ((q[b][0] - q[a][0]) * (q[k][1] - q[a][1]) != (q[b][1] - q[a][1]) * (q[k][0] - q[a][0]))
            return false;
    for (int i = 0; i < 2; ++i)
    {
        least[i] = q[a][i] < q[b][i] ? q[a][i] : q[b][i];
        most[i] = max(q[a][i], q[b][i]);
    }
    *to = (pc_vdp1_thin){most[0] - least[0] >= most[1] - least[1], {false}, a == b};
    for (int k = 0; k < 4; ++k)
        to->other_side[k] = across >= down ? k >= 2 : k == 1 || k == 2;
    return true;
}

static void             scale_corners(int q[4][2])
{
    pc_vdp1_thin        thin;
    const bool          is_thin = scale > 1 && pc_vdp1_is_thin((const int (*)[2])q, &thin);

    for (int i = 0; scale > 1 && i < 2; ++i)
    {
        int         least = q[0][i], most = least;

        for (int k = 1; k < 4; ++k)
        {
            least = q[k][i] < least ? q[k][i] : least;
            most = max(most, q[k][i]);
        }
        for (int k = 0; k < 4; ++k)
            if (is_thin && i == (thin.along_x ? 1 : 0))
                q[k][i] = q[k][i] * scale + (thin.other_side[k] ? scale - 1 : 0);
            else if (is_thin && thin.is_dot)
                q[k][i] = q[k][i] * scale + (k == 1 || k == 2 ? scale - 1 : 0);
            else
                q[k][i] = scaled(q[k][i], least + most);
    }
}

/* A line, as thick as a dot of the Saturn */
static void             thick_line(const drawing *d, const int a[2], const int b[2], const int from[3], const int to[3])
{
    const int   flat = absolute(b[0] - a[0]) >= absolute(b[1] - a[1]), is_dot = between_corners(a, b) == 0;
    const int   x0 = is_dot ? a[0] * scale : scaled(a[0], a[0] + b[0]), x1 = is_dot ? x0 + scale - 1 : scaled(b[0], a[0] + b[0]), y0 = scaled(a[1], a[1] + b[1]), y1 = scaled(b[1], a[1] + b[1]);

    ++count.lines;
    for (int k = 0; k < scale; ++k)
        if (flat)
            line(d, x0, a[1] * scale + k, x1, b[1] * scale + k, false, from, to);
        else
            line(d, a[0] * scale + k, y0, b[0] * scale + k, y1, false, from, to);
}

/* Where a command can draw: the clippings and the band */
static rectangle        drawn_in(unsigned int pmod)
{
    rectangle           in = band;

    in.right = system_clip.right < band.right ? system_clip.right : band.right;
    in.bottom = system_clip.bottom < band.bottom ? system_clip.bottom : band.bottom;
    if ((pmod & 0x600) == 0x400)        // inside the user's rectangle
        in = (rectangle){max(in.left, user_clip.left), max(in.top, user_clip.top), user_clip.right < in.right ? user_clip.right : in.right,
                         user_clip.bottom < in.bottom ? user_clip.bottom : in.bottom};
    return in;
}

/* The 4 corners of a command on the screen, A B C D: a sprite's are found from its size, or from its zoom point */
static void             corners_of(const command *c, int type, int q[4][2])
{
    const int           width = (c->size >> 8 & 63) * 8, height = c->size & 255;

    for (int k = 0; k < 4; ++k)
    {
        q[k][0] = c->p[k][0] + origin_x;
        q[k][1] = c->p[k][1] + origin_y;
    }
    if (type == 0)      // a normal sprite: A, and its texture's size
    {
        q[1][0] = q[2][0] = q[0][0] + width - 1;
        q[1][1] = q[0][1];
        q[2][1] = q[3][1] = q[0][1] + height - 1;
        q[3][0] = q[0][0];
    }
    else if (type == 1) // a scaled one: A and C, or a zoom point and its size on the screen
    {
        const int zoom = (c->ctrl >> 8) & 15;

        if (zoom != 0)
        {
            const int w = c->p[1][0], h = c->p[1][1];
            const int x = q[0][0] - ((zoom & 3) == 2 ? w / 2 : (zoom & 3) == 3 ? w : 0);
            const int y = q[0][1] - ((zoom >> 2) == 2 ? h / 2 : (zoom >> 2) == 3 ? h : 0);

            q[0][0] = x;
            q[0][1] = y;
            q[2][0] = x + w;
            q[2][1] = y + h;
        }
        q[1][0] = q[2][0];
        q[1][1] = q[0][1];
        q[3][0] = q[0][0];
        q[3][1] = q[2][1];
    }
}

/* A command that draws */
static void             draw_command(const command *c, int type)
{
    drawing     d = {.c = c};
    int         q[4][2];

    corners_of(c, type, q);
    d.shaded = (c->pmod & 4) != 0;
    d.plain = c->colr;
    d.inside = drawn_in(c->pmod);
    d.fast = frame->bytes || frame->dense || (c->pmod & (0x8100 | PC_EYES)) || (c->pmod & 0x600) == 0x600 ? 0 : (c->pmod & 3) == 0 ? 1 : (c->pmod & 3) == 3 ? 2 : 0;
    if (d.shaded)
        for (int k = 0; k < 4; ++k)
        {
            const unsigned short g = vram16(c->grda * 8u + (unsigned int)k * 2);

            d.gouraud[k][0] = g & 31;
            d.gouraud[k][1] = (g >> 5) & 31;
            d.gouraud[k][2] = (g >> 10) & 31;
        }
    if (type < 4)
    {
        d.width = ((c->size >> 8) & 63) * 8;
        d.height = c->size & 255;
        d.texture = c->srca * 8u;
        if (d.width == 0 || d.height == 0)
            return;
        ++count.textured;
    }
    else
        ++count.polygons;
    if (type >= 5)      // a polyline (its 4 edges) or a line
    {
        for (int k = 0; k < (type == 6 ? 1 : 4); ++k)
        {
            int from[3], to[3];

            for (int i = 0; i < 3; ++i)
            {
                from[i] = d.gouraud[k][i] << 16;
                to[i] = d.gouraud[(k + 1) & 3][i] << 16;
            }
            thick_line(&d, q[k], q[(k + 1) & 3], from, to);
        }
        return;
    }
    scale_corners(q);
    quad(&d, q);
}

/* The setting, where it can be: the pixels of 16 bits of the usual modes */
static int              wanted_scale(const pc_vdp1_frame *f)
{
    int                 samples;
    const int           dots = pc_vdp2_scale(&samples);

    return f->bytes || f->dense || f->turned || f->on_card || pc_mode.fine || pc_mode.interlace ? 1 : dots * samples;
}

/* (beside the last dot of a line: so the lines aren't a power of 2 apart, which are the ones that the cache can't keep together) */
#define BESIDE          40

static void             make_room(pc_vdp1_frame *f, int wanted)
{
    const int           stride = (f->bytes ? 1024 : 512) * wanted + BESIDE;
    const size_t        count = (size_t)stride * (size_t)((f->dense ? 512 : 256) * wanted);

    f->scale = wanted;      // (two of them can have the same room)
    if (f->dots != NULL && f->stride == stride && f->count == count)
        return;
    free(f->dots);
    f->dots = calloc(count, sizeof(*f->dots));
    if (f->dots == NULL)
        exit(1);
    f->count = count;
    f->stride = stride;
}

void                    pc_vdp1_empty(pc_vdp1_frame *f)
{
    if (f->dots == NULL)
        make_room(f, 1);
}

static rectangle        clip(int left, int top, int right, int bottom)
{
    return (rectangle){left * scale, top * scale, right * scale + scale - 1, bottom * scale + scale - 1};
}

/* What there is to draw, in the order of the table, with the clippings and the place of 0, 0 that each command has */
typedef struct { command c; rectangle system_clip, user_clip; int origin_x, origin_y, solid; } step;
static step             *steps = NULL;
static int              step_count = 0, step_room = 0;

#define BYTE            0xFF
#define NOT_IN_BYTES    0x8007      // of PMOD: the mark, the gouraud, the mixes

/* A command in a frame buffer of bytes, for the card: the low byte of its number is all that it leaves there */
static command          in_bytes(command c)
{
    c.pmod &= (unsigned short)~NOT_IN_BYTES;
    if ((c.ctrl & 15) >= 4 || (c.pmod >> 3 & 7) != 1)   // (1: the place of a table, see the numbers that are read there)
        c.colr &= BYTE;
    return c;
}

static void             add_step(const command *c)
{
    if (step_count == step_room)
    {
        step_room = step_room == 0 ? 1024 : step_room * 2;
        steps = realloc(steps, (size_t)step_room * sizeof(*steps));
        if (steps == NULL)
            exit(1);
    }
    steps[step_count++] = (step){frame->on_card && frame->bytes ? in_bytes(*c) : *c, system_clip, user_clip, origin_x, origin_y,
                                 pc_set.precise_3d && !frame->bytes && !frame->dense && !frame->turned && !frame->on_card ? pc_solid_make(c, origin_x, origin_y, scale) : -1};
}

#define POLYLINE        5           // a type of command

/* (a halo, a smoke, a mark for a shadow: nothing to see in it) */
static _Bool            is_see_through(const command *c) { return (c->ctrl & 15) < 4 && pc_solid_sprite_far(c) > 0 && (c->pmod & 0x8103); }

static void             add_wires(const command *c)
{
    command             wires;

    if (!pc_solid_wire(c, &wires))
        add_step(c);
    else if (!is_see_through(c))
    {
        if (frame->bytes)
            wires.colr = BYTE;
        if (!frame->on_card)
            wires.ctrl = POLYLINE;
        add_step(&wires);
    }
}

/* The command table read from its start, from jump to jump, until the end mark. The commands that draw nothing set the clippings
   and the place of 0, 0 for the next ones */
static void             read_table(void)
{
    unsigned int        at = 0, back = 0;

    step_count = 0;
    system_clip = clip(0, 0, pc_mode.width - 1, frame_lines / scale - 1);
    user_clip = system_clip;
    origin_x = origin_y = 0;
    memset(&read_count, 0, sizeof(read_count));
    /* (a limit: a table whose jumps go round would never end) */
    for (int n = 0; n < 16384; ++n)
    {
        const command       read = command_at(at & TABLES_MASK), *c = &read;
        const unsigned int  next = at + 32;

        if (c->ctrl & 0x8000)
            break;
        if (!(c->ctrl & 0x4000))    // (0x4000: the command itself is skipped, its jump isn't)
        {
            const int type = c->ctrl & 15;

            ++read_count.commands;
            if (pc_vdp1_trace)
                fprintf(stderr, "%05X %04X link %04X pmod %04X colr %04X srca %04X size %04X  %d,%d %d,%d %d,%d %d,%d  grda %04X\n", at, c->ctrl,
                        c->link, c->pmod, c->colr, c->srca, c->size, c->p[0][0], c->p[0][1], c->p[1][0], c->p[1][1], c->p[2][0], c->p[2][1],
                        c->p[3][0], c->p[3][1], c->grda);
            if (type <= 7 && pc_set.wireframe)
                add_wires(c);
            else if (type <= 7)
                add_step(c);
            else if (type == 8 || type == 11)
                user_clip = clip(c->p[0][0], c->p[0][1], c->p[2][0], c->p[2][1]);
            else if (type == 9)
                system_clip = clip(0, 0, c->p[2][0], c->p[2][1]);
            else if (type == 10)
            {
                origin_x = c->p[0][0];
                origin_y = c->p[0][1];
            }
            else
                ++read_count.unknown;
        }
        switch ((c->ctrl >> 12) & 3)
        {
        case 0: at = next; break;
        case 1: at = (unsigned int)c->link << JO_VDP1_LINK_SHIFT; break;
        case 2: back = next; at = (unsigned int)c->link << JO_VDP1_LINK_SHIFT; break;
        case 3: at = back; break;
        }
    }
}

/* All of it, in a band of the lines */
static void             draw_steps(int top, int bottom)
{
    band = (rectangle){0, top, frame->stride - BESIDE - 1, bottom};
    memset(&count, 0, sizeof(count));
    for (int i = 0; i < step_count; ++i)
    {
        const step * const  s = &steps[i];
        const int           type = s->c.ctrl & 15;

        system_clip = s->system_clip;
        user_clip = s->user_clip;
        origin_x = s->origin_x;
        origin_y = s->origin_y;
        if (s->solid >= 0)
            pc_solid_draw(s->solid, frame->dots, frame->stride, drawn_in(s->c.pmod));
        else
            draw_command(&s->c, type == 3 ? 2 : type == 7 ? 5 : type);
    }
}

#define LINE_DOTS       512         // of the frame buffer, what is beside the screen too

/* The same for the graphics card */
static void             give_to_card(int number)
{
    band = (rectangle){0, 0, pc_mode.width - 1, pc_mode.height - 1};
    pc_card_begin(frame->bytes);
    for (int i = 0; i < step_count; ++i)
    {
        const step * const  s = &steps[i];
        const int           type = s->c.ctrl & 15;
        const _Bool         layer = pc_layer.screen >= 0 && (s->c.pmod & 0x600) == 0x400 && s->user_clip.left >= pc_layer.left;
        int                 q[4][2];

        if (!layer && pc_mode.side > 0 && (s->c.pmod & 0x600) == 0x400 && s->user_clip.left >= pc_mode.width - 2 * pc_mode.side)
            continue;       // (a picture that the game makes beside the screen, to have it as a texture)
        system_clip = s->system_clip;
        user_clip = s->user_clip;
        origin_x = s->origin_x;
        origin_y = s->origin_y;
        corners_of(&s->c, type == 3 ? 2 : type == 7 ? 5 : type, q);
        if (layer)
            band.right = LINE_DOTS - 1;
        pc_card_add(&s->c, (const int (*)[2])q, drawn_in(s->c.pmod), user_clip, origin_x, origin_y, layer);
        band.right = pc_mode.width - 1;
    }
    frame->has_3d = pc_card_has_3d;
    pc_card_end(number);
}

/* What's on the screen is emptied; what's beside it stays, as on the chip, unless the mode has changed */
static void             empty_lines(int top, int bottom)
{
    const int           wide = frame->bytes ? 1024 : 512, width = (pc_mode.width < wide ? pc_mode.width : wide) * scale;

    for (int y = top; y <= bottom; ++y)
        memset(frame->dots + y * frame->stride, 0, (size_t)width * sizeof(*frame->dots));
}

/* (all the commands are gone through for each part) */
static void             draw_bands(int part, int parts, const void *unused)
{
    const int           top = frame_lines * part / parts, bottom = frame_lines * (part + 1) / parts - 1;

    (void)unused;
    empty_lines(top, bottom);
    draw_steps(top, bottom);
}

/* The numbers of color that the commands can leave in the frame: those of the texels, or of the polygons */
#define NUMBERS         0x10000
#define MOST_BITS       8           // of a texel that is a number

static void             add_numbers(unsigned char *found, const command *c)
{
    static const unsigned char bits_of[] = {4, 4, 6, 7, MOST_BITS};
    const unsigned int  mode = c->pmod >> 3 & 7, type = c->ctrl & 15;
    const bool          clear = !(c->pmod & 0x40), ends = !(c->pmod & 0x80);

    if (type >= 4)
        found[c->colr] = 1;
    else if (mode < sizeof(bits_of))
    {
        const unsigned int bits = bits_of[mode], last = mode == 0 ? 15 : mode == 1 ? 15 : 255;

        for (unsigned int v = clear; v < 1u << bits; ++v)
            if (!ends || v != last)
                found[mode == 1 ? vram16(c->colr * 8u + v * 2) & (frame->bytes ? BYTE : ~0u) : (c->colr >> bits << bits) | v] = 1;
    }
    else if (frame->bytes)
        memset(found, 1, BYTE + 1);
    else
        found[0x8000] = 1;
}

static void             find_numbers(pc_vdp1_frame *f)
{
    static unsigned char all[2][NUMBERS];
    unsigned char * const found = all[f->number];
    unsigned int        had = ~0u;
    bool                marks = false, shades = false;

    memset(found, 0, sizeof(all[0]));
    for (int i = 0; i < step_count; ++i)
    {
        const command * const c = &steps[i].c;
        const unsigned int now = (unsigned int)(c->pmod >> 3 & 31) << 16 | c->colr | ((c->ctrl & 15) >= 4) << 21;

        marks |= (c->pmod & 0x8000) != 0;
        shades |= (c->pmod & 4) && ((c->ctrl & 15) >= 4 ? !(c->colr & 0x8000) : (c->pmod >> 3 & 7) < 5);
        if (now != had)
            add_numbers(found, c);
        had = now;
    }
    if (shades)         // (a shade changes a number into any other)
        memset(found, 1, sizeof(all[0]));
    for (unsigned int n = 0; marks && n < NUMBERS / 2; ++n)
        found[n | 0x8000] |= found[n];
    f->numbers = found;
}

void                    pc_vdp1_draw(pc_vdp1_frame *to, _Bool whole)
{
    const _Bool         bytes = pc_get16(PC_AT(0x25D00000)) & 1, dense = (pc_get16(PC_AT(0x25D00002)) >> 3) & 1, card = pc_card_there();
    double              started = pc_milliseconds();

    frame = to;
    to->drawn = true;
    ++to->serial;
    to->turned = !bytes && (pc_get16(PC_AT(0x25D00000)) & 2);
    to->bytes = bytes;
    to->dense = dense;
    to->on_card = bytes == pc_mode.fine && dense == pc_mode.interlace && !to->turned && card;
    to->width = pc_mode.width;
    to->height = pc_mode.height;
    make_room(to, wanted_scale(to));
    if (scale != to->scale || odd[1] == 0)
    {
        scale = to->scale;
        for (int i = 0; i < 1024 * PC_MOST_SCALE; ++i)
            odd[i] = i / scale & 1;
    }
    frame_lines = (dense ? 512 : 256) * scale;
    if (pc_set.smooth_mesh)
        pc_vdp2_colors();
    pc_solid_start(scale);
    read_table();
    if (to->on_card)            // (first: it draws while the processor does)
    {
        find_numbers(to);
        give_to_card(to->number);
    }
    pc_part_done(PC_PART_COMMANDS, started);
    to->whole = whole || !to->on_card;
    if (!to->whole)
        return;
    started = pc_milliseconds();
    pc_parallel(draw_bands, NULL);
    pc_effects(to);
    pc_part_done(PC_PART_SPRITES, started);
}

const char              *pc_vdp1_report(void)
{
    static char text[160];

    snprintf(text, sizeof(text), "%d commands, %d plain polygons, %d textured, %d lines, %d off the screen, %d unknown", read_count.commands,
             count.polygons, count.textured, count.lines, count.clipped, read_count.unknown);
    return text;
}
