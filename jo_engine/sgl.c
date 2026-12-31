/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2026, Johannes Fetz (johannesfetz@gmail.com)
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the Johannes Fetz nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL Johannes Fetz BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

/** @file sgl.c
 *  @author Johannes Fetz
 *
 *  @brief The functions behind the names of the SGL (see jo/sgl.h) that need more than a function of the engine
 *  @bug No known bugs
 */

#include <stdbool.h>
#include <stdarg.h>
#include "jo/jo.h"
#include "jo/sgl.h"
#include "jo/sgl_macro.h"
#include "internal/core.h"
#include "internal/smpc.h"
#include "internal/sprites.h"
#include "internal/vdp1_command_pipeline.h"
#include "internal/vdp2.h"
#include "internal/sgl.h"
#include "internal/tools.h"
#ifdef JO_COMPILE_WITH_3D_SUPPORT
# include "internal/3d.h"
#endif

/** @brief The address of a register of the VDP2 */
# define JO_SGL_REGISTER(REG)           ((unsigned int)(__SIZE_TYPE__)&(REG))
# define JO_SGL_SET(REG, VALUE)         __jo_vdp2_write_register_bits(JO_SGL_REGISTER(REG), 0xffff, (unsigned short)(VALUE))
# define JO_SGL_SET_BITS(REG, MASK, VALUE)  __jo_vdp2_write_register_bits(JO_SGL_REGISTER(REG), (unsigned short)(MASK), (unsigned short)(VALUE))
/** @brief The screens NBG0 to NBG3 and RBG0, then with the line color screen (or the back one) and the sprites */
# define JO_SGL_SCROLL_SCREENS          (0x1f)
# define JO_SGL_ALL_SCREENS             (0x7f)

_Static_assert(sizeof(TEXTURE) == sizeof(jo_texture_definition) && sizeof(SPRITE) == sizeof(jo_vdp1_command) &&
               sizeof(SPR_ATTR) == sizeof(jo_vdp1_sprite_attribute), "Structures of the SGL");
#ifdef JO_COMPILE_WITH_3D_SUPPORT
_Static_assert(sizeof(PDATA) == sizeof(jo_3d_polygon_data), "Models of the SGL");
#endif

/** @brief Write the byte of a screen (scnNBG0...) in a table of registers: the odd bytes are the low ones */
static void                             jo_sgl_set_screen_byte(const unsigned int first_register, const int screen, const unsigned short mask, const unsigned short value)
{
    const unsigned int                  address = first_register + (unsigned int)screen;

    if (address & 1)
        __jo_vdp2_write_register_bits(address - 1, mask, value);
    else
        __jo_vdp2_write_register_bits(address, (unsigned short)JO_MULT_BY_256(mask), (unsigned short)JO_MULT_BY_256(value));
}

/** @brief The layer of a screen: scnNBG0 (1) is 0, scnNBG1 (0) is 1... */
static  __jo_force_inline int           jo_sgl_layer_of(const int screen)
{
    return (screen >= scnRBGB ? JO_VDP2_LAYER_RBG0 : screen ^ 1);
}

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
void                                    jo_init_nbg0_printf(void);
#endif

/*
** The frame
*/

/** @brief The copies of a VBLANK (slTransferEntry()) */
# define JO_SGL_MAX_TRANSFERS           (32)
/** @brief The heights of the modes: the bits 0 and 1, the interlace: the bit 4. The widths: the bits 2 and 3 */
# define JO_SGL_MODE_HEIGHT_MASK        (3)
# define JO_SGL_MODE_WIDTH_MASK         (3)
# define JO_SGL_MODE_INTERLACE          (1 << 4)

typedef struct
{
    const void                          *from;
    void                                *to;
    unsigned int                        size;
}                                       jo_sgl_transfer;

static jo_sgl_transfer                  __jo_sgl_transfers[JO_SGL_MAX_TRANSFERS];
static volatile int                     __jo_sgl_transfer_count = 0;
static void                             (* volatile __jo_sgl_vblank_function)(void) = JO_NULL;
static void                             (*__jo_sgl_synch_function)(void) = JO_NULL;
static const jo_texture_definition      *__jo_sgl_textures = JO_NULL;
static bool                             __jo_sgl_vblank_ready = false;

static void                             jo_sgl_vblank(void)
{
    int                                 i;

    for (JO_ZERO(i); i < __jo_sgl_transfer_count; ++i)
        jo_dma_copy(__jo_sgl_transfers[i].from, __jo_sgl_transfers[i].to, __jo_sgl_transfers[i].size);
    __jo_sgl_transfer_count = 0;
    if (__jo_sgl_vblank_function != JO_NULL)
        __jo_sgl_vblank_function();
}

static void                             jo_sgl_use_vblank(void)
{
    if (__jo_sgl_vblank_ready)
        return;
    __jo_sgl_vblank_ready = true;
    jo_core_add_vblank_callback(jo_sgl_vblank);
}

void                                    slIntFunction(void (* const function)(void))
{
    __jo_sgl_vblank_function = function;
    jo_sgl_use_vblank();
}

void                                    slSynchFunction(void (* const function)(void))
{
    __jo_sgl_synch_function = function;
}

Bool                                    slTransferEntry(void * const from, void * const to, const Uint16 size)
{
    unsigned int                        sr;
    bool                                room;

    jo_sgl_use_vblank();
    sr = __jo_core_disable_interrupts();
    room = __jo_sgl_transfer_count < JO_SGL_MAX_TRANSFERS;
    if (room)
    {
        __jo_sgl_transfers[__jo_sgl_transfer_count].from = from;
        __jo_sgl_transfers[__jo_sgl_transfer_count].to = to;
        __jo_sgl_transfers[__jo_sgl_transfer_count].size = size;
        __jo_sgl_transfer_count = __jo_sgl_transfer_count + 1;
    }
    __jo_core_restore_interrupts(sr);
    return (room);
}

#ifdef JO_COMPILE_WITH_3D_SUPPORT
void                                    __jo_3d_reset_matrix(void);
static void                             jo_sgl_gouraud_frame(void);
#endif

void                                    slSynch(void)
{
    if (__jo_sgl_textures != JO_NULL)
        __jo_sprite_use_table(__jo_sgl_textures);
#ifdef JO_COMPILE_WITH_3D_SUPPORT
    jo_sgl_gouraud_frame();
#endif
    if (__jo_sgl_synch_function != JO_NULL)
        __jo_sgl_synch_function();
    __jo_core_synch();
}

void                                    slSetTVMode(const Uint16 mode)
{
    static const short                  widths[JO_SGL_MODE_WIDTH_MASK + 1] = {320, 352, 640, 704};
    static const short                  heights[JO_SGL_MODE_HEIGHT_MASK + 1] = {224, 240, 256, 224};
    const int                           height = heights[mode & JO_SGL_MODE_HEIGHT_MASK];

    if (!jo_core_set_screen_resolution(widths[JO_DIV_BY_4(mode) & JO_SGL_MODE_WIDTH_MASK], mode & JO_SGL_MODE_INTERLACE ? JO_MULT_BY_2(height) : height))
    {
#ifdef JO_DEBUG
        jo_core_error("slSetTVMode(%d): the 352 and 704 modes need JO_SCREEN_WIDTH in the makefile", mode);
#endif
    }
}

void                                    slInitSystem(const Uint16 mode, TEXTURE * const textures, const Sint8 frame)
{
    static bool                         ready = false;

    if (!ready)
    {
        ready = true;
        jo_core_init(JO_COLOR_Black);
    }
    slSetTVMode(mode);
#ifndef JO_FRAMERATE_DYNAMIC
    jo_core_set_framerate(JO_CLAMP(JO_ABS((int)frame), 1, JO_CORE_MAX_FRAMERATE));
#else
    (void)frame;
#endif
    __jo_sgl_textures = (const jo_texture_definition *)textures;
    if (__jo_sgl_textures != JO_NULL)
        __jo_sprite_use_table(__jo_sgl_textures);
}

/*
** Memory
*/

/** @brief The modes of slDMAXCopy(): the steps of the source and of the destination, 7 of them for each size (1, 2 or 4 bytes) */
# define JO_SGL_COPY_STEPS              (7)

void                                    slDMAXCopy(const void * const from, void * const to, const Uint32 size, const Uint16 mode)
{
    static const signed char            steps[JO_SGL_COPY_STEPS][2] = {{1, 1}, {-1, 1}, {1, -1}, {0, 1}, {0, -1}, {1, 0}, {-1, 0}};
    static const unsigned char          units[3] = {1, 2, 4};
    const int                           unit = units[JO_MIN(mode / JO_SGL_COPY_STEPS, 2)];
    const int                           from_step = steps[mode % JO_SGL_COPY_STEPS][0] * unit;
    const int                           to_step = steps[mode % JO_SGL_COPY_STEPS][1] * unit;
    const volatile unsigned char        *source = (const volatile unsigned char *)from;
    volatile unsigned char              *target = (volatile unsigned char *)to;
    unsigned int                        i;

    if (from_step > 0 && to_step > 0)
    {
        jo_dma_copy(from, to, size);
        return;
    }
    for (JO_ZERO(i); i < size; i += (unsigned int)unit)
    {
        if (unit == 4)
            *(volatile unsigned int *)target = *(const volatile unsigned int *)source;
        else if (unit == 2)
            *(volatile unsigned short *)target = *(const volatile unsigned short *)source;
        else
            *target = *source;
        source += from_step;
        target += to_step;
    }
}

/*
** Mathematics
*/

/** @brief Decimal digits in 32 bits, 4 bits each */
# define JO_SGL_DIGITS                  (8)

FIXED                                   slInnerProduct(VECTOR a, VECTOR b)
{
    return (jo_fixed_dot(a, b));
}

/** @brief The normal of 3 points: (c - b) x (b - a), length 1 */
static void                             jo_sgl_normal(const FIXED * const a, const FIXED * const b, const FIXED * const c, FIXED * const normal)
{
    const jo_vector_fixed               first = {{b[X] - a[X], b[Y] - a[Y], b[Z] - a[Z]}};
    const jo_vector_fixed               second = {{c[X] - b[X], c[Y] - b[Y], c[Z] - b[Z]}};
    jo_vector_fixed                     u;
    jo_vector_fixed                     v;
    jo_vector_fixed                     n;

    // (each side of length 1 first: the product of two long sides is over 32767)
    jo_vector_fixed_normalize(&first, &u);
    jo_vector_fixed_normalize(&second, &v);
    jo_vector_fixed_cross(&v, &u, &n);
    jo_vector_fixed_normalize(&n, &n);
    normal[X] = n.x;
    normal[Y] = n.y;
    normal[Z] = n.z;
}

void                                    slNormalVector(VECTOR a, VECTOR b, VECTOR c, VECTOR normal)
{
    jo_sgl_normal(a, b, c, normal);
}

void                                    slRevNormalVector(VECTOR a, VECTOR b, VECTOR c, VECTOR normal)
{
    jo_sgl_normal(c, b, a, normal);
}

FIXED                                   slBallCollision(FIXED * const center1, const FIXED radius1, FIXED * const center2, const FIXED radius2)
{
    const jo_vector_fixed               way = {{center2[X] - center1[X], center2[Y] - center1[Y], center2[Z] - center1[Z]}};
    const FIXED                         distance = jo_vector_fixed_length(&way);
    const FIXED                         most = radius1 + radius2;

    return (distance <= most ? distance : most - distance);
}

void                                    slBezier(VECTOR a, VECTOR b, VECTOR c, VECTOR d, const FIXED time, VECTOR result)
{
    const FIXED                         left = JO_FIXED_1 - time;
    const FIXED                         left2 = jo_fixed_mult(left, left);
    const FIXED                         time2 = jo_fixed_mult(time, time);
    const FIXED                         weights[4] =
    {
        jo_fixed_mult(left2, left), 3 * jo_fixed_mult(left2, time), 3 * jo_fixed_mult(left, time2), jo_fixed_mult(time2, time)
    };
    int                                 i;

    for (JO_ZERO(i); i < XYZ; ++i)
        result[i] = jo_fixed_mult(a[i], weights[0]) + jo_fixed_mult(b[i], weights[1]) + jo_fixed_mult(c[i], weights[2]) + jo_fixed_mult(d[i], weights[3]);
}

Uint32                                  slHex2Dec(Uint32 value)
{
    Uint32                              digits;
    int                                 shift;

    JO_ZERO(digits);
    for (JO_ZERO(shift); value > 0 && shift < 4 * JO_SGL_DIGITS; shift += 4)
    {
        digits |= (value % 10) << shift;
        value /= 10;
    }
    return (digits);
}

Uint32                                  slDec2Hex(Uint32 value)
{
    Uint32                              number;
    int                                 shift;

    JO_ZERO(number);
    for (shift = 4 * (JO_SGL_DIGITS - 1); shift >= 0; shift -= 4)
        number = number * 10 + ((value >> shift) & 0xf);
    return (number);
}

/*
** Text
*/

/** @brief A place in the text of the engine: its line x this + its column. A place over it: an address of the VRAM */
# define JO_SGL_TEXT_COLUMNS            (0x100)
# define JO_SGL_TEXT_PLACES             (0x10000)
# define JO_SGL_FONT_CHARACTERS         (128)
/** @brief Cells of a page, characters of its lines and its columns; bytes of 16 colors of a cell */
# define JO_SGL_PAGE_CELLS              (64)
# define JO_SGL_CELL_BYTES              (32)
# define JO_SGL_MAP_PAGE_BYTES          (0x2000)
# define JO_SGL_HEXADECIMAL_CHARACTERS  (8)
# define JO_SGL_MATRIX_COLUMN           (11)
/** @brief Columns of the lines cleared by reset_vbar(), lines of a cell */
# define JO_SGL_CELL_LINES              (8)
# define JO_SGL_NUMBER_BUFFER           (32)

/** @brief A layer as the game set it */
typedef struct
{
    const void                          *cells;
    const void                          *maps[4];
    unsigned short                      pattern;
    unsigned char                       color;
    unsigned char                       palette;
    unsigned char                       plane;
    bool                                big;
    bool                                bitmap;
}                                       jo_sgl_layer;

static jo_sgl_layer                     __jo_sgl_layers[JO_VDP2_LAYER_COUNT];
/** @brief NBG0 has the maps of the game: the text of the engine is not displayed */
static bool                             __jo_sgl_nbg0_of_game = false;
static int                              __jo_sgl_text_layer = 0;
static unsigned short                   __jo_sgl_text_color = 0;

/** @brief Bytes of a pattern name of a layer */
static  __jo_force_inline int           jo_sgl_name_bytes(const jo_sgl_layer * const layer)
{
    return (layer->pattern & PNB_1WORD ? 2 : 4);
}

/** @brief Bytes of a cell of a layer: 16, 256, 2048 or 32768, 16.7 million colors */
static int                              jo_sgl_cell_bytes(const jo_sgl_layer * const layer)
{
    static const unsigned char          factors[8] = {1, 2, 4, 4, 8, 8, 8, 8};

    return (JO_SGL_CELL_BYTES * factors[layer->color & 7]);
}

void                                    slCurScrn(const Uint16 screen)
{
    __jo_sgl_text_layer = jo_sgl_layer_of(screen);
}

void                                    slCurColor(const Uint16 color)
{
    __jo_sgl_text_color = color;
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    jo_set_printf_color_index((unsigned char)color);
#endif
}

void                                    *slLocateNbg(const Uint16 column, const Uint16 line, const Uint16 screen)
{
    const jo_sgl_layer                  *layer = &__jo_sgl_layers[jo_sgl_layer_of(screen)];
    const int                           columns = JO_SGL_PAGE_CELLS;
    const unsigned char                 *map;

    if (jo_sgl_layer_of(screen) == 0 && !__jo_sgl_nbg0_of_game)
        return ((void *)(__SIZE_TYPE__)(line * JO_SGL_TEXT_COLUMNS + column));
    // (the page of the cell: the pages one after the other in a plane, then the planes)
    if (layer->plane == PL_SIZE_1x1)
        map = (const unsigned char *)layer->maps[(column / columns & 1) + (line / columns & 1) * 2];
    else
        map = (const unsigned char *)layer->maps[0] + ((column / columns & 1) + (line / columns & 1) * 2) * columns * columns * jo_sgl_name_bytes(layer);
    return ((void *)(map + ((line % columns) * columns + column % columns) * jo_sgl_name_bytes(layer)));
}

void                                    *slLocate(const Uint16 column, const Uint16 line)
{
    return (slLocateNbg(column, line, (Uint16)(__jo_sgl_text_layer ^ 1)));
}

void                                    *slLocatePage(const Uint16 column, const Uint16 line, const Uint16 page)
{
    return ((void *)(__SIZE_TYPE__)(JO_VDP2_VRAM + page * JO_SGL_MAP_PAGE_BYTES + (line * JO_SGL_PAGE_CELLS + column) * sizeof(unsigned short)));
}

/** @brief The cells that Stock() can keep: a byte below JO_SGL_MAP_FIRST_COMMAND for each */
# define JO_SGL_MAP_STOCK_SIZE          (JO_SGL_MAP_FIRST_COMMAND)
/** @brief The banks of the VRAM: A0, A1, B0, B1 */
# define JO_SGL_MAP_BANKS               (4)

/** @brief 2 bytes of the commands of a map */
static unsigned short                   jo_sgl_map_word(const unsigned char ** const commands)
{
    const unsigned char                 *c = *commands;

    *commands += 2;
    return ((unsigned short)(c[0] << 8 | c[1]));
}

/** @brief Write cells one after the other, whose number goes by a step
 *  @return The cell after the last one, in the direction of the stride
 */
static volatile unsigned short          *jo_sgl_map_run(volatile unsigned short *cell, unsigned int count, unsigned short number, const int step, const int stride)
{
    for (; count; --count, cell += stride)
    {
        *cell = number;
        number = (unsigned short)(number + step);
    }
    return (cell);
}

void                                    slExtendScroll(const Uint8 *commands, void * const place)
{
    static unsigned short               stock[JO_SGL_MAP_STOCK_SIZE];
    static const signed char            steps[] = {0, 1, 2, -1, -2};
    volatile unsigned short             *cell = (volatile unsigned short *)place;
    volatile unsigned short             *line;
    const volatile unsigned short       *from;
    const Uint8                         *back = JO_NULL;
    unsigned int                        stock_count = 0;
    unsigned int                        command;
    unsigned int                        count;
    unsigned int                        lines;
    unsigned int                        i;
    unsigned short                      number;
    int                                 step;

    for (;;)
    {
        command = *commands++;
        if (command < JO_SGL_MAP_FIRST_COMMAND)
        {
            *cell++ = stock[command];
            continue;
        }
        command = (command - JO_SGL_MAP_FIRST_COMMAND) >> JO_SGL_MAP_COMMAND_SHIFT;
        switch (command)
        {
            case JO_SGL_MAP_LOCATE_A0:
            case JO_SGL_MAP_LOCATE_A1:
            case JO_SGL_MAP_LOCATE_B0:
            case JO_SGL_MAP_LOCATE_B1:
                cell = (volatile unsigned short *)(JO_VDP2_VRAM + (command - JO_SGL_MAP_LOCATE_A0) * JO_VDP2_BANK_SIZE) + jo_sgl_map_word(&commands);
                break;
            case JO_SGL_MAP_SET:
            case JO_SGL_MAP_STOCK:
                for (count = *commands++ + 1u; count; --count)
                {
                    number = jo_sgl_map_word(&commands);
                    *cell++ = number;
                    if (command == JO_SGL_MAP_STOCK && stock_count < JO_SGL_MAP_STOCK_SIZE)
                        stock[stock_count++] = number;
                }
                break;
            case JO_SGL_MAP_SAME:
            case JO_SGL_MAP_INC:
            case JO_SGL_MAP_INC2:
            case JO_SGL_MAP_DEC:
            case JO_SGL_MAP_DEC2:
                count = *commands++ + 1u;
                cell = jo_sgl_map_run(cell, count, jo_sgl_map_word(&commands), steps[command - JO_SGL_MAP_SAME], 1);
                break;
            case JO_SGL_MAP_ADD:
                count = *commands++ + 1u;
                step = (signed char)*commands++;
                cell = jo_sgl_map_run(cell, count, jo_sgl_map_word(&commands), step, 1);
                break;
            case JO_SGL_MAP_VLINE:
            case JO_SGL_MAP_VLINE_MINUS:
                count = *commands++ + 1u;
                cell = jo_sgl_map_run(cell, count, jo_sgl_map_word(&commands), 0, command == JO_SGL_MAP_VLINE ? JO_SGL_PAGE_CELLS : -JO_SGL_PAGE_CELLS);
                break;
            case JO_SGL_MAP_SKIP:
                cell += (signed char)*commands++;
                break;
            case JO_SGL_MAP_SKIP2:
                cell += (short)jo_sgl_map_word(&commands);
                break;
            case JO_SGL_MAP_COPY:
            case JO_SGL_MAP_REL_COPY:
                if (command == JO_SGL_MAP_COPY)
                {
                    from = (const volatile unsigned short *)(JO_VDP2_VRAM + ((commands[0] << 17 | commands[1] << 9 | commands[2] << 1) & (JO_SGL_MAP_BANKS * JO_VDP2_BANK_SIZE - 1)));
                    commands += 3;
                }
                else
                    from = cell + (short)jo_sgl_map_word(&commands);
                for (count = *commands++ + 1u; count; --count)
                    *cell++ = *from++;
                break;
            case JO_SGL_MAP_FILL:
                count = jo_sgl_map_word(&commands) + 1u;
                jo_sgl_map_run(cell, count, jo_sgl_map_word(&commands), 0, 1);
                break;
            case JO_SGL_MAP_BSR:
                back = commands + sizeof(number);
                /* fall through */
            case JO_SGL_MAP_BRA:
                step = (short)jo_sgl_map_word(&commands);
                commands += step;
                break;
            case JO_SGL_MAP_RTS:
                if (back == JO_NULL)
                    return;
                commands = back;
                back = JO_NULL;
                break;
            case JO_SGL_MAP_BLOCK:
                count = *commands++ + 1u;
                lines = *commands++ + 1u;
                for (line = cell; lines; --lines, line += JO_SGL_PAGE_CELLS)
                    for (JO_ZERO(i); i < count; ++i)
                        line[i] = jo_sgl_map_word(&commands);
                cell += count;
                break;
            case JO_SGL_MAP_BLOCK_FILL:
            case JO_SGL_MAP_BLOCK_INC:
            case JO_SGL_MAP_BLOCK_INC2:
                count = *commands++ + 1u;
                lines = *commands++ + 1u;
                number = jo_sgl_map_word(&commands);
                step = command == JO_SGL_MAP_BLOCK_FILL ? 0 : command == JO_SGL_MAP_BLOCK_INC ? 1 : 2;
                for (line = cell; lines; --lines, line += JO_SGL_PAGE_CELLS, number = (unsigned short)(number + count * step))
                    jo_sgl_map_run(line, count, number, step, 1);
                cell += count;
                break;
            case JO_SGL_MAP_ONE:
                *cell++ = jo_sgl_map_word(&commands);
                break;
            case JO_SGL_MAP_HIGH:
                count = *commands++;
                number = jo_sgl_map_word(&commands);
                *cell++ = number;
                for (; count; --count)
                    *cell++ = (unsigned short)((number & 0xff00) | *commands++);
                break;
            default:
                return;
        }
    }
}

void                                    slPrint(char * const text, void * const place)
{
    const jo_sgl_layer                  *layer = &__jo_sgl_layers[__jo_sgl_text_layer];
    const unsigned int                  where = (unsigned int)(__SIZE_TYPE__)place;
    volatile unsigned short             *cell;
    unsigned int                        character;
    const unsigned char                 *c;

    if (where < JO_SGL_TEXT_PLACES)
    {
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
        jo_print((int)(where % JO_SGL_TEXT_COLUMNS), (int)(where / JO_SGL_TEXT_COLUMNS), text);
#endif
        return;
    }
    cell = (volatile unsigned short *)place;
    for (c = (const unsigned char *)text; *c; ++c)
    {
        character = (((unsigned int)(__SIZE_TYPE__)layer->cells & (4 * JO_VDP2_BANK_SIZE - 1)) + *c * (unsigned int)jo_sgl_cell_bytes(layer)) / JO_SGL_CELL_BYTES;
        if (layer->pattern & PNB_1WORD)
            *cell++ = (unsigned short)(__jo_sgl_text_color << 12 | (character & (layer->pattern & CN_12BIT ? 0xfff : 0x3ff)));
        else
        {
            *cell++ = __jo_sgl_text_color;
            *cell++ = (unsigned short)character;
        }
    }
}

/** @brief A text made by jo_sprintf() at a place */
static __attribute__((format(printf, 2, 3))) void jo_sgl_print(void * const place, const char * const format, ...)
{
    char                                text[JO_PRINTF_BUF_SIZE];
    va_list                             args;

    va_start(args, format);
    jo_vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    slPrint(text, place);
}

void                                    slDispHex(const Uint32 value, void * const place)
{
    jo_sgl_print(place, "%08X", value);
}

void                                    slPrintHex(const Uint32 value, void * const place)
{
    jo_sgl_print(place, "%8X", value);
}

void                                    slPrintFX(const FIXED value, void * const place)
{
    char                                text[JO_SGL_NUMBER_BUFFER];

    jo_sprintf(text, "%k  ", value);
    slPrint(text, place);
}

/** @brief A place more to the right and down of another one */
static void                             *jo_sgl_place(void * const place, const int columns, const int lines)
{
    if ((unsigned int)(__SIZE_TYPE__)place < JO_SGL_TEXT_PLACES)
        return ((void *)((__SIZE_TYPE__)place + (__SIZE_TYPE__)(lines * JO_SGL_TEXT_COLUMNS + columns)));
    return ((unsigned char *)place + (lines * JO_SGL_PAGE_CELLS + columns) * jo_sgl_name_bytes(&__jo_sgl_layers[__jo_sgl_text_layer]));
}

void                                    slPrintMatrix(MATRIX m, void * const place)
{
    MATRIX                              current;
    int                                 row;
    int                                 column;

    if (m == CURRENT)
    {
#ifdef JO_COMPILE_WITH_3D_SUPPORT
        slGetMatrix(current);
#else
        jo_memset(current, 0, sizeof(current));
#endif
        m = current;
    }
    for (JO_ZERO(row); row < XYZ + 1; ++row)
        for (JO_ZERO(column); column < XYZ; ++column)
            slPrintFX(m[row][column], jo_sgl_place(place, column * JO_SGL_MATRIX_COLUMN, row));
}

void                                    setASC_1to8(Uint8 * const font, void * const characters, const Uint32 count, const Uint8 color)
{
    volatile unsigned short             *pixels = (volatile unsigned short *)characters;
    unsigned int                        i;
    int                                 bit;

    for (JO_ZERO(i); i < count * JO_SGL_CELL_LINES; ++i)
        for (bit = 7; bit > 0; bit -= 2)
            *pixels++ = (unsigned short)((font[i] & __jo_bits[bit] ? color << 8 : 0) | (font[i] & __jo_bits[bit - 1] ? color : 0));
}

void                                    setASC_1to4(Uint8 * const font, void * const characters, const Uint32 count, const Uint8 color, const Sint32 skip)
{
    volatile unsigned short             *pixels = (volatile unsigned short *)characters;
    unsigned int                        i;
    unsigned int                        word;
    int                                 bit;

    for (JO_ZERO(i); i < count * JO_SGL_CELL_LINES; ++i)
    {
        JO_ZERO(word);
        for (bit = 7; bit >= 0; --bit)
            word = word << 4 | (font[i] & __jo_bits[bit] ? color & 0xf : 0);
        *pixels++ = (unsigned short)(word >> 16);
        *pixels++ = (unsigned short)word;
        if (i % JO_SGL_CELL_LINES == JO_SGL_CELL_LINES - 1)
            pixels += skip / (int)sizeof(*pixels);
    }
}

void                                    setASC_4to8(Uint8 * const from, void * const characters, const Uint32 count, const Uint8 color)
{
    volatile unsigned short             *pixels = (volatile unsigned short *)characters;
    unsigned int                        i;
    unsigned int                        left;
    unsigned int                        right;

    for (JO_ZERO(i); i < count * JO_SGL_CELL_BYTES; ++i)
    {
        left = from[i] >> 4;
        right = from[i] & 0xf;
        *pixels++ = (unsigned short)((left ? left + color : 0) << 8 | (right ? right + color : 0));
    }
}

Uint8                                   *__jo_sgl_ascii(void)
{
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    const unsigned char                 *font = __jo_vdp2_get_printf_glyph(0);

    return ((Uint8 *)(__SIZE_TYPE__)font);
#else
    static Uint8                        blank[JO_SGL_FONT_CHARACTERS * JO_SGL_CELL_LINES];

    return (blank);
#endif
}

void                                    slScrAscSet(void * const characters)
{
    setASC_1to8(__jo_sgl_ascii(), characters, JO_SGL_FONT_CHARACTERS, 1);
}

/** @brief The cells of a column of the screen from the top: filled down to a line, then blank */
static void                             jo_sgl_bar(const int column, const int line)
{
    static char                         full[2] = "|";
    static char                         blank[2] = " ";
    int                                 i;

    for (JO_ZERO(i); i < jo_core_get_screen_height() / JO_SGL_CELL_LINES; ++i)
        slPrint(i * JO_SGL_CELL_LINES < line ? full : blank, slLocate((Uint16)column, (Uint16)i));
}

void                                    set_vbar(const Uint16 column)
{
    jo_sgl_bar(column, slGetVCount());
}

void                                    reset_vbar(const Uint16 column)
{
    jo_sgl_bar(column, 0);
}

/*
** The scroll screens
*/

/** @brief The banks of the accesses given by the game (slScrCycleSet()) */
# define JO_SGL_BANKS                   (4)

static unsigned int                     __jo_sgl_cycles[JO_SGL_BANKS];
static bool                             __jo_sgl_cycles_of_game = false;
static jo_pos2D_fixed                   __jo_sgl_positions[JO_VDP2_LAYER_RBG0];
/** @brief RBG0: the map of each rotation parameter, their tables of coefficients */
static const unsigned short             *__jo_sgl_rotation_maps[2][16];
static const void                       *__jo_sgl_depths[2] = {JO_NULL, JO_NULL};
static unsigned short                   __jo_sgl_depth_modes[2] = {0, 0};
static unsigned int                     __jo_sgl_rotation_bitmap_size = 0;

static void                             jo_sgl_write_cycles(void)
{
    volatile unsigned short             *registers = &JO_VDP2_CYCA0L;
    int                                 i;

    if (!__jo_sgl_cycles_of_game)
        return;
    for (JO_ZERO(i); i < JO_SGL_BANKS; ++i)
    {
        JO_SGL_SET(registers[2 * i], __jo_sgl_cycles[i] >> 16);
        JO_SGL_SET(registers[2 * i + 1], __jo_sgl_cycles[i]);
    }
}

static void                             jo_sgl_display(const unsigned int screens)
{
    const jo_sgl_layer                  *rbg0 = &__jo_sgl_layers[JO_VDP2_LAYER_RBG0];

    if ((screens & RBG0ON) && rbg0->cells != JO_NULL)
        __jo_vdp2_set_rotation_banks(rbg0->cells, __jo_sgl_rotation_bitmap_size, __jo_sgl_rotation_maps[0][0],
                                     __jo_sgl_depth_modes[0] & K_ON ? __jo_sgl_depths[0] : __jo_sgl_depth_modes[1] & K_ON ? __jo_sgl_depths[1] : JO_NULL);
    jo_set_displayed_screens((jo_scroll_screen)(screens & JO_SGL_ALL_SCREENS));
    jo_sgl_write_cycles();
}

Bool                                    slScrAutoDisp(const Uint32 screens)
{
    __jo_sgl_cycles_of_game = false;
    jo_sgl_display(screens);
    return (TRUE);
}

void                                    slScrDisp(const Uint32 screens)
{
    jo_sgl_display(screens);
}

void                                    slScrCycleSet(const Uint32 a0, const Uint32 a1, const Uint32 b0, const Uint32 b1)
{
    __jo_sgl_cycles[0] = a0;
    __jo_sgl_cycles[1] = a1;
    __jo_sgl_cycles[2] = b0;
    __jo_sgl_cycles[3] = b1;
    __jo_sgl_cycles_of_game = true;
    jo_sgl_write_cycles();
}

void                                    slExtSignal(const Uint16 bits, const Uint16 mask)
{
    JO_SGL_SET_BITS(JO_VDP2_EXTEN, mask, bits);
}

/** @brief The address of a table in 2 registers: the high word then the low one, in words of the VRAM */
static void                             jo_sgl_set_table(volatile unsigned short * const registers, const void * const table, const bool enabled)
{
    const unsigned int                  offset = ((unsigned int)(__SIZE_TYPE__)table & (4 * JO_VDP2_BANK_SIZE - 1)) >> 1;

    JO_SGL_SET(registers[0], offset >> 16 | (enabled ? 0x8000 : 0));
    JO_SGL_SET(registers[1], offset);
}

void                                    slBackColTable(void * const table)
{
    jo_sgl_set_table(&JO_VDP2_BKTAU, table, true);
}

void                                    slLineColTable(void * const table)
{
    jo_sgl_set_table(&JO_VDP2_LCTAU, table, true);
}

void                                    slLine1ColSet(void * const address, const Uint16 color)
{
    *(volatile unsigned short *)address = color;
    jo_sgl_set_table(&JO_VDP2_LCTAU, address, false);
}

void                                    slLineColDisp(const Uint16 screens)
{
    JO_SGL_SET(JO_VDP2_LNCLEN, screens & 0x3f);
}

/** @brief The screen of the game in NBG0, or the text of the engine again (its map at NBG0_MAP) */
static void                             jo_sgl_apply_layer(const int layer)
{
    const jo_sgl_layer                  *l = &__jo_sgl_layers[layer];

    if (l->bitmap || (layer == 0 && !__jo_sgl_nbg0_of_game))
        return;
    __jo_vdp2_set_layer_characters(layer, l->color, l->big);
    __jo_vdp2_set_layer_plane_size(layer, l->plane);
    if (l->cells != JO_NULL)
        __jo_vdp2_set_layer_cells(layer, l->cells, l->palette, l->pattern);
    if (layer != JO_VDP2_LAYER_RBG0)
    {
        if (l->maps[0] != JO_NULL)
            __jo_vdp2_set_layer_maps(layer, l->maps);
        jo_sgl_write_cycles();
        return;
    }
    if (__jo_sgl_rotation_maps[0][0] != JO_NULL)
        __jo_vdp2_set_rotation_maps(0, __jo_sgl_rotation_maps[0]);
    if (__jo_sgl_rotation_maps[1][0] != JO_NULL)
        __jo_vdp2_set_rotation_maps(1, __jo_sgl_rotation_maps[1]);
}

void                                    __jo_sgl_characters(const int layer, const Uint16 type, const Uint16 size)
{
    jo_sgl_layer                        *l = &__jo_sgl_layers[layer];

    l->bitmap = false;
    if (layer == JO_VDP2_LAYER_RBG0)
        __jo_sgl_rotation_bitmap_size = 0;
    l->color = (unsigned char)JO_DIV_BY_16(type);
    l->big = size == CHAR_SIZE_2x2;
    jo_sgl_apply_layer(layer);
}

/** @brief Bytes of a palette of 256 colors in the color RAM */
# define JO_SGL_PALETTE_BYTES           (512)
# define JO_SGL_PALETTE_MASK            (7)

void                                    __jo_sgl_page(const int layer, void * const cells, void * const colors, const Uint16 type)
{
    jo_sgl_layer                        *l = &__jo_sgl_layers[layer];

    l->cells = cells;
    l->palette = (unsigned char)((unsigned int)(__SIZE_TYPE__)colors / JO_SGL_PALETTE_BYTES & JO_SGL_PALETTE_MASK);
    l->pattern = type & (PNB_1WORD | CN_12BIT);
    jo_sgl_apply_layer(layer);
}

void                                    __jo_sgl_plane(const int layer, const Uint16 size)
{
    __jo_sgl_layers[layer].plane = (unsigned char)size;
    jo_sgl_apply_layer(layer);
}

void                                    __jo_sgl_map(const int layer, void * const a, void * const b, void * const c, void * const d)
{
    jo_sgl_layer                        *l = &__jo_sgl_layers[layer];

    if (layer == 0)
    {
        __jo_sgl_nbg0_of_game = (unsigned int)(__SIZE_TYPE__)a != NBG0_MAP;
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
        if (!__jo_sgl_nbg0_of_game)
            jo_init_nbg0_printf();
#endif
    }
    l->maps[0] = a;
    l->maps[1] = b;
    l->maps[2] = c;
    l->maps[3] = d;
    jo_sgl_apply_layer(layer);
}

/** @brief Pixels of a bitmap of BM_512x256, 256 colors: its bytes */
# define JO_SGL_BITMAP_PIXELS           (512 * 256)
# define JO_SGL_BITMAP_TALL             (4)
# define JO_SGL_BITMAP_WIDE             (8)

void                                    __jo_sgl_bitmap(const int layer, const Uint16 type, const Uint16 size, void * const bitmap)
{
    jo_sgl_layer                        *l = &__jo_sgl_layers[layer];

    l->bitmap = true;
    l->color = (unsigned char)JO_DIV_BY_16(type);
    if (layer == JO_VDP2_LAYER_RBG0)
    {
        l->cells = bitmap;
        __jo_sgl_rotation_bitmap_size = JO_SGL_BITMAP_PIXELS / (2 * JO_SGL_CELL_BYTES) * (unsigned int)jo_sgl_cell_bytes(l) *
                                        (size & JO_SGL_BITMAP_TALL ? 2 : 1) * (size & JO_SGL_BITMAP_WIDE ? 2 : 1);
    }
    if (layer == 0)
        __jo_sgl_nbg0_of_game = true;
    __jo_vdp2_set_layer_bitmap(layer, l->color, size, bitmap);
    jo_sgl_write_cycles();
}

void                                    slBMPalette(const Uint16 screen, const Uint16 palette)
{
    jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_BMPNA), screen, JO_SGL_PALETTE_MASK, palette);
}

void                                    __jo_sgl_position(const int layer, const FIXED x, const FIXED y, const bool move)
{
    jo_pos2D_fixed                      *position = &__jo_sgl_positions[layer];

    position->x = move ? position->x + x : x;
    position->y = move ? position->y + y : y;
    switch (layer)
    {
        case 0: jo_vdp2_move_nbg0_fixed(position->x, position->y); break;
        case 1: jo_vdp2_move_nbg1_fixed(position->x, position->y); break;
        case 2: jo_vdp2_move_nbg2(jo_fixed2int(position->x), jo_fixed2int(position->y)); break;
        default: jo_vdp2_move_nbg3(jo_fixed2int(position->x), jo_fixed2int(position->y)); break;
    }
}

/*
** RBG0
*/

/** @brief The rotation without matrix (slLookR()...) */
typedef struct
{
    jo_pos2D_fixed                      look;
    jo_pos2D_fixed                      center;
}                                       jo_sgl_rotation;

static jo_sgl_rotation                  __jo_sgl_rotations[2];
static int                              __jo_sgl_parameter = RA;
/** @brief The next slScrMatSet() is seen by the camera (slScrMatConv()) */
static bool                             __jo_sgl_matrix_converted = false;

/** @brief The current rotation parameter, its table at RBG_PARA_ADR if the game gave none */
static jo_vdp2_rotation_parameter       *jo_sgl_rotation_parameter(void)
{
    jo_vdp2_rotation_parameter          *p = __jo_vdp2_rotation(__jo_sgl_parameter);

    if (p != JO_NULL)
        return (p);
    __jo_vdp2_set_rotation_table((void *)RBG_PARA_ADR);
    return (__jo_vdp2_rotation(__jo_sgl_parameter));
}

void                                    slRparaInitSet(ROTSCROLL * const table)
{
    __jo_vdp2_set_rotation_table(table);
}

void                                    slCurRpara(const Uint16 parameter)
{
    __jo_sgl_parameter = parameter == RB ? RB : RA;
}

void                                    slRparaMode(const Uint16 mode)
{
    JO_SGL_SET(JO_VDP2_RPMD, mode);
}

void                                    slRparaReadCtrlRA(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_RPRCTL, LnRd_Xst | LnRd_Yst | LnRd_KAst, mode);
}

void                                    slRparaReadCtrlRB(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_RPRCTL, JO_MULT_BY_256(LnRd_Xst | LnRd_Yst | LnRd_KAst), JO_MULT_BY_256(mode));
}

void                                    slMakeKtable(void * const table)
{
    __jo_vdp2_fill_depth_table(table);
}

static void                             jo_sgl_set_depths(const int parameter, void * const table, const unsigned short mode)
{
    __jo_sgl_depths[parameter] = table;
    __jo_sgl_depth_modes[parameter] = mode;
    __jo_vdp2_set_depth_table(parameter, table, (unsigned char)mode);
}

void                                    slKtableRA(void * const table, const Uint16 mode)
{
    jo_sgl_set_depths(RA, table, mode);
}

void                                    slKtableRB(void * const table, const Uint16 mode)
{
    jo_sgl_set_depths(RB, table, mode);
}

void                                    slScrMatConv(void)
{
    __jo_sgl_matrix_converted = true;
}

void                                    slScrMatSet(void)
{
    jo_sgl_rotation_parameter();
    if (__jo_sgl_parameter == RB)
        jo_vdp2_draw_rbg0_plane_b(__jo_sgl_matrix_converted);
    else
        jo_vdp2_draw_rbg0_plane_a(__jo_sgl_matrix_converted);
    __jo_sgl_matrix_converted = false;
}

/** @brief The screen turns around center, where the point look of the picture is */
static void                             jo_sgl_move_rotation(void)
{
    jo_vdp2_rotation_parameter          *p = jo_sgl_rotation_parameter();
    const jo_sgl_rotation               *r = &__jo_sgl_rotations[__jo_sgl_parameter];

    p->px = p->cx = (short)jo_fixed2int(r->center.x);
    p->py = p->cy = (short)jo_fixed2int(r->center.y);
    p->mx = r->look.x - r->center.x;
    p->my = r->look.y - r->center.y;
    __jo_vdp2_rotation_changed();
}

void                                    slLookR(const FIXED x, const FIXED y)
{
    __jo_sgl_rotations[__jo_sgl_parameter].look.x = x;
    __jo_sgl_rotations[__jo_sgl_parameter].look.y = y;
    jo_sgl_move_rotation();
}

void                                    slDispCenterR(const FIXED x, const FIXED y)
{
    __jo_sgl_rotations[__jo_sgl_parameter].center.x = x;
    __jo_sgl_rotations[__jo_sgl_parameter].center.y = y;
    jo_sgl_move_rotation();
}

void                                    slZoomR(const FIXED x, const FIXED y)
{
    jo_vdp2_rotation_parameter          *p = jo_sgl_rotation_parameter();

    p->kx = x;
    p->ky = y;
    __jo_vdp2_rotation_changed();
}

void                                    slZrotR(const ANGLE angle)
{
    jo_vdp2_rotation_parameter          *p = jo_sgl_rotation_parameter();
    const FIXED                         sine = slSin(angle);
    const FIXED                         cosine = slCos(angle);

    p->matrix[0] = cosine;
    p->matrix[1] = -sine;
    p->matrix[2] = 0;
    p->matrix[3] = sine;
    p->matrix[4] = cosine;
    p->matrix[5] = 0;
    __jo_vdp2_rotation_changed();
}

/** @brief The shift of the bits of a rotation parameter in the register of the planes: 2 bits of size then 2 of mode */
# define JO_SGL_PLANE_SHIFT_RA          (8)
# define JO_SGL_PLANE_SHIFT_RB          (12)
# define JO_SGL_PLANE_MASK              (3)
# define JO_SGL_OVER_SHIFT              (2)

void                                    slPlaneRB(const Uint16 size)
{
    JO_SGL_SET_BITS(JO_VDP2_PLSZ, JO_SGL_PLANE_MASK << JO_SGL_PLANE_SHIFT_RB, size << JO_SGL_PLANE_SHIFT_RB);
}

void                                    slOverRA(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_PLSZ, JO_SGL_PLANE_MASK << (JO_SGL_PLANE_SHIFT_RA + JO_SGL_OVER_SHIFT), mode << (JO_SGL_PLANE_SHIFT_RA + JO_SGL_OVER_SHIFT));
}

void                                    slOverRB(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_PLSZ, JO_SGL_PLANE_MASK << (JO_SGL_PLANE_SHIFT_RB + JO_SGL_OVER_SHIFT), mode << (JO_SGL_PLANE_SHIFT_RB + JO_SGL_OVER_SHIFT));
}

void                                    slOverPatRA(const Uint16 pattern)
{
    JO_SGL_SET(JO_VDP2_OVPNRA, pattern);
}

void                                    slOverPatRB(const Uint16 pattern)
{
    JO_SGL_SET(JO_VDP2_OVPNRB, pattern);
}

static void                             jo_sgl_one_map(const int parameter, const void * const map)
{
    int                                 i;

    for (JO_ZERO(i); i < 16; ++i)
        __jo_sgl_rotation_maps[parameter][i] = (const unsigned short *)map;
    __jo_vdp2_set_rotation_maps(parameter, __jo_sgl_rotation_maps[parameter]);
}

/** @brief The number of a page: its place in the VRAM, in pages */
static void                             jo_sgl_16_maps(const int parameter, const unsigned char * const pages)
{
    const jo_sgl_layer                  *rbg0 = &__jo_sgl_layers[JO_VDP2_LAYER_RBG0];
    const int                           page = JO_SGL_PAGE_CELLS * JO_SGL_PAGE_CELLS * jo_sgl_name_bytes(rbg0) / (rbg0->big ? 4 : 1);
    int                                 i;

    for (JO_ZERO(i); i < 16; ++i)
        __jo_sgl_rotation_maps[parameter][i] = (const unsigned short *)(JO_VDP2_VRAM + pages[i] * page);
    __jo_vdp2_set_rotation_maps(parameter, __jo_sgl_rotation_maps[parameter]);
}

void                                    sl1MapRA(void * const map)
{
    jo_sgl_one_map(RA, map);
}

void                                    sl1MapRB(void * const map)
{
    jo_sgl_one_map(RB, map);
}

void                                    sl16MapRA(Uint8 * const pages)
{
    jo_sgl_16_maps(RA, pages);
}

void                                    sl16MapRB(Uint8 * const pages)
{
    jo_sgl_16_maps(RB, pages);
}

/*
** Priorities, mixed colors
*/

/** @brief The bits of the registers: a priority, a rate, the mode of the mixed colors, the blur, a color offset */
# define JO_SGL_PRIORITY_MASK           (0x7)
# define JO_SGL_RATE_MASK               (0x1f)
# define JO_SGL_COLOR_MODE_MASK         (0x700)
# define JO_SGL_BLUR_MASK               (0xf000)
# define JO_SGL_COLOR_OFFSET_MASK       (0x1ff)
# define JO_SGL_WINDOW_MASK             (0xbf)
# define JO_SGL_BYTE_MASK               (0xff)

void                                    slPriority(const Sint16 screen, const Uint16 priority)
{
    jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_PRINA), screen, JO_SGL_PRIORITY_MASK, priority);
}

void                                    slColRate(const Sint16 screen, const Uint16 rate)
{
    jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_CCRNA), screen, JO_SGL_RATE_MASK, rate);
}

void                                    slColorCalc(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_CCCTL, JO_SGL_COLOR_MODE_MASK | JO_SGL_ALL_SCREENS, mode);
}

void                                    slColorCalcMode(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_CCCTL, JO_SGL_COLOR_MODE_MASK, mode);
}

void                                    slColorCalcOn(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_CCCTL, JO_SGL_ALL_SCREENS, screens);
}

void                                    slGradationOn(const Uint16 screen)
{
    JO_SGL_SET_BITS(JO_VDP2_CCCTL, JO_SGL_BLUR_MASK, screen);
}

void                                    slScrTransparent(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_BGON, JO_MULT_BY_256(JO_SGL_SCROLL_SCREENS), JO_MULT_BY_256(screens));
}

void                                    slColOffsetOn(const Uint16 screens)
{
    JO_SGL_SET(JO_VDP2_CLOFEN, screens & JO_SGL_ALL_SCREENS);
}

void                                    slColOffsetOff(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_CLOFEN, screens & JO_SGL_ALL_SCREENS, 0);
}

void                                    slColOffsetAUse(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_CLOFSL, screens & JO_SGL_ALL_SCREENS, 0);
    JO_SGL_SET_BITS(JO_VDP2_CLOFEN, screens & JO_SGL_ALL_SCREENS, screens);
}

void                                    slColOffsetBUse(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_CLOFSL, screens & JO_SGL_ALL_SCREENS, screens);
    JO_SGL_SET_BITS(JO_VDP2_CLOFEN, screens & JO_SGL_ALL_SCREENS, screens);
}

void                                    slColOffsetScrn(const Uint16 screens_a, const Uint16 screens_b)
{
    JO_SGL_SET(JO_VDP2_CLOFSL, screens_b & JO_SGL_ALL_SCREENS);
    JO_SGL_SET(JO_VDP2_CLOFEN, (screens_a | screens_b) & JO_SGL_ALL_SCREENS);
}

void                                    slColOffsetA(const Sint16 r, const Sint16 g, const Sint16 b)
{
    JO_SGL_SET(JO_VDP2_COAR, r & JO_SGL_COLOR_OFFSET_MASK);
    JO_SGL_SET(JO_VDP2_COAG, g & JO_SGL_COLOR_OFFSET_MASK);
    JO_SGL_SET(JO_VDP2_COAB, b & JO_SGL_COLOR_OFFSET_MASK);
}

void                                    slColOffsetB(const Sint16 r, const Sint16 g, const Sint16 b)
{
    JO_SGL_SET(JO_VDP2_COBR, r & JO_SGL_COLOR_OFFSET_MASK);
    JO_SGL_SET(JO_VDP2_COBG, g & JO_SGL_COLOR_OFFSET_MASK);
    JO_SGL_SET(JO_VDP2_COBB, b & JO_SGL_COLOR_OFFSET_MASK);
}

/** @brief Layers in the first register of the color RAM offsets, 4 bits each */
# define JO_SGL_COLOR_RAM_LAYERS        (4)

void                                    __jo_sgl_color_ram_offset(const int place, const Uint16 offset)
{
    const int                           shift = 4 * (place % JO_SGL_COLOR_RAM_LAYERS);

    if (place < JO_SGL_COLOR_RAM_LAYERS)
        JO_SGL_SET_BITS(JO_VDP2_CRAOFA, JO_SGL_PALETTE_MASK << shift, offset << shift);
    else
        JO_SGL_SET_BITS(JO_VDP2_CRAOFB, JO_SGL_PALETTE_MASK << shift, offset << shift);
}

/** @brief The bits of the register of the sprites */
# define JO_SGL_SPRITE_TYPE_MASK        (0xf)
# define JO_SGL_SPRITE_WINDOW           (1 << 4)
# define JO_SGL_SPRITE_RGB              (1 << 5)
# define JO_SGL_SPRITE_NUMBER_SHIFT     (8)
# define JO_SGL_SPRITE_CONDITION_SHIFT  (12)
# define JO_SGL_SPRITE_CONDITION_MASK   (3)
# define JO_SGL_SHADOW_SCREENS          (0x3f)
# define JO_SGL_TRANSPARENT_SHADOW      (1 << 8)

void                                    slSpriteType(const Uint16 type)
{
    JO_SGL_SET_BITS(JO_VDP2_SPCTL, JO_SGL_SPRITE_TYPE_MASK, type);
}

void                                    slSpriteColMode(const Uint16 mode)
{
    JO_SGL_SET_BITS(JO_VDP2_SPCTL, JO_SGL_SPRITE_RGB, mode != SPR_PAL ? JO_SGL_SPRITE_RGB : 0);
}

void                                    slSpriteWinMode(const Uint16 enabled)
{
    JO_SGL_SET_BITS(JO_VDP2_SPCTL, JO_SGL_SPRITE_WINDOW, enabled ? JO_SGL_SPRITE_WINDOW : 0);
}

void                                    slSpriteCCalcCond(const Uint16 condition)
{
    JO_SGL_SET_BITS(JO_VDP2_SPCTL, JO_SGL_SPRITE_CONDITION_MASK << JO_SGL_SPRITE_CONDITION_SHIFT, condition << JO_SGL_SPRITE_CONDITION_SHIFT);
}

void                                    slSpriteCCalcNum(const Uint16 number)
{
    JO_SGL_SET_BITS(JO_VDP2_SPCTL, JO_SGL_PRIORITY_MASK << JO_SGL_SPRITE_NUMBER_SHIFT, number << JO_SGL_SPRITE_NUMBER_SHIFT);
}

void                                    slShadowOn(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_SDCTL, JO_SGL_SHADOW_SCREENS, screens);
}

void                                    slTpShadowMode(const Uint16 enabled)
{
    JO_SGL_SET_BITS(JO_VDP2_SDCTL, JO_SGL_TRANSPARENT_SHADOW, enabled ? JO_SGL_TRANSPARENT_SHADOW : 0);
}

/*
** Mosaic, windows, lines, special functions
*/

# define JO_SGL_MOSAIC_MAX              (16)
/** @brief SCRCTL: the vertical scroll of the columns, the rest of the mode */
# define JO_SGL_LINE_MODE_MASK          (0x3e)
/** @brief The special bits of the maps in 1 word (priority, mixed colors), and the ones of the bitmaps */
# define JO_SGL_MAP_PRIORITY            (1 << 9)
# define JO_SGL_MAP_BLEND               (1 << 8)
# define JO_SGL_BITMAP_PRIORITY         (1 << 5)
# define JO_SGL_BITMAP_BLEND            (1 << 4)
# define JO_SGL_SPECIAL_MODE_MASK       (3)

static void                             *__jo_sgl_columns = JO_NULL;
static bool                             __jo_sgl_column_scroll[2] = {false, false};

void                                    slScrMosaicOn(const Uint16 screens)
{
    JO_SGL_SET_BITS(JO_VDP2_MZCTL, JO_SGL_SCROLL_SCREENS, screens);
}

void                                    slScrMosSize(const Uint16 width, const Uint16 height)
{
    const int                           w = JO_CLAMP((int)width, 1, JO_SGL_MOSAIC_MAX);
    const int                           h = JO_CLAMP((int)height, 1, JO_SGL_MOSAIC_MAX);

    JO_SGL_SET_BITS(JO_VDP2_MZCTL, JO_MULT_BY_256(JO_SGL_BYTE_MASK), (h - 1) << 12 | (w - 1) << 8);
}

void                                    slScrLineWindow0(void * const table)
{
    jo_sgl_set_table(&JO_VDP2_LWTA0U, table, table != JO_NULL);
}

void                                    slScrLineWindow1(void * const table)
{
    jo_sgl_set_table(&JO_VDP2_LWTA1U, table, table != JO_NULL);
}

void                                    slScrWindowMode(const Uint16 screen, const Uint16 mode)
{
    jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_WCTLA), screen, JO_SGL_WINDOW_MASK, mode);
}

static void                             jo_sgl_update_columns(void)
{
    if (__jo_sgl_columns != JO_NULL)
        __jo_vdp2_set_column_scroll_table(__jo_sgl_columns, __jo_sgl_column_scroll[0], __jo_sgl_column_scroll[1]);
}

void                                    slLineScrollMode(const Uint16 screen, const Uint16 mode)
{
    jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_SCRCTL), screen, JO_SGL_LINE_MODE_MASK, mode);
    __jo_sgl_column_scroll[jo_sgl_layer_of(screen) & 1] = (mode & VCellScroll) != 0;
    jo_sgl_update_columns();
}

void                                    slVCellTable(void * const table)
{
    __jo_sgl_columns = table;
    jo_sgl_update_columns();
}

void                                    slLineScrollTable0(void * const table)
{
    __jo_vdp2_set_layer_line_scroll_table(0, table);
}

void                                    slLineScrollTable1(void * const table)
{
    __jo_vdp2_set_layer_line_scroll_table(1, table);
}

void                                    __jo_sgl_special_mode(const bool blend, const int layer, const Uint16 mode)
{
    const int                           shift = JO_MULT_BY_2(layer);

    if (blend)
        JO_SGL_SET_BITS(JO_VDP2_SFCCMD, JO_SGL_SPECIAL_MODE_MASK << shift, mode << shift);
    else
        JO_SGL_SET_BITS(JO_VDP2_SFPRMD, JO_SGL_SPECIAL_MODE_MASK << shift, mode << shift);
}

void                                    slSpecialFuncCodeA(const Uint16 colors)
{
    JO_SGL_SET_BITS(JO_VDP2_SFCODE, JO_SGL_BYTE_MASK, colors);
}

void                                    slSpecialFuncCodeB(const Uint16 colors)
{
    JO_SGL_SET_BITS(JO_VDP2_SFCODE, JO_MULT_BY_256(JO_SGL_BYTE_MASK), JO_MULT_BY_256(colors));
}

void                                    slSpecialFuncSelectB(const Uint16 screens)
{
    JO_SGL_SET(JO_VDP2_SFSEL, screens & JO_SGL_SCROLL_SCREENS);
}

void                                    __jo_sgl_special_bit(const bool blend, const int screen, const Uint16 enabled)
{
    const int                           layer = jo_sgl_layer_of(screen);
    const unsigned short                map = blend ? JO_SGL_MAP_BLEND : JO_SGL_MAP_PRIORITY;
    const unsigned short                bitmap = blend ? JO_SGL_BITMAP_BLEND : JO_SGL_BITMAP_PRIORITY;

    // (a register per screen, one after the other: PNCN0 to PNCN3, PNCR)
    __jo_vdp2_write_register_bits(JO_SGL_REGISTER(JO_VDP2_PNCN0) + JO_MULT_BY_2((unsigned int)layer), map, enabled ? map : 0);
    if (screen == scnNBG0 || screen == scnNBG1)
        jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_BMPNA), screen, bitmap, enabled ? bitmap : 0);
    else if (layer == JO_VDP2_LAYER_RBG0)
        jo_sgl_set_screen_byte(JO_SGL_REGISTER(JO_VDP2_BMPNA), bmRBG0, bitmap, enabled ? bitmap : 0);
}

/*
** Drawing in a bitmap of 256 colors
*/

static volatile signed char             *__jo_sgl_canvas = JO_NULL;
static int                              __jo_sgl_canvas_width = 0;
static int                              __jo_sgl_canvas_height = 0;
static int                              __jo_sgl_canvas_x = 0;
static int                              __jo_sgl_canvas_y = 0;

Bool                                    slInitBitMap(const Uint16 screen, const Uint16 size, void * const bitmap)
{
    if ((unsigned int)(__SIZE_TYPE__)bitmap & (JO_VDP2_BANK_SIZE - 1))
        return (FALSE);
    __jo_sgl_bitmap(screen == bmRBG0 ? JO_VDP2_LAYER_RBG0 : screen ^ 1, COL_TYPE_256, size, bitmap);
    __jo_sgl_canvas = (volatile signed char *)bitmap;
    __jo_sgl_canvas_width = size & JO_SGL_BITMAP_WIDE ? 1024 : 512;
    __jo_sgl_canvas_height = size & JO_SGL_BITMAP_TALL ? 512 : 256;
    __jo_sgl_canvas_x = jo_core_get_screen_width() / 2;
    __jo_sgl_canvas_y = jo_core_get_screen_height() / 2;
    return (TRUE);
}

void                                    slBitMapBase(const Sint16 x, const Sint16 y)
{
    __jo_sgl_canvas_x = x;
    __jo_sgl_canvas_y = y;
}

Sint8                                   *slLocateBitMap(const Sint16 x, const Sint16 y)
{
    const int                           column = x + __jo_sgl_canvas_x;
    const int                           line = y + __jo_sgl_canvas_y;

    if (__jo_sgl_canvas == JO_NULL || column < 0 || column >= __jo_sgl_canvas_width || line < 0 || line >= __jo_sgl_canvas_height)
        return (JO_NULL);
    return ((Sint8 *)(__SIZE_TYPE__)&__jo_sgl_canvas[line * __jo_sgl_canvas_width + column]);
}

void                                    slClearBitMap(const Sint8 color)
{
    const unsigned int                  pixels = (unsigned char)color * 0x01010101u;
    volatile unsigned int               *p = (volatile unsigned int *)__jo_sgl_canvas;
    int                                 n;

    for (n = __jo_sgl_canvas_width * __jo_sgl_canvas_height / (int)sizeof(*p); p != JO_NULL && n > 0; --n)
        *p++ = pixels;
}

Bool                                    slBMPset(const Sint16 x, const Sint16 y, const Sint8 color)
{
    volatile Sint8                      *pixel = slLocateBitMap(x, y);

    if (pixel == JO_NULL)
        return (FALSE);
    *pixel = color;
    return (TRUE);
}

Sint8                                   slBMPoint(const Sint16 x, const Sint16 y)
{
    const volatile Sint8                *pixel = slLocateBitMap(x, y);

    return (pixel == JO_NULL ? 0 : *pixel);
}

/** @brief The 8 points of a circle at the same angle from its axes */
static void                             jo_sgl_circle_points(const int x, const int y, const int a, const int b, const Sint8 color)
{
    static const signed char            signs[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    int                                 i;

    for (JO_ZERO(i); i < 4; ++i)
    {
        slBMPset((Sint16)(x + signs[i][0] * a), (Sint16)(y + signs[i][1] * b), color);
        slBMPset((Sint16)(x + signs[i][0] * b), (Sint16)(y + signs[i][1] * a), color);
    }
}

void                                    slBMCircle(const Sint16 x, const Sint16 y, const Sint16 radius, const Sint8 color)
{
    int                                 a = radius;
    int                                 b;
    int                                 error = 1 - radius;

    for (JO_ZERO(b); b <= a; ++b)
    {
        jo_sgl_circle_points(x, y, a, b, color);
        if (error < 0)
            error += 2 * b + 3;
        else
        {
            --a;
            error += 2 * (b - a) + 3;
        }
    }
}

Bool                                    slBMLine(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, const Sint8 color)
{
    const int                           width = JO_ABS(x2 - x1);
    const int                           height = JO_ABS(y2 - y1);
    const int                           step_x = x2 < x1 ? -1 : 1;
    const int                           step_y = y2 < y1 ? -1 : 1;
    int                                 x = x1;
    int                                 y = y1;
    int                                 error = width - height;
    int                                 left;
    int                                 twice;
    Bool                                drawn = FALSE;

    for (left = JO_MAX(width, height); left >= 0; --left)
    {
        drawn |= slBMPset((Sint16)x, (Sint16)y, color);
        twice = 2 * error;
        if (twice > -height)
        {
            error -= height;
            x += step_x;
        }
        if (twice < width)
        {
            error += width;
            y += step_y;
        }
    }
    return (drawn);
}

Bool                                    slBMBox(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, const Sint8 color)
{
    Bool                                drawn;

    drawn = slBMLine(x1, y1, x2, y1, color);
    drawn |= slBMLine(x2, y1, x2, y2, color);
    drawn |= slBMLine(x2, y2, x1, y2, color);
    drawn |= slBMLine(x1, y2, x1, y1, color);
    return (drawn);
}

Bool                                    slBMBoxFill(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, const Sint8 color)
{
    Bool                                drawn = FALSE;
    int                                 y;

    for (y = JO_MIN(y1, y2); y <= JO_MAX(y1, y2); ++y)
        drawn |= slBMLine(x1, (Sint16)y, x2, (Sint16)y, color);
    return (drawn);
}

/** @brief A rectangle between the bitmap and a buffer
 *  @param write The buffer to the bitmap
 *  @param mask The color 0 of the buffer is not written */
static Bool                             jo_sgl_copy_pixels(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels, const bool write, const bool mask)
{
    Sint8                               *p = pixels;
    volatile Sint8                      *pixel;
    Bool                                seen = FALSE;
    int                                 x;
    int                                 y;

    for (y = y1; y < y2; ++y)
        for (x = x1; x < x2; ++x, ++p)
        {
            if ((pixel = slLocateBitMap((Sint16)x, (Sint16)y)) == JO_NULL)
                continue;
            seen = TRUE;
            if (!write)
                *p = *pixel;
            else if (!mask || *p != 0)
                *pixel = *p;
        }
    return (seen);
}

Bool                                    slBMGet(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels)
{
    return (jo_sgl_copy_pixels(x1, y1, x2, y2, pixels, false, false));
}

Bool                                    slBMPut(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels)
{
    return (jo_sgl_copy_pixels(x1, y1, x2, y2, pixels, true, false));
}

Bool                                    slBMSprPut(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels)
{
    return (jo_sgl_copy_pixels(x1, y1, x2, y2, pixels, true, true));
}

/*
** Sprites
*/

/** @brief The point of a sprite at its position: 1 to 3 from its left, x 4 from its top */
# define JO_SGL_ZOOM_SHIFT              (8)
# define JO_SGL_ZOOM_MIDDLE             (2)

/** @brief Draw a sprite with a point of it at its position */
static Bool                             jo_sgl_draw_sprite(const FIXED * const pos, const SPR_ATTR * const attr, const FIXED scale_x, const FIXED scale_y, const ANGLE angle,
                                                           const Uint16 flip)
{
    const jo_texture_definition         *texture = &__jo_sprite_def[attr->texno < JO_MAX_SPRITE ? attr->texno : 0];
    const int                           point = (attr->dir & __JO_SGL_ZOOM_POINT) >> JO_SGL_ZOOM_SHIFT;
    jo_vdp1_sprite_attribute            drawn;
    jo_vdp1_sprite_position             place = {pos[X], pos[Y], pos[Z], scale_x, scale_y};

    drawn = *(const jo_vdp1_sprite_attribute *)attr;
    drawn.direction = (unsigned short)((attr->dir & ~__JO_SGL_ZOOM_POINT) ^ flip);
    if (point != 0)
    {
        place.x += (JO_SGL_ZOOM_MIDDLE - (point & 3)) * (scale_x * texture->width / 2);
        place.y += (JO_SGL_ZOOM_MIDDLE - (point >> 2)) * (scale_y * texture->height / 2);
    }
    return (scale_x == scale_y ? __jo_vdp1_draw_sprite(&place, &drawn, angle) : __jo_vdp1_draw_sprite_hv(&place, &drawn, angle));
}

Bool                                    slDispSprite(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle)
{
    return (jo_sgl_draw_sprite(pos, attr, pos[S], pos[S], angle, 0));
}

/** @brief The flips of a mirrored sprite */
static  __jo_force_inline Uint16        jo_sgl_mirror(const FIXED x, const FIXED y)
{
    return ((Uint16)((x < 0 ? JO_VDP1_DIRECTION_COMMAND(sprHflip) ^ JO_VDP1_DIRECTION_COMMAND(sprNoflip) : 0) ^
                     (y < 0 ? JO_VDP1_DIRECTION_COMMAND(sprVflip) ^ JO_VDP1_DIRECTION_COMMAND(sprNoflip) : 0)));
}

Bool                                    slDispSpriteHV(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle)
{
    return (jo_sgl_draw_sprite(pos, attr, JO_ABS(pos[Sh]), JO_ABS(pos[Sv]), angle, jo_sgl_mirror(pos[Sh], pos[Sv])));
}

Bool                                    slDispSpriteSZ(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle)
{
    const jo_texture_definition         *texture = &__jo_sprite_def[attr->texno < JO_MAX_SPRITE ? attr->texno : 0];

    if (texture->width == 0 || texture->height == 0 || pos[Sh] == 0 || pos[Sv] == 0)
        return (FALSE);
    return (jo_sgl_draw_sprite(pos, attr, JO_ABS(pos[Sh]) / texture->width, JO_ABS(pos[Sv]) / texture->height, angle, jo_sgl_mirror(pos[Sh], pos[Sv])));
}

Bool                                    slSetSprite(SPRITE * const command, const FIXED depth)
{
    const jo_vdp1_window                *window = &__jo_vdp1_windows[__jo_vdp1_current_window];
    const int                           function = command->CTRL & JO_VDP1_DIRECTION_FUNCTION_MASK;
    const bool                          sized = function == JO_VDP1_CMD_SCALED_SPRITE && (command->CTRL & __JO_SGL_ZOOM_POINT) != 0;
    jo_vdp1_command                     *cmd = __jo_vdp1_add_command(depth);
    unsigned short                      link;
    short                               *points;
    int                                 i;

    if (cmd == JO_NULL)
        return (FALSE);
    link = cmd->link;
    *cmd = *(const jo_vdp1_command *)command;
    cmd->link = link;
    points = &cmd->xa;
    // (a sprite with a point at its position: its second point is its size)
    for (JO_ZERO(i); i < 4; ++i)
        if (i != 1 || !sized)
        {
            points[2 * i] = (short)(points[2 * i] + window->center_x - window->origin_x);
            points[2 * i + 1] = (short)(points[2 * i + 1] + window->center_y - window->origin_y);
        }
    return (TRUE);
}

/** @brief The VDP1: the end of the drawing, the pixels of a line of its image */
# define JO_SGL_DRAWING_ENDED           (2)
# define JO_SGL_IMAGE_WIDTH             (512)

void                                    slGetFrameData(void * const image, const Uint16 width, const Uint16 height)
{
    const volatile unsigned short       *line;
    unsigned short                      *pixel = (unsigned short *)image;
    int                                 x;
    int                                 y;

#ifndef JO_PC
    while ((JO_VDP1_EDSR & JO_SGL_DRAWING_ENDED) == 0)
        jo_cpu_pause();
#endif
    for (JO_ZERO(y); y < height; ++y)
    {
        line = (const volatile unsigned short *)JO_VDP1_FB + y * __jo_screen.background_height / height * JO_SGL_IMAGE_WIDTH;
        for (JO_ZERO(x); x < width; ++x)
            *pixel++ = line[x * __jo_screen.background_width / width];
    }
}

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/*
** Matrices
*/

/** @brief Values of a matrix: its axes, then all of it */
# define JO_SGL_AXES                    (XYZ * XYZ)

static MATRIX                           __jo_sgl_kept_matrix = {{JO_FIXED_1, 0, 0}, {0, JO_FIXED_1, 0}, {0, 0, JO_FIXED_1}, {0, 0, 0}};

/** @brief The matrix of a function: the current one for CURRENT */
static  __jo_force_inline FIXED         (*jo_sgl_matrix(MATRIX m))[XYZ]
{
    return (m == CURRENT ? __jo_3d_current_matrix() : m);
}

void                                    __jo_sgl_rotate(const int axis, const FIXED sine, const FIXED cosine)
{
    FIXED                               (*m)[XYZ] = __jo_3d_current_matrix();
    FIXED                               *a = m[(axis + 1) % XYZ];
    FIXED                               *b = m[(axis + 2) % XYZ];
    FIXED                               before;
    int                                 i;

    for (JO_ZERO(i); i < XYZ; ++i)
    {
        before = a[i];
        a[i] = jo_fixed_mult(before, cosine) + jo_fixed_mult(b[i], sine);
        b[i] = jo_fixed_mult(b[i], cosine) - jo_fixed_mult(before, sine);
    }
}

void                                    slRotAX(const FIXED x, const FIXED y, const FIXED z, const ANGLE angle)
{
    const jo_pos3D_fixed                axis = {x, y, z};

    jo_3d_rotate_matrix_axis(&axis, angle);
}

void                                    slInitMatrix(void)
{
    __jo_3d_reset_matrix();
}

void                                    slUnitAngle(MATRIX m)
{
    FIXED                               *v = jo_sgl_matrix(m)[0];
    int                                 i;

    for (JO_ZERO(i); i < JO_SGL_AXES; ++i)
        v[i] = i % (XYZ + 1) == 0 ? JO_FIXED_1 : 0;
}

void                                    slUnitTranslate(MATRIX m)
{
    FIXED                               *v = jo_sgl_matrix(m)[XYZ];

    JO_ZERO(v[X]);
    JO_ZERO(v[Y]);
    JO_ZERO(v[Z]);
}

void                                    slUnitMatrix(MATRIX m)
{
    slUnitAngle(m);
    slUnitTranslate(m);
}

Bool                                    slPushUnitMatrix(void)
{
    jo_3d_push_matrix();
    slUnitMatrix(CURRENT);
    return (TRUE);
}

Bool                                    slIncMatrixPtr(void)
{
    MATRIX                              after;
    FIXED                               (*before)[XYZ] = __jo_3d_current_matrix();

    jo_memcpy(after, before + XYZ + 1, sizeof(after));
    jo_3d_push_matrix();
    if (__jo_3d_current_matrix() == before)
        return (FALSE);
    slLoadMatrix(after);
    return (TRUE);
}

void                                    slLoadMatrix(MATRIX m)
{
    jo_memcpy(__jo_3d_current_matrix(), m, sizeof(MATRIX));
}

Bool                                    slCopyMatrix(void)
{
    FIXED                               (*m)[XYZ] = __jo_3d_current_matrix();

    jo_3d_pop_matrix();
    if (__jo_3d_current_matrix() == m)
        return (FALSE);
    jo_3d_push_matrix();
    return (TRUE);
}

void                                    slGetTranslate(FIXED * const position)
{
    jo_memcpy(position, __jo_3d_current_matrix()[XYZ], sizeof(VECTOR));
}

void                                    slLoadTranslate(const FIXED x, const FIXED y, const FIXED z)
{
    FIXED                               *v = __jo_3d_current_matrix()[XYZ];

    v[X] = x;
    v[Y] = y;
    v[Z] = z;
}

void                                    slRegistMatrix(MATRIX m)
{
    jo_memcpy(__jo_sgl_kept_matrix, jo_sgl_matrix(m), sizeof(MATRIX));
}

void                                    slRegistTranslate(const FIXED x, const FIXED y, const FIXED z)
{
    const jo_pos3D_fixed                point = {x, y, z};
    jo_pos3D_fixed                      place;

    jo_3d_transform_point_by((const jo_fixed (*)[3])__jo_sgl_kept_matrix, &point, &place);
    slLoadTranslate(place.x, place.y, place.z);
}

void                                    slInversMatrix(void)
{
    FIXED                               (*m)[XYZ] = __jo_3d_current_matrix();
    FIXED                               inverse[XYZ][XYZ];
    FIXED                               position[XYZ];
    int                                 i;
    int                                 j;

    if (!__jo_vdp2_invert_axes(m[0], inverse))
        return;
    for (JO_ZERO(i); i < XYZ; ++i)
        position[i] = -jo_fixed_dot(inverse[i], m[XYZ]);
    for (JO_ZERO(i); i < XYZ; ++i)
    {
        for (JO_ZERO(j); j < XYZ; ++j)
            m[j][i] = inverse[i][j];
        m[XYZ][i] = position[i];
    }
}

void                                    slTransposeMatrix(void)
{
    FIXED                               (*m)[XYZ] = __jo_3d_current_matrix();
    FIXED                               v;
    int                                 i;
    int                                 j;

    for (JO_ZERO(i); i < XYZ; ++i)
        for (j = i + 1; j < XYZ; ++j)
        {
            v = m[i][j];
            m[i][j] = m[j][i];
            m[j][i] = v;
        }
}

void                                    slMultiMatrix(MATRIX m)
{
    jo_3d_place_matrix((const jo_pos3D_fixed *)m[XYZ], (const jo_pos3D_fixed *)m[X], (const jo_pos3D_fixed *)m[Y], (const jo_pos3D_fixed *)m[Z]);
}

void                                    slSetScreenDist(const FIXED distance)
{
    // (the angle of view that has this distance)
    __jo_3d_set_perspective((jo_angle)(2 * jo_atan2_fixed(JO_MULT_BY_65536(__jo_screen.width_2), distance)));
}

FIXED                                   slCalcPoint(const FIXED x, const FIXED y, const FIXED z, FIXED * const result)
{
    const jo_pos3D_fixed                point = {x, y, z};

    jo_3d_transform_point(&point, (jo_pos3D_fixed *)result);
    return (result[Z]);
}

FIXED                                   slCalcVector(VECTOR vector, VECTOR result)
{
    const FIXED                         *position = __jo_3d_current_matrix()[XYZ];
    int                                 i;

    slCalcPoint(vector[X], vector[Y], vector[Z], result);
    for (JO_ZERO(i); i < XYZ; ++i)
        result[i] -= position[i];
    return (result[Z]);
}

FIXED                                   slConvert3Dto2DFX(FIXED * const point, FIXED * const place)
{
    jo_pos3D_fixed                      seen;

    jo_3d_point_to_screen((const jo_pos3D_fixed *)point, &seen);
    place[X] = seen.x;
    place[Y] = seen.y;
    return (seen.z);
}

FIXED                                   slConvert3Dto2D(FIXED * const point, Sint32 * const place)
{
    FIXED                               seen[XY];
    const FIXED                         depth = slConvert3Dto2DFX(point, seen);

    place[X] = jo_fixed2int(seen[X]);
    place[Y] = jo_fixed2int(seen[Y]);
    return (depth);
}

/** @brief The results of slCheckOnScreen() */
# define JO_SGL_TOO_NEAR                (-1)
# define JO_SGL_OUT_OF_SCREEN           (-2)

FIXED                                   slCheckOnScreen(FIXED * const center, const FIXED radius)
{
    VECTOR                              seen;

    slCalcPoint(center[X], center[Y], center[Z], seen);
    if (seen[Z] + radius < __jo_vdp1_near_clip())
        return (JO_SGL_TOO_NEAR);
    if (!jo_3d_is_bounding_sphere_seen((const jo_pos3D_fixed *)center, radius))
        return (JO_SGL_OUT_OF_SCREEN);
    return (JO_MAX(seen[Z], 0));
}

FIXED                                   slCheckOnScreen0(const FIXED radius)
{
    VECTOR                              center = {0, 0, 0};

    return (slCheckOnScreen(center, radius));
}

/*
** Models
*/

Bool                                    slPutSprite(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle)
{
    const jo_vdp1_sprite_position       place = {pos[X], pos[Y], pos[Z], JO_ABS(pos[S]), JO_ABS(pos[S])};
    jo_vdp1_sprite_attribute            drawn;

    drawn = *(const jo_vdp1_sprite_attribute *)attr;
    drawn.direction = (unsigned short)(attr->dir & ~__JO_SGL_ZOOM_POINT);
    return (__jo_vdp1_draw_sprite_3d(&place, &drawn, angle));
}

/** @brief The depth of a polygon, from the ones of its points and its sort */
static FIXED                            jo_sgl_polygon_depth(const jo_pos3D_fixed * const points, const int sort)
{
    FIXED                               least = points[0].z;
    FIXED                               most = points[0].z;
    FIXED                               sum = 0;
    int                                 i;

    for (JO_ZERO(i); i < 4; ++i)
    {
        least = JO_MIN(least, points[i].z);
        most = JO_MAX(most, points[i].z);
        sum += points[i].z / 4;
    }
    return (sort == SORT_MIN ? least : sort == SORT_MAX ? most : sum);
}

Bool                                    slDispPolygon(PDATA * const model, const Uint16 same_attribute)
{
    const ATTR                          *attr;
    const POLYGON                       *polygon;
    jo_pos3D_fixed                      points[4];
    jo_pos2D_fixed                      places[4];
    jo_vdp1_sprite_attribute            drawn;
    long long                           side;
    unsigned int                        i;
    int                                 j;
    Bool                                all = TRUE;

    for (JO_ZERO(i); i < model->nbPolygon; ++i)
    {
        polygon = &model->pltbl[i];
        attr = &model->attbl[same_attribute == 0 ? 0 : i];
        for (JO_ZERO(j); j < 4; ++j)
        {
            jo_3d_transform_point((const jo_pos3D_fixed *)model->pntbl[polygon->Vertices[j]], &points[j]);
            places[j].x = points[j].x;
            places[j].y = points[j].y;
        }
        // (its diagonals: the points turn to the right when its front is seen)
        side = (long long)(points[2].x - points[0].x) * (points[3].y - points[1].y) - (long long)(points[2].y - points[0].y) * (points[3].x - points[1].x);
        if (attr->flag == Single_Plane && side <= 0)
            continue;
        drawn.texture_id = attr->texno;
        drawn.draw_mode = attr->atrb;
        drawn.color = attr->colno;
        drawn.gouraud_table = attr->gstb;
        drawn.direction = attr->dir;
        if (!__jo_vdp1_draw_sprite_4p(places, jo_sgl_polygon_depth(points, attr->sort & SORT_CEN), &drawn))
            all = FALSE;
    }
    return (all);
}

Bool                                    slPutObject(OBJECT * const object)
{
    slTranslate(object->pos[X], object->pos[Y], object->pos[Z]);
    slRotX(object->ang[X]);
    slRotY(object->ang[Y]);
    slRotZ(object->ang[Z]);
    slScale(object->scl[X], object->scl[Y], object->scl[Z]);
    return (object->pat == JO_NULL ? TRUE : slPutPolygon(object->pat));
}

/*
** Lights
*/

/** @brief The levels of a light, the one that changes nothing, a component of a color */
# define JO_SGL_LIGHT_LEVELS            (32)
# define JO_SGL_LIGHT_NEUTRAL           (16)
# define JO_SGL_COMPONENT_BITS          (5)
# define JO_SGL_COMPONENT_MASK          (0x1f)
/** @brief The images whose tables the VDP1 may still read */
# define JO_SGL_GOURAUD_SETS            (3)

static GOURAUDTBL                       *__jo_sgl_gouraud = JO_NULL;
static unsigned char                    *__jo_sgl_point_levels = JO_NULL;
static unsigned int                     __jo_sgl_gouraud_max = 0;
static unsigned int                     __jo_sgl_gouraud_count = 0;
static unsigned int                     __jo_sgl_gouraud_set = 0;
static unsigned int                     __jo_sgl_gouraud_sets = 0;
static unsigned int                     __jo_sgl_gouraud_address = 0;
static unsigned short                   __jo_sgl_gouraud_colors[JO_SGL_LIGHT_LEVELS];
static unsigned short                   __jo_sgl_ambient = 0;
static unsigned short                   __jo_sgl_flat_color = CD_White;

/** @brief The color of a level, from a dark color to a bright one */
static unsigned short                   jo_sgl_level_color(const unsigned int dark, const unsigned int bright, const int level)
{
    unsigned int                        color;
    int                                 shift;
    int                                 from;
    int                                 to;

    JO_ZERO(color);
    for (JO_ZERO(shift); shift < 3 * JO_SGL_COMPONENT_BITS; shift += JO_SGL_COMPONENT_BITS)
    {
        from = (int)(dark >> shift & JO_SGL_COMPONENT_MASK);
        to = (int)(bright >> shift & JO_SGL_COMPONENT_MASK);
        color |= (unsigned int)(from + (to - from) * level / (JO_SGL_LIGHT_LEVELS - 1)) << shift;
    }
    return ((unsigned short)color);
}

void                                    slSetGouraudTbl(Uint16 * const colors)
{
    jo_memcpy(__jo_sgl_gouraud_colors, colors, sizeof(__jo_sgl_gouraud_colors));
}

void                                    slSetGouraudColor(const Uint16 color)
{
    int                                 i;

    for (JO_ZERO(i); i < JO_SGL_LIGHT_LEVELS; ++i)
        __jo_sgl_gouraud_colors[i] = jo_sgl_level_color(__jo_sgl_ambient, color, i);
}

/** @brief The tables of the lit polygons: a color for each level */
static void                             jo_sgl_write_flat_light(void)
{
    volatile unsigned short             *table = (volatile unsigned short *)(JO_VDP1_VRAM + JO_VDP1_LIGHT_TABLE_OFFSET);
    int                                 i;

    for (JO_ZERO(i); i < 4 * JO_SGL_LIGHT_LEVELS; ++i)
        table[i] = jo_sgl_level_color(__jo_sgl_ambient, __jo_sgl_flat_color, i / 4);
}

void                                    slSetFlatColor(const Uint16 color)
{
    __jo_sgl_flat_color = color;
    jo_sgl_write_flat_light();
}

void                                    slSetAmbient(const Uint16 color)
{
    __jo_sgl_ambient = color;
    jo_sgl_write_flat_light();
}

void                                    slInitGouraud(GOURAUDTBL * const tables, const Uint32 count, const Uint32 address, Uint8 * const work)
{
    __jo_sgl_gouraud = tables;
    __jo_sgl_gouraud_max = count;
    __jo_sgl_gouraud_count = 0;
    __jo_sgl_gouraud_set = 0;
    __jo_sgl_point_levels = work;
    __jo_sgl_gouraud_sets = JO_SGL_GOURAUD_SETS;
    __jo_sgl_gouraud_address = __jo_sgl_textures != JO_NULL ? 0 : jo_3d_add_gouraud_tables(JO_NULL, count * JO_SGL_GOURAUD_SETS);
    // (all the memory of the textures is the one of the game: its place, one set)
    if (__jo_sgl_gouraud_address == 0)
    {
        __jo_sgl_gouraud_address = address;
        __jo_sgl_gouraud_sets = 1;
    }
    if (__jo_sgl_gouraud_colors[JO_SGL_LIGHT_LEVELS - 1] == 0)
        slSetGouraudColor(CD_White);
}

/** @brief The tables of the image to the VRAM, the next image takes the next set */
static void                             jo_sgl_gouraud_frame(void)
{
    if (__jo_sgl_gouraud_count == 0)
        return;
    jo_dma_copy(__jo_sgl_gouraud, (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sgl_gouraud_address + __jo_sgl_gouraud_set * __jo_sgl_gouraud_max)),
                __jo_sgl_gouraud_count * sizeof(*__jo_sgl_gouraud));
    __jo_sgl_gouraud_count = 0;
    if (++__jo_sgl_gouraud_set >= __jo_sgl_gouraud_sets)
        __jo_sgl_gouraud_set = 0;
}

/** @brief The level of the light of each point of a model */
static void                             jo_sgl_light_points(const XPDATA * const model, const FIXED * const light)
{
    FIXED                               (*m)[XYZ] = __jo_3d_current_matrix();
    jo_vector_fixed                     direction;
    FIXED                               cosine;
    unsigned int                        i;

    // (the light in the space of the model: one product for each point)
    direction.x = jo_fixed_dot(m[X], light);
    direction.y = jo_fixed_dot(m[Y], light);
    direction.z = jo_fixed_dot(m[Z], light);
    jo_vector_fixed_normalize(&direction, &direction);
    for (JO_ZERO(i); i < model->nbPoint; ++i)
    {
        cosine = jo_fixed_dot(model->vntbl[i], (const FIXED *)&direction);
        cosine = JO_CLAMP(cosine, -JO_FIXED_1, JO_FIXED_1);
        __jo_sgl_point_levels[i] = (unsigned char)JO_CLAMP(JO_SGL_LIGHT_NEUTRAL - JO_DIV_BY_65536(JO_SGL_LIGHT_NEUTRAL * cosine), 0, JO_SGL_LIGHT_LEVELS - 1);
    }
}

void                                    slPutPolygonX(XPDATA * const model, FIXED * const light)
{
    GOURAUDTBL                          *table;
    unsigned int                        i;
    int                                 j;

    if (__jo_sgl_gouraud != JO_NULL && model->vntbl != JO_NULL)
    {
        jo_sgl_light_points(model, light);
        for (JO_ZERO(i); i < model->nbPolygon; ++i)
        {
            if ((model->attbl[i].atrb & CL_Trans) != 0 || (model->attbl[i].atrb & CL_Gouraud) == 0 || __jo_sgl_gouraud_count >= __jo_sgl_gouraud_max)
                continue;
            table = &__jo_sgl_gouraud[__jo_sgl_gouraud_count];
            for (JO_ZERO(j); j < 4; ++j)
                (*table)[j] = __jo_sgl_gouraud_colors[__jo_sgl_point_levels[model->pltbl[i].Vertices[j]]];
            model->attbl[i].gstb = (Uint16)(__jo_sgl_gouraud_address + __jo_sgl_gouraud_set * __jo_sgl_gouraud_max + __jo_sgl_gouraud_count);
            ++__jo_sgl_gouraud_count;
        }
    }
    __jo_3d_draw((const jo_3d_polygon_data *)model);
}

/** @brief The fog of slSetDepthLimit() */
static jo_fixed                         __jo_sgl_fog_start = 0;
static jo_fixed                         __jo_sgl_fog_end = 0;

void                                    slSetDepthLimit(const Uint32 near, const Uint16 depth, const Uint16 step)
{
    (void)step;
    __jo_sgl_fog_start = jo_int2fixed((int)near);
    __jo_sgl_fog_end = __jo_sgl_fog_start + jo_int2fixed((int)__jo_bits[JO_MIN(depth, 14)]);
}

void                                    slSetDepthTbl(Uint16 * const colors, const Uint16 address, const Uint16 count)
{
    (void)address;
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    // (a color under the neutral level makes the polygons darker, over it brighter)
    jo_3d_set_fog((colors[count - 1] & JO_SGL_COMPONENT_MASK) < JO_SGL_LIGHT_NEUTRAL ? JO_COLOR_Black : JO_COLOR_White, __jo_sgl_fog_start, __jo_sgl_fog_end,
                  JO_3D_FOG_DEFAULT_POLYGONS);
#else
    (void)colors;
    (void)count;
#endif
}

#endif

/*
** Events
*/

# define JO_SGL_EVENTS                  (64)
# define JO_SGL_WORKS                   (256)

static EVENT                            __jo_sgl_events[JO_SGL_EVENTS] __attribute__((aligned(16)));
static WORK                             __jo_sgl_works[JO_SGL_WORKS] __attribute__((aligned(16)));
/** @brief The memory left: lists by next */
static EVENT                            *__jo_sgl_free_events = JO_NULL;
static WORK                             *__jo_sgl_free_works = JO_NULL;
static EVENT                            *__jo_sgl_first_event = JO_NULL;
static EVENT                            *__jo_sgl_last_event = JO_NULL;
/** @brief The next event of slExecuteEvent(): one that closes it moves it */
static EVENT                            *__jo_sgl_next_event = JO_NULL;

void                                    slInitEvent(void)
{
    int                                 i;

    __jo_sgl_free_events = JO_NULL;
    __jo_sgl_free_works = JO_NULL;
    __jo_sgl_first_event = JO_NULL;
    __jo_sgl_last_event = JO_NULL;
    for (i = JO_SGL_EVENTS - 1; i >= 0; --i)
        slReturnEvent(&__jo_sgl_events[i]);
    for (i = JO_SGL_WORKS - 1; i >= 0; --i)
        slReturnWork(&__jo_sgl_works[i]);
}

EVENT                                   *slGetEvent(void)
{
    EVENT                               *event = __jo_sgl_free_events;

    if (event != JO_NULL)
    {
        __jo_sgl_free_events = event->next;
        event->work = JO_NULL;
    }
    return (event);
}

void                                    slReturnEvent(EVENT * const event)
{
    event->next = __jo_sgl_free_events;
    __jo_sgl_free_events = event;
}

WORK                                    *slGetWork(void)
{
    WORK                                *work = __jo_sgl_free_works;

    if (work != JO_NULL)
    {
        __jo_sgl_free_works = work->next;
        work->next = JO_NULL;
    }
    return (work);
}

void                                    slReturnWork(WORK * const work)
{
    work->next = __jo_sgl_free_works;
    __jo_sgl_free_works = work;
}

EVENT                                   *slSetEventNext(EVENT * const event, void (*function)())
{
    EVENT                               *added = slGetEvent();

    if (added == JO_NULL)
        return (JO_NULL);
    added->exad = function;
    added->before = event;
    added->next = event == JO_NULL ? __jo_sgl_first_event : event->next;
    if (event == JO_NULL)
        __jo_sgl_first_event = added;
    else
        event->next = added;
    if (added->next == JO_NULL)
        __jo_sgl_last_event = added;
    else
        added->next->before = added;
    // (added after the one that runs: it runs in this image too)
    if (event != JO_NULL && __jo_sgl_next_event == added->next)
        __jo_sgl_next_event = added;
    return (added);
}

EVENT                                   *slSetEvent(void (*function)())
{
    return (slSetEventNext(__jo_sgl_last_event, function));
}

void                                    slCloseEvent(EVENT * const event)
{
    WORK                                *work;
    WORK                                *next;

    for (work = event->work; work != JO_NULL; work = next)
    {
        next = work->next;
        slReturnWork(work);
    }
    if (event->before == JO_NULL)
        __jo_sgl_first_event = event->next;
    else
        event->before->next = event->next;
    if (event->next == JO_NULL)
        __jo_sgl_last_event = event->before;
    else
        event->next->before = event->before;
    if (__jo_sgl_next_event == event)
        __jo_sgl_next_event = event->next;
    slReturnEvent(event);
}

void                                    slExecuteEvent(void)
{
    EVENT                               *event;

    for (event = __jo_sgl_first_event; event != JO_NULL; event = __jo_sgl_next_event)
    {
        __jo_sgl_next_event = event->next;
        ((void (*)(EVENT *))event->exad)(event);
    }
}

/*
** Sound
*/

# define JO_SGL_SOUND_CHANNELS          (8)
/** @brief The pitch of the sound chip: 10 bits of fraction, then the octave from the bit 11 (-8 to 7) */
# define JO_SGL_PITCH_FRACTION          (1024)
# define JO_SGL_PITCH_OCTAVE_SHIFT      (11)
# define JO_SGL_PITCH_OCTAVES           (16)
# define JO_SGL_SAMPLE_RATE             (44100)
# define JO_SGL_NO_CHANNEL              (-2)

#ifdef JO_COMPILE_WITH_AUDIO_SUPPORT

static jo_sound                         __jo_sgl_sounds[JO_SGL_SOUND_CHANNELS];

static unsigned int                     jo_sgl_sample_rate(const unsigned int pitch)
{
    unsigned int                        rate = JO_SGL_SAMPLE_RATE * (JO_SGL_PITCH_FRACTION + pitch % JO_SGL_PITCH_FRACTION) / JO_SGL_PITCH_FRACTION;
    int                                 octave = (int)(pitch >> JO_SGL_PITCH_OCTAVE_SHIFT) % JO_SGL_PITCH_OCTAVES;

    if (octave >= JO_SGL_PITCH_OCTAVES / 2)
        octave -= JO_SGL_PITCH_OCTAVES;
    for (; octave > 0; --octave)
        rate *= 2;
    for (; octave < 0; ++octave)
        rate /= 2;
    return (rate);
}

Sint8                                   slSndPCMNum(const Uint8 mode)
{
    int                                 i;

    (void)mode;
    for (JO_ZERO(i); i < JO_SGL_SOUND_CHANNELS; ++i)
        if (!jo_audio_is_channel_playing((unsigned char)i))
            return ((Sint8)i);
    return (-1);
}

Sint8                                   slPCMOn(PCM * const pcm, void * const data, const Uint32 size)
{
    jo_sound                            *sound;

    if (pcm->channel >= JO_SGL_SOUND_CHANNELS)
        return (JO_SGL_NO_CHANNEL);
    sound = &__jo_sgl_sounds[pcm->channel];
    jo_audio_stop_channel(pcm->channel);
    jo_memset(sound, 0, sizeof(*sound));
    sound->data = (char *)data;
    sound->data_length = size;
    sound->mode = (jo_sound_mode)(pcm->mode & (_Stereo | _PCM8Bit));
    sound->sample_rate = jo_sgl_sample_rate(pcm->pitch);
    sound->volume = pcm->level;
    sound->pan = (char)pcm->pan;
    jo_audio_play_sound_on_channel(sound, pcm->channel);
    return ((Sint8)pcm->channel);
}

Bool                                    slPCMOff(PCM * const pcm)
{
    if (pcm->channel >= JO_SGL_SOUND_CHANNELS)
        return (FALSE);
    jo_audio_stop_channel(pcm->channel);
    return (TRUE);
}

Bool                                    slPCMStat(PCM * const pcm)
{
    return (pcm->channel < JO_SGL_SOUND_CHANNELS && jo_audio_is_channel_playing(pcm->channel));
}

Bool                                    slPCMParmChange(PCM * const pcm)
{
    if (!slPCMStat(pcm))
        return (FALSE);
    jo_audio_set_channel_sample_rate(pcm->channel, jo_sgl_sample_rate(pcm->pitch));
    jo_audio_set_channel_volume(pcm->channel, pcm->level);
    return (TRUE);
}

Bool                                    slSndVolume(const Uint8 volume)
{
    jo_audio_set_volume(JO_MIN(volume, JO_MAX_AUDIO_VOLUME));
    return (TRUE);
}

Bool                                    slCDDAOn(const Uint8 left, const Uint8 right, const Sint8 pan_left, const Sint8 pan_right)
{
    (void)pan_left;
    (void)pan_right;
    jo_audio_set_cd_volume(JO_MIN(JO_MAX(left, right), JO_MAX_AUDIO_VOLUME) * JO_AUDIO_CD_VOLUME_MAX / JO_MAX_AUDIO_VOLUME);
    return (TRUE);
}

Bool                                    slCDDAOff(void)
{
    jo_audio_set_cd_volume(0);
    return (TRUE);
}

#else

Sint8                                   slSndPCMNum(const Uint8 mode)
{
    (void)mode;
    return (-1);
}

Sint8                                   slPCMOn(PCM * const pcm, void * const data, const Uint32 size)
{
    (void)pcm;
    (void)data;
    (void)size;
    return (JO_SGL_NO_CHANNEL);
}

Bool                                    slPCMOff(PCM * const pcm)
{
    (void)pcm;
    return (FALSE);
}

Bool                                    slPCMStat(PCM * const pcm)
{
    (void)pcm;
    return (FALSE);
}

Bool                                    slPCMParmChange(PCM * const pcm)
{
    (void)pcm;
    return (FALSE);
}

Bool                                    slSndVolume(const Uint8 volume)
{
    (void)volume;
    return (FALSE);
}

Bool                                    slCDDAOn(const Uint8 left, const Uint8 right, const Sint8 pan_left, const Sint8 pan_right)
{
    (void)left;
    (void)right;
    (void)pan_left;
    (void)pan_right;
    return (FALSE);
}

Bool                                    slCDDAOff(void)
{
    return (FALSE);
}

#endif

/*
** SMPC and pads
*/

/** @brief The values only kept (see __jo_sgl_kept()): the language after them */
# define JO_SGL_KEPT_VALUES             (7)
# define JO_SGL_KEPT_LANGUAGE           (6)
/** @brief The registers of the ports: the pins (75, 77), their directions (79, 7B), then a bit per port for who reads
 *  them (7D) and for the light guns (7F) */
# define JO_SGL_PORT_REGISTERS          (0x20100075)
# define JO_SGL_PORT_SELECT             (0x2010007D)
# define JO_SGL_PORT_FUNCTIONS          (4)
/** @brief The reset button in the status register (0: pressed) */
# define JO_SGL_RESET_BUTTON            (1 << 4)

static unsigned char                    __jo_sgl_kept_values[JO_SGL_KEPT_VALUES] = {SMPC_OPT_ENA, 0, 0, SMPC_EFFECT_ON, SMPC_SOUND_STEREO, SMPC_HELP_ENA, 0};
static bool                             __jo_sgl_language_kept = false;
static unsigned char                    __jo_sgl_ports[2][JO_SGL_PORT_FUNCTIONS];

PerDigital                              *__jo_sgl_peripherals(void)
{
    static PerDigital                   pads[JO_SMPC_PERIPHERAL_PER_PORT * 2];
    static unsigned int                 vblank = ~0u;
    static unsigned int                 frame = ~0u;
    int                                 i;

    if (vblank == jo_core_get_vblank_count() && frame == __jo_vdp1_frame_tag())
        return (pads);
    if (vblank == ~0u)
        for (JO_ZERO(i); i < JO_SMPC_PERIPHERAL_PER_PORT * 2; ++i)
        {
            pads[i].id = PER_ID_NotConnect;
            pads[i].data = 0xffff;
            pads[i].push = 0xffff;
            pads[i].pull = 0xffff;
        }
    vblank = jo_core_get_vblank_count();
    frame = __jo_vdp1_frame_tag();
    jo_memcpy(pads, jo_inputs, JO_INPUT_PORT2_FIRST_DEVICE * sizeof(*pads));
    jo_memcpy(pads + JO_SMPC_PERIPHERAL_PER_PORT, jo_inputs + JO_INPUT_PORT2_FIRST_DEVICE, (JO_INPUT_MAX_DEVICE - JO_INPUT_PORT2_FIRST_DEVICE) * sizeof(*pads));
    return (pads);
}

int                                     __jo_sgl_connected(const int port)
{
    int                                 count;
    int                                 i;

    JO_ZERO(count);
    for (JO_ZERO(i); i < JO_INPUT_PORT2_FIRST_DEVICE; ++i)
        if (jo_inputs[port * JO_INPUT_PORT2_FIRST_DEVICE + i].id != JO_PERIPHERAL_ID_NOT_CONNECTED)
            ++count;
    return (count);
}

/** @brief The status that the game reads and writes, and as it was read last: a date or a memory that the game wrote is kept until
 *  slSetDateTime() or slSetSmpcMemory() (slGetStatus(): what the console has, again) */
static SmpcStatus                       __jo_sgl_status;
static SmpcStatus                       __jo_sgl_status_read;
static bool                             __jo_sgl_status_is_read = false;

static bool                             jo_sgl_is_same_date(const SmpcDateTime * const a, const SmpcDateTime * const b)
{
    return (a->year == b->year && a->month == b->month && a->date == b->date && a->hour == b->hour && a->minute == b->minute && a->second == b->second);
}

static void                             jo_sgl_read_status(void)
{
    SmpcStatus                          * const read = &__jo_sgl_status_read;
    const bool                          same_date = !__jo_sgl_status_is_read || jo_sgl_is_same_date(&__jo_sgl_status.rtc, &read->rtc);
    const bool                          same_memory = !__jo_sgl_status_is_read || __jo_sgl_status.smem == read->smem;
    const unsigned int                  sr = __jo_core_disable_interrupts();

    read->cond = __jo_smpc_status.cond;
    read->rtc.year = __jo_smpc_status.year;
    read->rtc.month = __jo_smpc_status.month;
    read->rtc.date = __jo_smpc_status.day;
    read->rtc.hour = __jo_smpc_status.hour;
    read->rtc.minute = __jo_smpc_status.minute;
    read->rtc.second = __jo_smpc_status.second;
    read->ctg = __jo_smpc_status.cartridge_code;
    read->area = __jo_smpc_status.area_code;
    read->system = __jo_smpc_status.system_status;
    read->smem = __jo_smpc_status.smpc_memory;
    __jo_core_restore_interrupts(sr);
    __jo_sgl_status.cond = read->cond;
    __jo_sgl_status.ctg = read->ctg;
    __jo_sgl_status.area = read->area;
    __jo_sgl_status.system = read->system;
    if (same_date)
        __jo_sgl_status.rtc = read->rtc;
    if (same_memory)
        __jo_sgl_status.smem = read->smem;
    __jo_sgl_status_is_read = true;
}

SmpcStatus                              *__jo_sgl_smpc_status(void)
{
    jo_sgl_read_status();
    return (&__jo_sgl_status);
}

static void                             jo_sgl_set_date(void)
{
    const SmpcDateTime                  * const date = &__jo_sgl_smpc_status()->rtc;
    const unsigned char                 clock[JO_SMPC_CLOCK_SIZE] = {(unsigned char)(date->year >> 8), (unsigned char)date->year, date->month,
                                                                     date->date, date->hour, date->minute, date->second};

    __jo_smpc_set_clock(clock);
    __jo_sgl_status_read.rtc = *date;
}

static void                             jo_sgl_set_memory(void)
{
    unsigned int                        memory;

    memory = __jo_sgl_smpc_status()->smem;
    if (__jo_sgl_language_kept)
        memory = JO_SMPC_MEMORY_WITH_LANGUAGE(memory, __jo_sgl_kept_values[JO_SGL_KEPT_LANGUAGE]);
    __jo_smpc_set_memory(memory);
    __jo_sgl_status.smem = memory;
    __jo_sgl_status_read.smem = memory;
    __jo_sgl_language_kept = false;
}

Uint8                                   __jo_sgl_kept(const int place)
{
    return (__jo_sgl_kept_values[place]);
}

Bool                                    __jo_sgl_keep(const int place, const Uint8 value)
{
    __jo_sgl_kept_values[place] = value;
    if (place == JO_SGL_KEPT_LANGUAGE)
        __jo_sgl_language_kept = true;
    return (TRUE);
}

Uint8                                   slGetLanguage(void)
{
    const jo_language                   language = jo_get_current_language();

    return (__jo_sgl_language_kept ? __jo_sgl_kept_values[JO_SGL_KEPT_LANGUAGE] : (Uint8)language);
}

Uint8                                   __jo_sgl_port(const int port, const int function)
{
    if (function == 0)
        return (*(volatile unsigned char *)(JO_SGL_PORT_REGISTERS + JO_MULT_BY_2((unsigned int)port)));
    return (__jo_sgl_ports[port][function]);
}

Bool                                    __jo_sgl_set_port(const int port, const int function, const Uint8 value)
{
    __jo_sgl_ports[port][function] = value;
    if (function < 2)
        *(volatile unsigned char *)(JO_SGL_PORT_REGISTERS + JO_MULT_BY_4((unsigned int)function) + JO_MULT_BY_2((unsigned int)port)) = value;
    else
        *(volatile unsigned char *)(JO_SGL_PORT_SELECT + JO_MULT_BY_2((unsigned int)function - 2)) =
            (unsigned char)((__jo_sgl_ports[0][function] & 1) | (__jo_sgl_ports[1][function] & 1) << 1);
    return (TRUE);
}

Uint8                                   slCheckReset(void)
{
#ifdef JO_PC
    return (SMPC_RES_OFF);
#else
    return (jo_smpc_read_byte(StatusRegister) & JO_SGL_RESET_BUTTON ? SMPC_RES_OFF : SMPC_RES_ON);
#endif
}

Bool                                    slRequestCommand(const Uint8 command, const Uint8 wait)
{
    (void)wait;
    switch (command)
    {
        case SMPC_SYSRES: __jo_smpc_command(SystemReset); break;
        case SMPC_NMIREQ: __jo_smpc_command(SendNMIRequestToMasterCPU); break;
        case SMPC_RESENA: jo_core_enable_reset(); break;
        case SMPC_RESDIS: jo_core_disable_reset(); break;
        case SMPC_SETTIM: jo_sgl_set_date(); break;
        case SMPC_SETMEM: jo_sgl_set_memory(); break;
        case SMPC_GETSTS: __jo_sgl_status_is_read = false; break;
        default: break;
    }
    return (command < SMPC_CMDMAX);
}

/*
** END OF FILE
*/
