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
/** @file tools.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Tools (printf, etc,)
 *  @bug No known bugs.
 */

#ifndef __JO_TOOLS_H__
# define __JO_TOOLS_H__

/*
** INCLUDES
*/
#include "math.h"
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Fixed value of JO_TV_WIDTH */
#define JO_FIXED_TV_WIDTH   JO_INT_TO_FIXED(JO_TV_WIDTH)
/** @brief Fixed value of JO_TV_HEIGHT */
#define JO_FIXED_TV_HEIGHT  JO_INT_TO_FIXED(JO_TV_HEIGHT)

/** @brief Swap Short endian
  * @param value Little or Big endian short
  * @return Endian swapped short
  */
static  __jo_force_inline short        jo_swap_endian_short(short value)
{
    return ((((value) >> 8) & 0xff) | (((value) & 0xff) << 8));
}

/** @brief Swap Unsigned short endian
  * @param value Little or Big endian unsigned short
  * @return Endian swapped unsigned short
  */
static  __jo_force_inline unsigned short        jo_swap_endian_ushort(unsigned short value)
{
    return ((((value) >> 8) & 0xff) | (((value) & 0xff) << 8));
}

/** @brief Swap unsigned int endian
  * @param value Little or Big endian unsigned int
  * @return Endian swapped unsigned int
  */
static  __jo_force_inline unsigned int        jo_swap_endian_uint(unsigned int value)
{
    return ((((value) & 0xff000000) >> 24) | (((value) & 0x00ff0000) >>  8) | (((value) & 0x0000ff00) <<  8) | (((value) & 0x000000ff) << 24));
}

/** @brief Swap int endian
  * @param value Little or Big endian int
  * @return Endian swapped int
  */
static  __jo_force_inline int        jo_swap_endian_int(int value)
{
    return ((((value) & 0xff000000) >> 24) | (((value) & 0x00ff0000) >>  8) | (((value) & 0x0000ff00) <<  8) | (((value) & 0x000000ff) << 24));
}

/** @brief Read a big endian unsigned short (16 bits) from any address (the bytes of a file, aligned or not)
  * @param p Address of the first byte
  * @return Value
  */
static  __jo_force_inline unsigned short        jo_read_big_endian_ushort(const unsigned char * const p)
{
    return ((unsigned short)((p[0] << 8) | p[1]));
}

/** @brief Read a big endian unsigned int (32 bits) from any address (the bytes of a file, aligned or not)
  * @param p Address of the first byte
  * @return Value
  */
static  __jo_force_inline unsigned int        jo_read_big_endian_uint(const unsigned char * const p)
{
    return (((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | p[3]);
}

/** @brief sprintf prototypes
 *  @param str String
 *  @param format Format string
 *  @param ... Arguments
 *  @return If successful, the total number of characters written is returned excluding the null-character appended at the end of the string, otherwise a negative number is returned in case of failure.
 */
int				sprintf(char* str, const char* format, ...);

/** @brief A small sprintf of the engine (jo_printf()...): %d %i %u %x %X %c %s %%, the flags - 0 + and space, a width, a
 *  precision (%.3d: 3 digits at least, %.5s: 5 characters at most), both can be arguments (%*d, %.*s). %k writes a
 *  jo_fixed (the conversion of the fixed point numbers in C): 3 decimals, its precision gives them (%.1k: -12.5, 5 at
 *  most), rounded. Faster and smaller
 *  than the one of the C library (which handles the floats: %f is not supported here, written as it is, its argument
 *  skipped). The modifiers l, h, z and t change nothing (32 bits); ll and j: a value of 64 bits written when it fits in 32
 *  bits (else the conversion is written as it is)
 *  @param str String (big enough)
 *  @param format Format string
 *  @param ... Arguments
 *  @return The number of characters written (without the null character)
 */
int                 jo_sprintf(char * const str, const char * const format, ...);

/** @brief jo_sprintf() with a list of arguments
 *  @param str String (big enough)
 *  @param format Format string
 *  @param args Arguments
 *  @return The number of characters written (without the null character)
 */
int                 jo_vsprintf(char * const str, const char * format, va_list args);

/** @brief jo_sprintf() with the size of the string: size - 1 characters at most, then the null character
 *  @param str String
 *  @param size Size of the string (bytes)
 *  @param format Format string
 *  @param ... Arguments
 *  @return The number of characters written (without the null character)
 */
int                 jo_snprintf(char * const str, const unsigned int size, const char * const format, ...);

/** @brief jo_snprintf() with a list of arguments
 *  @param str String
 *  @param size Size of the string (bytes)
 *  @param format Format string
 *  @param args Arguments
 *  @return The number of characters written (without the null character)
 */
int                 jo_vsnprintf(char * const str, const unsigned int size, const char * format, va_list args);

#ifdef JO_DEBUG

#define jo_printf_debug(X, Y, fmt, args...) \
        jo_printf(X, Y, "%s(%s)#%d : " fmt , \
                __FILE__, __FUNCTION__, __LINE__, ## args)

#endif

/** @brief Internal sprintf buffer
 *  @warning MC Hammer: don't touch this
 */
extern char		        __jo_sprintf_buf[JO_PRINTF_BUF_SIZE];

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT


/** @brief Print implementation
 *  @param x Horizontal position from top left screen corner
 *  @param y Vertical position from top left screen corner
 *  @param str String: ASCII and the half-width katakana of Shift-JIS (one byte each, 0xA1 to 0xDF: the comments of the
 *  saves in the backup memory, such as "\xBE\xB0\xCC\xDE" for "ｾｰﾌﾞ"); the 2 bytes characters of Shift-JIS (kanji,
 *  hiragana) are not supported
 */
void jo_print(int x, int y, char * str);

/** @brief printf implementation
 *  @param X Horizontal position from top left screen corner
 *  @param Y Vertical position from top left screen corner
 *  @param ... Arguments
 *  @remarks Called by a callback of jo_core_run(): the text is shown when the VDP1 displays the image of the frame (in
 *  step with the sprites, the screens and the fades of the frame); before jo_core_run() or in a VBLANK callback: at once
 */
# define jo_printf(X, Y, ...)		do {jo_snprintf(__jo_sprintf_buf, JO_PRINTF_BUF_SIZE, __VA_ARGS__); jo_print(X, Y, __jo_sprintf_buf); } while(0)

/** @brief printf implementation
 *  @param X Horizontal position from top left screen corner
 *  @param Y Vertical position from top left screen corner
 *  @param COLOR_INDEX Color palette index
 *  @param ... Arguments
 */
# define jo_printf_with_color(X, Y, COLOR_INDEX, ...)  do { jo_set_printf_color_index(COLOR_INDEX); jo_printf(X, Y, __VA_ARGS__); } while(0)

/** @brief Printf palette (Internal usage) */
extern unsigned short   __jo_vdp2_printf_palette;

/** @brief Set printf foreground color index
  * @param index palette color index
  */
static  __jo_force_inline void        jo_set_printf_color_index(const unsigned char index)
{
    __jo_vdp2_printf_palette = (unsigned short)((index & 7) << 12);
}

/** @brief The characters of jo_printf() with an outline (like the text of the arcade games: readable over any image)
 *  @param enabled The pixels around each glyph (in its 8x8 cell) drawn in the outline color, false: no outline
 *  @param color Outline color (example: JO_COLOR_Black)
 *  @remarks The glyphs fill 7 x 7 pixels of their cell: the outline is cut on the left and the top sides where a glyph
 *           touches its cell. The color 2 of the 8 printf palettes is used
 */
void            jo_set_printf_outline(const bool enabled, const jo_color color);

/** @brief Clear screen (useful for printf)
 *  @remarks With the image of the frame, as jo_printf()
 *  @warning Try to not use it by adding some whitespace at the end of jo_printf
 */
void            jo_clear_screen(void);

/** @brief Clear single screen line (useful for printf)
 *  @param y Vertical line index
 *  @warning Try to not use it by adding some whitespace at the end of jo_printf
 */
void            jo_clear_screen_line(const int y);

#endif // JO_COMPILE_WITH_PRINTF_SUPPORT

/** @brief Copies size bytes from the object pointed to by src to the object pointed to by dst
 *  @param dst Destination
 *  @param src Data source
 *  @param size Number of bytes to copy
 *  @remarks No return value in this implementation
 */
void            jo_memcpy(void * const restrict dst, const void * const restrict src, unsigned int size);

/** @brief Start a copy with the DMA controller of the current CPU (the function doesn't wait for the end of the copy)
  * @param src Data source
  * @param dest Destination
  * @param size Size in bytes
  * @remarks The CPU keeps working during the copy (the DMA controller steals bus cycles).
  *          Each CPU (master and slave) has its own DMA controller.
  * @remarks Small or unaligned (odd address or size) copies are done by the CPU with jo_memcpy() before returning.
  * @warning Don't change the source and don't read the destination before jo_dma_wait()
  */
void            jo_dma_copy_async(const void * const src, void * const dest, const unsigned int size);

/** @brief Wait for the end of the copy started by jo_dma_copy_async() on the current CPU
  * @remarks Returns immediately if no copy is in progress
  */
void            jo_dma_wait(void);

/** @brief Copy with the DMA controller of the current CPU and wait for the end of the copy
  * @param src Data source
  * @param dest Destination
  * @param size Size in bytes
  * @remarks Faster than jo_memcpy() for big copies, especially to VRAM or sound RAM.
  *          Small or unaligned (odd address or size) copies use jo_memcpy().
  */
void            jo_dma_copy(const void * const src, void * const dest, const unsigned int size);

/** @brief Fill memory with a 32 bits value using the DMA controller of the current CPU (waits for the end)
  * @param dest Destination (4 bytes aligned)
  * @param value Value
  * @param size Size in bytes (multiple of 4)
  */
void            jo_dma_fill32(void * const dest, const unsigned int value, const unsigned int size);

/** @brief NULL implementation
 */
#ifdef __cplusplus
# define JO_NULL                            nullptr
#else
# define JO_NULL                            ((void *)0)
#endif

/** @brief Mark function argument as unused
 */
# define JO_UNUSED_ARG(ARG)                     ((void)ARG)

/** @brief Number of elements of an array (an array, not a pointer: computed by the compiler)
 *  @param ARRAY The array
 */
# define JO_COUNT_OF(ARRAY)                     ((int)(sizeof(ARRAY) / sizeof((ARRAY)[0])))

/** @brief Check if the character is a whitespace
 *  @param c variable of char type
 *  @return true if the character is a whitespace otherwise false
 */
static  __jo_force_inline bool        jo_tools_is_whitespace(const char c)
{
    return c == '\n' || c == '\r' || c == '\t'  || c == ' ';
}

/** @brief Create an hash code based on the first four character of the string
 *  @param str String
 *  @return the hashcode (integer)
 *  @remarks Stops at the end of a shorter string (nothing read after its NUL)
 */
static  __jo_force_inline int        jo_4_char_hash(const char * const str)
{
    const unsigned char * const     s = (const unsigned char *)str;
    unsigned int                    hash;

    // (unsigned: a character over 127 does not fill the bytes above it)
    hash = s[0];
    if (s[0] != 0)
    {
        hash |= (unsigned int)s[1] << 8;
        if (s[1] != 0)
        {
            hash |= (unsigned int)s[2] << 16;
            if (s[2] != 0)
                hash |= (unsigned int)s[3] << 24;
        }
    }
    return ((int)hash);
}

/** @brief DateTime struct
 */
typedef struct
{
    unsigned char   day;
    unsigned char   month;
    unsigned short  year;
    unsigned char   hour;
    unsigned char   week;
    unsigned char   minute;
    unsigned char   second;
}                   jo_datetime;

/** @brief Language type
 */
typedef enum
{
    English = 0,
    Deutsch = 1,
    French = 2,
    Espanol = 3,
    Italiano = 4,
    Japanese = 5
}                   jo_language;

/** @brief Horizontal move
 */
typedef enum
{
    None,
    Left,
    Right
}                   jo_horizontal_move;

/** @brief Get Sega saturn current language
 *  @return The language
 */
jo_language     jo_get_current_language(void);

/** @brief Set the language of the console, as its own settings do: a menu of the game that asks for the language
 *  @param language The language
 *  @return false if it is not one of jo_language
 *  @warning It stays after the game, for all the games, in the battery-backed memory of the console: only when the player asks for
 *   it. On a PC it lasts until the end of the program
 */
bool            jo_set_current_language(const jo_language language);

/** @brief get current date and time
 *  @param now result
 */
void            jo_getdate(jo_datetime *now);

/** @brief The years that jo_setdate() takes (1980: the first one that a date of the backup memory can hold) */
# define JO_DATE_FIRST_YEAR     (1980)
# define JO_DATE_LAST_YEAR      (2099)

/** @brief Set the date and time of the console, as its own settings do
 *  @param date Date and time. The day of the week is not read: it comes from the date
 *  @return false if there is no such date or time (the 29th of February of a year that has none...): nothing is changed
 *  @remarks jo_getdate() gives the new date at once
 *  @warning It stays after the game, for all the games: only when the player asks for it. The clock of a PC is never changed: the
 *   game sees its own one, until the end of the program
 */
bool            jo_setdate(const jo_datetime * const date);

/** @brief atoi implementation
 *  @param str This is the string representation of an integral number
 *  @return This function returns the converted integral number as an int value. If no valid conversion could be performed, it returns zero
 */
int			    jo_tools_atoi(const char * restrict str);

/** @brief strlen implementation
 *  @param str This is the string
 *  @return This function returns the length of str
 */
int				jo_strlen(const char * restrict str);

/** @brief strcmp implementation
 *  @param p1 First string
 *  @param p2 Second string
 *  @return Compare p1 and p2, returning less than, equal to or greater than zero if p1 is lexicographically less than, equal to or greater than p2.
 */
int             jo_strcmp(const char * restrict p1, const char * restrict p2);

/** @brief Determine if two string equals
 *  @param p1 First string
 *  @param p2 Second string
 *  @return True if p1 and p2 is the same
 */
static  __jo_force_inline bool        jo_string_equals(const char * restrict p1, const char * restrict p2)
{
    return (jo_strcmp(p1, p2) == 0);
}

/** @brief determine if str end with a specific string
 *  @param str This is the string
 *  @param end The ending string
 *  @return This function returns true if str end with "end" param otherwise false
 */
bool            jo_endwith(const char * restrict str, const char * restrict end);

/** @brief Sets the first num bytes of the block of memory pointed by ptr to the specified value (interpreted as an unsigned char)
 *  @param ptr Pointer to the block of memory to fill.
 *  @param value Value to be set. The value is passed as an int, but the function fills the block of memory using the unsigned char conversion of this value.
 *  @param num Number of bytes to be set to the value.
 *  @remarks No return value in this implementation
 */
void            jo_memset(const void * const restrict ptr, const int value, unsigned int num);

/** @brief memcmp implementation
 *  @param p1 First block of memory
 *  @param p2 Second block of memory
 *  @param num Number of bytes to compare
 *  @return 0 if the num first bytes are the same, else the difference of the first different bytes (as unsigned char)
 */
int             jo_memcmp(const void * const p1, const void * const p2, unsigned int num);

/** @brief Size of the data compressed by Compiler/COMMON/jo_lz.py (the 4 bytes at its start, big endian)
 *  @param src Compressed data
 *  @return Size of the data once decompressed (bytes)
 */
static  __jo_force_inline unsigned int  jo_lz_size(const unsigned char * const src)
{
    return (((unsigned int)src[0] << 24) | ((unsigned int)src[1] << 16) | ((unsigned int)src[2] << 8) | src[3]);
}

/** @brief Decompress data compressed by Compiler/COMMON/jo_lz.py (LZSS: a byte of 8 flags, 1 a byte as it is, 0 a copy of 3 to 18
 *  bytes from 1 to 4096 bytes before: 12 bits of distance, 4 bits of length)
 *  @param src Compressed data (the size first, see jo_lz_size())
 *  @param dst Decompressed data (jo_lz_size() bytes)
 *  @return Size of the data once decompressed (bytes)
 *  @remarks About 4 times smaller in RAM than a model of a car with its textures: kept in RAM, read from the CD once
 *  (the CD audio goes on)
 */
unsigned int    jo_lz_decompress(const unsigned char * const src, unsigned char * const dst);

/** @brief Little pause possible
 */
static  __jo_force_inline void        jo_yield(void)
{
    asm("nop");
}

/** @brief Causes "a thread" to wait the number of times defined by the iterations parameter.
 *  @param iterations defines how long "a thread" is to wait
 */
static  __jo_force_inline void        jo_spin_wait(int iterations)
{
    while (iterations--) jo_yield();
}

/** @brief Copies the image map data to VRAM
 *  @param data Data source
 *  @param vram_addr VRAM address
 *  @param suui SUUI
 *  @param suuj SUUJ
 *  @param palnum Palette number
 *  @param mapoff MapOff
 */
void    jo_map_to_vram(unsigned short * restrict data, unsigned short * restrict vram_addr,
                        unsigned short suuj, unsigned short suui, unsigned short palnum, unsigned int mapoff);

/** @brief Copies the image cel data to VRAM
 *  @param data Data source
 *  @param vram_addr VRAM address
 *  @param size Data size
 */
static  __jo_force_inline void    jo_cell_to_vram(unsigned char * restrict data, unsigned char * restrict vram_addr, unsigned int size)
{
    while (size-- > 0) *(vram_addr++) = *(data++);
}

#ifdef __cplusplus
}
#endif

#endif /* !__JO_TOOLS_H__ */

/*
** END OF FILE
*/
