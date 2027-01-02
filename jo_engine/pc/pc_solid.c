/** @file pc_solid.c
 *  @brief The polygons of jo's 3D drawn as a computer of today does: corners between the dots, textures that follow the
 *         perspective, and smooth (the settings precise_3d and smooth_textures)
 *
 *  The VDP1 knows nothing of the depth: its corners are whole dots, and its textures bend. But jo knows where each corner is
 *  exactly, and how far. It gives them here as it writes the command (__jo_pc_polygon()), and the number of what it gave travels
 *  in the last field of the command, that the VDP1 doesn't read. A polygon without a number, or with one that isn't its own any
 *  more, is drawn by pc_vdp1.c.
 *
 *  A quad is a surface in the space: cut in 4 parts, its corners and middles as they are in the space, then 2 triangles each.
 */
#include <stdbool.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

/*
** What jo gives
*/
#define VERTICES        (1 << 16)
#define POLYGONS        (1 << 16)
#define DEPTH_BITS      7           // of a vertex: its low bits say where it is out of the screen
#define MIDDLE          0.5f        // of a dot: a corner that jo has made from others has no more than that
static struct { int xy, zc; float x, y; unsigned int object, frame; int vertex; } precise[VERTICES];
static struct { int xy[4]; float x[4], y[4], z[4]; unsigned int objects[4]; int vertices[4]; bool whole, sprite, shiny; int window, middle[2]; pc_shine shine; } given[POLYGONS];   // window: of the 3D; middle: of its view, on the screen. whole: a corner is only known by its dot. sprite: z[0] alone
static unsigned int     last_given = 0;

/* (a vertex is found again by what it holds: jo copies them) */
static unsigned int     place_of(int xy, int zc)
{
    const unsigned int  mixed = ((unsigned int)xy * 0x9E3779B1u) ^ ((unsigned int)zc * 0x85EBCA77u);

    return (mixed ^ mixed >> 15) % VERTICES;
}

void                    __jo_pc_vertex(int xy, int zc, unsigned int x_part, unsigned int y_part)
{
    const unsigned int  i = place_of(xy, zc);

    precise[i].xy = xy;
    precise[i].zc = zc;
    precise[i].x = (float)x_part / 4294967296.0f;
    precise[i].y = (float)y_part / 4294967296.0f;
    precise[i].object = pc_between_object();
    precise[i].frame = pc_between_frame();
    precise[i].vertex = pc_between_vertex();
}

void                    __jo_pc_vertex_behind(void) { pc_between_vertex(); }

/* Where a vertex is. jo moves the corners of some polygons by a dot, for them to cover the edges of the ones beside them on the
   Saturn: they are put back in their place, which leaves no hole. false: only its dot is known (jo has made it from others) */
static bool             place_known(int xy, int zc, float *x, float *y, unsigned int *object, int *vertex)
{
    static const signed char moves[] = {0, -1, 1};

    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
        {
            const int   px = (xy >> 16) + moves[i], py = (short)xy + moves[j];
            const int   there = (int)((unsigned int)px << 16 | (unsigned short)py);
            const unsigned int at = place_of(there, zc);

            if (precise[at].xy == there && precise[at].zc == zc)
            {
                *x = (float)px + precise[at].x;
                *y = (float)py + precise[at].y;
                /* (left there by a frame before: another thing was at that place) */
                *object = precise[at].frame == pc_between_frame() ? precise[at].object : pc_between_object();
                *vertex = precise[at].frame == pc_between_frame() ? precise[at].vertex : -1;
                return true;
            }
        }
    *x = (float)(xy >> 16) + MIDDLE;
    *y = (float)(short)xy + MIDDLE;
    *object = pc_between_object();          // (made from the corners of the last one)
    *vertex = -1;
    return false;
}

extern int              __jo_vdp1_current_window;       // (of the engine: in the order of the Saturn)

static void             note_view(unsigned int number)
{
    given[number].window = (int)pc_get32(&__jo_vdp1_current_window);
    for (int k = 0; k < 2; ++k)
        given[number].middle[k] = __jo_pc_window_middle(k);
}

unsigned int            __jo_pc_polygon(const void *a, const void *b, const void *c, const void *d)
{
    const unsigned char * const vertices[4] = {a, b, c, d};
    const unsigned int  number = last_given % (POLYGONS - 1) + 1;

    given[number].whole = given[number].sprite = given[number].shiny = false;
    for (int k = 0; k < 4; ++k)
    {
        const int       xy = (int)pc_get32(vertices[k]), zc = (int)pc_get32(vertices[k] + 4), z = zc >> DEPTH_BITS;

        if (z <= 0)
            return 0;
        given[number].xy[k] = xy;
        given[number].whole |= !place_known(xy, zc, &given[number].x[k], &given[number].y[k], &given[number].objects[k], &given[number].vertices[k]);
        given[number].z[k] = (float)z;
    }
    note_view(number);
    pc_shine_corners(vertices, &given[number].shiny, &given[number].shine);
    last_given = number;
    return number;
}

unsigned int            __jo_pc_sprite(const void *points, int middle_x, int middle_y, int z)
{
    const unsigned char * const from = points;
    const unsigned int  number = last_given % (POLYGONS - 1) + 1;

    if (z >> DEPTH_BITS <= 0)
        return 0;
    given[number].whole = given[number].sprite = given[number].shiny = false;
    for (int k = 0; k < 4; ++k)
    {
        const int       x = (int)pc_get32(from + k * 8) + middle_x * 65536, y = (int)pc_get32(from + k * 8 + 4) + middle_y * 65536;

        given[number].xy[k] = (int)((unsigned int)(x >> 16) << 16 | ((unsigned int)y >> 16));
        given[number].x[k] = (float)x / 65536;
        given[number].y[k] = (float)y / 65536;
        given[number].z[k] = (float)(z >> DEPTH_BITS);
        given[number].objects[k] = PC_OF_CAMERA;
        given[number].vertices[k] = -1;
    }
    note_view(number);
    last_given = number;
    return number;
}

/*
** The textures, decoded: kept as long as the VRAM has the same bytes
*/
#define TEXTURES        PC_SOLID_TEXTURES
#define TRIES           8
#define SPREAD          2654435761u // (2^32 / the golden ratio): textures are often at multiples of 1024, their places must not be the same
#define SPREAD_SHIFT    16
#define TEXEL_DRAWN     (1u << 24)
#define TEXEL_RGB       (1u << 25)
#define PALETTE_BYTES   32
#define CODES           64
typedef struct
{
    unsigned int        address, bytes, palette, modes;     // of the command
    int                 width, height;
    unsigned int        seen;           // the frame when it was compared
    unsigned char       *raw, colors[PALETTE_BYTES];
    unsigned int        *texels;        // 0xRRGGBB, TEXEL_xxx
    unsigned short      *numbers;       // as in the frame buffer
    size_t              room;
    float               rim, brightest; // see pc_solid_rim(). rim less than 0: not looked for
    unsigned int        version, since; // since: the frame when it was decoded
    bool                of_rgb;         // all that is drawn of it
    unsigned short      codes[CODES];   // the numbers of color that it has, if it isn't
    int                 code_count;     // more than CODES: too many of them
    unsigned int        looked, shown;  // the frame when their colors were looked at, and a sum of them. 0: one of them isn't a color
    float               scattered;      // see pc_solid_scattered(). Less than 0: not looked for
} texture;
static texture          textures[TEXTURES];
static unsigned int     versions = 0;
static unsigned int     frame_number = 0;

static texture          *texture_of(const pc_vdp1_command *c)
{

    const unsigned int  mode = c->pmod >> 3 & 7, address = c->srca * 8u;
    const int           width = (c->size >> 8 & 63) * 8, height = c->size & 255;
    const unsigned int  bytes = (unsigned int)(width * height) * (mode < 2 ? 1 : mode < 5 ? 2 : 4) / 2;
    const unsigned int  palette = mode == 1 ? c->colr * 8u : 0x80000000u | c->colr, modes = c->pmod & 0xF8;
    const unsigned int  key = (((address * 31 + palette) * 31 + c->size * 7 + modes) * SPREAD) >> SPREAD_SHIFT;
    const unsigned char *vram = PC_VDP1_VRAM;
    texture             *t = NULL, *oldest = NULL;

    if (width == 0 || height == 0 || address + bytes > PC_VDP1_VRAM_SIZE || (mode == 1 && palette + PALETTE_BYTES > PC_VDP1_VRAM_SIZE))
        return NULL;
    for (unsigned int i = 0; i < TRIES && t == NULL; ++i)
    {
        texture * const one = &textures[(key + i) % TEXTURES];

        if (one->raw != NULL && one->address == address && one->palette == palette && one->modes == modes && one->width == width && one->height == height)
            t = one;
        else if (oldest == NULL || one->seen < oldest->seen)
            oldest = one;
    }
    if (t != NULL && t->seen == frame_number)
        return t;
    if (t != NULL && memcmp(t->raw, vram + address, bytes) == 0 && (mode != 1 || memcmp(t->colors, vram + palette, PALETTE_BYTES) == 0))
    {
        t->seen = frame_number;
        return t;
    }
    t = t != NULL ? t : oldest;
    if (t->seen == frame_number && t->raw != NULL && frame_number != 0)
        return NULL;                    // (all of these are for this frame too)
    if (t->room < (size_t)(width * height))
    {
        free(t->raw);
        free(t->texels);
        free(t->numbers);
        t->room = (size_t)(width * height);
        t->raw = malloc(t->room * 2);
        t->texels = malloc(t->room * sizeof(*t->texels));
        t->numbers = malloc(t->room * sizeof(*t->numbers));
        if (t->raw == NULL || t->texels == NULL || t->numbers == NULL)
            exit(1);
    }
    t->address = address;
    t->bytes = bytes;
    t->palette = palette;
    t->modes = modes;
    t->width = width;
    t->height = height;
    t->seen = frame_number;
    t->rim = -1;
    t->scattered = -1;
    t->version = ++versions;
    t->since = frame_number;
    t->of_rgb = true;
    t->code_count = 0;
    t->looked = frame_number - 1;
    t->shown = 0;
    memcpy(t->raw, vram + address, bytes);
    if (mode == 1)
        memcpy(t->colors, vram + palette, PALETTE_BYTES);
    for (int i = 0; i < width * height; ++i)
    {
        unsigned short  color = 0;

        t->texels[i] = pc_vdp1_texel(c, i % width, i / width, &color) ? TEXEL_DRAWN : 0;
        t->numbers[i] = color;
        if (color & 0x8000)
            t->texels[i] |= TEXEL_RGB | pc_vdp1_shown(color);
        if ((t->texels[i] & (TEXEL_DRAWN | TEXEL_RGB)) == TEXEL_DRAWN)
        {
            int         k = 0;

            while (k < t->code_count && k < CODES && t->codes[k] != color)
                ++k;
            if (k == t->code_count && k < CODES)
                t->codes[k] = color;
            t->code_count += k == t->code_count && k <= CODES;
            t->of_rgb = false;
        }
    }
    return t;
}

/*
** The polygons of a frame, ready to be drawn
*/
#define PARTS           2           // of a side
#define POINTS          ((PARTS + 1) * (PARTS + 1))
#define SMALL           16          // the places are in these parts of a dot
typedef struct { int x, y; float w, u, v, shade[3]; } point;    // w: 1 / depth; the others multiplied by it
struct pc_solid
{
    point               points[POINTS];
    const texture       *t;
    unsigned int        plain;          // as a texel
    unsigned short      number, pmod;
    bool                shaded, smooth, half, veil;
    float               least_w;        // of the points
    int                 priority;
};
static pc_solid         *solids = NULL;
static int              count = 0, room = 0, samples = 1;    // (samples: see triangle())

void                    pc_solid_start(int scale)
{
    pc_vdp2_scale(&samples);
    if (samples > scale || scale % samples != 0)
        samples = 1;
    count = 0;
    ++frame_number;
}

static float            between(const float v[4], float s, float t)
{
    return (v[0] * (1 - t) + v[1] * t) * (1 - s) + (v[3] * (1 - t) + v[2] * t) * s;
}

/* The sides of two polygons don't always have the same points: one can be cut in parts, not the one beside it. A little wider, they
   leave no hole between them (the VDP1's are a whole dot wider) */
#define WIDER           0.3f        // of a dot, on each side
#define WIDER_WHOLE     0.8f        // when only the dots of the corners are known

static void             widen(point points[POINTS], int scale, bool whole)
{
    const int           by = (int)((whole ? WIDER_WHOLE : WIDER) * (float)(scale * SMALL));
    int                 x = 0, y = 0;

    for (int i = 0; i < POINTS; ++i)
        x += points[i].x, y += points[i].y;
    x /= POINTS;
    y /= POINTS;
    for (int i = 0; i < POINTS; ++i)
        if (i != POINTS / 2)            // (the middle)
        {
            points[i].x += points[i].x > x ? by : points[i].x < x ? -by : 0;
            points[i].y += points[i].y > y ? by : points[i].y < y ? -by : 0;
        }
}

unsigned int            __jo_pc_sprite_far(int z)
{
    const unsigned int  number = last_given % (POLYGONS - 1) + 1;

    if (z >> DEPTH_BITS <= 0)
        return 0;
    given[number].sprite = true;
    given[number].z[0] = (float)(z >> DEPTH_BITS);
    last_given = number;
    return number;
}

_Bool                   pc_solid_shine(const pc_vdp1_command *c, pc_shine *to)
{
    if (c->reserved == 0 || !given[c->reserved].shiny)
        return false;
    *to = given[c->reserved].shine;
    return true;
}

float                   pc_solid_sprite_far(const pc_vdp1_command *c)
{
    return c->reserved != 0 && given[c->reserved].sprite ? given[c->reserved].z[0] : 0;
}

_Bool                   pc_solid_corners(const pc_vdp1_command *c, float x[4], float y[4], float z[4], float *wider)
{
    const unsigned int  number = c->reserved;

    if (number == 0 || given[number].sprite)
        return false;
    for (int k = 0; k < 4; ++k)
    {
        if (given[number].xy[k] != (int)((unsigned int)c->p[k][0] << 16 | (unsigned short)c->p[k][1]))
            return false;
        x[k] = given[number].x[k];
        y[k] = given[number].y[k];
        z[k] = given[number].z[k];
    }
    *wider = given[number].whole ? WIDER_WHOLE : WIDER;
    return true;
}

void                    pc_solid_objects(const pc_vdp1_command *c, unsigned int of[4], int vertices[4])
{
    memcpy(of, given[c->reserved].objects, sizeof(given[0].objects));
    memcpy(vertices, given[c->reserved].vertices, sizeof(given[0].vertices));
}

int                     pc_solid_window(const pc_vdp1_command *c, float middle[2])
{
    middle[0] = (float)given[c->reserved].middle[0], middle[1] = (float)given[c->reserved].middle[1];
    return given[c->reserved].window & (PC_VIEWS - 1);
}

#define LEAST_SUN       24          // texels across
#define SUN_WAYS        8
#define SUN_WHITE       0.85f
#define HALF_WAY        0.50f       // to its side: how bright, at most
#define AT_ITS_SIDE     0.15f

static float            brightness(const texture *t, float x, float y, float *least)
{
    const int           at = (int)((y + 1) / 2 * (float)(t->height - 1) + 0.5f) * t->width + (int)((x + 1) / 2 * (float)(t->width - 1) + 0.5f);
    unsigned int        shown = t->texels[at] & 0xFFFFFF;
    int                 priority, most, low;

    *least = 0;
    if (!(t->texels[at] & TEXEL_DRAWN) || (!(t->texels[at] & TEXEL_RGB) && !pc_vdp2_sprite_color(t->numbers[at], &shown, &priority)))
        return 0;
    most = low = (int)(shown & 255);
    for (int k = 8; k < 24; k += 8)
    {
        const int       v = (int)(shown >> k & 255);

        most = v > most ? v : most;
        low = v < low ? v : low;
    }
    *least = (float)low / 255;
    return (float)most / 255;
}

_Bool                   pc_solid_is_sun(const pc_vdp1_command *c)
{
    static const float  ways[SUN_WAYS][2] = {{1, 0}, {0.7f, 0.7f}, {0, 1}, {-0.7f, 0.7f}, {-1, 0}, {-0.7f, -0.7f}, {0, -1}, {0.7f, -0.7f}};
    const int           width = (c->size >> 8 & 63) * 8, height = c->size & 255;
    const texture       *t;
    float               least;

    if (width < LEAST_SUN || abs(width - height) * 4 > width || (t = texture_of(c)) == NULL)
        return false;
    brightness(t, 0, 0, &least);
    if (least < SUN_WHITE)
        return false;
    for (int k = 0; k < SUN_WAYS; ++k)
    {
        const float     half = brightness(t, ways[k][0] / 2, ways[k][1] / 2, &least), side = brightness(t, ways[k][0] * 0.95f, ways[k][1] * 0.95f, &least);

        if (half > HALF_WAY || side > AT_ITS_SIDE || side > half || half <= 0)
            return false;
    }
    return true;
}

#define LOOKED          8           // texels, both ways
static float            brightest(unsigned int texel)
{
    const unsigned int  r = texel >> 16 & 255, g = texel >> 8 & 255, b = texel & 255;

    return (float)(r > g ? (r > b ? r : b) : g > b ? g : b) / 255;
}

/* A halo of the Saturn is bright in its middle, darker and darker, then cut: how bright it is where it is cut. 0: it isn't one */
#define RIM_MOST        0.6f        // of its brightest texel

float                   pc_solid_rim(const pc_vdp1_command *c, float *most)
{
    texture * const     t = texture_of(c);
    float               sum = 0, highest = 0;
    int                 cut = 0;

    *most = 1;
    if (t == NULL)
        return 0;
    if (t->rim >= 0)
        *most = t->brightest;
    if (t->rim >= 0)
        return t->rim;
    for (int at = 0; at < t->width * t->height; ++at)
    {
        const int       x = at % t->width, y = at / t->width;
        const float     bright = brightest(t->texels[at]);

        if ((t->texels[at] & (TEXEL_DRAWN | TEXEL_RGB)) != (TEXEL_DRAWN | TEXEL_RGB))
            continue;
        highest = bright > highest ? bright : highest;
        if ((x > 0 && !(t->texels[at - 1] & TEXEL_DRAWN)) || (x < t->width - 1 && !(t->texels[at + 1] & TEXEL_DRAWN)) ||
            (y > 0 && !(t->texels[at - t->width] & TEXEL_DRAWN)) || (y < t->height - 1 && !(t->texels[at + t->width] & TEXEL_DRAWN)))
        {
            sum += bright;
            ++cut;
        }
    }
    t->brightest = *most = highest;
    t->rim = cut > 0 && sum / (float)cut < highest * RIM_MOST ? sum / (float)cut : 0;
    return t->rim;
}

_Bool                   pc_solid_mean(const pc_vdp1_command *c, float color[3], float *part, float *even)
{
    const texture * const t = texture_of(c);
    float               all = 0, sum = 0, highest = 0;
    int                 drawn = 0;

    color[0] = color[1] = color[2] = 0;
    if (t == NULL)
        return false;
    for (int i = 0; i < LOOKED * LOOKED; ++i)
    {
        const int       at = (i / LOOKED * 2 + 1) * t->height / (2 * LOOKED) * t->width + (i % LOOKED * 2 + 1) * t->width / (2 * LOOKED);
        unsigned int    shown = t->texels[at] & 0xFFFFFF;
        int             priority;

        if (!(t->texels[at] & TEXEL_DRAWN) || (!(t->texels[at] & TEXEL_RGB) && !pc_vdp2_sprite_color(t->numbers[at], &shown, &priority)))
            continue;
        {
            const unsigned int r = shown >> 16 & 255, g = shown >> 8 & 255, b = shown & 255;
            const float most = brightest(shown), weight = most * most * most;

            color[0] += (float)r / 255 * weight;
            color[1] += (float)g / 255 * weight;
            color[2] += (float)b / 255 * weight;
            all += weight;
            sum += most;
            highest = most > highest ? most : highest;
            ++drawn;
        }
    }
    for (int k = 0; k < 3; ++k)
        color[k] /= all > 0 ? all : 1;
    *part = sum / (LOOKED * LOOKED);
    *even = drawn > 0 && highest > 0 ? sum / (float)drawn / highest : 0;
    return all > 0;
}

/* The wires: in the color of the texture, as bright as it can be. A game without any color of RGB keeps a number of its own */
#define BLACK           0.02f
#define CLIPPED         0x600       // of the draw mode: the rectangle of the user
#define MOST_PART       31          // of a color of 15 bits

_Bool                   pc_solid_wire(const pc_vdp1_command *c, pc_vdp1_command *to)
{
    const int           type = c->ctrl & 15;
    float               x[4], y[4], z[4], wider, color[3] = {1, 1, 1}, part, even, most;
    unsigned int        shown = 0;
    int                 priority;

    if (pc_solid_sprite_far(c) <= 0 && ((type != 2 && type != 4) || !pc_solid_corners(c, x, y, z, &wider)))
        return false;
    *to = *c;
    to->pmod = c->pmod & (CLIPPED | PC_EYES);
    if (type == 4)
    {
        if (c->colr & 0x8000)
            shown = pc_vdp1_shown(c->colr);
        else
            pc_vdp2_sprite_color(c->colr, &shown, &priority);
        for (int k = 0; k < 3; ++k)
            color[k] = (float)(shown >> (16 - 8 * k) & 255) / 255;
    }
    else if (!pc_solid_mean(c, color, &part, &even))
        color[0] = color[1] = color[2] = 1;
    most = fmaxf(color[0], fmaxf(color[1], color[2]));
    to->colr = 0x8000;
    for (int k = 0; k < 3; ++k)
        to->colr |= (unsigned short)((unsigned int)((most > BLACK ? color[k] / most : 1) * MOST_PART + 0.5f) << 5 * k);
    return true;
}

#define STEADY          2           // frames

/* The VDP2 gives their colors to the numbers: it can change them at any time (a fade, a water). That makes another picture then */
static void             look_at_codes(texture *t)
{
    unsigned int        sum = 1, color = 0;
    int                 priority;

    if (t->looked == frame_number)
        return;
    t->looked = frame_number;
    if (t->code_count > CODES)
        sum = 0;
    for (int k = 0; k < t->code_count && sum != 0; ++k)
        sum = pc_vdp2_sprite_color(t->codes[k], &color, &priority) ? (sum * 31 + (color & 0xFFFFFF)) | 1 : 0;
    if (sum == t->shown)
        return;
    t->shown = sum;
    t->since = frame_number;
    t->version = ++versions;
}

_Bool                   pc_solid_colors(const pc_vdp1_command *c, pc_solid_picture *to)
{
    texture * const     t = texture_of(c);

    if (t == NULL)
        return false;
    if (!t->of_rgb)
        look_at_codes(t);
    if (frame_number - t->since < STEADY || (!t->of_rgb && t->shown == 0))
        return false;
    *to = (pc_solid_picture){(int)(t - textures), t->version, t->width, t->height, t->of_rgb};
    return true;
}

void                    pc_solid_write(const pc_solid_picture *from, unsigned int *to, int stride)
{
    const texture * const t = &textures[from->number];

    for (int j = 0; j < t->height; ++j)
        for (int i = 0; i < t->width; ++i)
        {
            const unsigned int texel = t->texels[j * t->width + i];
            unsigned int color = texel;
            int         priority;

            if (!(texel & TEXEL_RGB) && (texel & TEXEL_DRAWN))
                pc_vdp2_sprite_color(t->numbers[j * t->width + i], &color, &priority);
            to[j * stride + i] = (texel & TEXEL_DRAWN) ? 0xFF000000u | (color & 0xFFFFFF) : 0;
        }
}

/* A cloud of the Saturn has fewer and fewer dots toward its sides: how many there are alone, a dot drawn or a hole, for one drawn */
#define ALONE           3           // of its 4 neighbors aren't as it is

float                   pc_solid_scattered(const pc_vdp1_command *c)
{
    texture * const     t = texture_of(c);
    int                 alone = 0, drawn = 0;

    if (t == NULL || t->scattered >= 0)
        return t == NULL ? 0 : t->scattered;
    for (int at = 0; at < t->width * t->height; ++at)
    {
        const int       x = at % t->width, y = at / t->width;
        const unsigned int here = t->texels[at] & TEXEL_DRAWN;
        const int       others = (x > 0 && (t->texels[at - 1] & TEXEL_DRAWN) != here) + (x < t->width - 1 && (t->texels[at + 1] & TEXEL_DRAWN) != here) +
                                 (y > 0 && (t->texels[at - t->width] & TEXEL_DRAWN) != here) + (y < t->height - 1 && (t->texels[at + t->width] & TEXEL_DRAWN) != here);

        drawn += here != 0;
        alone += others >= ALONE;
    }
    t->scattered = drawn > 0 ? (float)alone / (float)drawn : 0;
    return t->scattered;
}

/* A command with a number: what it is, or -1. x, y: the origin of the coordinates */
int                     pc_solid_make(const pc_vdp1_command *c, int origin_x, int origin_y, int scale)
{
    const unsigned int  number = c->reserved, mode = c->pmod & 3, type = c->ctrl & 15;
    float               shades[3][4];
    pc_solid            *s;

    if (number == 0 || given[number].sprite || (type != 2 && type != 4) || mode == 1 || mode == 2 || (c->pmod & 0x8000) || (c->pmod & 0x600) == 0x600)
        return -1;
    if ((c->pmod & 0x100) && (!pc_set.smooth_mesh || mode != 0))
        return -1;
    for (int k = 0; k < 4; ++k)
        if (given[number].xy[k] != (int)((unsigned int)c->p[k][0] << 16 | (unsigned short)c->p[k][1]))
            return -1;
    if (count == room)
    {
        room = room == 0 ? 1024 : room * 2;
        solids = realloc(solids, (size_t)room * sizeof(*solids));
        if (solids == NULL)
            exit(1);
    }
    s = &solids[count];
    memset(s, 0, sizeof(*s));
    s->pmod = c->pmod;
    s->number = c->colr;
    s->half = mode == 3;
    s->veil = c->pmod & 0x100;
    s->plain = TEXEL_DRAWN | ((c->colr & 0x8000) ? TEXEL_RGB | pc_vdp1_shown(c->colr) : 0);
    s->smooth = pc_set.smooth_textures;
    if (type == 2 && (s->t = texture_of(c)) == NULL)
        return -1;
    s->shaded = c->pmod & 4;
    for (int k = 0; s->shaded && k < 4; ++k)
    {
        const unsigned int g = pc_get16(PC_VDP1_VRAM + ((c->grda * 8u + (unsigned int)k * 2) & (PC_VDP1_VRAM_SIZE - 1)));

        for (int i = 0; i < 3; ++i)
            shades[i][k] = (float)((int)(g >> (5 * i) & 31) - 16) * 8;
    }
    for (int i = 0; i < POINTS; ++i)
    {
        const float     down = (float)(i / (PARTS + 1)) / PARTS, across = (float)(i % (PARTS + 1)) / PARTS;
        point * const   p = &s->points[i];
        float           x[4], y[4], z = between(given[number].z, down, across);

        for (int k = 0; k < 4; ++k)
        {
            x[k] = (given[number].x[k] + (float)origin_x) * given[number].z[k];
            y[k] = (given[number].y[k] + (float)origin_y) * given[number].z[k];
        }
        p->x = (int)(between(x, down, across) / z * (float)(scale * SMALL) + (float)(1 << 20)) - (1 << 20);
        p->y = (int)(between(y, down, across) / z * (float)(scale * SMALL) + (float)(1 << 20)) - (1 << 20);
        if (abs(p->x) > 1 << 20 || abs(p->y) > 1 << 20)
            return -1;
        p->w = 1.0f / z;
        s->least_w = i == 0 || p->w < s->least_w ? p->w : s->least_w;
        if (s->t != NULL)
        {
            p->u = ((c->ctrl & 0x10) ? 1 - across : across) * (float)s->t->width * p->w;
            p->v = ((c->ctrl & 0x20) ? 1 - down : down) * (float)s->t->height * p->w;
        }
        for (int k = 0; s->shaded && k < 3; ++k)
            p->shade[k] = between(shades[k], down, across) * p->w;
    }
    if (!s->half && !s->veil)       // (over the one beside it, a half transparent one would draw a line)
        widen(s->points, scale, given[number].whole);
    return count++;
}

/* Four texels as one, each as much as it is near. A texel that isn't drawn has no color: the others share its part */
static inline unsigned int smooth_texel(const texture *t, float u, float v, unsigned short *number)
{
    const int           at_u = (int)(u * 256) - 128, at_v = (int)(v * 256) - 128;
    const int           u0 = at_u >> 8, v0 = at_v >> 8, part_u = at_u & 255, part_v = at_v & 255;
    const int           left = u0 < 0 ? 0 : u0, right = u0 + 1 >= t->width ? t->width - 1 : u0 + 1;
    const int           top = (v0 < 0 ? 0 : v0) * t->width, bottom = (v0 + 1 >= t->height ? t->height - 1 : v0 + 1) * t->width;
    const int           at[4] = {top + left, top + right, bottom + left, bottom + right};
    const unsigned int  parts[4] = {(unsigned int)((256 - part_u) * (256 - part_v)), (unsigned int)(part_u * (256 - part_v)),
                                    (unsigned int)((256 - part_u) * part_v), (unsigned int)(part_u * part_v)};
    const unsigned int  nearest = t->texels[at[(part_v >= 128) * 2 + (part_u >= 128)]];
    unsigned int        red = 0, green = 0, blue = 0, sum = 0;

    *number = t->numbers[at[(part_v >= 128) * 2 + (part_u >= 128)]];
    for (int i = 0; i < 4; ++i)
    {
        const unsigned int one = t->texels[at[i]], part = parts[i] >> 4;

        if (!(one & TEXEL_DRAWN))
            continue;
        if (!(one & TEXEL_RGB))
            return nearest;
        red += (one >> 16 & 255) * part;
        green += (one >> 8 & 255) * part;
        blue += (one & 255) * part;
        sum += part;
    }
    if (sum < 2048)
        return 0;
    if (sum == 4096 || sum == 0)
        return TEXEL_DRAWN | TEXEL_RGB | red >> 12 << 16 | green >> 12 << 8 | blue >> 12;
    return TEXEL_DRAWN | TEXEL_RGB | red / sum << 16 | green / sum << 8 | blue / sum;
}

static inline unsigned int light(unsigned int color, float r, float g, float b)
{
    const int           red = (int)(color >> 16 & 255) + (int)r, green = (int)(color >> 8 & 255) + (int)g, blue = (int)(color & 255) + (int)b;

    return (unsigned int)(red < 0 ? 0 : red > 255 ? 255 : red) << 16 | (unsigned int)(green < 0 ? 0 : green > 255 ? 255 : green) << 8 |
           (unsigned int)(blue < 0 ? 0 : blue > 255 ? 255 : blue);
}

static inline unsigned short to_number(unsigned int c)
{
    return (unsigned short)(0x8000 | (c >> 3 & 31) << 10 | (c >> 11 & 31) << 5 | (c >> 19 & 31));
}

static inline void      write_dot(const pc_solid *s, pc_vdp1_pixel *to, unsigned int color, unsigned short number, float depth)
{
    const unsigned int  exact = color & 0xFFFFFF;

    if (s->veil)
    {
        unsigned int    shown = exact;
        int             priority = 0;

        if (pc_vdp2_sprite_color((color & TEXEL_RGB) ? to_number(exact) : number, &shown, &priority))
        {
            to->veil = 0x80000000u | (shown >> 1 & 0x7F7F7F);
            to->veil_priority = (unsigned char)priority;
        }
        return;
    }
    if (s->pmod & PC_EYES)
    {
        pc_vdp1_eye(to, s->half && to->pixel != 0 ? (exact >> 1 & 0x7F7F7F) + (to->exact >> 1 & 0x7F7F7F) : exact, pc_seen_by(s->pmod));
        to->veil = 0;
        return;
    }
    if (s->half && (to->pixel & 0x8000) && (color & TEXEL_RGB))
    {
        to->exact = (exact >> 1 & 0x7F7F7F) + (to->exact >> 1 & 0x7F7F7F);
        to->pixel = to_number(to->exact);
        to->shines = 1;
        to->depth = to->depth > 0 ? to->depth : depth;
        return;
    }
    to->pixel = (color & TEXEL_RGB) ? to_number(exact) : number;
    to->exact = (color & TEXEL_RGB) ? exact : 0;
    to->depth = depth;
    to->shines = s->half;
    if (!s->half)
        to->veil = 0;
}

/* The colors of a line of squares */
typedef struct { unsigned int color; float depth; unsigned short number; } ready;

static void             fill_colors(const pc_solid *s, ready *to, int n, float now[6], const float by_x[6], int samples)
{
    for (int i = 0; i < n; ++i, ++to)
    {
        const float     z = 1.0f / (now[0] > s->least_w ? now[0] : s->least_w);     // (the middle can be out of the triangle)
        unsigned int    color = s->plain;

        to->number = s->number;
        if (s->t != NULL)
        {
            const float u = now[1] * z, v = now[2] * z;
            const float in_u = u < 0 ? 0 : u > (float)s->t->width ? (float)s->t->width : u, in_v = v < 0 ? 0 : v > (float)s->t->height ? (float)s->t->height : v;

            if (s->smooth)
                color = smooth_texel(s->t, in_u, in_v, &to->number);
            else
            {
                const int at = ((int)in_v >= s->t->height ? s->t->height - 1 : (int)in_v) * s->t->width +
                               ((int)in_u >= s->t->width ? s->t->width - 1 : (int)in_u);

                color = s->t->texels[at];
                to->number = s->t->numbers[at];
            }
        }
        if (s->shaded && (color & TEXEL_RGB))
            color = (color & 0xFF000000u) | light(color, now[3] * z, now[4] * z, now[5] * z);
        to->color = color;
        to->depth = z;
        for (int k = 0; k < 6; ++k)
            now[k] += by_x[k] * (float)samples;
    }
}

static int              floor_div(long long a, long long b)     // b > 0
{
    return (int)(a >= 0 ? a / b : -((-a + b - 1) / b));
}

static void             triangle(const pc_solid *s, const point *a, const point *b, const point *c, pc_vdp1_pixel *dots, int stride, pc_rectangle in)
{
    long long           area = (long long)(b->x - a->x) * (c->y - a->y) - (long long)(b->y - a->y) * (c->x - a->x);
    const point         *q[3];
    int                 top, bottom;
    float               by_x[6], by_y[6], start[6], part;

    if (area == 0)
        return;
    if (area < 0)
    {
        const point     *other = b;

        b = c;
        c = other;
        area = -area;
    }
    q[0] = a, q[1] = b, q[2] = c;
    top = bottom = a->y;
    for (int k = 1; k < 3; ++k)
    {
        top = q[k]->y < top ? q[k]->y : top;
        bottom = q[k]->y > bottom ? q[k]->y : bottom;
    }
    top = (top + SMALL / 2 - 1) >> 4;
    bottom = (bottom - SMALL / 2) >> 4;
    top = top < in.top ? in.top : top;
    bottom = bottom > in.bottom ? in.bottom : bottom;
    if (top > bottom)
        return;
    /* What changes over the triangle: 1 / depth, the texture and the light, as planes */
    part = 1.0f / (float)area;
#define PLANE(I, OF) do { \
        const float at_a = a->OF, ab = b->OF - at_a, ac = c->OF - at_a; \
        by_x[I] = (ab * (float)(c->y - a->y) - ac * (float)(b->y - a->y)) * part * SMALL; \
        by_y[I] = (ac * (float)(b->x - a->x) - ab * (float)(c->x - a->x)) * part * SMALL; \
        start[I] = at_a + ((float)(SMALL / 2 - a->x) * by_x[I] + (float)(SMALL / 2 - a->y) * by_y[I]) / SMALL; } while (0)
    PLANE(0, w);
    PLANE(1, u);
    PLANE(2, v);
    PLANE(3, shade[0]);
    PLANE(4, shade[1]);
    PLANE(5, shade[2]);
    /* A square of samples x samples dots is one of the picture: it has one color, the one of its middle. Its edges only are finer */
    for (int block = top / samples; block <= bottom / samples; ++block)
    {
        const int       y0 = block * samples < top ? top : block * samples;
        const int       y1 = block * samples + samples - 1 > bottom ? bottom : block * samples + samples - 1;
        int             firsts[PC_MOST_SCALE], lasts[PC_MOST_SCALE], least = in.right + 1, most = in.left - 1;
        ready           colors[PC_MOST_WIDTH * PC_MOST_SCALE];

        for (int y = y0; y <= y1; ++y)
        {
            int         first = in.left, last = in.right;

            /* Inside of the 3 sides: a dot whose middle is just on a side is of one triangle only, the one under it or on its right */
            for (int k = 0; k < 3; ++k)
            {
                const point * const from = q[k], * const end = q[(k + 1) % 3];
                const long long dx = end->x - from->x, dy = end->y - from->y;
                const long long mine = dy < 0 || (dy == 0 && dx > 0) ? 0 : 1;
                /* dx * (Y - from.y) - dy * (X - from.x) >= mine, with X = 16 x + 8 */
                const long long left = dx * (y * SMALL + SMALL / 2 - from->y) - dy * (SMALL / 2 - from->x) - mine;

                if (dy == 0 && left < 0)
                    last = first - 1;
                else if (dy < 0)
                {
                    const int x = -floor_div(left, -dy * SMALL);

                    first = x > first ? x : first;
                }
                else if (dy > 0)
                {
                    const int x = floor_div(left, dy * SMALL);

                    last = x < last ? x : last;
                }
            }
            firsts[y - y0] = first;
            lasts[y - y0] = last;
            if (first <= last)
            {
                least = first < least ? first : least;
                most = last > most ? last : most;
            }
        }
        if (least > most)
            continue;
        least /= samples;
        most /= samples;
        {
            const float at_x = (float)(least * samples) + (float)(samples - 1) * 0.5f;
            const float at_y = (float)(block * samples) + (float)(samples - 1) * 0.5f;
            float       now[6];

            for (int k = 0; k < 6; ++k)
                now[k] = start[k] + by_x[k] * at_x + by_y[k] * at_y;
            fill_colors(s, colors, most - least + 1, now, by_x, samples);
        }
        for (int y = y0; y <= y1; ++y)
        {
            pc_vdp1_pixel *to = dots + y * stride + firsts[y - y0];

            for (int x = firsts[y - y0]; x <= lasts[y - y0]; ++x, ++to)
            {
                const ready * const c = &colors[x / samples - least];

                if (c->color & TEXEL_DRAWN)
                    write_dot(s, to, c->color, c->number, c->depth);
            }
        }
    }
}

void                    pc_solid_draw(int solid, pc_vdp1_pixel *dots, int stride, pc_rectangle in)
{
    const pc_solid * const s = &solids[solid];
    int                 top = s->points[0].y, bottom = top;

    for (int i = 1; i < POINTS; ++i)
    {
        top = s->points[i].y < top ? s->points[i].y : top;
        bottom = s->points[i].y > bottom ? s->points[i].y : bottom;
    }
    if (bottom >> 4 < in.top || top >> 4 > in.bottom)
        return;
    for (int i = 0; i < PARTS * PARTS; ++i)
    {
        const point * const p = &s->points[i / PARTS * (PARTS + 1) + i % PARTS];

        triangle(s, p, p + 1, p + PARTS + 2, dots, stride, in);
        triangle(s, p, p + PARTS + 2, p + PARTS + 1, dots, stride, in);
    }
}
