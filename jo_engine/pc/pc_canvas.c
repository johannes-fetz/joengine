/** @file pc_canvas.c
 *  @brief What the menu is drawn with: flat shapes with smooth sides, letters, a picture of the makers of the game
 *
 *  In the dots of the screen, by the processor: nothing of it is made bigger after. Nothing of a system nor of SDL here.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

#define FULL            255
static unsigned int     *canvas;
static int              across, down;           // its dots
static float            fine;                   // dots of a place

void                    pc_canvas_start(unsigned int *to, int width, int height, float dots_of_place)
{
    canvas = to;
    across = width;
    down = height;
    fine = dots_of_place;
}

void                    pc_canvas_clear(void) { memset(canvas, 0, (size_t)across * (size_t)down * sizeof(*canvas)); }

/* A color over what is there, which lets the game be seen: 0xAARRGGBB. part: 0 to FULL */
static unsigned int     over(unsigned int under, unsigned int color, unsigned int part)
{
    const unsigned int  alpha = part + (under >> 24) * (FULL - part) / FULL;
    unsigned int        out = alpha << 24;

    for (int k = 0; alpha != 0 && k < 24; k += 8)
        out |= ((color >> k & 255) * part + (under >> k & 255) * ((under >> 24) * (FULL - part) / FULL)) / alpha << k;
    return out;
}

/* covers: 0 to 1, how much of the dot */
static void             put(int x, int y, unsigned int color, float covers)
{
    const unsigned int  part = (unsigned int)((float)(color >> 24) * (covers > 1 ? 1 : covers) + 0.5f);

    if (covers > 0 && x >= 0 && y >= 0 && x < across && y < down)
        canvas[y * across + x] = part == FULL ? color : over(canvas[y * across + x], color, part);
}

static float            shared(float from, float to, int dot)
{
    const float         start = from > (float)dot ? from : (float)dot, end = to < (float)dot + 1 ? to : (float)dot + 1;

    return end > start ? end - start : 0;
}

static void             line(int y, float left, float right, unsigned int color, float covers)
{
    const int           first = left < 0 ? 0 : (int)left, last = right > (float)across ? across : (int)ceilf(right);

    for (int x = first; x < last; ++x)
        put(x, y, color, covers * shared(left, right, x));
}

void                    pc_canvas_box(float x, float y, float width, float height, unsigned int color)
{
    const float         top = roundf(y * fine), bottom = roundf((y + height) * fine);

    for (int j = top < 0 ? 0 : (int)top; (float)j < bottom && j < down; ++j)
        line(j, roundf(x * fine), roundf((x + width) * fine), color, 1);
}

void                    pc_canvas_slab(float y, float height, float right_above, float right_below, unsigned int color)
{
    const float         top = roundf(y * fine), bottom = roundf((y + height) * fine);

    for (int j = top < 0 ? 0 : (int)top; (float)j < bottom && j < down; ++j)
        line(j, 0, (right_above + (right_below - right_above) * ((float)j + 0.5f - top) / (bottom - top)) * fine, color, 1);
}

/* side: from its middle to its point. way: 1 or -1 along one of the axes */
void                    pc_canvas_arrow(float x, float y, float side, int way_x, int way_y, unsigned int color)
{
    const int           reach = (int)ceilf(side * fine) + 1;

    for (int j = -reach; j <= reach; ++j)
        for (int i = -reach; i <= reach; ++i)
        {
            const float ahead = (float)(way_x != 0 ? i * way_x : j * way_y), aside = (float)abs(way_x != 0 ? j : i);
            const float inside = fminf((side * fine - ahead - aside) * (float)M_SQRT1_2, ahead + side * fine / 2);

            put((int)(x * fine) + i, (int)(y * fine) + j, color, inside + 0.5f);
        }
}

/*
** The letters
*/
#define SPACE           0.28f       // of the size
#define SLANT           0.2f        // to the right, of what is above the baseline
#define FIRST_FAR       0x2E80      // the letters of East Asia, full of lines: a little bold, never slanted
#define BOLD_FAR        0.3f

static float            bold_of(const pc_letter *l, const pc_writing *how) { return l->code >= FIRST_FAR ? how->bold * BOLD_FAR : how->bold; }

/* How far from the outline of a letter: less than 0 outside */
static float            far_at(const pc_letter *l, int x, int y)
{
    char                c;

    if (x < 0 || y < 0 || x >= PC_LETTER_SIDE || y >= PC_LETTER_SIDE)
        return -PC_LETTER_REACH;
    c = l->dots[y * PC_LETTER_SIDE + x];
    return ((float)((c == 'z' ? '\\' : c) - PC_LETTER_FIRST) / PC_LETTER_LEVELS * 2 - 1) * PC_LETTER_REACH;
}

/* x, y: where the letter starts on its baseline, in dots. size: of the font; narrow: its width, 1 is its own */
static void             put_letter(const pc_letter *l, float x, float y, float size, float narrow, unsigned int color, const pc_writing *how)
{
    const float         step = PC_LETTER_EM / size, step_x = step / narrow, bold = bold_of(l, how), slant = how->slanted && l->code < FIRST_FAR ? SLANT : 0;
    const int           left = (int)(x - PC_LETTER_LEFT / step_x - slant * size), top = (int)(y - PC_LETTER_BASELINE / step);
    const int           width = (int)(PC_LETTER_SIDE / step_x + 2 * slant * size) + 2, height = (int)(PC_LETTER_SIDE / step) + 2;

    for (int j = top < 0 ? 0 : top; j < top + height && j < down; ++j)
        for (int i = left < 0 ? 0 : left; i < left + width && i < across; ++i)
        {
            const float above = y - (float)j - 0.5f;
            const float u = ((float)i + 0.5f - x - slant * above) * step_x + PC_LETTER_LEFT, v = PC_LETTER_BASELINE - above * step;
            const int   at_x = (int)floorf(u - 0.5f), at_y = (int)floorf(v - 0.5f);
            const float part_x = u - 0.5f - (float)at_x, part_y = v - 0.5f - (float)at_y;
            const float far = (far_at(l, at_x, at_y) * (1 - part_x) + far_at(l, at_x + 1, at_y) * part_x) * (1 - part_y) +
                              (far_at(l, at_x, at_y + 1) * (1 - part_x) + far_at(l, at_x + 1, at_y + 1) * part_x) * part_y;

            put(i, j, color, (far + bold) / step + 0.5f);
        }
}

/* The one of the language if it is there. NULL: none */
static const pc_letter  *find_letter(unsigned int code)
{
    const _Bool         chinese = pc_text_is_chinese();
    const pc_letter     *found = NULL;

    for (int n = 0; n < pc_letter_count; ++n)
        if (pc_letters[n].code == code && (found == NULL || pc_letters[n].chinese == chinese))
            found = &pc_letters[n];
    return found;
}

/* The next letter of a text in UTF-8. NULL: a space */
static const pc_letter  *next_letter(const char **text)
{
    const unsigned char *t = (const unsigned char *)*text;
    unsigned int        code = t[0] < 0x80 ? t[0] : t[0] < 0xE0 ? t[0] & 31u : t[0] & 15u;
    const pc_letter     *found;

    for (++t; (*t & 0xC0) == 0x80; ++t)
        code = code << 6 | (*t & 63u);
    *text = (const char *)t;
    if (code == ' ')
        return NULL;
    found = find_letter(code);
    return found != NULL ? found : find_letter('?');
}

/* In places */
static float            step_of(const pc_letter *l, const pc_writing *how)
{
    return l == NULL ? SPACE * how->size : ((float)l->width + bold_of(l, how)) * how->size / PC_LETTER_EM;
}

int                     pc_canvas_width_of(const char *text, const pc_writing *how)
{
    float               width = 0;

    while (*text != 0)
        width += step_of(next_letter(&text), how);
    return (int)ceilf(width);
}

void                    pc_canvas_write(float x, float baseline, const char *text, float room, unsigned int color, const pc_writing *how)
{
    const float         wanted = (float)pc_canvas_width_of(text, how), narrow = wanted > room ? room / wanted : 1;
    float               at = roundf(x * fine);

    while (*text != 0)
    {
        const pc_letter * const l = next_letter(&text);

        if (l != NULL)
            put_letter(l, at, roundf(baseline * fine), how->size * fine, narrow, color, how);
        at += step_of(l, how) * narrow * fine;
    }
}

/*
** The pictures of the makers, after the program in its file
*/
#define DOT_BYTES       3
typedef struct { const pc_carried_picture *of; unsigned char *dots; } kept;

unsigned char           *pc_carried_read(const pc_carried *what)
{
    unsigned char       *read = malloc(what->bytes);
    char                program[PC_PATH];
    FILE                *f;

    pc_system_program(program);
    f = pc_file_open(program, "rb");
    if (f == NULL || read == NULL || !pc_file_seek(f, -what->from_end, SEEK_END) || fread(read, 1, what->bytes, f) != what->bytes)
    {
        free(read);
        read = NULL;
    }
    if (f != NULL)
        fclose(f);
    return read;
}

static const unsigned char *dots_of(const pc_carried_picture *picture)
{
    static kept         all[2];
    kept                *to = all[0].of == picture || all[0].of == NULL ? &all[0] : &all[1];

    if (to->of != picture)
        to->dots = pc_carried_read(&picture->at);
    to->of = picture;
    return to->dots;
}

/* The middle of it, as big as it takes to leave nothing empty. Smaller than it is: the mean of the dots that are there */
static unsigned int     color_at(const pc_carried_picture *p, const unsigned char *dots, float x, float y, float size)
{
    const int           many = size > 1 ? (int)ceilf(size) : 1;
    float               sum[DOT_BYTES] = {0, 0, 0};

    for (int n = 0; n < many * many; ++n)
    {
        const float     u = fmaxf(x + ((float)(n % many) + 0.5f) / (float)many * size - size / 2 - 0.5f, 0), v = fmaxf(y + ((float)(n / many) + 0.5f) / (float)many * size - size / 2 - 0.5f, 0);
        const int       left = (int)u < p->width - 1 ? (int)u : p->width - 1, top = (int)v < p->height - 1 ? (int)v : p->height - 1;
        const int       right = left + 1 < p->width ? left + 1 : left, bottom = top + 1 < p->height ? top + 1 : top;
        const float     a = fminf(u - (float)left, 1), b = fminf(v - (float)top, 1);

        for (int k = 0; k < DOT_BYTES; ++k)
            sum[k] += ((float)dots[(top * p->width + left) * DOT_BYTES + k] * (1 - a) + (float)dots[(top * p->width + right) * DOT_BYTES + k] * a) * (1 - b) +
                      ((float)dots[(bottom * p->width + left) * DOT_BYTES + k] * (1 - a) + (float)dots[(bottom * p->width + right) * DOT_BYTES + k] * a) * b;
    }
    for (int k = 0; k < DOT_BYTES; ++k)
        sum[k] = sum[k] / (float)(many * many) + 0.5f;
    return 0xFF000000u | (unsigned int)sum[0] << 16 | (unsigned int)sum[1] << 8 | (unsigned int)sum[2];
}

void                    pc_canvas_picture(const pc_carried_picture *picture, float left)
{
    static unsigned int *made = NULL;
    static int          made_width = 0, made_height = 0;
    static const pc_carried_picture *made_of = NULL;
    const unsigned char * const dots = dots_of(picture);
    const int           from = (int)(left * fine), width = across - from;
    const float         size = fminf((float)picture->width / (float)width, (float)picture->height / (float)down);

    if (dots == NULL || width <= 0)
        return;
    if (made_of != picture || made_width != width || made_height != down)
    {
        made = realloc(made, (size_t)width * (size_t)down * sizeof(*made));
        if (made == NULL)
            exit(1);
        made_of = picture, made_width = width, made_height = down;
        for (int j = 0; j < down; ++j)
            for (int i = 0; i < width; ++i)
                made[j * width + i] = color_at(picture, dots, (float)picture->width / 2 + ((float)i + 0.5f - (float)width / 2) * size,
                                               (float)picture->height / 2 + ((float)j + 0.5f - (float)down / 2) * size, size);
    }
    for (int j = 0; j < down; ++j)
        memcpy(&canvas[j * across + from], &made[j * width], (size_t)width * sizeof(*made));
}
