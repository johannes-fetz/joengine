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
/** @file log.h
 *  @author Johannes Fetz
 *
 *  @brief Log lines: the last ones on the error screens, and in the log console of an emulator
 *
 *  jo_log() writes a line (the format of jo_sprintf(), %k for a jo_fixed included). The engine keeps the last
 *  JO_LOG_LINES lines: the error screens (jo_core_error(), a CPU exception) show them, a game reads them with
 *  jo_log_get_line(). On a console without a debugger, the last lines before a crash tell where it happened.
 *
 *  In the makefile of the game: JO_COMPILE_WITH_LOG_MODULE = 1. Off: jo_log() makes no code (its arguments are not
 *  computed, they still count as used: no warning) and the calls can stay in the source.
 *
 *  With JO_LOG_TO_EMULATOR = 1 too, each line is also written to the log console of the Kronos emulator, with its
 *  development cartridge (its extension cartridge for the homebrew developers, which also gives 4 MB of RAM to
 *  jo_malloc() with JO_COMPILE_WITH_RAM_CARD_MODULE). Only for the development: the line is written one character at a
 *  time to an address of the cartridge port, that a console or another cartridge ignores, or not.
 *  @remarks The lines of both CPUs go to the same list (written through the cache: the master CPU reads the lines of the
 *  slave CPU); 2 lines written at the same time by the 2 CPUs can mix
 *  @remarks Each line takes a few microseconds (jo_sprintf()) and, to the emulator, one write per character: not in
 *  the loops of each frame
 */

#ifndef __JO_LOG_H__
# define __JO_LOG_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief The number of lines kept (the oldest one replaced) */
# define JO_LOG_LINES                       (8)
/** @brief The characters of a line, with its null character: a longer line is cut */
# define JO_LOG_LINE_SIZE                   (64)

#ifdef JO_COMPILE_WITH_LOG_SUPPORT

/** @brief Write a log line
 *  @param format Format string of jo_sprintf(): each \\n in it starts a new line (none needed at the end); 127
 *  characters at most per call
 *  @param ... Arguments
 */
void                jo_log_printf(const char * const format, ...);

/** @brief Write a log line (see jo_log_printf()); nothing when the log module is off
 *  @param ... Format string of jo_sprintf() and its arguments
 */
# define jo_log(...)                        jo_log_printf(__VA_ARGS__)

/** @brief A line kept
 *  @param index 0: the last line, 1: the one before, etc
 *  @return The line, or JO_NULL beyond the lines written (JO_LOG_LINES at most)
 */
const char          *jo_log_get_line(const int index);

/** @brief Forget the lines kept */
void                jo_log_clear(void);

/** @brief Print the last lines kept with jo_printf() (the error screens)
 *  @param y Line of the screen of the first one (the oldest one)
 *  @param count Lines at most
 */
void                __jo_log_print_last_lines(const int y, const int count);

#else

/** @brief The arguments of jo_log() checked but not computed (sizeof): no code, no warning of an unused variable */
static  __inline__ int                      __jo_log_none(const char * const format, ...)
{
    (void)format;
    return (0);
}

# define jo_log(...)                        ((void)sizeof(__jo_log_none(__VA_ARGS__)))

#endif // JO_COMPILE_WITH_LOG_SUPPORT

#ifdef __cplusplus
}
#endif

#endif /* !__JO_LOG_H__ */

/*
** END OF FILE
*/
