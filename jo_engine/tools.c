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

/*
** INCLUDES
*/
#include <stdbool.h>
#include <stdarg.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/time.h"
#include "jo/core.h"
#include "jo/tate.h"
#include "jo/tools.h"
#include "jo/math.h"
#include "jo/colors.h"
#include "jo/image.h"
#include "jo/vdp2.h"
#include "internal/smpc.h"
#include "internal/core.h"
#include "internal/tools.h"

/*
** GLOBALS
*/
char			            __jo_sprintf_buf[JO_PRINTF_BUF_SIZE];

/** @brief Write an unsigned number in a base (10 or 16), backward from the end of a buffer
 *  @return The first character
 */
static char                 *__jo_format_unsigned(unsigned int value, const unsigned int base, const char * const digits, char *end)
{
    // The tens and units are stored in the high and low nibbles.
    static const unsigned char pairs[] =
    {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19,
        0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29,
        0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39,
        0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49,
        0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
        0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
        0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79,
        0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
        0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99,
    };

    // (constant divisors: a multiplication, no call of the division of the C library)
    if (base == 16)
    {
        do
        {
            *--end = digits[value & 15];
            value >>= 4;
        } while (value != 0);
        return (end);
    }
    while (value >= 100u)
    {
        const unsigned int quotient = value / 100u;
        const unsigned int pair = pairs[value - quotient * 100u];

        end -= 2;
        end[0] = (char)('0' + (pair >> 4));
        end[1] = (char)('0' + (pair & 15));
        value = quotient;
    }
    if (value >= 10u)
    {
        const unsigned int pair = pairs[value];

        end -= 2;
        end[0] = (char)('0' + (pair >> 4));
        end[1] = (char)('0' + (pair & 15));
    }
    else
        *--end = (char)('0' + value);
    return (end);
}

/** @brief Decimals of a jo_fixed written by %k without a precision, and at most (16 bits of fraction: about 5 digits) */
# define JO_SPRINTF_FIXED_DECIMALS          (3)
# define JO_SPRINTF_FIXED_MAX_DECIMALS      (5)

/** @brief Write a jo_fixed without its sign (%k), rounded to its decimals, at the end of a buffer
 *  @param value Absolute value (16.16)
 *  @param decimals Decimals (negative: JO_SPRINTF_FIXED_DECIMALS)
 *  @param end End of the buffer (12 characters before it at least)
 *  @return The first character
 */
static __attribute__((noinline, cold)) char *jo_format_fixed(const unsigned int value, int decimals, char *end)
{
    static const unsigned int   powers_of_10[JO_SPRINTF_FIXED_MAX_DECIMALS + 1] = { 1, 10, 100, 1000, 10000, 100000 };
    unsigned int                integer;
    unsigned int                fraction;
    register int                i;

    if (decimals < 0)
        decimals = JO_SPRINTF_FIXED_DECIMALS;
    else if (decimals > JO_SPRINTF_FIXED_MAX_DECIMALS)
        decimals = JO_SPRINTF_FIXED_MAX_DECIMALS;
    integer = (unsigned int)JO_DIV_BY_65536(value);
    fraction = (unsigned int)JO_DIV_BY_65536((unsigned long long)(value & (JO_FIXED_1 - 1)) * powers_of_10[decimals] +
                                             JO_FIXED_1_DIV_2);
    if (fraction >= powers_of_10[decimals])
    {
        fraction -= powers_of_10[decimals];
        ++integer;
    }
    for (i = decimals; i > 0; --i)
    {
        *--end = (char)('0' + fraction % 10u);
        fraction /= 10u;
    }
    if (decimals > 0)
        *--end = '.';
    return (__jo_format_unsigned(integer, 10, "0123456789", end));
}

/** @brief A value of 64 bits of the arguments (%lld, %jd...), read in a function of its own: with a long long in
 *  jo_vsnprintf(), GCC kept its other values on the stack (the conversions were 12 % slower)
 *  @param args Arguments
 *  @param is_signed %d or %i
 *  @param value Output: its low 32 bits
 *  @return false if the value doesn't fit in 32 bits
 */
static __attribute__((noinline, cold)) bool jo_vsnprintf_wide_arg(va_list * const args, const bool is_signed, int * const value)
{
    long long               wide;

    wide = va_arg(*args, long long);
    *value = (int)wide;
    return (is_signed ? wide == (long long)*value : ((unsigned long long)wide >> 32) == 0);
}

int                         jo_vsnprintf(char * const str, const unsigned int size, const char * format, va_list args)
{
    char                    number[12];
    char                    *out;
    char                    *limit;
    const char              *text;
    int                     length;
    int                     width;
    int                     precision;
    int                     zeros;
    int                     value;
    bool                    wide;
    bool                    left;
    bool                    zero;
    char                    sign;
    char                    plus;
    char                    c;
    va_list                 ap;

// (the characters after size - 1 are not written: the count is the length of the string written)
# define JO_SPRINTF_PUT(C)  do { if (out < limit) *out++ = (C); } while (0)

    // (a copy: its address is given to jo_vsnprintf_wide_arg(), the address of a parameter of type va_list is not a
    // va_list * on every compiler)
    va_copy(ap, args);
    out = str;
    limit = size == 0 ? str : str + size - 1;
    for (; *format != '\0'; ++format)
    {
        if (*format != '%')
        {
            JO_SPRINTF_PUT(*format);
            continue;
        }
        ++format;
        left = false;
        zero = false;
        plus = '\0';
        for (;; ++format)
        {
            switch (*format)
            {
                case '-':
                    left = true;
                    continue;
                case '0':
                    zero = true;
                    continue;
                case '+':
                    plus = '+';
                    continue;
                case ' ':
                    // (a space after a + or a second space: still a flag. It ended the flags, the conversion was written
                    // as it is and its argument not taken: the next conversions read the wrong arguments)
                    if (plus == '\0')
                        plus = ' ';
                    continue;
                default:
                    break;
            }
            break;
        }
        // (* : the width and the precision given as arguments, a negative width aligned on the left. They were not read:
        // the next conversions read the wrong arguments, a %s an int as a pointer)
        if (*format == '*')
        {
            width = va_arg(ap, int);
            if (width < 0)
            {
                left = true;
                width = -width;
            }
            ++format;
        }
        else
            for (JO_ZERO(width); *format >= '0' && *format <= '9'; ++format)
                width = width * 10 + *format - '0';
        // Precision: the minimum of digits of a number, the maximum of characters of a string (negative: none)
        precision = -1;
        if (*format == '.')
        {
            if (*++format == '*')
            {
                if ((precision = va_arg(ap, int)) < 0)
                    precision = -1;
                ++format;
            }
            else
                for (JO_ZERO(precision); *format >= '0' && *format <= '9'; ++format)
                    precision = precision * 10 + *format - '0';
        }
        // (the long type is an int: the l and h modifiers change nothing, nor z and t (32 bits on the SH-2). ll and j: a value
        // of 64 bits, taken whole (taken as an int, the next arguments were wrong), written when it fits in 32 bits)
        wide = false;
        for (;; ++format)
        {
            // (a switch: a conversion without modifier is found after 2 or 3 tests, it was 6)
            switch (*format)
            {
                case 'j':
                    wide = true;
                    continue;
                case 'l':
                    if (format[1] == 'l')
                    {
                        wide = true;
                        ++format;
                    }
                    continue;
                case 'h':
                case 'z':
                case 't':
                    continue;
                default:
                    break;
            }
            break;
        }
        sign = '\0';
        c = *format;
        // (read only by the conversions of a number below: GCC warned that it may be used uninitialized)
        JO_ZERO(value);
        // (the value of 64 bits of a number read here, the other values in the switch: one test for most conversions)
        if (wide && (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X') &&
            !jo_vsnprintf_wide_arg(&ap, c == 'd' || c == 'i', &value))
        {
            // (more than 32 bits: written as it is)
            JO_SPRINTF_PUT('%');
            JO_SPRINTF_PUT(c);
            continue;
        }
        switch (c)
        {
            case 'd':
            case 'i':
                if (!wide)
                    value = va_arg(ap, int);
                sign = value < 0 ? '-' : plus;
                text = __jo_format_unsigned(value < 0 ? 0u - (unsigned int)value : (unsigned int)value, 10, "0123456789", number + sizeof(number));
                break;
            case 'u':
                if (!wide)
                    value = va_arg(ap, int);
                text = __jo_format_unsigned((unsigned int)value, 10, "0123456789", number + sizeof(number));
                break;
            case 'x':
                if (!wide)
                    value = va_arg(ap, int);
                text = __jo_format_unsigned((unsigned int)value, 16, "0123456789abcdef", number + sizeof(number));
                break;
            case 'X':
                if (!wide)
                    value = va_arg(ap, int);
                text = __jo_format_unsigned((unsigned int)value, 16, "0123456789ABCDEF", number + sizeof(number));
                break;
            case 'p':
                text = __jo_format_unsigned(va_arg(ap, unsigned int), 16, "0123456789ABCDEF", number + sizeof(number));
                break;
            case 'k':
                // (a jo_fixed: its precision is its decimals, not a minimum of digits)
                value = va_arg(ap, int);
                sign = value < 0 ? '-' : plus;
                text = jo_format_fixed(value < 0 ? 0u - (unsigned int)value : (unsigned int)value, precision, number + sizeof(number));
                precision = -1;
                break;
            case 'c':
                number[0] = (char)va_arg(ap, int);
                text = number;
                zero = false;
                break;
            case 's':
                text = va_arg(ap, const char *);
                if (text == JO_NULL)
                    text = "(null)";
                zero = false;
                break;
            case '%':
                JO_SPRINTF_PUT('%');
                continue;
            case '\0':
                --format;
                continue;
            case 'f':
            case 'F':
            case 'e':
            case 'E':
            case 'g':
            case 'G':
                // (not supported: written as it is, its argument skipped, the next ones are right)
                (void)va_arg(ap, double);
                JO_SPRINTF_PUT('%');
                JO_SPRINTF_PUT(c);
                continue;
            default:
                // (not supported: written as it is)
                JO_SPRINTF_PUT('%');
                JO_SPRINTF_PUT(c);
                continue;
        }
        JO_ZERO(zeros);
        if (c == 'c')
            length = 1;
        else if (c == 's')
        {
            // (no call: the registers of the function are not saved around it. A precision: the characters after it are
            // not read)
            for (JO_ZERO(length); length != precision && text[length] != '\0'; ++length)
                ;
        }
        else
        {
            length = (int)(number + sizeof(number) - text);
            if (precision >= 0)
            {
                // (a precision: no padding with 0 by the width; the value 0 with a precision of 0: no digit)
                zero = false;
                if (precision == 0 && *text == '0')
                    JO_ZERO(length);
                if (precision > length)
                    zeros = precision - length;
            }
        }
        width -= length + zeros + (sign != '\0' ? 1 : 0);
        if (sign != '\0' && zero)
            JO_SPRINTF_PUT(sign);
        if (!left)
            for (; width > 0; --width)
                JO_SPRINTF_PUT(zero ? '0' : ' ');
        if (sign != '\0' && !zero)
            JO_SPRINTF_PUT(sign);
        for (; zeros > 0; --zeros)
            JO_SPRINTF_PUT('0');
        for (; length > 0; --length)
            JO_SPRINTF_PUT(*text++);
        for (; width > 0; --width)
            JO_SPRINTF_PUT(' ');
    }
    va_end(ap);
    if (size != 0)
        *out = '\0';
# undef JO_SPRINTF_PUT
    return ((int)(out - str));
}

int                         jo_vsprintf(char * const str, const char * format, va_list args)
{
    return (jo_vsnprintf(str, 0x7FFFFFFFu, format, args));
}

int                         jo_snprintf(char * const str, const unsigned int size, const char * const format, ...)
{
    va_list                 args;
    int                     length;

    va_start(args, format);
    length = jo_vsnprintf(str, size, format, args);
    va_end(args);
    return (length);
}

int                         jo_sprintf(char * const str, const char * const format, ...)
{
    va_list                 args;
    int                     length;

    va_start(args, format);
    length = jo_vsprintf(str, format, args);
    va_end(args);
    return (length);
}

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT

/** @brief Cells cleared by jo_clear_screen_line(): a line of the widest screen (352 pixels) */
# define JO_PRINTF_LINE_CELLS       (44)

void            __jo_vdp2_print(const int x, const int y, const char * str);
void            __jo_vdp2_clear_text(const int x, const int y, const int count);

void            jo_print(int x, int y, char * str)
{
#ifdef JO_DEBUG
    if (str == JO_NULL)
    {
        jo_core_error("str is null");
        return;
    }
#endif
    __jo_vdp2_print(x, y, str);
}

void                    jo_clear_screen_line(const int y)
{
    __jo_vdp2_clear_text(0, y, JO_PRINTF_LINE_CELLS);
}

void                    jo_clear_screen(void)
{
    register int        y;

    // (the lines of the screen as the player sees it, see jo_tate_set())
    for (JO_ZERO(y); y < JO_DIV_BY_8(jo_tate_get() != JO_TATE_OFF ? __jo_screen.background_width : __jo_screen.background_height); ++y)
        jo_clear_screen_line(y);
}

#endif // JO_COMPILE_WITH_PRINTF_SUPPORT


/** @brief Convert a BCD value to an integer
 *  @param bcd Binary coded decimal value (0x1234 = 1234)
 *  @return Integer value
 */
static unsigned int             jo_bcd_to_int(unsigned int bcd)
{
    unsigned int                result;
    unsigned int                factor;

    for (JO_ZERO(result), factor = 1; bcd; bcd >>= 4, factor *= 10)
        result += (bcd & 0xf) * factor;
    return (result);
}

/** @brief Convert an integer to BCD (2 digits)
 *  @param value 0 to 99
 *  @return Binary coded decimal value (12 = 0x12)
 */
static unsigned char            jo_int_to_bcd(const unsigned int value)
{
    return ((unsigned char)((value / 10) << 4 | value % 10));
}

/** @brief Every fourth year is a leap year from JO_DATE_FIRST_YEAR to JO_DATE_LAST_YEAR */
# define JO_DATE_IS_LEAP_YEAR(YEAR)     (((YEAR) & 3) == 0)
/** @brief The day of the week of the 1st of January of JO_DATE_FIRST_YEAR: a Tuesday */
# define JO_DATE_FIRST_WEEK_DAY         (2)
# define JO_DATE_FEBRUARY               (2)

bool                    jo_setdate(const jo_datetime * const date)
{
    static const unsigned char  month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned char               clock[JO_SMPC_CLOCK_SIZE];
    unsigned int                years;
    unsigned int                days;
    unsigned int                month;

#ifdef JO_DEBUG
    if (date == JO_NULL)
    {
        jo_core_error("date is null");
        return (false);
    }
#endif
    if (date->year < JO_DATE_FIRST_YEAR || date->year > JO_DATE_LAST_YEAR || date->month < 1 || date->month > JO_COUNT_OF(month_days) ||
        date->hour > 23 || date->minute > 59 || date->second > 59)
        return (false);
    days = month_days[date->month - 1];
    if (date->month == JO_DATE_FEBRUARY && JO_DATE_IS_LEAP_YEAR(date->year))
        ++days;
    if (date->day < 1 || date->day > days)
        return (false);
    years = date->year - JO_DATE_FIRST_YEAR;
    days = JO_DATE_FIRST_WEEK_DAY + years * 365 + (years + 3) / 4 + date->day - 1;
    for (month = 1; month < date->month; ++month)
        days += month_days[month - 1];
    if (date->month > JO_DATE_FEBRUARY && JO_DATE_IS_LEAP_YEAR(date->year))
        ++days;
    clock[0] = jo_int_to_bcd(date->year / 100);
    clock[1] = jo_int_to_bcd(date->year % 100);
    clock[2] = (unsigned char)((days % 7) << 4 | date->month);
    clock[3] = jo_int_to_bcd(date->day);
    clock[4] = jo_int_to_bcd(date->hour);
    clock[5] = jo_int_to_bcd(date->minute);
    clock[6] = jo_int_to_bcd(date->second);
    __jo_smpc_set_clock(clock);
    return (true);
}

void                    jo_getdate(jo_datetime *now)
{
    jo_smpc_status      status;
    unsigned int        sr;

#ifdef JO_DEBUG
   if (now == JO_NULL)
   {
	 	jo_core_error("now is null");
	 	return;
   }
#endif
    // The SMPC status is refreshed every frame (by the SMPC interrupt: copied at once, a refresh between the reads of the
    // fields gave 10:05:00 for 10:05:59 -> 10:06:00, 23:00:00 at midnight)
    sr = __jo_core_disable_interrupts();
    status = __jo_smpc_status;
    __jo_core_restore_interrupts(sr);
    now->year = (unsigned short)jo_bcd_to_int(status.year);
    now->month = (unsigned char)(status.month & 0x0f);
    now->week = (unsigned char)(status.month >> 4);
    now->day = (unsigned char)jo_bcd_to_int(status.day);
    now->hour = (unsigned char)jo_bcd_to_int(status.hour);
    now->minute = (unsigned char)jo_bcd_to_int(status.minute);
    now->second = (unsigned char)jo_bcd_to_int(status.second);
}


jo_language     jo_get_current_language(void)
{
    unsigned int    language;

    // The language is stored in the SMPC battery-backed memory
    language = JO_SMPC_MEMORY_LANGUAGE(__jo_smpc_status.smpc_memory);
    if (language > Japanese)
        return (English);
    return ((jo_language)language);
}

bool            jo_set_current_language(const jo_language language)
{
    if ((unsigned int)language > Japanese)
        return (false);
    if (jo_get_current_language() != language || JO_SMPC_MEMORY_LANGUAGE(__jo_smpc_status.smpc_memory) > Japanese)
        __jo_smpc_set_memory(JO_SMPC_MEMORY_WITH_LANGUAGE(__jo_smpc_status.smpc_memory, language));
    return (true);
}

/*
** This is a fast unsafe(doesn't check JO_NULL param, etc.) implementation of atoi
*/
int				jo_tools_atoi(const char * restrict str)
{
    int					val;
    bool		        is_negative;

    JO_ZERO(val);
    is_negative = false;
#ifdef JO_DEBUG
    if (str == JO_NULL)
    {
        jo_core_error("str is null");
        return (0);
    }
#endif
    // (the spaces before, a sign, then the digits until another character)
    while (jo_tools_is_whitespace(*str))
        ++str;
    if (*str == '-' || *str == '+')
        is_negative = *str++ == '-';
    while (*str >= '0' && *str <= '9')
        val = val * 10 + (*str++ - '0');
    if (is_negative)
        return (-val);
    return (val);
}

int				jo_strlen(const char * restrict str)
{
    char                *begin;

#ifdef JO_DEBUG
    if (str == JO_NULL)
    {
        jo_core_error("str is null");
        return (0);
    }
#endif
    for (begin = (char *)str; *str; ++str)
        ;
    return (str - begin);
}

bool                    jo_endwith(const char * restrict str, const char * restrict end)
{
    int                 str_len;
    int                 end_len;
    register int        i;

#ifdef JO_DEBUG
    if (str == JO_NULL)
    {
        jo_core_error("str is null");
        return (0);
    }
    if (end == JO_NULL)
    {
        jo_core_error("end is null");
        return (0);
    }
#endif
    str_len = jo_strlen(str);
    end_len = jo_strlen(end);
    if (str_len < end_len)
        return (false);
    str += (str_len - end_len);
    for (JO_ZERO(i); i < end_len; ++i)
    {
        if (str[i] != end[i])
            return (false);
    }
    return (true);
}

unsigned int                        jo_lz_decompress(const unsigned char * const src, unsigned char * const dst)
{
    register const unsigned char    *s;
    register unsigned char          *d;
    const unsigned char             *m;
    unsigned char                   *end;
    unsigned int                    size;
    unsigned int                    flags;
    unsigned int                    bits;
    unsigned int                    v;
    unsigned int                    n;

    size = jo_lz_size(src);
    s = src + 4;
    d = dst;
    end = dst + size;
    JO_ZERO(flags);
    JO_ZERO(bits);
    while (d < end)
    {
        // A whole group of 8 items far from the end (at most 8 x 18 bytes): without the tests of the end and of the flags
        // left at each item (19 cycles per byte before)
        if (bits == 0 && (unsigned int)(end - d) >= 8 * 18)
        {
            flags = *s++;
            for (bits = 8; bits != 0; --bits, flags <<= 1)
            {
                if (flags & 0x80)
                    *d++ = *s++;
                else
                {
                    v = ((unsigned int)s[0] << 8) | s[1];
                    s += 2;
                    m = d - ((v >> 4) + 1);
                    n = (v & 15) + 3;
                    do
                        *d++ = *m++;
                    while (--n != 0);
                }
            }
            continue;
        }
        if (bits == 0)
        {
            flags = *s++;
            bits = 8;
        }
        if (flags & 0x80)
            *d++ = *s++;
        else
        {
            v = ((unsigned int)s[0] << 8) | s[1];
            s += 2;
            m = d - ((v >> 4) + 1);
            for (n = (v & 15) + 3; n > 0 && d < end; --n)
                *d++ = *m++;
        }
        flags <<= 1;
        --bits;
    }
    return (size);
}

int                                 jo_memcmp(const void * const p1, const void * const p2, unsigned int num)
{
    register const unsigned char    *s1 = (const unsigned char *)p1;
    register const unsigned char    *s2 = (const unsigned char *)p2;

    // The same alignment: by words up to the first difference (13 cycles per byte one by one), then the bytes of the word
    if (((((unsigned int)s1) ^ ((unsigned int)s2)) & 3) == 0 && num >= 8)
    {
        for (; (((unsigned int)s1) & 3) != 0; --num, ++s1, ++s2)
            if (*s1 != *s2)
                return (*s1 - *s2);
        for (; num >= 4 && *(const __jo_uint32_alias *)s1 == *(const __jo_uint32_alias *)s2; num -= 4, s1 += 4, s2 += 4)
            ;
    }
    for (; num > 0; --num, ++s1, ++s2)
        if (*s1 != *s2)
            return (*s1 - *s2);
    return (0);
}

int                                 jo_strcmp(const char * restrict p1, const char * restrict p2)
{
    // MOV.B sign-extends each byte on the SH-2. Convert to unsigned only for the result.
    const signed char               *s1 = (const signed char *)p1;
    const signed char               *s2 = (const signed char *)p2;
    int                             c1;
    int                             c2;

    do
    {
        c1 = *s1++;
        c2 = *s2++;
        if (!c1)
            break;
    }
    while (c1 == c2);
    return ((unsigned char)c1 - (unsigned char)c2);
}

void                        jo_memset(const void * const restrict ptr, const int value, unsigned int num)
{
    register __jo_uint32_alias  * restrict p;
    register unsigned char  * restrict pp;
    unsigned int            tail;
    unsigned int            x;
    unsigned char           xx;

    if(num == 0)
        return;

    x = value & 0xff;
    xx = value & 0xff;
    pp = (unsigned char*)ptr;
    // (num must not wrap around when it is smaller than the misalignment)
    while (((unsigned int)pp & 3) && num != 0)
    {
        *pp++ = xx;
        --num;
    }
    p = (__jo_uint32_alias *)pp;
    tail = num & 3;
    x |= x << 8;
    x |= x << 16;
    num >>= 2;
    // 4 words per iteration (fewer loop instructions)
    for (; num >= 4; num -= 4)
    {
        p[0] = x;
        p[1] = x;
        p[2] = x;
        p[3] = x;
        p += 4;
    }
    while (num--)
        *p++ = x;
    pp = (unsigned char*)p;
    while (tail--)
        *pp++ = xx;
}

void                            jo_memcpy(void * const restrict dst, const void * const restrict src, unsigned int size)
{
    register unsigned char          *d8;
    register const unsigned char    *s8;
    register __jo_uint32_alias          *d32;
    register const __jo_uint32_alias    *s32;
    register __jo_uint16_alias          *d16;
    register const __jo_uint16_alias    *s16;

    d8 = (unsigned char *)dst;
    s8 = (const unsigned char *)src;
    // Same misalignment: the first bytes are copied one by one, then the 32 bits (or 16 bits) copy is used
    if (((((unsigned int)d8) ^ ((unsigned int)s8)) & 3) == 0)
    {
        while ((((unsigned int)d8) & 3) && size)
        {
            *d8++ = *s8++;
            --size;
        }
    }
    else if (((((unsigned int)d8) ^ ((unsigned int)s8)) & 1) == 0 && (((unsigned int)d8) & 1) && size)
    {
        *d8++ = *s8++;
        --size;
    }
    else if (((((unsigned int)d8) ^ ((unsigned int)s8)) & 1) != 0 && size >= 16)
    {
        // An odd difference (a byte): the destination aligned, the words of the source read aligned and joined by shifts
        // (11.6 cycles per byte one by one). (A word of the source read only for its bytes copied: none read after the end)
        unsigned int                w;
        unsigned int                n;
        unsigned int                offset;

        while (((unsigned int)d8) & 3)
        {
            *d8++ = *s8++;
            --size;
        }
        offset = ((unsigned int)s8) & 3;
        s32 = (const __jo_uint32_alias *)(s8 - offset);
        d32 = (__jo_uint32_alias *)d8;
        w = *s32++;
        if (offset == 1)
            for (; size >= 4; size -= 4)
            {
                n = *s32++;
                *d32++ = (w << 8) | (n >> 24);
                w = n;
            }
        else
            for (; size >= 4; size -= 4)
            {
                n = *s32++;
                *d32++ = (w << 24) | (n >> 8);
                w = n;
            }
        d8 = (unsigned char *)d32;
        s8 = (const unsigned char *)s32 - 4 + offset;
    }
    if (((((unsigned int)d8) | ((unsigned int)s8)) & 3) == 0)
    {
        d32 = (__jo_uint32_alias *)d8;
        s32 = (const __jo_uint32_alias *)s8;
        if (size >= 16)
        {
            unsigned int blocks = size >> 4;
            unsigned int word;

#ifdef JO_PC
            (void)word;
            for (; blocks > 0; --blocks, d32 += 4, s32 += 4)
            {
                d32[0] = s32[0];
                d32[1] = s32[1];
                d32[2] = s32[2];
                d32[3] = s32[3];
            }
#else
            __asm__ volatile ("1:\n\t"
                              "mov.l @%1+, %3\n\t"
                              "mov.l %3, @%0\n\t"
                              "mov.l @%1+, %3\n\t"
                              "mov.l %3, @(4,%0)\n\t"
                              "mov.l @%1+, %3\n\t"
                              "mov.l %3, @(8,%0)\n\t"
                              "mov.l @%1+, %3\n\t"
                              "mov.l %3, @(12,%0)\n\t"
                              "dt %2\n\t"
                              "bf/s 1b\n\t"
                              "add #16, %0"
                              : "+&r" (d32), "+&r" (s32), "+&r" (blocks), "=&r" (word)
                              : : "t", "memory");
#endif
            size &= 15;
        }
        for (; size >= 4; size -= 4)
            *d32++ = *s32++;
        d8 = (unsigned char *)d32;
        s8 = (const unsigned char *)s32;
    }
    else if (((((unsigned int)d8) | ((unsigned int)s8)) & 1) == 0)
    {
        d16 = (__jo_uint16_alias *)d8;
        s16 = (const __jo_uint16_alias *)s8;
        // (unrolled like the 32 bits copy: the keys of the commands of the slave CPU, for instance)
        for (; size >= 8; size -= 8)
        {
            d16[0] = s16[0];
            d16[1] = s16[1];
            d16[2] = s16[2];
            d16[3] = s16[3];
            d16 += 4;
            s16 += 4;
        }
        for (; size >= 2; size -= 2)
            *d16++ = *s16++;
        d8 = (unsigned char *)d16;
        s8 = (const unsigned char *)s16;
    }
    while (size--)
        *d8++ = *s8++;
}

/*
** DMA (DMA controller of the SH-2)
*/

/** @brief Smallest copy done by the DMA controller (the CPU is faster for smaller copies) */
# define JO_DMA_MIN_SIZE                (64)
/** @brief Bytes of a copy from or to the VDP1 or the VDP2 without an interrupt */
# define JO_DMA_BUS_PIECE               (1024u)

/** @brief Check if a copy is in progress on the DMA channel 0 of the current CPU
 *  @return true if the copy is not finished
 */
static  __jo_force_inline bool  jo_dma_busy(void)
{
    return ((JO_SH2_CHCR0 & (JO_SH2_CHCR_ENABLE | JO_SH2_CHCR_TRANSFER_END)) == JO_SH2_CHCR_ENABLE);
}

/** @brief Invalidate the cache lines of a memory area written by the DMA controller
 *  @param addr Address
 *  @param size Size in bytes
 *  @remarks The cache is write-through: the lines are only invalidated (the cache-through areas are ignored)
 */
static void                     jo_dma_purge_cache(const void * const addr, const unsigned int size)
{
    register unsigned int       a;
    unsigned int                end;

    a = (unsigned int)addr;
    // Only the cache area (0x00000000 to 0x1FFFFFFF) uses the cache
    if (a >= 0x20000000)
        return;
    // As big as the cache (4 KB) or more: the whole cache purged at once (a write per line of 16 bytes: the sectors of the
    // CD read by the DMA, 1.2 % of the loading of a 3D game). The cache disabled while it is purged
    if (size >= JO_SH2_CACHE_SIZE)
    {
        jo_cpu_cache_purge();
        return;
    }
    end = a + size;
#ifndef JO_PC // (no cache to purge)
    for (a &= ~(JO_SH2_CACHE_LINE_SIZE - 1); a < end; a += JO_SH2_CACHE_LINE_SIZE)
        *(volatile unsigned int *)(JO_SH2_CACHE_PURGE_AREA | a) = 0;
#else
    JO_UNUSED_ARG(end);
#endif
}

/** @brief Start a transfer on the DMA channel 0 of the current CPU
 *  @param src Source
 *  @param dest Destination
 *  @param size Size in bytes
 *  @param src_mode JO_SH2_CHCR_SRC_INCREMENT or 0 (the source address doesn't change)
 *  @return false if the transfer is too small or unaligned (nothing is done)
 */
static bool                     jo_dma_start(const void * const src, void * const dest, const unsigned int size, const unsigned int src_mode)
{
#ifdef JO_PC
    // (the callers copy by the CPU then, as for a small transfer)
    return (false);
#else
    unsigned int                align;
    unsigned int                unit;
    unsigned int                chcr;
    unsigned int                sr;

    if (size < JO_DMA_MIN_SIZE)
        return (false);
    align = ((unsigned int)src) | ((unsigned int)dest) | size;
    if ((align & 3) == 0)
    {
        unit = 4;
        chcr = JO_SH2_CHCR_SIZE_32;
    }
    else if ((align & 1) == 0)
    {
        unit = 2;
        chcr = JO_SH2_CHCR_SIZE_16;
    }
    else
        return (false);
    // The lines of the destination must be loaded again from the memory after the transfer
    jo_dma_purge_cache(dest, size);
    // The previous transfer must be finished (an interrupt handler can also use the channel)
    for (;;)
    {
        jo_dma_wait();
        sr = __jo_core_disable_interrupts();
        if (!jo_dma_busy())
            break;
        __jo_core_restore_interrupts(sr);
    }
    // TE has been read by jo_dma_busy(): writing 0 clears it
    JO_SH2_CHCR0 = 0;
    JO_SH2_SAR0 = (unsigned int)src;
    JO_SH2_DAR0 = (unsigned int)dest;
    // (a shift: the division was a call of the library of the compiler)
    JO_SH2_TCR0 = unit == 4 ? JO_DIV_BY_4(size) : JO_DIV_BY_2(size);
    // Clears the address error and NMI flags (read, then write 0) and enables the DMA
    if (JO_SH2_DMAOR != JO_SH2_DMAOR_ENABLE)
        JO_SH2_DMAOR = JO_SH2_DMAOR_ENABLE;
    JO_SH2_CHCR0 = JO_SH2_CHCR_DEST_INCREMENT | src_mode | chcr | JO_SH2_CHCR_AUTO_REQUEST | JO_SH2_CHCR_ENABLE;
    __jo_core_restore_interrupts(sr);
    return (true);
#endif
}

void                            jo_dma_wait(void)
{
    while (jo_dma_busy())
        ;
}

void                            jo_dma_copy_async(const void * const src, void * const dest, const unsigned int size)
{
    if (jo_dma_start(src, dest, size, JO_SH2_CHCR_SRC_INCREMENT))
        return;
    // Small or unaligned: the CPU copies it (after the previous transfer, to keep the order)
    jo_dma_wait();
    jo_memcpy(dest, src, size);
}

/** @brief A copy from or to the VDP1 or the VDP2, piece by piece: not during a copy by the SCU DMA, and the VBLANK interrupt, that writes there too, waits
 *  for the end of a piece (with the interrupts disabled for a short time) */
static void                     jo_dma_copy_on_bus(const void * const src, void * const dest, const unsigned int size)
{
    unsigned int                piece;
    unsigned int                done;
    unsigned int                sr;

    for (JO_ZERO(done); done < size; done += piece)
    {
        piece = JO_MIN(size - done, JO_DMA_BUS_PIECE);
        __jo_bus_begin();
        sr = __jo_core_disable_interrupts();
        if (jo_dma_start((const unsigned char *)src + done, (unsigned char *)dest + done, piece, JO_SH2_CHCR_SRC_INCREMENT))
            jo_dma_wait();
        else
            jo_memcpy((unsigned char *)dest + done, (const unsigned char *)src + done, piece);
        __jo_core_restore_interrupts(sr);
        __jo_bus_end();
    }
#ifdef JO_DEBUG
    if (JO_IS_PTR_IN_B_BUS(dest))
        __jo_check_vram_copy(src, dest, size);
#endif
}

void                            jo_dma_copy(const void * const src, void * const dest, const unsigned int size)
{
    if (JO_IS_PTR_IN_B_BUS(dest) || JO_IS_PTR_IN_B_BUS(src))
    {
        jo_dma_wait();
        jo_dma_copy_on_bus(src, dest, size);
        jo_dma_purge_cache(dest, size);
        return;
    }
    if (!jo_dma_start(src, dest, size, JO_SH2_CHCR_SRC_INCREMENT))
    {
        jo_dma_wait();
        jo_memcpy(dest, src, size);
        return;
    }
    jo_dma_wait();
    // The CPU may have loaded a line shared with the destination during the transfer
    jo_dma_purge_cache(dest, size);
}

void                            jo_dma_fill32(void * const dest, const unsigned int value, const unsigned int size)
{
    volatile unsigned int       source;
    register unsigned int       *ptr;
    register unsigned int       i;

    // The DMA controller reads the value in memory (the cache is write-through)
    source = value;
    if (jo_dma_start((const void *)&source, dest, size, 0))
    {
        jo_dma_wait();
        jo_dma_purge_cache(dest, size);
        return;
    }
    ptr = (unsigned int *)dest;
    for (JO_ZERO(i); i < JO_DIV_BY_4(size); ++i)
        ptr[i] = value;
}

const unsigned int              __jo_bits[32] =
{
    0x00000001u, 0x00000002u, 0x00000004u, 0x00000008u, 0x00000010u, 0x00000020u, 0x00000040u, 0x00000080u,
    0x00000100u, 0x00000200u, 0x00000400u, 0x00000800u, 0x00001000u, 0x00002000u, 0x00004000u, 0x00008000u,
    0x00010000u, 0x00020000u, 0x00040000u, 0x00080000u, 0x00100000u, 0x00200000u, 0x00400000u, 0x00800000u,
    0x01000000u, 0x02000000u, 0x04000000u, 0x08000000u, 0x10000000u, 0x20000000u, 0x40000000u, 0x80000000u
};

const unsigned char             __jo_lowest_bits[32] =
{
    0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8, 31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9
};

void                            __jo_dma_read_port32(const volatile void * const port, void * const dest, const unsigned int size)
{
    register volatile unsigned int  *src;
    register unsigned int       *ptr;
    register unsigned int       i;

    if (jo_dma_start((const void *)port, dest, size, 0))
    {
        jo_dma_wait();
        jo_dma_purge_cache(dest, size);
        return;
    }
    src = (volatile unsigned int *)port;
    ptr = (unsigned int *)dest;
    for (JO_ZERO(i); i < JO_DIV_BY_4(size); ++i)
        ptr[i] = *src;
}

void                    jo_map_to_vram(unsigned short * restrict data, unsigned short * restrict vram_addr,
                                       unsigned short suuj, unsigned short suui, unsigned short palnum, unsigned int mapoff)
{
    unsigned short      j;
    unsigned short      paloff;

    paloff = palnum << 12;
    while (suui-- > 0)
    {
        for (JO_ZERO(j); j < suuj; ++j, ++data)
            *vram_addr++ = (*data | paloff) + mapoff;
        vram_addr += (64 - suuj);
    }
}

/*
** END OF FILE
*/
