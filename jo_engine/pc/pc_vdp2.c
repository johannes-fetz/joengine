/** @file pc_vdp2.c
 *  @brief The VDP2 in software: reads its registers and its memory, and makes the picture of the TV, line by line.
 *
 *  The VDP2 has no picture in memory. For each pixel it asks each of its screens for a color:
 *    NBG0 to NBG3: maps of cells, or bitmaps, scrolled and zoomed (a text, a sky)
 *    RBG0: a map seen through a rotation, with a coefficient per pixel for the perspective (the floor and the sky)
 *    RBG1: a second one, with the registers of NBG0. It takes its place, and with RBG0 the one of the 3 others too
 *    the sprites: the frame buffer of the VDP1
 *    the back screen: one color, under all
 *  The screen with the highest priority wins; it can be mixed with the next one (or with the "line color", the floor's
 *  fog), then a color offset is added (the fades and the flashes).
 *
 *  Not done: the VRAM access cycles (a screen the Saturn has no time to read is shown here), the parameters of a rotation
 *  changed between two lines (RPRCTL).
 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../jo/pc.h"
#include "pc_internal.h"
#include "pc_saturn.h"

#define VRAM            PC_VDP2_VRAM
#define VRAM_MASK       0x7FFFFu
#define COLOR_RAM       ((const unsigned char *)0x25F00000)
/* The registers, as they were for the line drawn: the lines are drawn by several threads, in any order */
#define REGISTERS       (0x120 / 2)
static unsigned short   current[REGISTERS], of_lines[PC_MOST_HEIGHT][REGISTERS];
static _Thread_local const unsigned short *registers = current;
#define REG(OFFSET)     registers[(OFFSET) / 2]

static void             read_registers(unsigned short to[REGISTERS])
{
    for (unsigned int i = 0; i < REGISTERS; ++i)
        to[i] = pc_get16(PC_AT(0x25F80000 + i * 2));
}


/* In the order that decides between equal priorities; `bit`: their place in the registers of 1 bit per screen */
enum { SPRITE, RBG0, NBG0, NBG1, NBG2, NBG3, BACK, SCREENS };
static const char       *const letters = "SR0123B";

/* line: the color of the line screen that a coefficient asks for this dot, + 128 (0: the line's own) */
typedef struct { unsigned int color; unsigned char priority, blend, ratio, shadow, rgb, line; } dot;
enum { UNDER = 1, ITSELF };     // what a shadow darkens
static _Thread_local dot lines[BACK][PC_MOST_WIDTH];
pc_screen_mode          pc_mode = {PC_WIDTH, PC_HEIGHT, 0, 0, 0};

/* What a screen shows: a map of cells, or a bitmap */
typedef struct
{
    int                 colors;         // 0: 16, 1: 256, 2: 2048, 3: 32768, 4: 16 millions
    int                 bitmap, width, height;
    unsigned int        base;           // of the bitmap
    int                 big;            // characters of 2 x 2 cells
    unsigned int        pattern;        // PNCN: the entries of the map
    int                 pages_x, pages_y, side;     // a plane: 1 or 2 pages each way; the map: side x side planes
    unsigned int        planes[16];
    unsigned int        palette;        // of the bitmap
    unsigned int        offset;         // first color in the color RAM
    int                 opaque;         // the color 0 is drawn
} screen;

#define PARTS           32          // of a mix
typedef struct { unsigned int color; int code, special_priority, special_blend, msb, rgb; } texel;

static unsigned int     vram16(unsigned int at) { return pc_get16(VRAM + (at & VRAM_MASK & ~1u)); }
static unsigned int     vram32(unsigned int at) { return pc_get32(VRAM + (at & VRAM_MASK & ~3u)); }

/* The registers of 32 bits are written in 2 halves, the high one first */
static unsigned int     reg32(unsigned int offset) { return (unsigned int)REG(offset) << 16 | REG(offset + 2); }

/* n bits with a sign */
static int              extend(unsigned int v, int bits) { return (int)(v << (32 - bits)) >> (32 - bits); }

static unsigned int     rgb555(unsigned int c)
{
    return (c & 31) << 19 | ((c >> 5) & 31) << 11 | ((c >> 10) & 31) << 3;
}

/* The color RAM as 0xRRGGBB, and the top bit of each: worked out once a picture (asked for several times a pixel) */
static unsigned int     colors[2048];
static unsigned char    color_msb[2048];

/* The color RAM, once a picture: 1024 or 2048 colors of 15 bits, or 1024 of 24 bits (CRMD) */
static void             read_color_ram(void)
{
    const int           mode = (REG(0x0E) >> 12) & 3;

    for (unsigned int i = 0; i < 2048; ++i)
        if (mode >= 2)
        {
            const unsigned int c = pc_get32(COLOR_RAM + (i & 0x3FF) * 4);

            color_msb[i] = (unsigned char)(c >> 31);
            colors[i] = (c & 255) << 16 | (c & 0xFF00) | ((c >> 16) & 255);
        }
        else
        {
            const unsigned int c = pc_get16(COLOR_RAM + (i & (mode == 1 ? 0x7FF : 0x3FF)) * 2);

            color_msb[i] = (unsigned char)(c >> 15);
            colors[i] = rgb555(c);
        }
}

static unsigned int     color_ram(unsigned int index, int *msb)
{
    *msb = color_msb[index & 0x7FF];
    return colors[index & 0x7FF];
}

/* The pixel n of the pixels at `at`. False: transparent */
static int              pixel(const screen *s, unsigned int at, unsigned int n, unsigned int palette, texel *t)
{
    unsigned int        c;

    t->rgb = s->colors > 2;
    switch (s->colors)
    {
    case 4:
        c = vram32(at + n * 4);
        t->code = (int)(c & 15);
        t->msb = (int)(c >> 31);
        t->color = (c & 255) << 16 | (c & 0xFF00) | ((c >> 16) & 255);
        return t->msb || s->opaque;
    case 0:
        c = VRAM[(at + (n >> 1)) & VRAM_MASK];
        c = (n & 1) ? c & 15 : c >> 4;
        t->code = (int)c;
        t->color = color_ram(s->offset + palette * 16 + c, &t->msb);
        return c != 0 || s->opaque;
    case 1:
        c = VRAM[(at + n) & VRAM_MASK];
        t->code = (int)c;
        t->color = color_ram(s->offset + (palette >> 4) * 256 + c, &t->msb);
        return c != 0 || s->opaque;
    case 2:
        c = vram16(at + n * 2) & 0x7FF;
        t->code = (int)c;
        t->color = color_ram(s->offset + c, &t->msb);
        return c != 0 || s->opaque;
    default:
        c = vram16(at + n * 2);
        t->code = (int)c;
        t->msb = (int)(c >> 15);
        t->color = rgb555(c);
        return t->msb || s->opaque;
    }
}

/* An entry of the map (or the character repeated out of a rotation map): its pixel x, y */
static int              character(const screen *s, unsigned int entry, unsigned int second, int x, int y, texel *t)
{
    static const unsigned int cell_bytes[5] = {32, 64, 128, 128, 256};
    unsigned int        number, palette, flips;

    if (s->pattern & 0x8000)    // 1 word: some of its bits are in PNCN
    {
        const unsigned int extra = s->pattern & 31;

        if (s->pattern & 0x4000)    // 12 bits of character, no flip
        {
            flips = 0;
            number = s->big ? (entry & 0xFFF) << 2 | (extra & 3) | (extra & 16) << 10 : (entry & 0xFFF) | (extra & 28) << 10;
        }
        else
        {
            flips = (entry >> 10) & 3;
            number = s->big ? (entry & 0x3FF) << 2 | (extra & 3) | (extra & 28) << 10 : (entry & 0x3FF) | extra << 10;
        }
        palette = s->colors == 0 ? (entry >> 12) | ((s->pattern >> 5) & 7) << 4 : ((entry >> 12) & 7) << 4;
        t->special_priority = (s->pattern >> 9) & 1;
        t->special_blend = (s->pattern >> 8) & 1;
    }
    else
    {
        flips = entry >> 14;
        palette = entry & 127;
        number = second & 0x7FFF;
        t->special_priority = (entry >> 13) & 1;
        t->special_blend = (entry >> 12) & 1;
    }
    if (flips & 1)
        x = (s->big ? 15 : 7) - x;
    if (flips & 2)
        y = (s->big ? 15 : 7) - y;
    return pixel(s, number * 32 + (unsigned int)((y >> 3) * 2 + (x >> 3)) * cell_bytes[s->colors], (unsigned int)((y & 7) * 8 + (x & 7)),
                 palette, t);
}

/* The dot x, y of a screen. In a map, from the biggest to the smallest: the plane, its page, the character in the page (an
   entry of 1 or 2 words), then the dot in the character */
/* Where the entry of the map for a dot is */
static unsigned int     entry_of(const screen *s, int x, int y)
{
    int                 plane, page, shift, cells;

    /* (all the sizes are powers of 2) */
    x &= 512 * s->pages_x * s->side - 1;
    y &= 512 * s->pages_y * s->side - 1;
    plane = (y >> (9 + (s->pages_y >> 1))) * s->side + (x >> (9 + (s->pages_x >> 1)));
    page = ((y >> 9) & (s->pages_y - 1)) * s->pages_x + ((x >> 9) & (s->pages_x - 1));
    shift = s->big ? 4 : 3;
    cells = 512 >> shift;
    return s->planes[plane] + (unsigned int)(page * cells * cells + ((y & 511) >> shift) * cells + ((x & 511) >> shift)) * ((s->pattern & 0x8000) ? 2 : 4);
}

static int              fetch(const screen *s, int x, int y, texel *t)
{
    const int           most = s->big ? 15 : 7;
    unsigned int        at;

    if (s->bitmap)
    {
        t->special_priority = t->special_blend = 0;
        return pixel(s, s->base, (unsigned int)((y & (s->height - 1)) * s->width + (x & (s->width - 1))), s->palette, t);
    }
    at = entry_of(s, x, y);
    return character(s, vram16(at), vram16(at + 2), x & most, y & most, t);
}

/* The planes of a map: their numbers count pages (the low bits are ignored in the planes of 2 or 4 pages) */
static void             set_planes(screen *s, unsigned int size, unsigned int maps, int count, unsigned int high)
{
    const unsigned int  page = (s->big ? 1024u : 4096u) * ((s->pattern & 0x8000) ? 2 : 4);

    s->pages_x = (size & 1) + 1;
    s->pages_y = (size >> 1 & 1) + 1;
    s->side = count == 16 ? 4 : 2;
    for (int i = 0; i < count; ++i)
    {
        const unsigned int number = ((REG(maps + (unsigned int)(i & ~1)) >> (i & 1 ? 8 : 0)) & 63) | high << 6;

        s->planes[i] = (number & ~(unsigned int)(s->pages_x * s->pages_y - 1)) * page;
    }
}

/* The windows on this line: from where to where. A rectangle, or a table with the two ends for each line (a circle) */
static _Thread_local struct { int left, right; } windows[2];
static _Thread_local unsigned char sprite_window[PC_MOST_WIDTH];   // the third one: the shape of the sprites that have a mark

/* (a window that isn't on this line ends before it starts) */
static void             set_windows(int y)
{
    for (unsigned int w = 0; w < 2; ++w)
    {
        const unsigned int      at = 0xC0 + 8 * w, table = reg32(0xD8 + 4 * w);
        const bool              by_line = table >> 31;
        const unsigned int      ends = ((table & 0x7FFFE) << 1) + (unsigned int)y * 4;
        const unsigned int      left = by_line ? vram16(ends) : REG(at), right = by_line ? vram16(ends + 2) : REG(at + 4);

        windows[w].left = (int)(left & 0x3FF) >> !pc_mode.fine;     // (in half dots)
        windows[w].right = (int)(right & 0x3FF) >> !pc_mode.fine;
        if (windows[w].left > 0)
            windows[w].left += pc_mode.side;
        windows[w].right += pc_mode.side * (windows[w].right + 1 >= pc_mode.width - 2 * pc_mode.side ? 2 : 1);      // (to its side: to the one of the wide screen)
        if (y < (REG(at + 2) & 0x1FF) || y > (REG(at + 6) & 0x1FF))
            windows[w].right = -1;
    }
}

/* True where this screen is cut out */
static int              cut_by_window(unsigned int control, int x)
{
    int                 any = 0, all = 1;

    if (!(control & 0x2A))      // no window for this screen
        return 0;
    for (int w = 0; w < 3; ++w)
        if (control & (2u << (2 * w)))
        {
            const int inside = w == 2 ? sprite_window[x] : x >= windows[w].left && x <= windows[w].right;
            const int out = (control & (1u << (2 * w))) ? !inside : inside;

            any |= out;
            all &= out;
        }
    return (control & 0x80) ? all : any;
}

/* The size of the mosaic's squares for a screen (1: none) */
static int              mosaic_width(int bit) { return (REG(0x22) >> bit) & 1 ? ((REG(0x22) >> 8) & 15) + 1 : 1; }
static int              mosaic_height(int bit) { return ((REG(0x22) >> bit) & 1 ? (REG(0x22) >> 12) + 1 : 1) << pc_mode.interlace; }

/* A dot of a scroll screen, with its special functions. bit: NBG0 to 3: 0 to 3, RBG0: 4 */
static void             put(dot *d, const texel *t, int bit, int priority, int ratio)
{
    const int           special = (REG(0xEA) >> (2 * bit)) & 3, blend = (REG(0xEE) >> (2 * bit)) & 3;
    const unsigned int  codes = REG(0x26) >> ((REG(0x24) >> bit) & 1 ? 8 : 0);
    const int           code = (int)(codes >> ((t->code & 15) >> 1)) & 1;

    if (special != 0)
        priority = (priority & 6) | (t->special_priority && (special == 1 || code));
    d->color = t->color;
    d->rgb = (unsigned char)t->rgb;
    d->priority = (unsigned char)priority;
    d->ratio = (unsigned char)ratio;
    d->blend = ((REG(0xEC) >> bit) & 1) &&
               (blend == 0 || (blend == 1 && t->special_blend) || (blend == 2 && t->special_blend && code) || (blend == 3 && t->msb));
}

/* A line of NBG0 to 3: where it starts in the map (its scroll, its table by line), then a step for each dot (its zoom) */
/* From here to there, on a map that goes on at its other side after so many dots (0: it has no other side). More than a jump: it was
   put elsewhere, not moved */
#define JUMP            (48LL << 16)
static bool             is_near(long long here, long long there, int size, long long *step)
{
    *step = there - here;
    if (size > 0)
        *step -= ((*step + ((long long)size << 15)) >> 16) / size * ((long long)size << 16);
    if (size > 0 && *step < -((long long)size << 15))
        *step += (long long)size << 16;
    return *step <= JUMP && *step >= -JUMP;
}

/* Between two frames, the screens are a part of the way from where they are to where the next one puts them. Its registers are those
   that wait in the engine for its picture */
static struct { bool on, turns[2]; float part; unsigned short registers[REGISTERS]; unsigned char turned[2 * PC_TURN_SIZE]; } between;
static _Thread_local const unsigned char *turned = NULL;        // the parameters of the rotations read (NULL: those of the VDP2)

static long long        moved_to(long long here, long long there, int size)
{
    long long           step;

    return is_near(here, there, size, &step) ? here + (long long)((float)step * between.part) : here;
}

/* Where a screen that scrolls is, for a line. columns: a scroll for each column of 8 dots, where the table is; apart: from one to the
   next, 0: none */
typedef struct { int x, y, step_x, step_y; unsigned int columns, apart; } scrolled;

static scrolled         scroll_of(int n, int y)
{
    scrolled            to = {.step_x = 0x10000, .step_y = 0x10000};

    if (n >= 2)
    {
        to.x = (REG(0x90 + 4 * (n - 2)) & 0x7FF) << 16;
        to.y = ((REG(0x92 + 4 * (n - 2)) & 0x7FF) + y) << 16;
        return to;
    }
    const unsigned int  at = 0x70 + 16 * (unsigned int)n, scroll = REG(0x9A) >> (8 * n);

    to.x = (int)((REG(at) & 0x7FFu) << 16 | (REG(at + 2) & 0xFF00));
    to.y = (int)((REG(at + 4) & 0x7FFu) << 16 | (REG(at + 6) & 0xFF00));
    to.step_x = (int)((REG(at + 8) & 7u) << 16 | (REG(at + 10) & 0xFF00));
    to.step_y = (int)((REG(at + 12) & 7u) << 16 | (REG(at + 14) & 0xFF00));
    to.y += to.step_y * y;
    if (scroll & 1)             // (both screens: their entries in turn)
    {
        to.apart = (REG(0x9A) & 0x101) == 0x101 ? 8 : 4;
        to.columns = ((reg32(0x9C) & 0x7FFFE) << 1) + (n == 1 && to.apart == 8 ? 4 : 0);
    }
    if (scroll & 0x0E)          // a table: for each line (or each 2, 4 or 8 lines) its own scroll and zoom
    {
        const unsigned int entries = ((scroll >> 1) & 1) + ((scroll >> 2) & 1) + ((scroll >> 3) & 1);
        unsigned int    from = ((reg32(0xA0 + 4 * (unsigned int)n) & 0x7FFFE) << 1) + (unsigned int)(y >> ((scroll >> 4) & 3)) * entries * 4;

        if (scroll & 2)
            to.x += (int)(vram32(from) & 0x07FFFF00), from += 4;
        if (scroll & 4)
            to.y = (int)((REG(at + 4) & 0x7FFu) << 16) + (int)(vram32(from) & 0x07FFFF00), from += 4;
        if (scroll & 8)
            to.step_x = (int)(vram32(from) & 0x0007FF00);
    }
    return to;
}

/* What a screen has moved by in a dot, for the card to show it (see pc_card_shift) */
static _Thread_local pc_card_shift shifts[4][PC_MOST_WIDTH];
#define SHIFT_OF(V)     ((unsigned char)((V) >> 8 & 255))

/* The map or the bitmap of a scroll screen */
static screen           screen_of(int n)
{
    const unsigned int  control = n < 2 ? REG(0x28) >> (8 * n) : REG(0x2A) >> (4 * (n - 2));
    screen              s = {0};

    s.opaque = (REG(0x20) >> (8 + n)) & 1;
    s.offset = ((REG(0xE4) >> (4 * n)) & 7) * 256;
    s.big = control & 1;
    s.colors = n < 2 ? (control >> 4) & 7 : (control >> 1) & 1;
    if (n < 2 && (control & 2))
    {
        s.bitmap = 1;
        s.width = (control & 8) ? 1024 : 512;
        s.height = (control & 4) ? 512 : 256;
        s.base = ((REG(0x3C) >> (4 * n)) & 7) * 0x20000u;
        s.palette = ((REG(0x2C) >> (8 * n)) & 7) << 4;
    }
    else
    {
        s.pattern = REG(0x30 + 2 * n);
        set_planes(&s, (REG(0x3A) >> (2 * n)) & 3, 0x40 + 4 * (unsigned int)n, 4, (REG(0x3C) >> (4 * n)) & 7);
    }
    return s;
}

/* Where it is for a line of this picture. next: where the next frame puts it */
static scrolled         scroll_now(int n, int y, const screen *s, scrolled *next)
{
    scrolled            here = scroll_of(n, y);

    *next = (scrolled){0};
    if (between.on)
    {
        const unsigned short * const those = registers;

        registers = between.registers;
        *next = scroll_of(n, y);
        registers = those;
        here.x = (int)moved_to(here.x, next->x, s->bitmap ? s->width : 512 * s->pages_x * s->side);
        here.y = (int)moved_to(here.y, next->y, s->bitmap ? s->height : 512 * s->pages_y * s->side);
        here.step_x = (int)moved_to(here.step_x, next->step_x, 0);
    }
    here.x -= here.step_x * pc_mode.side;
    return here;
}

static bool             is_letter(int n, int x, int y);     // of jo_printf(): the card draws it

static void             draw_nbg(int n, int y)
{
    dot                 *const line = lines[NBG0 + n];
    const int           priority = (REG(0xF8 + 2 * (n >> 1)) >> (8 * (n & 1))) & 7;
    const int           ratio = (REG(0x108 + 2 * (n >> 1)) >> (8 * (n & 1))) & 31;
    const unsigned int  window = REG(0xD0 + 2 * (n >> 1)) >> (8 * (n & 1));
    const int           wide = mosaic_width(n), high = mosaic_height(n);
    int                 shown = 0, cell = 0, moved = 0;
    scrolled            here, next;
    bool                finely;
    texel               t;

    if (priority == 0 || !((REG(0x20) >> n) & 1))
        return;
    if (high > 1)
        y -= y % high;
    const screen        s = screen_of(n);
    const int           high_of = s.bitmap ? s.height : 512 * s.pages_y * s.side;

    here = scroll_now(n, y, &s, &next);
    finely = here.step_x == 0x10000 && here.step_y == 0x10000 && wide == 1 && high == 1;
    for (int x = 0; x < pc_mode.width; ++x, here.x += here.step_x)
    {
        /* (the chip reads the line of a cell once, as the picture enters it: with a zoom, that's when the scroll changes,
           not every 8 dots of the TV) */
        if (here.apart != 0 && (x == 0 || here.x >> 19 != cell))
        {
            const unsigned int column = (unsigned int)((x < pc_mode.side ? 7 : x - pc_mode.side + 7) >> 3);

            cell = here.x >> 19;
            moved = (int)(vram32(here.columns + column * here.apart) & 0x07FFFF00);
            if (next.apart != 0)
                moved = (int)moved_to(moved, vram32(next.columns + column * next.apart) & 0x07FFFF00, high_of);
        }
        shifts[n][x] = finely ? (pc_card_shift){SHIFT_OF(here.x), SHIFT_OF(here.y + moved), 0, 0} : (pc_card_shift){0};
        if (wide == 1 || x % wide == 0)     // (else the square's first dot again)
        {
            if (wide == 1 && cut_by_window(window, x))
                continue;
            shown = !is_letter(n, here.x >> 16, (here.y + moved) >> 16) && fetch(&s, here.x >> 16, (here.y + moved) >> 16, &t);
        }
        if (shown && (wide == 1 || !cut_by_window(window, x)))
            put(&line[x], &t, n, priority, ratio);
    }
}

/* One of the 2 rotations of RBG0, for a line. All in 16.16; the products on 64 bits */
typedef struct
{
    screen              s;
    int                 enabled, over;  // over: what's out of the map
    unsigned int        over_character;
    int                 kx, ky, coefficients, mode, words, colored;    // colored: a coefficient has a line color too
    long long           xsp, ysp, dx, dy, xp, yp;
    unsigned int        ka, table;
    int                 dka;
} rotation;

/* The map of a rotation: its planes (PLSZ, MPxxRx, MPOFR), and what each entry holds */
static void             set_rotation_map(rotation *r, int b, unsigned int pattern)
{
    r->s.pattern = pattern;
    set_planes(&r->s, (REG(0x3A) >> (b ? 12 : 8)) & 3, b ? 0x60 : 0x50, 16, (REG(0x3E) >> (4 * b)) & 7);
}

/* What's the same for a whole line of a rotation: its map, and the parameters that jo wrote in the VRAM (0x60 bytes, A then
   B). The manual's formula: the start of the line is turned by the matrix (xsp, ysp), each dot adds a step (dx, dy), and the
   coefficient of the dot multiplies it all: far away on a floor, one dot of the TV crosses more of the map */
static void             set_rotation(rotation *r, int b, int y)
{
    const unsigned char * const p = (turned != NULL ? turned : VRAM + (((reg32(0xBC) & 0x7FFFE) << 1 & ~0xFFu) & VRAM_MASK)) + (b ? PC_TURN_SIZE : 0);
    const unsigned int  control = REG(0xB4) >> (8 * b), size = REG(0x3A) >> (b ? 12 : 8);
    long long           m[6];
    long long           sx, sy, sz;
    int                 view[3], center[3];

    memset(r, 0, sizeof(*r));
    r->s.colors = (REG(0x2A) >> 12) & 7;
    r->s.big = (REG(0x2A) >> 8) & 1;
    r->s.opaque = (REG(0x20) >> 12) & 1;
    r->s.offset = (REG(0xE6) & 7) * 256;
    if (REG(0x2A) & 0x200)
    {
        r->s.bitmap = 1;
        r->s.width = 512;
        r->s.height = (REG(0x2A) & 0x400) ? 512 : 256;
        r->s.base = ((REG(0x3E) >> (4 * b)) & 7) * 0x20000u;
        r->s.palette = (REG(0x2E) & 7) << 4;
    }
    else
        set_rotation_map(r, b, REG(0x38));
    r->over = (size >> 2) & 3;
    r->over_character = REG(0xB8 + 2 * b);
    for (int i = 0; i < 6; ++i)
        m[i] = extend(pc_get32(p + 0x1C + 4 * (unsigned int)i), 20) & ~63;
    for (int i = 0; i < 3; ++i)
    {
        view[i] = extend(pc_get16(p + 0x34 + 2 * (unsigned int)i), 14);
        center[i] = extend(pc_get16(p + 0x3C + 2 * (unsigned int)i), 14);
    }
    /* The start of the line in the space of the screen, from the point of view */
    sx = (long long)(extend(pc_get32(p), 29) & ~63) + (long long)(extend(pc_get32(p + 0x0C), 19) & ~63) * y - ((long long)view[0] << 16);
    sy = (long long)(extend(pc_get32(p + 4), 29) & ~63) + (long long)(extend(pc_get32(p + 0x10), 19) & ~63) * y - ((long long)view[1] << 16);
    sz = (long long)(extend(pc_get32(p + 8), 29) & ~63) - ((long long)view[2] << 16);
    r->xsp = (m[0] * sx + m[1] * sy + m[2] * sz) >> 16;
    r->ysp = (m[3] * sx + m[4] * sy + m[5] * sz) >> 16;
    r->xp = m[0] * (view[0] - center[0]) + m[1] * (view[1] - center[1]) + m[2] * (view[2] - center[2]) + ((long long)center[0] << 16) +
            (extend(pc_get32(p + 0x44), 30) & ~63);
    r->yp = m[3] * (view[0] - center[0]) + m[4] * (view[1] - center[1]) + m[5] * (view[2] - center[2]) + ((long long)center[1] << 16) +
            (extend(pc_get32(p + 0x48), 30) & ~63);
    sx = extend(pc_get32(p + 0x14), 19) & ~63;
    sy = extend(pc_get32(p + 0x18), 19) & ~63;
    r->dx = (m[0] * sx + m[1] * sy) >> 16;
    r->dy = (m[3] * sx + m[4] * sy) >> 16;
    r->kx = extend(pc_get32(p + 0x4C), 24);
    r->ky = extend(pc_get32(p + 0x50), 24);
    r->coefficients = control & 1;
    r->words = (control & 2) ? 1 : 2;
    r->mode = (control >> 2) & 3;
    r->colored = r->coefficients && r->words == 2 && (control & 0x10);
    r->table = ((REG(0xB6) >> (8 * b)) & 7) * 0x10000u;
    r->ka = pc_get32(p + 0x54) + (unsigned int)((extend(pc_get32(p + 0x58), 26) & ~63) * y);
    r->dka = extend(pc_get32(p + 0x5C), 26) & ~63;
}

/* The same one, for the next frame */
static rotation         next_rotation(int b, int y)
{
    const unsigned short * const those = registers;
    rotation            to;

    registers = between.registers;
    turned = between.turned;
    set_rotation(&to, b, y);
    turned = NULL;
    registers = those;
    return to;
}

static int              size_of(const rotation *r, bool high)
{
    return r->over != 0 ? 0 : r->s.bitmap ? (high ? r->s.height : r->s.width) : 512 * r->s.side * (high ? r->s.pages_y : r->s.pages_x);
}

/* Whether what is between two rotations is a rotation between them */
#define TURN_JUMP       0.35f       // of its steps
#define LINES_JUMP      64          // in the table of the coefficients

/* Its coefficients for the next picture are in another place of the memory: 2 tables that take turns, nothing between them */
static bool             is_table_changed(const rotation *here, const rotation *there)
{
    const long long     lines = (int)(there->ka - here->ka);     // (half of the memory apart: its opposite isn't an int)

    return here->coefficients && llabs(lines) > (long long)LINES_JUMP << 16;
}

static bool             turns_on(int b)
{
    rotation            here, there;
    long long           step;
    float               most;

    set_rotation(&here, b, pc_mode.height / 2);
    there = next_rotation(b, pc_mode.height / 2);
    most = TURN_JUMP * (fabsf((float)here.dx) + fabsf((float)here.dy));
    if (here.coefficients != there.coefficients || here.mode != there.mode || here.words != there.words || here.over != there.over || here.table != there.table || here.dka != there.dka ||
        fabsf((float)(there.dx - here.dx)) > most || fabsf((float)(there.dy - here.dy)) > most)
        return false;
    if (is_table_changed(&here, &there) || (here.coefficients && here.ka != there.ka && here.dka != 0))
        return false;
    return is_near(here.xp, there.xp, size_of(&here, false), &step) && is_near(here.yp, there.yp, size_of(&here, true), &step);
}

static void             turn_on(rotation *r, int b, int y)
{
    const rotation      there = next_rotation(b, y);

#define TOWARD(FIELD)   r->FIELD += (long long)((float)(there.FIELD - r->FIELD) * between.part)
    TOWARD(xsp); TOWARD(ysp); TOWARD(dx); TOWARD(dy);
    r->kx += (int)((float)(there.kx - r->kx) * between.part);
    r->ky += (int)((float)(there.ky - r->ky) * between.part);
    r->ka += (unsigned int)(int)((float)(int)(there.ka - r->ka) * between.part);
    r->xp = moved_to(r->xp, there.xp, size_of(r, false));
    r->yp = moved_to(r->yp, there.yp, size_of(r, true));
}

static _Thread_local pc_card_place found;       // the dot that rotated() has just read, in its map
static _Thread_local float found_way[2];        // from it to the next one

/* Where a map that isn't repeated ends */
static int              end_of(const rotation *r, int bitmap_size, int pages)
{
    return r->over == 3 ? 512 : r->s.bitmap ? bitmap_size : 2048 * pages;
}

/* The dot x. -1: the coefficient says transparent, 0: nothing there. line: see dot */
static int              rotated(const rotation *r, int x, texel *t, unsigned char *line)
{
    const int           last_dot = pc_mode.width - 2 * pc_mode.side - 1;       // (a table of the game: it has no more)
    long long           kx = r->kx, ky = r->ky, xp = r->xp, px, py;
    int                 u, v, width, height;

    *line = 0;
    if (r->coefficients)
    {
        const unsigned int entry = r->table + ((r->ka + (unsigned int)(r->dka * (x < 0 ? 0 : x < last_dot ? x : last_dot))) >> 16);
        unsigned int k;
        int value;

        if (r->words == 2)
        {
            k = vram32(entry * 4);
            value = extend(k, 24);
        }
        else
        {
            k = vram16(entry * 2) << 16;
            value = extend(k >> 16, 15) << 6;
        }
        if (k & 0x80000000u)
            return -1;
        if (r->colored)
            *line = (unsigned char)(k >> 24 | 0x80);
        if (r->mode == 0)
            kx = ky = value;
        else if (r->mode == 1)
            kx = value;
        else if (r->mode == 2)
            ky = value;
        else
            xp = (long long)value << 8;
    }
    px = ((kx * (r->xsp + r->dx * x)) >> 16) + xp;
    py = ((ky * (r->ysp + r->dy * x)) >> 16) + r->yp;
    u = (int)(px >> 16);
    v = (int)(py >> 16);
    found = (pc_card_place){(float)px / 65536, (float)py / 65536, 0};
    found_way[0] = (float)((kx * r->dx) >> 16) / 65536;
    found_way[1] = (float)((ky * r->dy) >> 16) / 65536;
    if (r->over != 0)
    {
        width = end_of(r, r->s.width, r->s.pages_x);
        height = end_of(r, r->s.height, r->s.pages_y);
        if (u < 0 || v < 0 || u >= width || v >= height)
        {
            if (r->over != 1 || r->s.bitmap)
                found.map = -1;
            return r->over == 1 && !r->s.bitmap
                       ? character(&r->s, r->over_character, 0, u & (r->s.big ? 15 : 7), v & (r->s.big ? 15 : 7), t)
                       : 0;
        }
    }
    return fetch(&r->s, u, v, t);
}

/* For the graphics card (see pc_card_place) */
static pc_card_screens  *all_screens = NULL;    // (too big for the memory of the program itself: see windows/pc_system.c)
#define screens         (*all_screens)

static void __attribute__((constructor)) make_screens(void)
{
    all_screens = calloc(1, sizeof(*all_screens));
    if (all_screens == NULL)
        exit(1);
}
static bool             by_card = false;    // this picture
static _Thread_local pc_card_place second[PC_MOST_WIDTH];   // of RBG1, when both are there
static bool             finer = false;      // and the card looks between the dots of the rotations

static void             give_map(int which, const rotation *r)
{
    const screen * const s = &r->s;
    pc_card_map * const m = &screens.maps[which];

    *m = (pc_card_map){s->bitmap, s->width, s->height, (int)s->base, (int)s->palette, (int)s->pattern, s->pages_x, s->pages_y, s->side,
                       s->colors, s->big, s->opaque, (int)s->offset, {0}};
    for (int i = 0; i < 16; ++i)
        m->planes[i] = (int)s->planes[i];
    if (r->over != 0)
    {
        m->end_u = end_of(r, s->width, s->pages_x);
        m->end_v = end_of(r, s->height, s->pages_y);
        m->beside = r->over == 1 && !s->bitmap ? (int)r->over_character + 1 : 0;
    }
}

/* In a fine mode the rotations are as coarse as in the others: 2 dots across and 2 lines have the same place. For the card, the place
   that each of them would have. beside: the rotation on the coarse line that this line is nearest to, but its own */
#define FROM_MIDDLE     0.25f       // of a coarse dot, to the middle of a fine one

static pc_card_place    finer_place(const rotation *beside, int at, int x)
{
    const pc_card_place here = found;
    const float         side = !pc_mode.fine ? 0 : x & 1 ? FROM_MIDDLE : -FROM_MIDDLE, way[2] = {found_way[0], found_way[1]};
    pc_card_place       to = here;
    unsigned char       colored;
    texel               t;

    if (rotated(beside, at, &t, &colored) >= 0 && found.map >= 0)
    {
        to.u += (found.u - here.u) * FROM_MIDDLE;
        to.v += (found.v - here.v) * FROM_MIDDLE;
    }
    to.u += way[0] * side;
    to.v += way[1] * side;
    found = here;
    found_way[0] = way[0];
    found_way[1] = way[1];
    return to;
}

static int              line_beside(int line)
{
    return !pc_mode.interlace ? line : line < 1 ? 0 : (line >> 1) + (line & 1 ? 1 : -1);
}

/* A line of RBG0. Its two rotations can share it: by a window, or B where A's coefficient says there's nothing */
static void             draw_rbg0(int y)
{
    static _Thread_local rotation r[2], beside[2];
    const int           line = y;
    const bool          fine_card = finer && (pc_mode.fine || pc_mode.interlace);
    const int           priority = REG(0xFC) & 7, which = REG(0x20) & 0x20 ? 0 : REG(0xB0) & 3;  // (with RBG1: A)
    const int           ratio = REG(0x10C) & 31;
    const unsigned int  window = REG(0xD4);
    const int           wide = mosaic_width(4);
    int                 shown = 0, from = 0;
    unsigned char       colored = 0;
    texel               t;

    if (priority == 0 || !(REG(0x20) & 0x10))
        return;
    /* (it's as coarse in all the modes: its dots are 2 wide in the fine ones, and 2 lines high with the interlace) */
    y >>= pc_mode.interlace;
    set_rotation(&r[0], 0, y);
    set_rotation(&r[1], 1, y);
    for (int i = 0; i < 2; ++i)
        if (between.turns[i])
            turn_on(&r[i], i, y);
    for (int i = 0; fine_card && i < 2; ++i)
    {
        set_rotation(&beside[i], i, line_beside(line));
        if (between.turns[i])
            turn_on(&beside[i], i, line_beside(line));
    }
    for (int i = 0; finer && line == 0 && i < ((REG(0x20) & 0x20) ? 1 : 2); ++i)
        give_map(i, &r[i]);
    for (int x = 0; x < pc_mode.width; ++x)
    {
        const int at = (x >> pc_mode.fine) - pc_mode.side;
        const bool again = (pc_mode.fine && (x & 1)) || (wide > 1 && at % wide != 0);   // the dot before, seen again

        if (wide == 1 && !pc_mode.fine && cut_by_window(window, x))
            continue;
        if (!again)
        {
            if (which == 3)     // by the window of the rotations
            {
                from = cut_by_window(REG(0xD6), x) ? 1 : 0;
                shown = rotated(&r[from], at, &t, &colored);
            }
            else
            {
                from = which & 1;
                shown = rotated(&r[from], at, &t, &colored);
                if (shown < 0 && which == 2)    // the sky, where the floor's coefficient says it has ended
                    from = 1, shown = rotated(&r[1], at, &t, &colored);
            }
        }
        if (shown > 0 && ((wide == 1 && !pc_mode.fine) || !cut_by_window(window, x)))
        {
            put(&lines[RBG0][x], &t, 4, priority, ratio);
            lines[RBG0][x].line = colored;
            if (finer && wide == 1 && found.map >= 0)
            {
                const pc_card_place place = fine_card ? finer_place(&beside[from], at, x) : found;

                screens.places[line * pc_mode.width + x] = (pc_card_place){place.u, place.v, (float)from, 0};
            }
        }
    }
}

/* A line of RBG1: the rotation B, and for all the rest (colors, priority, window...) the registers of NBG0 */
static void             draw_rbg1(int y)
{
    static _Thread_local rotation r;
    const int           priority = REG(0xF8) & 7, ratio = REG(0x108) & 31;
    unsigned char       colored = 0;
    texel               t;

    if (priority == 0)
        return;
    set_rotation(&r, 1, y >> pc_mode.interlace);
    r.s.bitmap = 0;     // (RBG1 has no bitmap)
    r.s.colors = (REG(0x28) >> 4) & 7;
    r.s.big = REG(0x28) & 1;
    r.s.opaque = (REG(0x20) >> 8) & 1;
    r.s.offset = (REG(0xE4) & 7) * 256;
    set_rotation_map(&r, 1, REG(0x30));
    if (finer && y == 0)
        give_map(1, &r);
    for (int x = 0; x < pc_mode.width; ++x)
        if (!cut_by_window(REG(0xD0), x) && rotated(&r, (x >> pc_mode.fine) - pc_mode.side, &t, &colored) > 0)
        {
            put(&lines[NBG0][x], &t, 0, priority, ratio);
            lines[NBG0][x].line = colored;
            if (finer && found.map >= 0)
                second[x] = (pc_card_place){found.u, found.v, 1, 0};
        }
}

/* The frame buffer read with the rotation A (TVMR), for a line: the whole image of the VDP1 turns */
static void             turn_sprites(const pc_vdp1_frame *f, int y, unsigned short *to)
{
    const unsigned int  p = (reg32(0xBC) & 0x7FFFE) << 1 & ~0xFFu;
    const int           dx = extend(vram32(p + 0x14), 19) & ~63, dy = extend(vram32(p + 0x18), 19) & ~63;
    long long           u = (long long)(extend(vram32(p), 29) & ~63) + (long long)(extend(vram32(p + 0x0C), 19) & ~63) * y;
    long long           v = (long long)(extend(vram32(p + 4), 29) & ~63) + (long long)(extend(vram32(p + 0x10), 19) & ~63) * y;

    for (int x = 0; x < pc_mode.width; ++x, u += dx, v += dy)
        to[x] = u < 0 || v < 0 || u >> 16 >= 512 || v >> 16 >= 256 ? 0 : f->dots[(v >> 16) * f->stride + (u >> 16)].pixel;
}

/* Where a number of color has its priority, its ratio and its color, by SPCTL's type */
static const struct { unsigned char priority_at, priority_bits, ratio_at, ratio_bits, color_bits; } types[16] = {
    {14, 3, 11, 7, 11}, {13, 7, 11, 3, 11}, {14, 1, 11, 7, 11}, {13, 3, 11, 3, 11},
    {13, 3, 10, 7, 10}, {12, 7, 11, 1, 11}, {12, 7, 10, 3, 10}, {12, 7, 9, 7, 9},
    {7, 1, 0, 0, 7}, {7, 1, 6, 1, 6}, {6, 3, 0, 0, 6}, {0, 0, 6, 3, 6},
    {7, 1, 0, 0, 8}, {7, 1, 6, 1, 8}, {6, 3, 0, 0, 8}, {0, 0, 6, 3, 8}};

static int              sprite_priority(const int which)
{
    return (REG(0xF0 + (which & ~1)) >> (8 * (which & 1))) & 7;
}

static unsigned int     sprite_palette(void)
{
    return ((REG(0xE6) >> 4) & 7) * 256u;
}

void                    pc_vdp2_colors(void)
{
    read_registers(current);
    read_color_ram();
}

_Bool                   pc_vdp2_sprite_color(const unsigned int pixel, unsigned int *color, int *priority)
{
    const unsigned int  control = REG(0xE0), type = control & 15, mask = (1u << types[type].color_bits) - 1;
    int                 msb;

    if ((pixel & 0x8000) && (control & 0x20))   // (its color: the caller has it already)
    {
        *priority = sprite_priority(0);
        return true;
    }
    if ((pixel & mask) == 0 || (pixel & mask) == mask - 1 || ((pixel & 0x8000) && type >= 2 && type < 8))
        return false;
    *priority = sprite_priority((int)(pixel >> types[type].priority_at) & types[type].priority_bits);
    *color = color_ram(sprite_palette() + (pixel & mask), &msb);
    return true;
}

/* What's the same for a whole line of the VDP1's frame buffer (SPCTL) */
static _Thread_local struct { int type, limit, rule, twice; unsigned int window, mask; bool mixed, marks, exact; } sprites_line;

static void             set_sprites_line(const pc_vdp1_frame *f)
{
    const unsigned int  control = REG(0xE0);

    sprites_line.window = REG(0xD4) >> 8;
    sprites_line.type = control & 15;
    sprites_line.limit = (control >> 8) & 7;
    sprites_line.rule = (control >> 12) & 3;
    sprites_line.mask = (1u << types[sprites_line.type].color_bits) - 1;
    sprites_line.mixed = control & 0x20;    // RGB pixels too
    sprites_line.marks = control & 0x10;    // the top bit: the window's shape
    sprites_line.twice = pc_mode.fine && !f->bytes && !f->turned;
    sprites_line.exact = pc_set.smooth_colors && !f->turned && !f->bytes && !f->dense;
}

/* A pixel of it: a color, or a number with a priority and a ratio in its high bits (SPCTL's type; 8 to 15: the pixels of 8
   bits, where these bits can be some of the color's too). exact: its color with 8 bits each */
static void             sprite_dot(dot *d, const unsigned int p, const unsigned int exact)
{
    const int           type = sprites_line.type, rule = sprites_line.rule, limit = sprites_line.limit;
    const unsigned int  mask = sprites_line.mask;
    int                 which = 0, ratio = 0, msb = 1;

    if ((p & 0x8000) && sprites_line.mixed)
    {
        d->color = sprites_line.exact ? exact : rgb555(p);
        d->rgb = 1;
    }
    else
    {
        const bool marked = (p & 0x8000) && !sprites_line.marks && type >= 2 && type < 8;   // the top bit: a shadow

        which = (p >> types[type].priority_at) & types[type].priority_bits;
        ratio = (p >> types[type].ratio_at) & types[type].ratio_bits;
        if ((p & mask) == 0 && !(marked && (REG(0xE2) & 0x100)))
            return;
        d->shadow = (p & mask) == mask - 1 || (p & mask) == 0 ? UNDER : marked ? ITSELF : 0;
        d->color = color_ram(sprite_palette() + (p & mask), &msb);
    }
    d->priority = sprite_priority(which);
    d->ratio = (REG(0x100 + (ratio & ~1)) >> (8 * (ratio & 1))) & 31;
    d->blend = (REG(0xEC) & 0x40) && (rule == 0 ? d->priority <= limit : rule == 1 ? d->priority == limit :
                                      rule == 2 ? d->priority >= limit : msb);
}

/* (for the card: the shape of the window is all that is needed of them) */
static void             mark_sprites(const pc_vdp1_frame *f, int y)
{
    const pc_vdp1_pixel * const from = f->dots + ((y * f->scale) + f->scale / 2) * f->stride + f->scale / 2;

    set_sprites_line(f);
    for (int x = 0; sprites_line.marks && !sprites_line.mixed && x < pc_mode.width; ++x)
        sprite_window[x] = from[x * f->scale].pixel >> 15;
}

static void             draw_sprites(const pc_vdp1_frame *f, int y)
{
    const int           s = f->scale, middle = s / 2;
    const int           start = ((pc_mode.interlace && !f->dense ? y >> 1 : y) * s + middle) * f->stride;
    const pc_vdp1_pixel *from = f->dots + start;
    unsigned short      turned[PC_MOST_WIDTH];

    set_sprites_line(f);
    if (f->turned)
        turn_sprites(f, y >> pc_mode.interlace, turned);
    for (int x = 0; x < pc_mode.width; ++x)
    {
        const int           at = (x >> sprites_line.twice) * s + middle;
        const unsigned int  p = f->turned ? turned[x] : from[at].pixel;

        if (sprites_line.marks && !sprites_line.mixed)
            sprite_window[x] = p >> 15;
        if (p != 0 && !cut_by_window(sprites_line.window, x))
            sprite_dot(&lines[SPRITE][x], p, sprites_line.exact ? from[at].exact : 0);
    }
}

/* Two colors as one: added, or a part of each (ratio: 0, nearly all of the top one, to 31, all of the one under) */
static unsigned int     mix(unsigned int top, unsigned int under, int ratio, int add)
{
    unsigned int        out = 0;

    for (int k = 0; k < 24; k += 8)
    {
        const unsigned int a = (top >> k) & 255, b = (under >> k) & 255;
        const unsigned int c = add ? a + b : (a * (unsigned int)(31 - ratio) + b * (unsigned int)(ratio + 1)) >> 5;

        out |= (c > 255 ? 255 : c) << k;
    }
    return out;
}

/* What's under a screen that lets it through, when two more are mixed under it (EXCCEN: 3 or 4 at once) */
static unsigned int     mix_under(const dot *next, const dot *third, bool line, unsigned int line_color)
{
    const bool          all = ((REG(0x0E) >> 12) & 3) == 0; // (the other modes of the color RAM: RGB dots only)
    unsigned int        c = next->color;

    if (next->blend && (all || third->rgb))
        c = mix(c, third->color, 15, 0);
    else if (next->blend && pc_set.smooth_mesh)     // (the VDP2 can't with these palettes, and its light on the ground is opaque under the shadow of a cloud)
        c = mix(c, third->color, next->ratio, 0);
    if (!line)
        return c;
    return (REG(0xEC) & 0x20) && (all || next->rgb) ? mix(line_color, c, 15, 0) : line_color;
}

/* A screen blurred sideways: each dot with the two on its left */
static unsigned int     blurred(int i, int x, unsigned int color)
{
    const unsigned int  one = x > 0 && lines[i][x - 1].priority ? lines[i][x - 1].color : color;
    const unsigned int  two = x > 1 && lines[i][x - 2].priority ? lines[i][x - 2].color : one;

    return mix(color, mix(one, two, 15, 0), 15, 0);
}

void                    pc_vdp2_mode(void)
{
    static const int    widths[4] = {320, 352, 640, 704};
    static const int    heights[4] = {224, 240, 256, 256};
    unsigned int        mode;

    read_registers(current);
    mode = REG(0);
    pc_mode.side = mode & 0xC2 ? 0 : pc_side;
    pc_mode.width = widths[mode & 3] + 2 * pc_mode.side;
    pc_mode.fine = (mode >> 1) & 1;
    pc_mode.interlace = ((mode >> 6) & 3) == 3;
    pc_mode.height = heights[(mode >> 4) & 3] << pc_mode.interlace;
}

/* The smooth mesh of the VDP1 over a pixel of the picture. offset: the color offset of the sprites (a fade to black), or
   NULL */
static unsigned int     under_veil(const unsigned int veil, const unsigned int color, const int *offset)
{
    const unsigned int  left = 256 - (veil >> 24);
    unsigned int        out = 0;

    for (int k = 0; k < 24; k += 8)
    {
        const int       more = offset != NULL ? offset[2 - k / 8] * (int)(veil >> 24) / 256 : 0;
        const int       c = (int)((veil >> k) & 255) + more;
        const unsigned int  sum = (unsigned int)(c < 0 ? 0 : c) + (((color >> k) & 255) * left >> 8);

        out |= (sum > 255 ? 255 : sum) << k;
    }
    return out;
}

/* All that's the same for the whole line, read once (the DMA can change it between two lines) */
static _Thread_local struct
{
    unsigned int        line_base, line_color, blend, with_line, line_ratio, shadowed, no_blend;
    bool                extended;
    int                 blur, count, offsets[SCREENS][3], offset_on[SCREENS], shown[SCREENS];
    dot                 back;
} now;
/* The place of a screen in the registers of a bit per screen: LNCLEN, CLOFEN, SDCTL */
static const unsigned char color_bit[SCREENS] = {6, 4, 0, 1, 2, 3, 5}, line_bit[SCREENS] = {5, 4, 0, 1, 2, 3, 7};

static unsigned int     with_offset(unsigned int color, const int offset[3])
{
    unsigned int        out = 0;

    for (int k = 0; k < 3; ++k)
    {
        const int       c = (int)(color >> (16 - 8 * k) & 255) + offset[k];

        out = out << 8 | (unsigned int)(c < 0 ? 0 : c > 255 ? 255 : c);
    }
    return out;
}

/* A dot of the picture: the two highest priorities, and how they are mixed. best: the screen on top, whose offset is to be added;
   shadow: then it is half as bright */
typedef struct { unsigned int color; int best, top, shadow, most, next; } composed;     // most: the one that its color comes from, mostly. next: the one under it

static composed         mixed(const int x)
{
    const dot           *best_dot = &now.back, *next_dot = &now.back;
    int                 best = BACK, next = BACK, shadow = 0, msb, most;
    unsigned int        color;

    /* (with equal priorities, the first screen of the list wins; priority 0: nothing there, as the back) */
    for (int n = 0; n < now.count; ++n)
    {
        const dot       *d = &lines[now.shown[n]][x];

        if (d->priority > best_dot->priority)
        {
            next = best, next_dot = best_dot;
            best = now.shown[n], best_dot = d;
        }
        else if (d->priority > next_dot->priority)
            next = now.shown[n], next_dot = d;
    }
    const int           top = best_dot->priority;

    if (best_dot->shadow == UNDER)      // not a color: what's under is half as bright
    {
        best = next, best_dot = next_dot;
        next = BACK, next_dot = &now.back;
        /* (what is under it can be mixed with the next one, as without the shadow) */
        for (int n = 0; n < now.count; ++n)
        {
            const dot   *d = &lines[now.shown[n]][x];

            if (now.shown[n] != SPRITE && now.shown[n] != best && d->priority > next_dot->priority)
                next = now.shown[n], next_dot = d;
        }
        shadow = (now.shadowed >> color_bit[best]) & 1;
    }
    else if (best_dot->shadow == ITSELF)
        shadow = 1;
    color = best_dot->color;
    most = best;
    if (best == now.blur && best_dot->blend)
        color = blurred(best, x, color);
    if (best_dot->blend && !cut_by_window(now.no_blend, x))
    {
        const int       line = (now.with_line >> line_bit[best]) & 1;
        const int       ratio = !(now.blend & 0x200) ? best_dot->ratio : line ? now.line_ratio & 31 :
                                next == BACK ? (now.line_ratio >> 8) & 31 : next_dot->ratio;
        const unsigned int inserted_color = line && best_dot->line ? color_ram(now.line_base | (best_dot->line & 127), &msb) : now.line_color;
        unsigned int    under = line ? inserted_color : next_dot->color;

        if (now.extended)
        {
            const dot   *third = &now.back;

            for (int n = 0; n < now.count; ++n)
                if (now.shown[n] != best && now.shown[n] != next && lines[now.shown[n]][x].priority > third->priority)
                    third = &lines[now.shown[n]][x];
            under = mix_under(next_dot, third, line, inserted_color);
        }
        else if (next == now.blur && !line)
            under = blurred(next, x, under);
        color = mix(color, under, ratio, now.blend & 0x100);
        if (!line && ((now.blend & 0x100) || ratio >= PARTS / 2))
            most = next;
    }
    return (composed){color, best, top, shadow, most, next};
}

static unsigned int     finished(const composed *m)
{
    const unsigned int  color = now.offset_on[m->best] ? with_offset(m->color, now.offsets[m->best]) : m->color;     // (the color offset A or B)

    return m->shadow ? (color >> 1) & 0x7F7F7F : color;
}

/* veil: of the smooth mesh over it */
static unsigned int     compose(const int x, const unsigned int veil, const int veil_priority)
{
    const composed      m = mixed(x);
    unsigned int        color = finished(&m);

    if (veil != 0 && m.top <= veil_priority && !cut_by_window(REG(0xD4) >> 8, x))
        color = under_veil(veil, color, now.offset_on[SPRITE] ? now.offsets[SPRITE] : NULL);
    return color;
}

/* What a pixel of RGB of the VDP1 becomes at the place x, most often the same for any color: asked once a dot, not for each sample */
typedef enum { AS_IT_IS, WITH_OFFSET, HIDDEN, COMPOSED } rgb_fate;

static rgb_fate         fate_of_rgb(int x)
{
    const dot           *under = &now.back;
    dot                 *const mine = &lines[SPRITE][x];

    *mine = (dot){0};
    sprite_dot(mine, 0x8000, 0);
    if (!mine->rgb)
        return COMPOSED;
    for (int n = 0; n < now.count; ++n)
        if (now.shown[n] != SPRITE && lines[now.shown[n]][x].priority > under->priority)
            under = &lines[now.shown[n]][x];
    if (mine->priority == 0 || mine->priority < under->priority)
        return under->blend ? COMPOSED : HIDDEN;
    if (mine->blend)
        return COMPOSED;
    return now.offset_on[SPRITE] ? WITH_OFFSET : AS_IT_IS;
}

/*
** For the graphics card
*/
static dot              class_dot[PC_CLASSES];
#define PROBE           32          // a color to see what becomes of it: small, two of them added are never too much

/* The class of the dots like this one. The first ones asked have theirs; when there are too many, one of the same priority */
static unsigned int     class_of(const dot *d, int *classes)
{
    int                 c = 1;

    while (c < *classes && (class_dot[c].priority != d->priority || class_dot[c].blend != d->blend || class_dot[c].ratio != d->ratio ||
                            class_dot[c].shadow != d->shadow))
        ++c;
    if (c < *classes)
        return (unsigned int)c;
    if (*classes < PC_CLASSES)
    {
        class_dot[(*classes)++] = *d;
        return (unsigned int)c;
    }
    for (c = PC_CLASSES - 1; c > 1 && class_dot[c].priority != d->priority; --c)
        ;
    return (unsigned int)c;
}

/* The numbers of the frame buffer: their colors, and their classes, the ones seen in this frame first. The class 0: the dots of RGB */
#define SPRITE_REGISTERS    0x70    // those that tell what a number is, from this one
#define SPRITE_REGISTERS_END 0x88
typedef struct { unsigned char numbers[0x10000]; unsigned int colors[2048]; unsigned char msb[2048]; unsigned short registers[SPRITE_REGISTERS_END - SPRITE_REGISTERS]; pc_settings set; } numbers_source;

static bool             put_if_new(void *had, const void *now, size_t size)
{
    if (memcmp(had, now, size) == 0)
        return false;
    memcpy(had, now, size);
    return true;
}

static void             class_numbers(const pc_vdp1_frame *f)
{
    static numbers_source had;
    static bool         known = false;
    bool                changed = !known;
    int                 classes = 1;

    changed |= put_if_new(had.numbers, f->numbers, sizeof(had.numbers));
    changed |= put_if_new(had.colors, colors, sizeof(colors));
    changed |= put_if_new(had.msb, color_msb, sizeof(color_msb));
    changed |= put_if_new(had.registers, current + SPRITE_REGISTERS, sizeof(had.registers));
    changed |= put_if_new(&had.set, &pc_set, sizeof(pc_set));
    known = true;
    if (!changed)
        return;
    memset(screens.used, 0, sizeof(screens.used));
    set_sprites_line(f);
    class_dot[0] = (dot){0};
    sprite_dot(&class_dot[0], 0x8000, 0);
    for (int first = 1; first >= 0; --first)
        for (unsigned int n = 0; n < 0x10000; ++n)
        {
            dot         d = {0};
            unsigned int c;

            if (f->numbers[n] != first)
                continue;
            if (n != 0)
                sprite_dot(&d, n, 0);
            if (!d.blend || d.shadow == UNDER)
                d.ratio = 0;            // (nothing asks for it: one class for all)
            c = d.priority == 0 && d.shadow == 0 ? PC_CLASSES : d.rgb ? 0 : class_of(&d, &classes);
            if (first && c < PC_CLASSES)
                screens.used[c] = true;
            screens.numbers[n] = c << 24 | (d.color & 0xFFFFFF);
        }
    screens.used[0] = sprites_line.mixed;
    for (int c = 0; c < PC_CLASSES; ++c)
        screens.priority[c] = class_dot[c].priority;
}

/* All that is mixed is so in proportion: two colors of the dot of a screen tell how */
static pc_card_change   change_in(int i, int x, const dot *d)
{
    dot * const         mine = &lines[i][x];
    composed            dark, bright;
    pc_card_change      change;
    float               whole = 0, more[3];

    *mine = *d;
    mine->color = 0;
    dark = mixed(x);
    mine->color = PROBE << 16 | PROBE << 8 | PROBE;
    bright = mixed(x);
    for (int k = 0; k < 3; ++k)
    {
        const int       at = 16 - 8 * k, a = (int)(dark.color >> at & 255), b = (int)(bright.color >> at & 255);
        const float     part = (float)(b - a) / PROBE;

        whole = part > whole ? part : whole;
        more[k] = (float)(a + (now.offset_on[dark.best] ? now.offsets[dark.best][k] : 0));
    }
    change.part = (short)((whole > 1 ? 1 : whole) * PC_CARD_WHOLE / (dark.shadow ? 2 : 1));
    for (int k = 0; k < 3; ++k)
        change.more[k] = (short)(more[k] * PC_CARD_MORE / (dark.shadow ? 2 : 1));
    return change;
}

/* A color as it is, without a part of the one of the VDP1. half: in a shadow */
static pc_card_change   only_added(unsigned int color, int screen, int part, bool half)
{
    pc_card_change      change = {.part = (short)(half ? part / 2 : part)};

    for (int k = 0; k < 3; ++k)
        change.more[k] = (short)(((int)(color >> (16 - 8 * k) & 255) + (now.offset_on[screen] ? now.offsets[screen][k] : 0)) * PC_CARD_MORE / (half ? 2 : 1));
    return change;
}

/* What the card draws between the dots of a rotation (the screen i) is seen where it is */
static pc_card_change   ground_of(int i, int x, const composed *m)
{
    const dot           was = lines[i][x];
    pc_card_change      change;

    if (m->best == i && !was.blend && !m->shadow && !now.offset_on[i])
        return (pc_card_change){{0, 0, 0}, PC_CARD_WHOLE};
    if (m->best != i && !lines[m->best == BACK ? i : m->best][x].blend)
        return (pc_card_change){{0, 0, 0}, 0};
    change = change_in(i, x, &was);
    lines[i][x] = was;
    return change;
}

static bool             narrow = false;     // only the screen of the game on a wide one: without 3D, it has nothing beside it

/* What there is at each place of the line without the VDP1: all that its dots become comes from it, whatever their class */
typedef struct { pc_card_change cut, hidden, shaded; unsigned int color; unsigned char top, ratio; bool is_cut, blends; } place_under;     // color: of what is there, with what it is mixed with when 3 screens can be
static _Thread_local place_under unders[PC_MOST_WIDTH];

static void             look_under(int x, const composed *m, bool cut, unsigned int color)
{
    place_under * const u = &unders[x];
    const dot * const   d = m->best == BACK ? &now.back : &lines[m->best][x];

    u->is_cut = cut;
    if (cut)
    {
        for (int k = 0; k < 3; ++k)
            u->cut.more[k] = (short)((color >> (16 - 8 * k) & 255) * PC_CARD_MORE);
        u->cut.part = 0;
        return;
    }
    u->hidden = only_added(m->color, m->best, 0, false);
    u->shaded = only_added(m->color, m->best, 0, (now.shadowed >> color_bit[m->best]) & 1);
    u->color = now.extended ? mix_under(d, m->next == BACK ? &now.back : &lines[m->next][x], false, 0) : d->color;
    u->top = (unsigned char)m->top;
    u->ratio = m->best == BACK ? (now.line_ratio >> 8) & 31 : d->ratio;
    u->blends = m->best != BACK && d->blend;
}

/* A line of what the dots of a class become. The ways of the VDP2 to mix that are seldom asked for: change_in(), far longer */

static void             changes_of(const dot *d, pc_card_change *to)
{
    const bool          usual = now.blur < 0 && !((now.with_line >> line_bit[SPRITE]) & 1) && !(now.no_blend & 0x2A);
    const bool          adds = now.blend & 0x100, by_under = now.blend & 0x200, half = d->shadow == ITSELF;
    const pc_card_change plain = only_added(0, SPRITE, PC_CARD_WHOLE, half);

    for (int x = 0; x < pc_mode.width; ++x)
    {
        const place_under * const u = &unders[x];

        if (u->is_cut)
            to[x] = u->cut;
        else if (d->priority == 0 || d->priority < u->top)
            to[x] = u->blends ? change_in(SPRITE, x, d) : u->hidden;
        else if (d->shadow == UNDER && !now.extended)
            to[x] = u->shaded;
        else if (d->shadow != UNDER && !d->blend)
            to[x] = plain;
        else if (d->shadow != UNDER && usual)
        {
            const unsigned int ratio = by_under ? u->ratio : d->ratio;
            unsigned int under = u->color;

            if (!adds)
                under = ((under & 0xFF00FF) * (ratio + 1) / PARTS & 0xFF00FF) | ((under & 0xFF00) * (ratio + 1) / PARTS & 0xFF00);
            to[x] = only_added(under, SPRITE, adds ? PC_CARD_WHOLE : (int)(PARTS - 1 - ratio) * PC_CARD_WHOLE / PARTS, half);
        }
        else
            to[x] = change_in(SPRITE, x, d);
    }
}

static struct { int width; pc_card_change had[PC_MOST_HEIGHT]; } veils;     // of each line: most often always the same

static void             line_for_card(int y, bool sprites)
{
    const int           first = y * pc_mode.width;
    pc_card_change      veil = {{0, 0, 0}, 0};
    bool                shifted = false;

    for (int x = 0; x < pc_mode.width; ++x)
    {
        const int       at = first + x;
        const bool      beside = narrow && (x < pc_mode.side || x >= pc_mode.width - pc_mode.side);
        const bool      cut = beside || !sprites || cut_by_window(sprites_line.window, x);
        composed        m;
        unsigned int    color;

        lines[SPRITE][x] = (dot){0};
        m = mixed(x);
        color = beside ? 0 : finished(&m);
        if (beside)
            screens.places[at].map = second[x].map = -1;
        screens.shifts[at] = m.most >= NBG0 && m.most <= NBG3 && !(m.most == NBG0 && (REG(0x20) & 0x20)) ? shifts[m.most - NBG0][x] : (pc_card_shift){0};
        screens.shifts[at].screen = (unsigned char)m.most;
        shifted = shifted || screens.shifts[at].x != 0 || screens.shifts[at].y != 0;
        if (finer)
        {
            const bool  other = second[x].map >= 0 && (m.best == NBG0 || screens.places[at].map < 0);

            if (other)
                screens.places[at] = second[x];
            screens.seen[at] = screens.places[at].map >= 0 ? ground_of(other ? NBG0 : RBG0, x, &m) : (pc_card_change){{0, 0, 0}, 0};
        }
        screens.empty[at] = (unsigned int)(cut ? 255 : m.top) << 24 | (color & 0xFFFFFF);
        if (!screens.even)
            look_under(x, &m, cut, color);
    }
    if (shifted)
        screens.shifted = true;
    if (screens.even)
        return;
    for (int c = 0; c < PC_CLASSES; ++c)
        if (screens.used[c])
            changes_of(&class_dot[c], &screens.change[c][first]);
    for (int k = 0; now.offset_on[SPRITE] && k < 3; ++k)
        veil.more[k] = (short)(now.offsets[SPRITE][k] * PC_CARD_MORE / 2);
    if (veils.width == pc_mode.width && memcmp(&veils.had[y], &veil, sizeof(veil)) == 0)
        return;
    veils.had[y] = veil;
    for (int x = 0; x < pc_mode.width; ++x)
        screens.change[PC_CLASSES][first + x] = veil;
}

/* Most often the registers are the same for all the lines, no screen is mixed with another one nor has its colors moved: the card finds
   by itself what the dots of the VDP1 become. Their classes: as in changes_of() */
#define SCREEN_BITS     0x1F        // of the registers of 1 bit for each screen, those that scroll
#define UNDER_BITS      0x3F        // and the back
#define OFFSET_BITS     0x7F        // and the sprites

static bool             are_even(bool same_lines)
{
    const unsigned int  layer = screens.layered ? 1u << pc_layer.screen : 0;    // (put over it all by the card)
    const unsigned int  blend = REG(0xEC) & ~layer, shadowed = REG(0xE2) & UNDER_BITS;

    if (!same_lines || (blend & (0x8000 | 0x400 | 0x200 | SCREEN_BITS)) || (REG(0x110) & OFFSET_BITS) || ((REG(0xE8) >> line_bit[SPRITE]) & 1) || ((REG(0xD6) >> 8) & 0x2A))
        return false;
    for (int c = 0; c < PC_CLASSES; ++c)
    {
        const dot * const d = &class_dot[c];
        const float     whole = d->shadow == ITSELF ? 0.5f : 1;
        pc_card_class * const k = &screens.classes[c];

        if (!screens.used[c])
            continue;
        *k = (pc_card_class){d->priority, whole, 0, 0};
        if (d->shadow == UNDER)
        {
            if (shadowed != 0 && shadowed != UNDER_BITS)
                return false;
            k->part = 0;
            k->under = shadowed != 0 ? 0.5f : 1;
        }
        else if (d->blend && (blend & 0x100))
            k->under = whole;
        else if (d->blend)
        {
            k->part = whole * (float)(PARTS - 1 - d->ratio) / PARTS;
            k->under = whole * (float)(d->ratio + 1) / PARTS;
        }
    }
    return true;
}

#define NIGHT           0.8f        // of the light of the day
static float            part_of(unsigned int class)
{
    const unsigned int  there = screens.empty[(pc_mode.height / 2) * pc_mode.width + pc_mode.width / 2] >> 24;

    if (screens.even)
        return screens.used[class] && screens.classes[class].priority > 0 && screens.classes[class].priority >= (float)there ? screens.classes[class].part : 0;
    return screens.used[class] ? (float)screens.change[class][(pc_mode.height / 2) * pc_mode.width + pc_mode.width / 2].part / PC_CARD_WHOLE : 0;
}

_Bool                   pc_vdp2_layer_adds(void) { return pc_layer.screen >= 0 && (pc_get16(PC_AT(0x25F800EC)) & (0x100 | 1u << pc_layer.screen)) == (0x100 | 1u << pc_layer.screen); }

_Bool                   pc_vdp2_night(void)
{
    return by_card && screens.used[0] && part_of(0) < NIGHT;
}

#define SKY_PART        4           // the top of the picture: one part in so many
#define SKY_STEP        7           // one dot in so many

float                   pc_vdp2_sky(void)
{
    const int           dots = pc_mode.width * pc_mode.height / SKY_PART;
    unsigned int        sum = 0, n = 0;

    for (int at = 0; by_card && at < dots; at += SKY_STEP, ++n)
    {
        const unsigned int c = screens.empty[at];

        sum += (c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255);
    }
    return n > 0 ? (float)sum / (float)n / 2550 : 0;
}

/* The color of the sky far away: the lower half of the same part */
void                    pc_vdp2_far_color(float color[3])
{
    const int           dots = pc_mode.width * pc_mode.height / SKY_PART;
    float               n = 0;

    color[0] = color[1] = color[2] = 0;
    for (int at = dots / 2; by_card && at < dots; at += SKY_STEP, ++n)
        for (int k = 0; k < 3; ++k)
            color[k] += (float)(screens.empty[at] >> (16 - 8 * k) & 255) / 255;
    for (int k = 0; k < 3 && n > 0; ++k)
        color[k] /= n;
}

/* A round white spot, all of it in the sky: a cloud isn't round */
#define WHITE           238         // each color, at least
#define LEAST_SUN       6           // dots across
#define MOST_SUN        48
#define NO_HOLE         0.95f
#define ROUND_LEAST     0.70f       // of its square: 0.79 for a disc
#define ROUND_MOST      0.90f
#define MOST_DOTS       (PC_MOST_FINE)

static bool             is_white(int at)
{
    const unsigned int  c = screens.empty[at];

    return (c >> 16 & 255) >= WHITE && (c >> 8 & 255) >= WHITE && (c & 255) >= WHITE;
}

_Bool                   pc_vdp2_painted_sun(float *x, float *y)
{
    static unsigned char looked[MOST_DOTS];
    static int          todo[MOST_DOTS];
    const int           width = pc_mode.width, height = pc_mode.height * 2 / 3;

    const int           least = LEAST_SUN << pc_mode.fine, most = MOST_SUN << pc_mode.fine;

    if (!by_card)
        return false;
    memset(looked, 0, (size_t)(width * height));
    for (int start = 0; start < width * height; ++start)
    {
        int             left = width, right = 0, top = height, bottom = 0, own = 0, waiting = 0;

        if (looked[start] || !is_white(start))
            continue;
        todo[waiting++] = start;
        looked[start] = 1;
        while (waiting > 0)
        {
            const int   at = todo[--waiting], i = at % width, j = at / width;
            const int   beside[4] = {i > 0 ? at - 1 : at, i < width - 1 ? at + 1 : at, j > 0 ? at - width : at, j < height - 1 ? at + width : at};

            ++own;
            left = i < left ? i : left, right = i > right ? i : right;
            top = j < top ? j : top, bottom = j > bottom ? j : bottom;
            for (int k = 0; k < 4; ++k)
                if (!looked[beside[k]] && is_white(beside[k]))
                {
                    looked[beside[k]] = 1;
                    todo[waiting++] = beside[k];
                }
        }
        const int       wide = right - left + 1, high = bottom - top + 1;
        const float     round = (float)own / (float)(wide * high);

        if (wide < least || high < least || wide > most || high > most || abs(wide - high) * 6 > wide + high ||
            left == 0 || top == 0 || right == width - 1 || bottom == height - 1 || round < ROUND_LEAST || round > ROUND_MOST)
            continue;
        int             across = 0;     // of its lines, from their first white dot to their last

        for (int j = top; j <= bottom; ++j)
        {
            int         first = left, last = right;

            while (first < last && !is_white(j * width + first))
                ++first;
            while (last > first && !is_white(j * width + last))
                --last;
            across += last - first + 1;
        }
        if ((float)own < (float)across * NO_HOLE)       // (a letter: 0, O)
            continue;
        *x = (float)(left + right + 1) / 2;
        *y = (float)(top + bottom + 1) / 2;
        return true;
    }
    return false;
}

#define FINE_PART       2           // a dot of a fine mode is one of 2 across a dot of the usual ones, both ways
#define MOST_ONE_WAY    3           // when it is so one way only: the room there is for the picture

/* The settings. In a fine mode, only the card draws finer than the Saturn. The processor has no more than PC_MOST_SCALE for both together: the samples give way. (The card has them all) */
int                     pc_vdp2_scale(int *samples)
{
    const bool          finer_mode = pc_mode.fine || pc_mode.interlace, plain = finer_mode && !pc_card_there();
    const int           most = pc_set.resolution;
    const int           dots = plain ? 1 : pc_mode.fine && pc_mode.interlace ? (most + FINE_PART - 1) / FINE_PART : finer_mode && most > MOST_ONE_WAY ? MOST_ONE_WAY : most;

    *samples = plain ? 1 : pc_set.antialiasing;
    while (!pc_card_there() && dots * *samples > PC_MOST_SCALE)
        --*samples;
    return dots;
}

/* A line of the Saturn as `dots` lines, each dot made of samples x samples ones. The screens of the VDP2 have the same color all
   over a dot, only what comes from the VDP1 is finer */
static void             fine_line(const pc_vdp1_frame *f, const int y, unsigned int *to, const int dots, const int samples, const bool veiled,
                                  const bool sprites)
{
    const int           width = pc_mode.width * dots, all = dots * samples, count = samples * samples;
    int                 place[PC_MOST_SCALE];   // of a sample in a dot of the frame buffer (its scale can be the one before)

    for (int k = 0; k < all; ++k)
        place[k] = k * f->scale / all;
    for (int x = 0; x < pc_mode.width; ++x)
    {
        const bool      cut = !sprites || cut_by_window(sprites_line.window, x);
        const pc_vdp1_pixel * const corner = &f->dots[y * f->scale * f->stride + x * f->scale];
        const rgb_fate  fate = sprites_line.mixed ? fate_of_rgb(x) : COMPOSED;
        unsigned int    had_pixel = 0, had_exact = 0, had_veil = 0, color = 0, empty;

        lines[SPRITE][x] = (dot){0};
        color = empty = compose(x, 0, 0);
        for (int j = 0; j < dots; ++j)
            for (int i = 0; i < dots; ++i)
            {
                unsigned int sum[3] = {0, 0, 0};

                for (int n = 0; n < count; ++n)
                {
                    const pc_vdp1_pixel *from = corner + place[j * samples + n / samples] * f->stride + place[i * samples + n % samples];
                    const unsigned int p = cut ? 0 : from->pixel, veil = veiled ? from->veil : 0;
                    unsigned int shown;

                    if (veil == 0 && p == 0)
                        shown = empty;
                    else if (veil == 0 && (p & 0x8000) && fate != COMPOSED)
                    {
                        shown = fate == HIDDEN ? empty : sprites_line.exact ? from->exact : rgb555(p);
                        if (fate == WITH_OFFSET)
                            shown = with_offset(shown, now.offsets[SPRITE]);
                    }
                    else
                    {
                        const unsigned int exact = sprites_line.exact && p != 0 ? from->exact : 0;

                        if (p != had_pixel || exact != had_exact || veil != had_veil)
                        {
                            lines[SPRITE][x] = (dot){0};
                            if (p != 0)
                                sprite_dot(&lines[SPRITE][x], p, exact);
                            color = compose(x, veil, from->veil_priority);
                            had_pixel = p, had_exact = exact, had_veil = veil;
                        }
                        shown = color;
                    }
                    if (from->shines >> PC_SEEN_SHIFT)
                    {
                        const unsigned int bits = pc_seen_bits(from->shines >> PC_SEEN_SHIFT);

                        shown = (shown & bits) | (empty & ~bits);
                    }
                    sum[0] += shown >> 16;
                    sum[1] += shown >> 8 & 255;
                    sum[2] += shown & 255;
                }
                if (count > 1)
                    for (int k = 0; k < 3; ++k)
                        sum[k] /= (unsigned int)count;
                to[j * width + x * dots + i] = sum[0] << 16 | sum[1] << 8 | sum[2];
            }
    }
}

/* The glow (pc_effects.c) over a line of the Saturn, drawn as `dots` lines: a point of it for 2 dots, and evenly between them */
static void             add_glow(int y, unsigned int *to, int dots)
{
    const int           wide = pc_mode.width / 2, high = pc_mode.height / 2, step = 256 / (2 * dots);

    for (int j = 0; j < dots; ++j)
    {
        const int       at_y = (y * dots + j) * step + step / 2 - 128, top = at_y < 0 ? 0 : at_y >> 8, part_y = at_y < 0 ? 0 : at_y & 255;
        const unsigned char (*above)[4] = pc_glow[top], (*under)[4] = pc_glow[top + 1 < high ? top + 1 : top];

        for (int x = 0; x < pc_mode.width * dots; ++x, ++to)
        {
            const int   at_x = x * step + step / 2 - 128, left = at_x < 0 ? 0 : at_x >> 8, part_x = at_x < 0 ? 0 : at_x & 255;
            const int   right = left + 1 < wide ? left + 1 : left;
            unsigned int out = 0;

            for (int k = 0; k < 3; ++k)
            {
                const int   light = ((above[left][k] * (256 - part_x) + above[right][k] * part_x) * (256 - part_y) +
                                     (under[left][k] * (256 - part_x) + under[right][k] * part_x) * part_y) >> 18;
                const int   c = (int)(*to >> (16 - 8 * k) & 255), sum = c + light * (255 - c) / 255;

                out = out << 8 | (unsigned int)sum;
            }
            *to = out;
        }
    }
}

typedef struct { const pc_vdp1_frame *sprites; unsigned int *picture; const char *only; bool same; } picture_job;

/* A line of the picture: a line of each screen that's on, then its dots */
static void             draw_line(const picture_job *job, int y)
{
    const pc_vdp1_frame * const sprites = job->sprites;
    const char * const  only = job->only;
    static const signed char blur_screen[8] = {SPRITE, RBG0, NBG0, -1, NBG1, NBG2, NBG3, -1};
    int                 msb, samples;
    const int           dots = pc_vdp2_scale(&samples);
    const bool          with_sprites = only == NULL || strchr(only, letters[SPRITE]);
    unsigned int * const picture = job->picture + (size_t)y * (size_t)(pc_mode.width * dots * dots);

    while (dots * samples > PC_MOST_SCALE)      // (a frame that the processor has drawn: it has no more)
        --samples;
    registers = of_lines[job->same ? 0 : y];
    memset(sprite_window, 0, sizeof(sprite_window));
    {
        const unsigned int  back = (reg32(0xAC) & 0x7FFFF) * 2 + ((REG(0xAC) & 0x8000) ? (unsigned int)y * 2 : 0);
        const unsigned int  inserted = (reg32(0xA8) & 0x7FFFF) * 2 + ((REG(0xA8) & 0x8000) ? (unsigned int)y * 2 : 0);
        const bool          both = (REG(0x20) & 0x30) == 0x30;      // RBG0 and RBG1: nothing left for the other screens

        if (!(REG(0) & 0x8000))     // the display is off
        {
            memset(picture, 0, (size_t)(pc_mode.width * dots * dots) * sizeof(*picture));
            registers = current;
            return;
        }
        now.line_base = vram16(inserted) & 0x780;
        now.line_color = color_ram(vram16(inserted) & 0x7FF, &msb);
        now.blend = REG(0xEC);
        now.with_line = REG(0xE8);
        now.line_ratio = REG(0x10E);
        now.shadowed = REG(0xE2);
        now.no_blend = REG(0xD6) >> 8;      // the window where nothing is mixed
        now.extended = (now.blend & 0x400) && !pc_mode.fine;
        now.blur = (now.blend & 0x8000) && !pc_mode.fine ? blur_screen[(now.blend >> 12) & 7] : -1;
        now.back = (dot){.color = rgb555(vram16(back)), .rgb = 1};
        now.count = 0;
        set_windows(y);
        for (int i = 0; i < SCREENS; ++i)
        {
            const unsigned int at = 0x114 + ((REG(0x112) >> color_bit[i]) & 1 ? 6 : 0);

            now.offset_on[i] = (REG(0x110) >> color_bit[i]) & 1;
            for (unsigned int k = 0; k < 3; ++k)            // red, green, blue
                now.offsets[i][k] = extend(REG(at + 2 * k), 9);
        }
        for (int x = 0; finer && x < pc_mode.width; ++x)
            screens.places[y * pc_mode.width + x].map = second[x].map = -1;
        /* The screens that are on, in their order: the others cost nothing */
        for (int i = 0; i < BACK; ++i)
        {
            const int on = i == SPRITE ? 1 : i == RBG0 ? (REG(0x20) >> 4) & 1 : (REG(0x20) >> (i - NBG0)) & 1;

            if (by_card && screens.layered && i == NBG0 + pc_layer.screen)      // (the card has it, as fine as the 3D)
                continue;
            if ((!on && !(i == NBG0 && (REG(0x20) & 0x20))) || (both && i > NBG0) || (only && !strchr(only, letters[i])))
                continue;
            memset(lines[i], 0, (size_t)pc_mode.width * sizeof(lines[i][0]));
            now.shown[now.count++] = i;
            if (i == SPRITE && by_card)
                mark_sprites(sprites, y);
            else if (i == SPRITE)
                draw_sprites(sprites, y);
            else if (i == RBG0)
                draw_rbg0(y);
            else if (i == NBG0 && (REG(0x20) & 0x20))
                draw_rbg1(y);
            else
                draw_nbg(i - NBG0, y);
        }
        const int           veil_line = ((y >> pc_mode.interlace) * sprites->scale + sprites->scale / 2) * sprites->stride + sprites->scale / 2;
        const bool          veiled = pc_set.smooth_mesh && !sprites->dense && !sprites->turned && !sprites->bytes && with_sprites;

        if (by_card)
            line_for_card(y, with_sprites);
        else if (dots * samples > 1 && !sprites->turned && !sprites->bytes && !sprites->dense && !pc_mode.fine && !pc_mode.interlace)
            fine_line(sprites, y, picture, dots, samples, veiled, with_sprites);
        else
            for (int x = 0; x < pc_mode.width; ++x)
            {
                const int   at = veil_line + (x >> pc_mode.fine) * sprites->scale;
                const unsigned int color = compose(x, veiled ? sprites->dots[at].veil : 0, sprites->dots[at].veil_priority);

                for (int k = 0; k < dots * dots; ++k)
                    picture[k / dots * pc_mode.width * dots + x * dots + k % dots] = color;
            }
        if (pc_glows && !by_card && !sprites->on_card && with_sprites && !sprites->turned)
            add_glow(y, picture, dots);
    }
    registers = current;
}

/* (a band is a few lines, each thread takes one in turn: a picture is often heavier at the bottom) */
#define BAND            8

static void             draw_bands(int part, int parts, const void *data)
{
    for (int y = 0; y < pc_mode.height; ++y)
        if (y / BAND % parts == part)
            draw_line(data, y);
}

/*
** The text of jo_printf(). Its cells are found by what is in them, or by their place for a font that a game has put there instead
*/
#define ENTRIES         0x10000     // of a map of 1 word
#define CODES           16
typedef struct { unsigned char known, letter, code, border; const pc_font *font; } entry_letter;     // font: of the game, NULL: of the engine

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
const unsigned char     *__jo_vdp2_get_printf_glyph(const char c);     // vdp2.c of the engine
#endif

const unsigned char     *pc_glyph(int letter)
{
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    return __jo_vdp2_get_printf_glyph((char)letter);
#else
    static const unsigned char none[PC_GLYPH];

    (void)letter;
    return none;
#endif
}

static bool             is_letter(int n, int x, int y)
{
    const pc_card_text * const text = &screens.text;
    const int           column = (x >> 3) - text->first_column, line = (y >> 3) - text->first_line;

    return text->on && by_card && n == text->screen && column >= 0 && column < PC_TEXT_COLUMNS && line >= 0 && line < PC_TEXT_LINES && text->cells[0][line][column] != 0;
}

/* (an entry of 1 word: see character()) */
static entry_letter     letter_of_game(int n, const screen *s, unsigned int entry)
{
    const unsigned int  extra = s->pattern & 31;
    const bool          flips = !(s->pattern & 0x4000) && (entry & 0xC00);
    const unsigned int  number = s->pattern & 0x4000 ? (entry & 0xFFF) | (extra & 28) << 10 : (entry & 0x3FF) | extra << 10;
    int                 letter;
    const pc_font * const f = flips ? NULL : pc_font_of_cell(s->colors == 0 ? 0 : n, s->colors == 0, number, &letter);

    if (f == NULL || !f->good)
        return (entry_letter){1, 0, 0, 0, NULL};
    return (entry_letter){1, f->letters[letter], 0, f->second, f};
}

/* The letter that a cell is, its color, and the one around it (jo_set_printf_outline()) */
static entry_letter     letter_of(int n, const screen *s, unsigned int entry)
{
    unsigned char       dots[CODES][PC_GLYPH] = {{0}};
    const entry_letter  other = letter_of_game(n, s, entry);
    int                 count = 0, codes[2] = {0, 0};
    texel               t;

    if (s->colors != 0 || (other.font != NULL && other.font->turn != 0))
        return other;
    for (int y = 0; y < PC_GLYPH; ++y)
        for (int x = 0; x < PC_GLYPH; ++x)
            if (character(s, entry, 0, x, y, &t))
                dots[t.code][y] |= (unsigned char)(0x80 >> x);
    for (int c = 1; c < CODES; ++c)
    {
        static const unsigned char none[PC_GLYPH];

        if (memcmp(dots[c], none, PC_GLYPH) == 0)
            continue;
        if (count == 2)
            return other;
        codes[count++] = c;
    }
    for (int k = 0; k < count; ++k)
        for (int c = PC_FIRST_GLYPH; c <= PC_LAST_GLYPH; ++c)
            if (memcmp(dots[codes[k]], pc_glyph(c), PC_GLYPH) == 0)
                return (entry_letter){1, (unsigned char)c, (unsigned char)codes[k], (unsigned char)(count == 2 ? codes[1 - k] : 0), NULL};
    return other;
}

/* Only where nothing special is asked of the screen: all its lines the same, no window, no mix */
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
# define HAS_PRINTF     true
#else
# define HAS_PRINTF     false        // (jo_vdp2_set_nbg2_8bits_font() goes without it)
#endif
static bool             can_be_text(int n, const screen *s, const scrolled *here)
{
    const int           priority = (REG(0xF8 + 2 * (n >> 1)) >> (8 * (n & 1))) & 7;
    const unsigned int  window = REG(0xD0 + 2 * (n >> 1)) >> (8 * (n & 1)), bit = 1u << n;

    return priority > 0 && (REG(0x20) & bit) && !(n == 0 && (REG(0x20) & 0x20)) && !s->bitmap && !s->opaque && !s->big && s->colors == (n >= 2 && pc_font_has_cells(n)) && (HAS_PRINTF || s->colors != 0) && (s->pattern & 0x8000) &&
           !(window & 0x2A) && !(REG(0xEC) & bit) && !(REG(0xE8) & bit) && ((REG(0xEA) >> (2 * n)) & 3) == 0 && mosaic_width(n) == 1 &&
           mosaic_height(n) == 1 << pc_mode.interlace && here->columns == 0 && (n >= 2 || !((REG(0x9A) >> (8 * n)) & 0x0E)) && here->step_x > 0 && here->step_y > 0 &&
           !((REG(0x20) & 0x10) && (int)(REG(0xFC) & 7) == priority);
}

/* The number of the shades of these colors, + 1. 0: too many */
static unsigned int     shade_of(pc_card_text *text, int *count, const pc_font *f, unsigned int from, const int more[3])
{
    unsigned int        shade[PC_TEXT_SHADE_ROWS];
    int                 n = 0, msb;

    for (int y = 0; y < PC_TEXT_SHADE_ROWS; ++y)
        shade[y] = with_offset(color_ram(from + f->rows[y], &msb), more);
    while (n < *count && memcmp(text->shades[n], shade, sizeof(shade)) != 0)
        ++n;
    if (n == PC_TEXT_SHADES)
        return 0;
    memcpy(text->shades[n], shade, sizeof(shade));
    *count = n == *count ? n + 1 : *count;
    return (unsigned int)n + 1;
}

/* The registers that a text depends on don't change from a line to the next (a game can change others: a sky, a ground) */
static bool             has_even_lines(bool same)
{
    static const struct { int first, last; } used[] = {{0x20, 0x4E}, {0x70, 0x9A}, {0xD0, 0xD6}, {0xE4, 0xFC}, {0x110, 0x11E}};

    for (int y = 1; !same && y < pc_mode.height; ++y)
        for (size_t i = 0; i < sizeof(used) / sizeof(used[0]); ++i)
            if (memcmp(&of_lines[y][used[i].first / 2], &of_lines[0][used[i].first / 2], (size_t)(used[i].last - used[i].first + 2)) != 0 && !(pc_mode.interlace && (y & 1)))
                return false;
    return true;
}

static void             find_text(bool wanted)
{
    static entry_letter known[ENTRIES];
    pc_card_text * const text = &screens.text;

    text->on = false;
    if (!wanted)
        return;
    for (int n = 0; n < 4 && !text->on; ++n)
    {
        const screen    s = screen_of(n);
        scrolled        next;
        const scrolled  here = scroll_now(n, 0, &s, &next);
        const unsigned int offsets = 0x114 + (REG(0x112) >> n & 1 ? 6 : 0);
        int             more[3] = {0, 0, 0}, msb, shades = 0;

        if (!can_be_text(n, &s, &here))
            continue;
        for (unsigned int k = 0; k < 3 && (REG(0x110) >> n & 1); ++k)
            more[k] = extend(REG(offsets + 2 * k), 9);
        memset(known, 0, sizeof(known));
        memset(text->cells, 0, sizeof(text->cells));
        memset(text->shades, 0, sizeof(text->shades));
        text->screen = n;
        text->priority = (REG(0xF8 + 2 * (n >> 1)) >> (8 * (n & 1))) & 7;
        text->first_column = here.x >> 19;
        text->first_line = here.y >> 19;
        text->left = -(float)(here.x & 0x7FFFF) / (float)here.step_x;
        text->top = -(float)(here.y & 0x7FFFF) / (float)here.step_y;
        text->wide = (float)(PC_GLYPH << 16) / (float)here.step_x;
        text->high = (float)(PC_GLYPH << 16) / (float)here.step_y;
        for (int y = 0; y < PC_TEXT_LINES && text->top + (float)y * text->high < (float)pc_mode.height; ++y)
            for (int x = 0; x < PC_TEXT_COLUMNS && text->left + (float)x * text->wide < (float)pc_mode.width; ++x)
            {
                const unsigned int entry = vram16(entry_of(&s, (text->first_column + x) * PC_GLYPH, (text->first_line + y) * PC_GLYPH));
                entry_letter * const l = &known[entry];

                if (!l->known)
                    *l = letter_of(n, &s, entry);
                if (l->letter == 0)
                    continue;
                const unsigned int from = s.offset + (s.colors == 0 ? ((entry >> 12) | ((s.pattern >> 5) & 7) << 4) * CODES : (entry >> 12 & 7) << 8);

                if (l->font != NULL)
                {
                    const unsigned int shade = shade_of(text, &shades, l->font, from, more);

                    if (shade == 0)
                        continue;
                    text->cells[2][y][x] = shade << 16 | (unsigned int)l->font->weights[l->letter] << 8 | (unsigned int)l->font->turn;
                }
                text->cells[0][y][x] = (unsigned int)l->letter << 24 | with_offset(color_ram(from + l->code, &msb), more);
                text->cells[1][y][x] = l->border != 0 ? (l->font != NULL && l->font->seconds == PC_FONT_SHADOW ? PC_TEXT_SHADOW : PC_TEXT_BORDER) << 24 | with_offset(color_ram(from + l->border, &msb), more) : 0;
                text->on = true;
            }
    }
}

/* How the VDP2 mixes the transparency layer (transparency.c) with what is under it */
static void             look_at_layer(bool alone)
{
    const int           n = pc_layer.screen;

    screens.layered = !alone && !pc_mode.fine && n >= 0 && (REG(0x20) >> n & 1) && !(n == 0 && (REG(0x20) & 0x20));
    if (!screens.layered)
        return;
    const bool          mixes = REG(0xEC) >> n & 1, adds = REG(0xEC) & 0x100;
    const int           ratio = REG(0x108) >> (8 * n) & 31;
    const unsigned int  at = 0x114 + (REG(0x112) >> n & 1 ? 6 : 0);

    screens.layer_priority = REG(0xF8) >> (8 * n) & 7;
    screens.layer_part = !mixes || adds ? 1 : (float)(31 - ratio) / 32;
    screens.under_part = !mixes ? 0 : adds ? 1 : (float)(ratio + 1) / 32;
    for (unsigned int k = 0; k < 3; ++k)
        screens.layer_more[k] = (REG(0x110) >> n & 1) ? (float)extend(REG(at + 2 * k), 9) / 255 : 0;
}

/* The picture. only: the letters of the screens to show (--only), NULL: all */
static void             draw_lines(const pc_vdp1_frame *sprites, unsigned int *picture, const char *only)
{
    picture_job         job = {sprites, picture, only, true};
    int                 samples;
    pc_hblank_kind      did = PC_HBLANK_NOTHING;

    read_registers(current);
    read_color_ram();
    if (by_card)
        class_numbers(sprites);
    finer = by_card && pc_set.resolution > 1 && (REG(0x20) & 0x30);
    if (by_card)
        screens.ground = finer;
    if (by_card)
        look_at_layer(only != NULL);
    if (finer)
        memcpy(screens.colors, colors, sizeof(screens.colors));
    screens.shifted = false;
    for (int i = 0; i < 2; ++i)
        between.turns[i] = between.on && (REG(0x20) & 0x30) == 0x10 && turns_on(i);
    screens.turned = between.turns[0] && between.turns[1];
    /* The registers of each line first, with what the DMA changes in them. If it changes something else, line after line then */
    for (int y = 0; y < pc_mode.height; ++y)
    {
        if (y == 0 || did != PC_HBLANK_NOTHING)
            read_registers(of_lines[y]);
        if (pc_mode.interlace && !(y & 1))      // (a line of the TV is 2 of the picture: one each time)
            continue;
        did = pc_hblank();
        if (did == PC_HBLANK_NOTHING && y <= 1)
            break;
        job.same = false;
        if (did == PC_HBLANK_NOTHING)           // (it has ended: the registers stay as they are)
            did = PC_HBLANK_REGISTERS;
        if (did == PC_HBLANK_OTHER)
        {
            veils.width = 0;
            screens.even = false;
            screens.text.on = false;
            for (int k = y - pc_mode.interlace; k <= y; ++k)
                draw_line(&job, k);
            for (++y; y < pc_mode.height; ++y)
            {
                read_registers(of_lines[y]);
                read_color_ram();
                draw_line(&job, y);
                if (!pc_mode.interlace || (y & 1))
                    pc_hblank();
            }
            return;
        }
    }
    find_text(by_card && only == NULL && pc_set.smooth_text && pc_vdp2_scale(&samples) * samples > 1 && has_even_lines(job.same));
    screens.even = by_card && are_even(job.same);
    pc_parallel(draw_bands, &job);
    if (by_card && !screens.even)
        veils.width = pc_mode.width;
}

/* A perspective goes farther and farther in the map; the table of a game (a mirror ball) can go from a copy of a picture to another
   at each dot: far in the map, but near in the picture that goes on at its other side */
#define FAR_STEP        64          // texels
#define NEAR_STEP       16
#define FEW             8           // one in so many: by chance
#define LOOKED_AT       3           // one dot in so many

static float            around(float step, int size)
{
    return fabsf(step - (float)size * floorf(step / (float)size + 0.5f));
}

static bool             places_jump(void)
{
    int                 far = 0, near = 0;

    for (int at = 0; at < pc_mode.width * (pc_mode.height - 1); at += LOOKED_AT)
    {
        const pc_card_place *a = &screens.places[at], *b = &screens.places[at + pc_mode.width];
        const float     u = b->u - a->u, v = b->v - a->v;

        if (a->map < 0 || a->map != b->map || (fabsf(u) < FAR_STEP && fabsf(v) < FAR_STEP))
            continue;
        const pc_card_map *m = &screens.maps[(int)a->map];

        ++far;
        near += around(u, m->bitmap ? m->width : 512 * m->pages_x * m->side) < NEAR_STEP && around(v, m->bitmap ? m->height : 512 * m->pages_y * m->side) < NEAR_STEP;
    }
    return near * FEW > far;
}

/* For the card, all that comes from the screens is the same as for the last picture when the memories and the registers are: most often,
   a game changes them once for the 2 or 3 pictures that its frame lasts */
#define COUNTERS        2           // the registers that tell where the beam is, from this one
#define AFTER_COUNTERS  6
typedef struct
{
    unsigned char       memory[PC_VDP2_VRAM_SIZE], colors[PC_COLOR_RAM_SIZE];
    unsigned short      registers[REGISTERS];
    pc_screen_mode      mode;
    pc_settings         set;
    pc_layer_place      layer;
    unsigned int        serial;
    const void          *dots;
    bool                narrow, known;
    unsigned char       between[sizeof(between)];
} screens_source;

static bool             screens_changed(const pc_vdp1_frame *sprites, bool usual)
{
    static screens_source had;
    unsigned short      now[REGISTERS];
    bool                changed = !had.known;

    had.known = usual && by_card && !pc_hblank_waited();
    if (!had.known)
        return true;
    read_registers(now);
    for (int i = COUNTERS; i < AFTER_COUNTERS; ++i)
        now[i] = 0;
#define NEW(FIELD, NOW) changed |= put_if_new(&had.FIELD, NOW, sizeof(had.FIELD))
    NEW(memory, PC_VDP2_VRAM);
    NEW(colors, COLOR_RAM);
    NEW(registers, now);
    NEW(mode, &pc_mode);
    NEW(set, &pc_set);
    NEW(layer, &pc_layer);
    NEW(serial, &sprites->serial);
    NEW(dots, &sprites->dots);
    NEW(narrow, &narrow);
    NEW(between, &between);
    return changed;
}

static bool             can_card(const pc_vdp1_frame *sprites)
{
    return pc_card_there() && (pc_get16(PC_AT(0x25F80000)) & 0x8000) && sprites->on_card &&
           sprites->width == pc_mode.width && sprites->height == pc_mode.height;
}

/* The shape of the window that the sprites draw is one of dots too */
_Bool                   pc_vdp2_needs_dots(const pc_vdp1_frame *sprites)
{
    return !can_card(sprites) || (pc_get16(PC_AT(0x25F800E0)) & 0x30) == 0x10;
}

/* (a frame drawn before the game changed its screen mode has another size: the one of the processor then. The same if the card fails) */
/* What the engine keeps for the next picture (vdp2.c of the engine): false when nothing of the VDP2 changes with it */
static bool             next_screens(void)
{
    static unsigned short kept[REGISTERS];

    for (unsigned int i = 0; i < REGISTERS; ++i)
        memcpy(&kept[i], PC_AT(0x25F80000 + i * 2), sizeof(kept[i]));
    memcpy(between.turned, VRAM + ((((unsigned int)pc_get16(PC_AT(0x25F800BC)) << 16 | pc_get16(PC_AT(0x25F800BE))) & 0x7FFFE) << 1 & ~0xFFu), sizeof(between.turned));
    if (!__jo_pc_next_screens(kept, between.turned))
        return false;
    for (unsigned int i = 0; i < REGISTERS; ++i)
        between.registers[i] = pc_get16((const unsigned char *)&kept[i]);
    return true;
}

/* Whether something can move between this picture and the next one. Not when the rotation screen waits for its other table: the sprites
   would leave it */
_Bool                   pc_vdp2_moves_between(void)
{
    rotation            here, there;
    int                 which;

    read_registers(current);
    registers = current;
    which = REG(0xB0) & 3;
    if (!(REG(0x20) & 0x10) || !next_screens())
        return true;
    for (int i = which == 1; i <= (which != 0); ++i)
    {
        set_rotation(&here, i, pc_mode.height / 2);
        there = next_rotation(i, pc_mode.height / 2);
        if (is_table_changed(&here, &there))
            return false;
    }
    return true;
}

void                    pc_vdp2_draw(const pc_vdp1_frame *sprites, float part, unsigned int *picture, const char *only)
{
    double              started = pc_milliseconds();
    int                 samples;
    bool                drawn;

    by_card = can_card(sprites);        // (asked before the threads: the first time, it opens the card)
    narrow = pc_mode.side > 0 && !sprites->has_3d;
    if (!by_card)
        pc_card_forget();
    between.part = part;
    between.on = part > 0 && next_screens();
    screens.same = !screens_changed(sprites, only == NULL);
    if (!screens.same)
        draw_lines(sprites, picture, only);
    if (!screens.same && by_card && finer && places_jump())
        screens.ground = 2;
    pc_part_done(PC_PART_SCREENS, started);
    started = pc_milliseconds();
    drawn = by_card && pc_card_picture(sprites->number, &screens, picture, pc_vdp2_scale(&samples));
    pc_part_done(PC_PART_CARD, started);
    if (by_card && !drawn)
    {
        by_card = false;
        draw_lines(sprites, picture, only);
    }
}


void                    pc_vdp2_trace(void)
{
    fprintf(stderr, "VDP2:");
    for (unsigned int i = 0; i < 0x120; i += 2)
        fprintf(stderr, "%s%04X", i % 32 == 0 ? "\n  " : " ", REG(i));
    fprintf(stderr, "\n");
}
