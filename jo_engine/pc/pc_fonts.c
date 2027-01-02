/** @file pc_fonts.c
 *  @brief The fonts of the games: small letters in big dots, that are drawn again with the shapes of pc_text_letters.c, in their colors.
 *
 *  Which letter a picture is, is never guessed: the engine says it. The letters written over those of jo_printf() are at the place of
 *  their code, the ones of jo_font_load() and of jo_vdp2_set_nbg2_8bits_font() are in the order of their mapping. But only a font made of
 *  a color, or of shades from the top of the letters to their foot, with a border all around, a shadow, or nothing, can be drawn again.
 *  Another one, or a cell where there is something else (a picture), stays as it is.
 */
#include <stdbool.h>
#include <string.h>
#include "../jo/types.h"
#include "../jo/vdp2_malloc.h"
#include "pc_internal.h"

#define SAME_BORDER     60          // percent of the dots at the rim of the letters: they are a border
#define SAME_SHADE      70          // percent of the dots of the letters that have the color of their row
#define SAME_SHAPE      75          // percent of the dots that have one of the other shape near them
#define SAME_POINT      60          // the same for a shape of a few dots
#define SAME_SHADOW     85          // percent of the dots of a shadow that have a dot of the letter beside them
#define NAKED           25          // percent of the dots of the letters with nothing beside them: there is no border
#define FEW_DOTS        6
#define INSIDE_LETTER   40          // percent of a dot that a shape covers, for it to be one of its dots
#define OTHER_LETTER    7           // from a letter to one that isn't alike
#define COLORS          256
#define MOST_FONTS      16
#define SPACE           ' '
typedef struct { unsigned char dots[PC_GLYPH]; } glyph;     // a bit each
typedef struct { unsigned char codes[PC_FONT_MOST_HIGH][PC_FONT_MOST_WIDE]; bool there; } picture;      // 0: nothing there
typedef struct { picture letters[PC_FONT_LETTERS]; int width, height; } drawing;

/* What the engine has said: where the pictures of a font are */
typedef struct { unsigned int at[PC_FONT_LETTERS]; unsigned short width, height; } sprite_font;     // at: + 1, in the VRAM of the VDP1
typedef struct { unsigned int at; unsigned char letters[PC_FONT_LETTERS * 2]; int count; } cell_font;     // at: in the VRAM of the VDP2
static sprite_font      sprite_fonts[MOST_FONTS];
static int              sprite_font_count = 0;
static cell_font        cell_fonts[PC_CELL_FONTS];

void                    pc_fonts_state(void)
{
    pc_state_part(sprite_fonts, sizeof(sprite_fonts));
    pc_state_part(&sprite_font_count, sizeof(sprite_font_count));
    pc_state_part(cell_fonts, sizeof(cell_fonts));
}

static int              dots_in(const glyph *g)
{
    int                 n = 0;

    for (int y = 0; y < PC_GLYPH; ++y)
        n += __builtin_popcount(g->dots[y]);
    return n;
}

static glyph            wider(const glyph *g)
{
    glyph               out;

    for (int y = 0; y < PC_GLYPH; ++y)
    {
        const unsigned int rows = g->dots[y] | (y > 0 ? g->dots[y - 1] : 0u) | (y < PC_GLYPH - 1 ? g->dots[y + 1] : 0u);

        out.dots[y] = (unsigned char)(rows | rows << 1 | rows >> 1);
    }
    return out;
}

static glyph            both(const glyph *a, const glyph *b)
{
    glyph               out;

    for (int y = 0; y < PC_GLYPH; ++y)
        out.dots[y] = a->dots[y] & b->dots[y];
    return out;
}

/* In percent */
static int              alike(const glyph *a, const glyph *b)
{
    const glyph         wide_a = wider(a), wide_b = wider(b), in_a = both(b, &wide_a), in_b = both(a, &wide_b);
    const int           of_a = dots_in(a), of_b = dots_in(b);

    if (of_a == 0 || of_b == 0)
        return 0;
    return (dots_in(&in_a) * 100 / of_b < dots_in(&in_b) * 100 / of_a) ? dots_in(&in_a) * 100 / of_b : dots_in(&in_b) * 100 / of_a;
}

/* A letter is made of lines: a picture put in the place of one has far more dots, or many with others all around them */
static bool             is_the_letter(const glyph *own, const glyph *shape)
{
    const int           dots = dots_in(own), of_shape = dots_in(shape);
    int                 solid = 0;

    for (int y = 1; y < PC_GLYPH - 1; ++y)
        solid += __builtin_popcount(own->dots[y] & own->dots[y - 1] & own->dots[y + 1] & (own->dots[y] << 1) & (own->dots[y] >> 1));
    return dots <= of_shape * 5 / 4 + FEW_DOTS && solid * 4 <= dots && alike(own, shape) >= (of_shape <= FEW_DOTS ? SAME_POINT : SAME_SHAPE);
}

/* One of our shapes, in the dots of the Saturn */
static glyph            shape_of(int letter)
{
    const char * const  far = pc_text_letters[letter - PC_FIRST_GLYPH];
    glyph               out = {{0}};

    for (int i = 0; i < PC_GLYPH * PC_GLYPH; ++i)
    {
        int             inside = 0;

        for (int k = 0; k < PC_TEXT_LETTER_DOT * PC_TEXT_LETTER_DOT; ++k)
            inside += far[(PC_TEXT_LETTER_AROUND + i / PC_GLYPH * PC_TEXT_LETTER_DOT + k / PC_TEXT_LETTER_DOT) * PC_TEXT_LETTER_SIDE +
                          PC_TEXT_LETTER_AROUND + i % PC_GLYPH * PC_TEXT_LETTER_DOT + k % PC_TEXT_LETTER_DOT] > PC_LETTER_FIRST + PC_LETTER_LEVELS / 2;
        if (inside * 100 > PC_TEXT_LETTER_DOT * PC_TEXT_LETTER_DOT * INSIDE_LETTER)
            out.dots[i / PC_GLYPH] |= (unsigned char)(0x80 >> i % PC_GLYPH);
    }
    return out;
}

static const glyph      *shape(int letter)
{
    static glyph        shapes[PC_FONT_LETTERS];
    static bool         made = false;

    for (int k = PC_FIRST_GLYPH; !made && k <= PC_COPYRIGHT; ++k)
        shapes[k] = shape_of(k);
    made = true;
    return &shapes[letter];
}

static int              code_at(const drawing *d, int letter, int x, int y)
{
    return x < 0 || y < 0 || x >= d->width || y >= d->height ? 0 : d->letters[letter].codes[y][x];
}

static bool             is_common(int letter) { return (letter >= '0' && letter <= '9') || (letter >= 'A' && letter <= 'Z'); }

static int              most_of(const int counts[COLORS])
{
    int                 most = 1;

    for (int c = 2; c < COLORS; ++c)
        most = counts[c] > counts[most] ? c : most;
    return most;
}

/* The color that isn't of the letters: all around them, or only at their right and under them. PC_FONT_ALONE: there is none */
static pc_font_second   find_second(const drawing *d, const int all[COLORS], int of_all, unsigned char *color)
{
    int                 rim[COLORS] = {0}, of_rim = 0, naked = 0, first;

    for (int n = 0; n < PC_FONT_LETTERS * d->width * d->height; ++n)
    {
        const int       letter = n / (d->width * d->height), x = n % d->width, y = n / d->width % d->height, code = is_common(letter) ? code_at(d, letter, x, y) : 0;

        if (code == 0 || (code_at(d, letter, x - 1, y) != 0 && code_at(d, letter, x + 1, y) != 0 && code_at(d, letter, x, y - 1) != 0 && code_at(d, letter, x, y + 1) != 0))
            continue;
        ++rim[code];
        ++of_rim;
    }
    first = most_of(rim);
    naked = of_rim - rim[first];
    if (rim[first] * 100 >= of_rim * SAME_BORDER && all[first] < of_all && naked * 100 < (of_all - all[first]) * NAKED)
    {
        *color = (unsigned char)first;
        return PC_FONT_BORDER;
    }
    for (int c = 1; c < COLORS; ++c)
    {
        int             beside = 0;

        if (all[c] * 100 < of_all * NAKED / 2 || all[c] * 2 > of_all)
            continue;
        for (int n = 0; n < PC_FONT_LETTERS * d->width * d->height; ++n)
        {
            const int   letter = n / (d->width * d->height), x = n % d->width, y = n / d->width % d->height, before = code_at(d, letter, x - 1, y - 1);

            beside += is_common(letter) && code_at(d, letter, x, y) == c && before != 0 && before != c;
        }
        if (beside * 100 >= all[c] * SAME_SHADOW)
        {
            *color = (unsigned char)c;
            return PC_FONT_SHADOW;
        }
    }
    return PC_FONT_ALONE;
}

/* The colors of the letters, one for each row. false: they aren't made so */
static bool             find_shades(const drawing *d, pc_font *f)
{
    int                 all[COLORS] = {0}, rows[PC_FONT_MOST_HIGH][COLORS] = {{0}}, of_all = 0, in_shade = 0, of_letters = 0;

    for (int n = 0; n < PC_FONT_LETTERS * d->width * d->height; ++n)
    {
        const int       letter = n / (d->width * d->height), y = n / d->width % d->height, code = is_common(letter) ? code_at(d, letter, n % d->width, y) : 0;

        if (code == 0)
            continue;
        ++all[code];
        ++of_all;
        ++rows[y][code];
    }
    if (of_all == 0)
        return false;
    f->seconds = find_second(d, all, of_all, &f->second);
    for (int y = 0; y < d->height; ++y)
    {
        if (f->seconds != PC_FONT_ALONE)
            rows[y][f->second] = 0;
        for (int c = 1; c < COLORS; ++c)
            of_letters += rows[y][c];
        f->rows[y] = (unsigned char)most_of(rows[y]);
        in_shade += rows[y][f->rows[y]];
        if (rows[y][f->rows[y]] == 0)
            f->rows[y] = 0;
    }
    /* (a row with nothing: as the one before, the first ones as the next) */
    for (int y = 1; y < d->height; ++y)
        f->rows[y] = f->rows[y] != 0 ? f->rows[y] : f->rows[y - 1];
    for (int y = d->height - 2; y >= 0; --y)
        f->rows[y] = f->rows[y] != 0 ? f->rows[y] : f->rows[y + 1];
    return in_shade * 100 >= of_letters * SAME_SHADE;
}

typedef struct { int left, top, right, bottom; } edges;      // right, bottom: the dot after

static void             take_in(edges *e, int x, int y)
{
    e->left = x < e->left ? x : e->left;
    e->top = y < e->top ? y : e->top;
    e->right = x >= e->right ? x + 1 : e->right;
    e->bottom = y >= e->bottom ? y + 1 : e->bottom;
}

/* Where our shapes go in the cells of this font: the capitals of both at the same place, at the same size */
static bool             find_place(const drawing *d, pc_font *f)
{
    edges               own = {PC_FONT_MOST_WIDE, PC_FONT_MOST_HIGH, 0, 0}, ours = {PC_GLYPH, PC_GLYPH, 0, 0};

    for (int letter = 0; letter < PC_FONT_LETTERS; ++letter)
    {
        if (!is_common(letter) || !d->letters[letter].there)
            continue;
        for (int n = 0; n < d->width * d->height; ++n)
        {
            const int   code = code_at(d, letter, n % d->width, n / d->width);

            if (code != 0 && (f->seconds == PC_FONT_ALONE || code != f->second))
                take_in(&own, n % d->width, n / d->width);
        }
        for (int n = 0; n < PC_GLYPH * PC_GLYPH; ++n)
            if (shape(letter)->dots[n / PC_GLYPH] >> (PC_GLYPH - 1 - n % PC_GLYPH) & 1)
                take_in(&ours, n % PC_GLYPH, n / PC_GLYPH);
    }
    if (own.right <= own.left || own.bottom <= own.top)
        return false;
    f->across = (float)(ours.right - ours.left) / (float)(own.right - own.left);
    f->down = (float)(ours.bottom - ours.top) / (float)(own.bottom - own.top);
    f->left = (float)ours.left - (float)own.left * f->across;
    f->top = (float)ours.top - (float)own.top * f->down;
    return true;
}

/* A letter as this font has it, in the cells of our shapes */
static glyph            own_shape(const drawing *d, const pc_font *f, int letter)
{
    glyph               out = {{0}};

    for (int n = 0; n < PC_GLYPH * PC_GLYPH; ++n)
    {
        const float     x = ((float)(n % PC_GLYPH) + 0.5f - f->left) / f->across, y = ((float)(n / PC_GLYPH) + 0.5f - f->top) / f->down;
        const int       code = x < 0 || y < 0 ? 0 : code_at(d, letter, (int)x, (int)y);

        if (code != 0 && (f->seconds == PC_FONT_ALONE || code != f->second))
            out.dots[n / PC_GLYPH] |= (unsigned char)(0x80 >> n % PC_GLYPH);
    }
    return out;
}

static int              weight_of(int dots, int of_shape)
{
    const int           weight = of_shape == 0 ? 0 : (dots - of_shape) * PC_FONT_WEIGHTS / of_shape;

    return weight < 0 ? 0 : weight > PC_FONT_WEIGHTS - 1 ? PC_FONT_WEIGHTS - 1 : weight;
}

/* What is drawn for each letter. Nothing where it isn't it. named: the game has said which letter each one is, not only put them at their place */
static void             find_letters(const drawing *d, bool named, pc_font *f)
{
    glyph               own[PC_FONT_LETTERS] = {{{0}}};
    int                 good = 0, others = 0, dots = 0, of_shapes = 0;

    for (int letter = PC_FIRST_GLYPH; letter < PC_FONT_LETTERS; ++letter)
        if (d->letters[letter].there)
            own[letter] = own_shape(d, f, letter);
    for (int letter = '0'; letter <= 'Z'; ++letter)
    {
        const int       other = letter + OTHER_LETTER;

        if (!d->letters[letter].there || !is_common(letter))
            continue;
        dots += dots_in(&own[letter]);
        of_shapes += dots_in(shape(letter));
        if (!is_common(other))
            continue;
        good += alike(&own[letter], shape(letter));
        others += alike(&own[letter], shape(other));
    }
    f->good = good > others;
    f->sure = good - others;
    for (int letter = PC_FIRST_GLYPH; f->good && letter < PC_FONT_LETTERS; ++letter)
    {
        const int       capital = letter >= 'a' && letter <= 'z' ? letter - 'a' + 'A' : letter;
        int             is = letter;

        if (!d->letters[letter].there)
            continue;
        if (d->letters[capital].there && memcmp(&own[letter], &own[capital], sizeof(*own)) == 0)
            is = capital;
        else if (!named && memcmp(&own[letter], &own['?'], sizeof(*own)) == 0)
            is = '?';               // (the font hasn't got it)
        f->letters[letter] = (unsigned char)(is_the_letter(&own[letter], shape(is)) || (named && alike(&own[letter], shape(is)) >= SAME_POINT) ? is : 0);
        /* (a sign isn't always as thick as the letters: = would be a block) */
        const int       weight = weight_of(dots, of_shapes), own_weight = weight_of(dots_in(&own[letter]), dots_in(shape(is)));

        f->weights[is] = (unsigned char)(f->seconds == PC_FONT_BORDER ? 0 : is_common(is) || own_weight > weight ? weight : own_weight);
    }
}

static void             look_at(const drawing *d, bool named, bool placed, pc_font *f)
{
    memset(f, 0, sizeof(*f));
    f->height = d->height;
    if (!find_shades(d, f))
        return;
    f->across = f->down = 1;
    if (placed && !find_place(d, f))
        return;
    find_letters(d, named, f);
}

/* A font for a TV on its side (jo_tate_set()): the way it is turned is the one where its letters are the most like ours */
static void             look_at_turned(const drawing *d, bool named, pc_font *f)
{
    static drawing      upright;
    pc_font             other;

    look_at(d, named, false, f);
    for (int turn = 1; turn < 4; turn += 2)
    {
        for (int letter = 0; letter < PC_FONT_LETTERS; ++letter)
            for (int n = 0; n < PC_GLYPH * PC_GLYPH; ++n)
            {
                const int       x = n % PC_GLYPH, y = n / PC_GLYPH, end = PC_GLYPH - 1;

                upright.letters[letter].codes[turn == 1 ? end - x : x][turn == 1 ? y : end - y] = d->letters[letter].codes[y][x];
                upright.letters[letter].there = d->letters[letter].there;
            }
        upright.width = upright.height = PC_GLYPH;
        look_at(&upright, named, false, &other);
        if (other.good && other.sure > f->sure)
        {
            *f = other;
            f->turn = turn;
        }
    }
}

/* The letters of a screen of the VDP2 */

void                    __jo_pc_text_font(int screen, const void *cells, const char *letters)
{
    cell_font * const   f = &cell_fonts[screen];

    memset(f, 0, sizeof(*f));
    f->at = (unsigned int)((const unsigned char *)cells - PC_VDP2_VRAM);
    for (; letters[f->count] != 0 && f->count < (int)sizeof(f->letters); ++f->count)
        f->letters[f->count] = (unsigned char)letters[f->count];
}

_Bool                   pc_font_has_cells(int screen) { return cell_fonts[screen].count != 0; }

/* The screens have 16 colors for jo_printf(), 256 for the others. NULL: it isn't a cell of a font */
const pc_font           *pc_font_of_cell(int screen, bool of_16, unsigned int number, int *letter)
{
    static pc_font      fonts[PC_CELL_FONTS];
    static cell_font    had[PC_CELL_FONTS];
    static unsigned char dots[PC_CELL_FONTS][PC_FONT_LETTERS * 2 * PC_GLYPH * PC_GLYPH];
    static drawing      d;
    const int           bytes = of_16 ? PC_GLYPH * PC_GLYPH / 2 : PC_GLYPH * PC_GLYPH;
    cell_font * const   f = &cell_fonts[screen];

    if (of_16 && f->count == 0)
    {
        f->at = JO_VDP2_PRINTF_CELL_OFFSET;
        for (f->count = 0; f->count < PC_FONT_LETTERS; ++f->count)
            f->letters[f->count] = (unsigned char)f->count;
    }
    const int           n = ((int)(number * PC_CELL_UNIT) - (int)f->at) / bytes;

    if (number * PC_CELL_UNIT < f->at || n >= f->count || f->letters[n] >= PC_FONT_LETTERS)
        return NULL;
    *letter = f->letters[n];
    if (memcmp(&had[screen], f, sizeof(*f)) == 0 && memcmp(dots[screen], PC_VDP2_VRAM + f->at, (size_t)(f->count * bytes)) == 0)
        return &fonts[screen];
    had[screen] = *f;
    memcpy(dots[screen], PC_VDP2_VRAM + f->at, (size_t)(f->count * bytes));
    memset(&d, 0, sizeof(d));
    d.width = d.height = PC_GLYPH;
    for (int k = 0; k < f->count; ++k)
        for (int i = 0; f->letters[k] < PC_FONT_LETTERS && i < PC_GLYPH * PC_GLYPH; ++i)
        {
            const unsigned char * const cell = dots[screen] + k * bytes;

            d.letters[f->letters[k]].there = true;
            d.letters[f->letters[k]].codes[i / PC_GLYPH][i % PC_GLYPH] = of_16 ? cell[i / 2] >> (i & 1 ? 0 : 4) & 15 : cell[i];
        }
    look_at_turned(&d, !of_16, &fonts[screen]);
    return &fonts[screen];
}

/* The letters that are sprites */

void                    __jo_pc_letter(unsigned int at, int width, int height, int letter, int first)
{
    sprite_font         *f;

    if (width > PC_FONT_MOST_WIDE || height > PC_FONT_MOST_HIGH || letter <= SPACE || letter >= PC_FONT_LETTERS)
        return;
    if (first || sprite_font_count == 0)
        sprite_font_count = sprite_font_count % MOST_FONTS + 1;
    f = &sprite_fonts[sprite_font_count - 1];
    if (first)
        memset(f, 0, sizeof(*f));
    f->at[letter] = at + 1;
    f->width = (unsigned short)width;
    f->height = (unsigned short)height;
}

static int              letter_at(const sprite_font *f, unsigned int at, int width, int height)
{
    if (f->width != width || f->height != height)
        return 0;
    for (int letter = PC_FIRST_GLYPH; letter < PC_FONT_LETTERS; ++letter)
        if (f->at[letter] == at + 1)
            return letter;
    return 0;
}

const pc_font           *pc_font_of_sprite(const pc_vdp1_command *c, int *letter)
{
    static pc_font      fonts[MOST_FONTS];
    static struct { sprite_font font; unsigned short mode, colors; unsigned int sum, looked_at; } had[MOST_FONTS];
    static drawing      d;
    const int           width = (c->size >> 8 & 63) * 8, height = c->size & 255;
    int                 n = 0;

    while (n < MOST_FONTS && (*letter = letter_at(&sprite_fonts[n], c->srca * 8u, width, height)) == 0)
        ++n;
    if (n == MOST_FONTS)
        return NULL;
    if (had[n].looked_at == pc_vblanks + 1 && had[n].mode == c->pmod && had[n].colors == c->colr)
        return &fonts[n];
    /* (its colors: a number for each other one. Too many of them: not such a font) */
    unsigned short      known[COLORS] = {0}, color;
    unsigned int        sum = 1;
    int                 count = 1;

    memset(&d, 0, sizeof(d));
    d.width = width;
    d.height = height;
    for (int k = PC_FIRST_GLYPH; k < PC_FONT_LETTERS; ++k)
    {
        pc_vdp1_command one = *c;

        if (sprite_fonts[n].at[k] == 0)
            continue;
        one.srca = (unsigned short)((sprite_fonts[n].at[k] - 1) / 8);
        d.letters[k].there = true;
        for (int i = 0; i < width * height; ++i)
        {
            int         code = 1;

            if (!pc_vdp1_texel(&one, i % width, i / width, &color))
                continue;
            while (code < count && known[code] != color)
                ++code;
            if (code == COLORS)
                return NULL;
            known[code] = color;
            count = code == count ? count + 1 : count;
            d.letters[k].codes[i / width][i % width] = (unsigned char)code;
            sum = sum * 31 + (unsigned int)(i + k) * color;
        }
    }
    if (had[n].sum != sum || memcmp(&had[n].font, &sprite_fonts[n], sizeof(sprite_font)) != 0)
    {
        had[n].font = sprite_fonts[n];
        had[n].sum = sum;
        look_at(&d, true, true, &fonts[n]);
        fonts[n].second_color = known[fonts[n].second];
    }
    had[n].looked_at = pc_vblanks + 1;
    had[n].mode = c->pmod;
    had[n].colors = c->colr;
    return &fonts[n];
}
