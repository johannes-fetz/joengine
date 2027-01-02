/** @file pc_fine.c
 *  @brief The textures that the project gives for a PC (its folder pc_textures), finer than the ones of the game
 *
 *  After the program in its file, written by jo_pc.py: each one with the texture of the game that it stands for. The game knows nothing of it:
 *  a texture is found by its texels, or a part of it, since the engine cuts the ones of the polygons near the camera in tiles.
 */
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

#define DOT_BYTES       3
#define NUMBERS         4           // before each one: its sizes
typedef struct { int width, height, fine_width, fine_height; const unsigned char *texels, *fine; } one;      // texels: 15 bits, 2 bytes each
static one              *all = NULL;
static int              count = 0;

static int              number_at(const unsigned char *from) { return from[0] | from[1] << 8 | from[2] << 16 | from[3] << 24; }

static void             open_file(void)
{
    static bool         opened = false;
    const unsigned char *at;

    if (opened)
        return;
    opened = true;
    at = pc_fine_file.bytes > 0 ? pc_carried_read(&pc_fine_file) : NULL;
    if (at == NULL)
        return;
    count = number_at(at);
    all = calloc((size_t)count, sizeof(*all));
    if (all == NULL)
        count = 0;
    at += 4;
    for (int i = 0; i < count; ++i)
    {
        all[i] = (one){number_at(at), number_at(at + 4), number_at(at + 8), number_at(at + 12), NULL, NULL};
        all[i].texels = at + NUMBERS * 4;
        all[i].fine = all[i].texels + all[i].width * all[i].height * 2;
        at = all[i].fine + all[i].fine_width * all[i].fine_height * DOT_BYTES;
    }
}

static unsigned int     color_of(const one *o, int x, int y)
{
    const unsigned char * const t = o->texels + (y * o->width + x) * 2;

    return (unsigned int)(t[0] | t[1] << 8);
}

/* A game lights a place with other colors for the same picture (a table of colors): what each color has become, then how much more of red, of
   green and of blue that is. again: each texel of the part is there so many times (the smallest tiles of the engine) */
#define COLORS          32768
#define LEAST_COLORS    4           // fewer: it can be a part of anything
#define MOST_APART      14.0f       // of 255, the mean: these colors aren't a light on the others

static bool             is_part(const one *o, int x, int y, const unsigned int *texels, int stride, int width, int height, int again, float light[3])
{
    static unsigned int became[COLORS], round[COLORS], now = 0;
    float               both[3] = {0, 0, 0}, own[3] = {0, 0, 0}, apart = 0;
    int                 colors = 0;

    ++now;
    for (int i = 0; i < width * height; ++i)
    {
        const unsigned int seen = texels[i / width * stride + i % width], color = color_of(o, x + i % width / again, y + i / width);

        if (seen == 0 || (round[color] == now && became[color] != seen))
            return false;
        colors += round[color] != now;
        round[color] = now;
        became[color] = seen;
    }
    if (colors < LEAST_COLORS)
        return false;
    for (int turn = 0; turn < 2; ++turn)
        for (int i = 0; i < width * height; ++i)
        {
            const unsigned int seen = texels[i / width * stride + i % width], color = color_of(o, x + i % width / again, y + i / width);

            for (int k = 0; k < 3; ++k)
            {
                const float is = (float)(color >> 5 * k & 31) * 8, shown = (float)(seen >> (16 - 8 * k) & 255);

                if (turn == 0)
                    both[k] += is * shown, own[k] += is * is;
                else
                    apart += fabsf(is * light[k] - shown);
            }
            for (int k = 0; turn == 0 && k < 3; ++k)
                light[k] = own[k] > 0 ? both[k] / own[k] : 1;
        }
    return apart < MOST_APART * 3 * (float)(width * height);
}

/* (the VDP1 can start a texture at any of its lines, so the engine cuts some in bands) */
_Bool                   pc_fine_find(const unsigned int *texels, int stride, int width, int height, pc_fine_part *to)
{
    open_file();
    for (int n = 0; n < count; ++n)
        for (int again = 1; again <= 2; ++again)
        {
            const one * const o = &all[n];
            const int   own = width / again, step = height > 0 && o->height % height == 0 ? height : 1;

            for (int y = 0; own > 0 && y + height <= o->height; y += step)
                for (int x = 0; x + own <= o->width; x += own)
                    if (is_part(o, x, y, texels, stride, width, height, again, to->light))
                    {
                        const int wide = o->fine_width / o->width, high = o->fine_height / o->height;

                        to->number = n;
                        to->x = x * wide, to->y = y * high, to->width = own * wide, to->height = height * high;
                        return true;
                    }
        }
    return false;
}

void                    pc_fine_size(int number, int *width, int *height)
{
    *width = all[number].fine_width;
    *height = all[number].fine_height;
}

void                    pc_fine_write(int number, unsigned int *to, int stride)
{
    const one * const   o = &all[number];

    for (int i = 0; i < o->fine_width * o->fine_height; ++i)
    {
        const unsigned char * const d = o->fine + i * DOT_BYTES;

        to[i / o->fine_width * stride + i % o->fine_width] = 0xFF000000u | (unsigned int)d[0] << 16 | (unsigned int)d[1] << 8 | d[2];
    }
}
