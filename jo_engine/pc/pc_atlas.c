/** @file pc_atlas.c
 *  @brief The textures of the polygons side by side in a big picture, for the graphics card: it reads a texel, or 4 mixed, at once.
 *
 *  From the VRAM of the Saturn, a texel is a few bytes put together, then a color of a table: several readings each time, and dozens of texels
 *  for a dot. Here they are decoded once (pc_solid.c), as long as the game leaves them as they are. Not all of them: what changes at each
 *  image (a video, a palette of the VDP2 that fades) would be sent each time. The card reads those in the VRAM.
 */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

#define SHELVES         256
#define FINES           256
#define FOR_FINES       (PC_ATLAS_SIDE * 3 / 4)     // of the height: what the game has can always come
#define STEP            8           // of the heights of the shelves: pictures of nearly the same height are on the same one
typedef struct { unsigned int version; short x, y, width, height; pc_atlas_place fine; } place;     // version 0: nowhere
typedef struct { short y, height, left; } shelf;                // left: the first column that is free
static place            places[PC_SOLID_TEXTURES];
static shelf            shelves[SHELVES];
static int              shelf_count = 0, used_height = 0;
static bool             full = false;
static pc_atlas_place   fines[FINES];           // of pc_fine.c: width 0: not there yet, less: no room for it
static pc_atlas_part    to_send[PC_SOLID_TEXTURES + FINES];
static int              send_count = 0;
static unsigned int     *pixels = NULL;         // not in the program: on Windows its variables have to fit under the memories of the Saturn

/* When there is no room left, all start again at the next frame: what it uses comes back, the rest was old. true: it is so now */
_Bool                   pc_atlas_start(void)
{
    if (!full)
        return false;
    send_count = 0;
    memset(places, 0, sizeof(places));
    memset(fines, 0, sizeof(fines));
    shelf_count = used_height = 0;
    full = false;
    return true;
}

static bool             find_room(int width, int height, place *to)
{
    const int           high = (height + STEP - 1) / STEP * STEP;
    shelf               *s = NULL;

    for (int i = 0; i < shelf_count && s == NULL; ++i)
        if (shelves[i].height == high && shelves[i].left + width <= PC_ATLAS_SIDE)
            s = &shelves[i];
    if (s == NULL)
    {
        if (shelf_count == SHELVES || used_height + high > PC_ATLAS_SIDE)
            return false;
        s = &shelves[shelf_count++];
        *s = (shelf){(short)used_height, (short)high, 0};
        used_height += high;
    }
    to->x = s->left;
    to->y = s->y;
    s->left = (short)(s->left + width);
    return true;
}

#define TEN_BITS        1023

static unsigned int     ten_bits(float light) { return light * PC_ATLAS_LIGHT < TEN_BITS ? (unsigned int)(light * PC_ATLAS_LIGHT + 0.5f) : TEN_BITS; }

/* The one of the project for what has just come, its part. It is sent once, whatever shows a part of it */
static void             find_fine(place *p)
{
    pc_fine_part        part;
    pc_atlas_place      *of;
    place               room = {0};
    int                 width, height;

    p->fine = (pc_atlas_place){0, 0, 0, 0, 0};
    if (!pc_fine_find(&pixels[p->y * PC_ATLAS_SIDE + p->x], PC_ATLAS_SIDE, p->width, p->height, &part) || part.number >= FINES)
        return;
    of = &fines[part.number];
    if (of->width == 0)
    {
        pc_fine_size(part.number, &width, &height);
        of->width = -1;
        if (used_height + height > FOR_FINES || !find_room(width, height, &room))
            return;
        *of = (pc_atlas_place){room.x, room.y, width, height, 0};
        pc_fine_write(part.number, &pixels[of->y * PC_ATLAS_SIDE + of->x], PC_ATLAS_SIDE);
        to_send[send_count++] = (pc_atlas_part){of->x, of->y, width, height, &pixels[of->y * PC_ATLAS_SIDE + of->x]};
    }
    if (of->width > 0)
        p->fine = (pc_atlas_place){of->x + part.x, of->y + part.y, part.width, part.height, ten_bits(part.light[0]) | ten_bits(part.light[1]) << 10 | ten_bits(part.light[2]) << 20};
}

_Bool                   pc_atlas_has(const pc_vdp1_command *c, int *x, int *y, _Bool *of_rgb, pc_atlas_place *fine)
{
    pc_solid_picture    picture;
    place               *p;

    if (full || send_count >= PC_SOLID_TEXTURES || !pc_solid_colors(c, &picture))
        return false;
    if (pixels == NULL && (pixels = calloc(PC_ATLAS_SIDE * PC_ATLAS_SIDE, sizeof(*pixels))) == NULL)
        return false;
    p = &places[picture.number];
    if (p->version != picture.version)
    {
        if ((p->version == 0 || p->width != picture.width || p->height != picture.height) && !find_room(picture.width, picture.height, p))
        {
            full = true;
            return false;
        }
        p->version = picture.version;
        p->width = (short)picture.width;
        p->height = (short)picture.height;
        pc_solid_write(&picture, &pixels[p->y * PC_ATLAS_SIDE + p->x], PC_ATLAS_SIDE);
        to_send[send_count++] = (pc_atlas_part){p->x, p->y, p->width, p->height, &pixels[p->y * PC_ATLAS_SIDE + p->x]};
        find_fine(p);
    }
    *fine = p->fine;
    *x = p->x;
    *y = p->y;
    *of_rgb = picture.of_rgb;
    return true;
}

/* What is new since the last time it was asked */
int                     pc_atlas_parts(const pc_atlas_part **parts)
{
    const int           count = send_count;

    *parts = to_send;
    send_count = 0;
    return count;
}
