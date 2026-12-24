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
/** @file log.c
 *  @author Johannes Fetz
 *
 *  @brief Log lines (see jo/log.h)
 */

#ifdef JO_COMPILE_WITH_LOG_SUPPORT

#include <stdbool.h>
#include <stdarg.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/colors.h"
#include "jo/vdp2.h"
#include "jo/log.h"

/** @brief The address of the log console of the development cartridge of Kronos (in the area of the cartridge) */
# define JO_LOG_EMULATOR_PORT               (0x24001000)
/** @brief The characters of a call (its lines together): a small array on the stack of the CPU (the slave CPU too) */
# define JO_LOG_TEXT_SIZE                   (2 * JO_LOG_LINE_SIZE)
/** @brief The width of the text screen (the lines shown on the error screens are cut there) */
# define JO_LOG_SCREEN_COLUMNS              (39)

/** @brief The lines kept: a ring, written through the cache (both CPUs) */
static char                                 __jo_log_lines[JO_LOG_LINES][JO_LOG_LINE_SIZE];
/** @brief The lines written since the start (the next one: modulo JO_LOG_LINES) */
static unsigned int                         __jo_log_count;

#ifdef JO_LOG_TO_EMULATOR

static void                                 jo_log_to_emulator(const char *text)
{
    volatile unsigned char * const          port = (volatile unsigned char *)JO_LOG_EMULATOR_PORT;

    while (*text != '\0')
        *port = (unsigned char)*text++;
    *port = '\n';
}

#endif

/** @brief Keep a line (and write it to the emulator)
 *  @param text First character
 *  @param length Characters (no null character after them)
 */
static void                                 jo_log_keep(const char * const text, unsigned int length)
{
    char                                    *line;
    unsigned int                            count;

    count = JO_SHARED(__jo_log_count);
    JO_SHARED(__jo_log_count) = count + 1;
    line = (char *)JO_CACHE_THROUGH(__jo_log_lines[count % JO_LOG_LINES]);
    if (length >= JO_LOG_LINE_SIZE)
        length = JO_LOG_LINE_SIZE - 1;
    jo_memcpy(line, text, length);
    line[length] = '\0';
#ifdef JO_LOG_TO_EMULATOR
    jo_log_to_emulator(line);
#endif
}

void                                        jo_log_printf(const char * const format, ...)
{
    char                                    text[JO_LOG_TEXT_SIZE];
    const char                              *start;
    const char                              *end;
    va_list                                 args;

    va_start(args, format);
    jo_vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    for (start = text; *start != '\0'; start = *end == '\n' ? end + 1 : end)
    {
        for (end = start; *end != '\0' && *end != '\n'; ++end)
            ;
        jo_log_keep(start, (unsigned int)(end - start));
    }
}

const char                                  *jo_log_get_line(const int index)
{
    unsigned int                            count;

    count = JO_SHARED(__jo_log_count);
    if (index < 0 || index >= JO_LOG_LINES || (unsigned int)index >= count)
        return (JO_NULL);
    return ((const char *)JO_CACHE_THROUGH(__jo_log_lines[(count - 1 - (unsigned int)index) % JO_LOG_LINES]));
}

void                                        jo_log_clear(void)
{
    JO_SHARED(__jo_log_count) = 0;
}

void                                        __jo_log_print_last_lines(const int y, const int count)
{
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    const char                              *line;
    int                                     lines;
    int                                     i;

    for (lines = 0; lines < count && jo_log_get_line(lines) != JO_NULL; ++lines)
        ;
    if (lines == 0)
        return;
    jo_printf_with_color(0, y, JO_COLOR_INDEX_Yellow, "Last log lines:");
    jo_set_printf_color_index(0);
    for (i = 0; i < lines; ++i)
    {
        line = jo_log_get_line(lines - 1 - i);
        jo_printf(0, y + 1 + i, "%.*s", JO_LOG_SCREEN_COLUMNS, line);
    }
#else
    JO_UNUSED_ARG(y);
    JO_UNUSED_ARG(count);
#endif
}

#endif // JO_COMPILE_WITH_LOG_SUPPORT

/*
** END OF FILE
*/
