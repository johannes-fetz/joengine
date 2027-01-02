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
/** @file math.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Math tools
 */

#ifndef __JO_MATH_H__
# define __JO_MATH_H__

#ifdef __cplusplus
extern "C" {
#endif

/*
███╗   ███╗ █████╗ ████████╗██╗  ██╗     ██████╗ ██████╗ ███╗   ██╗███████╗████████╗███████╗
████╗ ████║██╔══██╗╚══██╔══╝██║  ██║    ██╔════╝██╔═══██╗████╗  ██║██╔════╝╚══██╔══╝██╔════╝
██╔████╔██║███████║   ██║   ███████║    ██║     ██║   ██║██╔██╗ ██║███████╗   ██║   ███████╗
██║╚██╔╝██║██╔══██║   ██║   ██╔══██║    ██║     ██║   ██║██║╚██╗██║╚════██║   ██║   ╚════██║
██║ ╚═╝ ██║██║  ██║   ██║   ██║  ██║    ╚██████╗╚██████╔╝██║ ╚████║███████║   ██║   ███████║
╚═╝     ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝     ╚═════╝ ╚═════╝ ╚═╝  ╚═══╝╚══════╝   ╚═╝   ╚══════╝
*/

/** @brief PI value
 *  @remarks float constant: a double constant made the whole expression use the double precision, even slower than
 *  the float on the SH-2 (no FPU, both are computed by libgcc)
 */
# define JO_PI                      (3.1415927f)

/** @brief PI/2 value */
# define JO_PI_2                    (1.5707963f)

/*
███╗   ███╗██╗   ██╗██╗  ████████╗ ██╗██████╗ ██╗██╗   ██╗
████╗ ████║██║   ██║██║  ╚══██╔══╝██╔╝██╔══██╗██║██║   ██║
██╔████╔██║██║   ██║██║     ██║  ██╔╝ ██║  ██║██║██║   ██║
██║╚██╔╝██║██║   ██║██║     ██║ ██╔╝  ██║  ██║██║╚██╗ ██╔╝
██║ ╚═╝ ██║╚██████╔╝███████╗██║██╔╝   ██████╔╝██║ ╚████╔╝
╚═╝     ╚═╝ ╚═════╝ ╚══════╝╚═╝╚═╝    ╚═════╝ ╚═╝  ╚═══╝
*/

/** @brief Multiply a variable by 2
 *  @remarks faster than X * 2
 *  @param X Variable name
 */
# define JO_MULT_BY_2(X)			((X) << 1)

/** @brief Multiply a variable by 4
 *  @remarks faster than X * 4
 *  @param X Variable name
 */
# define JO_MULT_BY_4(X)			((X) << 2)

/** @brief Multiply a variable by 8
 *  @remarks faster than X * 8
 *  @param X Variable name
 */
# define JO_MULT_BY_8(X)			((X) << 3)

/** @brief Multiply a variable by 16
 *  @remarks faster than X * 16
 *  @param X Variable name
 */
# define JO_MULT_BY_16(X)			((X) << 4)

/** @brief Multiply a variable by 32
 *  @remarks faster than X * 32
 *  @param X Variable name
 */
# define JO_MULT_BY_32(X)			((X) << 5)

/** @brief Multiply a variable by 64
 *  @remarks faster than X * 64
 *  @param X Variable name
 */
# define JO_MULT_BY_64(X)			((X) << 6)

/** @brief Multiply a variable by 128
 *  @remarks faster than X * 128
 *  @param X Variable name
 */
# define JO_MULT_BY_128(X)			((X) << 7)

/** @brief Multiply a variable by 256
 *  @remarks faster than X * 256
 *  @param X Variable name
 */
# define JO_MULT_BY_256(X)			((X) << 8)

/** @brief Multiply a variable by 512
 *  @remarks faster than X * 512
 *  @param X Variable name
 */
# define JO_MULT_BY_512(X)			((X) << 9)

/** @brief Multiply a variable by 1024
 *  @remarks faster than X * 1024
 *  @param X Variable name
 */
# define JO_MULT_BY_1024(X)			((X) << 10)

/** @brief Multiply a variable by 2048
 *  @remarks faster than X * 2048
 *  @param X Variable name
 */
# define JO_MULT_BY_2048(X)			((X) << 11)

/** @brief Multiply a variable by 4096
 *  @remarks faster than X * 4096
 *  @param X Variable name
 */
# define JO_MULT_BY_4096(X)			((X) << 12)

/** @brief Multiply a variable by 32768
 *  @remarks faster than X * 32768
 *  @param X Variable name
 */
# define JO_MULT_BY_32768(X)			((X) << 15)

/** @brief Multiply a variable by 65536
 *  @remarks faster than X * 65536
 *  @param X Variable name
 */
# define JO_MULT_BY_65536(X)			((X) << 16)

/** @brief Divide a variable by 2
 *  @remarks faster than X / 2
 *  @param X Variable name
 */
# define JO_DIV_BY_2(X)				((X) >> 1)

/** @brief Divide a variable by 4
 *  @remarks faster than X / 4
 *  @param X Variable name
 */
# define JO_DIV_BY_4(X)				((X) >> 2)

/** @brief Divide a variable by 8
 *  @remarks faster than X / 8
 *  @param X Variable name
 */
# define JO_DIV_BY_8(X)				((X) >> 3)

/** @brief Divide a variable by 16
 *  @remarks faster than X / 16
 *  @param X Variable name
 */
# define JO_DIV_BY_16(X)			((X) >> 4)

/** @brief Divide a variable by 32
 *  @remarks faster than X / 32
 *  @param X Variable name
 */
# define JO_DIV_BY_32(X)			((X) >> 5)

/** @brief Divide a variable by 64
 *  @remarks faster than X / 64
 *  @param X Variable name
 */
# define JO_DIV_BY_64(X)			((X) >> 6)

/** @brief Divide a variable by 128
 *  @remarks faster than X / 128
 *  @param X Variable name
 */
# define JO_DIV_BY_128(X)			((X) >> 7)

/** @brief Divide a variable by 256
 *  @remarks faster than X / 256
 *  @param X Variable name
 */
# define JO_DIV_BY_256(X)			((X) >> 8)

/** @brief Divide a variable by 512
 *  @remarks faster than X / 512
 *  @param X Variable name
 */
# define JO_DIV_BY_512(X)			((X) >> 9)

/** @brief Divide a variable by 1024
 *  @remarks faster than X / 1024
 *  @param X Variable name
 */
# define JO_DIV_BY_1024(X)			((X) >> 10)

/** @brief Divide a variable by 32768
 *  @remarks faster than X / 32768
 *  @param X Variable name
 */
# define JO_DIV_BY_32768(X)			((X) >> 15)

/** @brief Divide a variable by 65536
 *  @remarks faster than X / 65536
 *  @param X Variable name
 */
# define JO_DIV_BY_65536(X)			((X) >> 16)

/** @brief Divide a variable by 2147483648
 *  @remarks faster than X / 2147483648
 *  @param X Variable name
 */
# define JO_DIV_BY_2147483648(X)    ((X) >> 31)

/*
████████╗ ██████╗  ██████╗ ██╗     ███████╗
╚══██╔══╝██╔═══██╗██╔═══██╗██║     ██╔════╝
   ██║   ██║   ██║██║   ██║██║     ███████╗
   ██║   ██║   ██║██║   ██║██║     ╚════██║
   ██║   ╚██████╔╝╚██████╔╝███████╗███████║
   ╚═╝    ╚═════╝  ╚═════╝ ╚══════╝╚══════╝
*/

/** @brief Set a variable to zero
 *  @remarks faster than X = 0
 *  @param X Variable name
 */
# define JO_ZERO(X)                 X ^= X

/** @brief Fast modulo of a power of 2
 *  @remarks faster than N % M
 *  @param N Number
 *  @param M Modulo
 */
# define JO_MOD_POW2(N, M)          ((N) & ((M) - 1))

/** @brief Fast check if N of a power of 2
 *  @param N Number
 */
# define JO_IS_POW2(N)              ((N) != 0 && (((N) & ((N) - 1)) == 0))

/** @brief Get the absolute value of X
 *  @param X Variable name
 */
# define JO_ABS(X)                  ((X) < 0 ? -(X) : (X))

/** @brief Get the absolute value of X
 *  @param X Variable name
 */
# define JO_FABS(X)                 ((X) < 0.0f ? -(X) : (X))

/** @brief Get the smaller value between A and B
 *  @param A First operand
 *  @param B Second operand
 */
# define JO_MIN(A, B)               (((A) < (B)) ? (A) : (B))

/** @brief Get the bigger value between A and B
 *  @param A First operand
 *  @param B Second operand
 */
# define JO_MAX(A, B)               (((A) > (B)) ? (A) : (B))

/** @brief Keep X between MIN and MAX
 *  @param X Value
 *  @param MIN Smallest value
 *  @param MAX Biggest value (MAX >= MIN)
 *  @remarks JO_CLAMP(x, -100, 100) is JO_MAX(-100, JO_MIN(100, x)): like JO_MIN() and JO_MAX(), the operands may be
 *  evaluated twice (no function call or side effect in them)
 */
# define JO_CLAMP(X, MIN, MAX)      JO_MAX((MIN), JO_MIN((MAX), (X)))

/** @brief Change the sign of X
 *  @param X Variable name
 */
# define JO_CHANGE_SIGN(X)          (-(X))

/** @brief Float minimum positive value */
# define JO_FLOAT_EPSILON           (0.00001f)

/** @brief Check if A and B is nearly the same value
 *  @param A First operand
 *  @param B Second operand
 */
# define JO_FLOAT_NEARLY_EQUALS(A, B)     ((A) <= ((B) + JO_FLOAT_EPSILON) && (A) >= ((B) - JO_FLOAT_EPSILON))

/** @brief Check if A nearly equals zero
 *  @param A operand
 */
# define JO_IS_FLOAT_NULL(A)              ((A) <= JO_FLOAT_EPSILON && (A) >= (-JO_FLOAT_EPSILON))

/** @brief Convert radians to degrees
 *  @param A operand
 */
# define JO_RAD_TO_DEG(A)                  ((A) * 57.295780f)

/** @brief Convert degrees to radians
 *  @param A operand
 */
# define JO_DEG_TO_RAD(A)                  ((A) * 0.017453292f)

/** @brief Check if A is odd
 *  @param A operand
 */
# define JO_IS_ODD(A)                       ((A) & 1)

/** @brief Swap A and B values
 *  @param A operand
 *  @param B operand
 *  @remarks With a temporary variable: the XOR swap gave 0 when A and B were the same variable
 */
# define JO_SWAP(A, B)                      { __typeof__((A) + 0) __jo_swap_tmp = (A); (A) = (B); (B) = __jo_swap_tmp; }

/** @brief Hide the value of a variable from the optimizer of the compiler (no instruction)
 *  @param VAR Variable (in a register)
 *  @remarks GCC replaces "x != 1 ? y / x : y" by a division in all the cases (y / 1 = y) and a product by a variable
 *           power of 2 by a shift by a variable amount: calls of the library of the compiler on the SH-2 (no division
 *           instruction, no barrel shifter). The variable hidden in the branch, or before the product, keeps the code written
 */
# define JO_OPAQUE(VAR)                     __asm__ ("" : "+r" (VAR))

/** @brief Compute percent ((TOTAL - FREE) x 100 / TOTAL, rounded down)
 *  @param TOTAL Total (42 949 672 at most, 0: 0 %)
 *  @param FREE Free
 *  @remarks Integers: the float version linked the float emulation of the compiler in every program (about 2 KB)
 */
# define JO_PERCENT_USED(TOTAL, FREE)       ((TOTAL) == 0 ? 0 : (int)((unsigned int)((TOTAL) - (FREE)) * 100u / (unsigned int)(TOTAL)))

/** @brief Square computation (x²)
 *  @param A operand
 */
# define JO_SQUARE(A)                       ((A) * (A))

/** @brief BCD to integer
 *  @param BCD BCD
 */
# define JO_BCD_INT(BCD)                    (((((BCD) & 0xF0) >> 4) * 10) + ((BCD) & 0x0F))

/*
██████╗ ██╗   ██╗████████╗███████╗███████╗██╗███████╗██╗     ██████╗
██╔══██╗╚██╗ ██╔╝╚══██╔══╝██╔════╝██╔════╝██║██╔════╝██║     ██╔══██╗
██████╔╝ ╚████╔╝    ██║   █████╗  █████╗  ██║█████╗  ██║     ██║  ██║
██╔══██╗  ╚██╔╝     ██║   ██╔══╝  ██╔══╝  ██║██╔══╝  ██║     ██║  ██║
██████╔╝   ██║      ██║   ███████╗██║     ██║███████╗███████╗██████╔╝
╚═════╝    ╚═╝      ╚═╝   ╚══════╝╚═╝     ╚═╝╚══════╝╚══════╝╚═════╝
*/

/** @brief Set flags in bytefield
 *  @param BYTEFIELD Bytefield
 *  @param FLAGS Flags
 */
# define JO_SET_FLAGS(BYTEFIELD, FLAGS)         BYTEFIELD = (FLAGS)

/** @brief Set all flags in bytefield
 *  @param BYTEFIELD Bytefield
 */
# define JO_SET_ALL_FLAGS(BYTEFIELD)            BYTEFIELD = (~0)

/** @brief Add flag in bytefield
 *  @param BYTEFIELD Bytefield
 *  @param FLAG Flag
 */
# define JO_ADD_FLAG(BYTEFIELD, FLAG)           BYTEFIELD |= (FLAG)

/** @brief Remove flag in bytefield
 *  @param BYTEFIELD Bytefield
 *  @param FLAG Flag
 */
# define JO_REMOVE_FLAG(BYTEFIELD, FLAG)        BYTEFIELD &= ~(FLAG)

/** @brief Remove all flags in bytefield
 *  @param BYTEFIELD Bytefield
 */
# define JO_REMOVE_ALL_FLAGS(BYTEFIELD)         BYTEFIELD = 0

/** @brief Check if flag is checked in bytefield
 *  @param BYTEFIELD Bytefield
 *  @param FLAG Flag
 */
# define JO_HAS_FLAG(BYTEFIELD, FLAG)           (((BYTEFIELD) & (FLAG)) == (FLAG))

/*
███████╗██╗██╗  ██╗███████╗██████╗      ██████╗ ██████╗ ███╗   ██╗██╗   ██╗███████╗██████╗ ████████╗██╗ ██████╗ ███╗   ██╗
██╔════╝██║╚██╗██╔╝██╔════╝██╔══██╗    ██╔════╝██╔═══██╗████╗  ██║██║   ██║██╔════╝██╔══██╗╚══██╔══╝██║██╔═══██╗████╗  ██║
█████╗  ██║ ╚███╔╝ █████╗  ██║  ██║    ██║     ██║   ██║██╔██╗ ██║██║   ██║█████╗  ██████╔╝   ██║   ██║██║   ██║██╔██╗ ██║
██╔══╝  ██║ ██╔██╗ ██╔══╝  ██║  ██║    ██║     ██║   ██║██║╚██╗██║╚██╗ ██╔╝██╔══╝  ██╔══██╗   ██║   ██║██║   ██║██║╚██╗██║
██║     ██║██╔╝ ██╗███████╗██████╔╝    ╚██████╗╚██████╔╝██║ ╚████║ ╚████╔╝ ███████╗██║  ██║   ██║   ██║╚██████╔╝██║ ╚████║
╚═╝     ╚═╝╚═╝  ╚═╝╚══════╝╚═════╝      ╚═════╝ ╚═════╝ ╚═╝  ╚═══╝  ╚═══╝  ╚══════╝╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

 ▲ NOTE ABOUT FIXED NUMBER ▲
 Only values between -32767.99998 and 32767.99998 can be converted to fixed number.

*/

/** @brief Fixed floating point value for 0 */
# define JO_FIXED_0					(0)
/** @brief Fixed floating point value for 0.5 */
# define JO_FIXED_1_DIV_2           (32768)
/** @brief Fixed floating point value for 0.999 */
# define JO_FIXED_ALMOST_1          (65470)
/** @brief Fixed floating point value for 1 */
# define JO_FIXED_1					(65536)
/** @brief Fixed floating point value for 2 */
# define JO_FIXED_2                 JO_INT_TO_FIXED(2)
/** @brief Fixed floating point value for 3 */
# define JO_FIXED_3                 JO_INT_TO_FIXED(3)
/** @brief Fixed floating point value for 4 */
# define JO_FIXED_4                 JO_INT_TO_FIXED(4)
/** @brief Fixed floating point value for 8 */
# define JO_FIXED_8                 JO_INT_TO_FIXED(8)
/** @brief Fixed floating point value for 16 */
# define JO_FIXED_16                JO_INT_TO_FIXED(16)
/** @brief Fixed floating point value for 32 */
# define JO_FIXED_32                JO_INT_TO_FIXED(32)
/** @brief Fixed floating point value for 120 */
# define JO_FIXED_120				JO_INT_TO_FIXED(120)
/** @brief Fixed floating point value for 150 */
# define JO_FIXED_150				JO_INT_TO_FIXED(150)
/** @brief Fixed floating point value for 180 */
# define JO_FIXED_180				JO_INT_TO_FIXED(180)
/** @brief Fixed floating point value for 360 */
# define JO_FIXED_360				JO_INT_TO_FIXED(360)

/** @brief Fixed floating point value for -32767.99998 */
# define JO_FIXED_MIN				(-2147483647)
/** @brief Fixed floating point value for +32767.99998 */
# define JO_FIXED_MAX				(2147483647)
/** @brief Jo Fixed minimum positive value */
# define JO_FIXED_EPSILON           (1)
/** @brief Indicate an overflow error */
# define JO_FIXED_OVERFLOW          (0x80000000)
/** @brief Fixed value of PI */
# define JO_FIXED_PI                (205887)
/** @brief Fixed value of 2 PI */
# define JO_FIXED_PI_2              (411775)
/** @brief Fixed value of 180/PI */
# define JO_FIXED_180_DIV_PI        (3754936)
/** @brief Fixed value of PI/180 */
# define JO_FIXED_PI_DIV_180        (1144)
/** @brief Fixed value of PI/2 */
# define JO_FIXED_PI_DIV_2          (102944)
/** @brief Fixed value of PI/2 */
# define JO_FIXED_PI_OVER_2         JO_FIXED_PI_DIV_2
/** @brief Fixed value of 3 PI / 2 */
# define JO_FIXED_3_PI_OVER_2       (308831)
/** @brief Fixed value of 1/65536 */
# define JO_FIXED_1_DIV             (1.0f / 65536.0f)

/** @brief Convert int to jo_fixed
 *  @param X operand
 */
# define JO_INT_TO_FIXED(X)         JO_MULT_BY_65536(X)
/** @brief Convert jo_fixed to int
 *  @param X operand
 */
# define JO_FIXED_TO_INT(X)         JO_DIV_BY_65536(X)
/** @brief Decimal part mask of a jo_fixed */
# define JO_FIXED_DECIMAL_MASK      (0xFFFF)
/** @brief Convert a float to jo_fixed
 *  @param X Float (constant expression friendly, usable in static initializers)
 *  @remarks For a constant: a value computed at run time is converted by jo_float2fixed() (integers only)
 */
# define JO_FLOAT_TO_FIXED(X)       ((jo_fixed)(65536.0f * (X)))
/** @brief Convert a degree to jo_angle
 *  @param X Degree (constant expression friendly, usable in static initializers)
 *  @remarks 65536 / 360 = 8192 / 45: an integer degree is converted in integers, no float computed at run time
 *  (|X| < 262144), the same values as before
 */
# define JO_DEG_TO_ANGLE(X)         ((jo_angle)(int)((X) * 8192 / 45))
/** @brief A whole turn in jo_angle units (65536: a jo_angle wraps around after it) */
# define JO_ANGLE_TURN              (65536)
/** @brief Convert a radian to jo_angle
 *  @param X Radian (constant expression friendly, usable in static initializers)
 *  @remarks For a constant: a radian computed at run time is converted by jo_fixed_rad2ANGLE(jo_float2fixed(X))
 */
# define JO_RAD_TO_ANGLE(X)         ((jo_angle)(int)((65536.0 * (X)) / (2.0 * 3.14159265358979)))

/** @brief Convert int to jo engine fixed
 *  @param x Float to convert
 *  @return Fixed value
 */
static __jo_force_inline jo_fixed       jo_int2fixed(const int x)
{
    return JO_INT_TO_FIXED(x);
}

/** @brief Convert jo engine fixed to int
 *  @param x Fixed
 *  @return Integer value
 */
static __jo_force_inline int            jo_fixed2int(const jo_fixed x)
{
    return JO_FIXED_TO_INT(x);
}

/*
** The float API of the engine works on the bits of the floats with integers: no float computation, no float routine
** of libgcc (the SH-2 has no FPU: each float operation was a call of about 100 cycles). A constant is converted by the
** compiler.
*/

/** @brief The bits of a float (Internal usage)
 *  @param f Float
 *  @return Its 32 bits (IEEE 754: sign, 8 bits of exponent, 23 bits of mantissa)
 */
static __jo_force_inline unsigned int   __jo_float_bits(const float f)
{
    union
    {
        float                           f;
        unsigned int                    i;
    }                                   u;

    u.f = f;
    return (u.i);
}

/** @brief A float from its bits (Internal usage)
 *  @param i Its 32 bits
 *  @return Float
 */
static __jo_force_inline float          __jo_float_from_bits(const unsigned int i)
{
    union
    {
        float                           f;
        unsigned int                    i;
    }                                   u;

    u.i = i;
    return (u.f);
}

/** @brief Convert float to jo engine fixed at run time (Internal usage, see jo_float2fixed())
 *  @param x Float
 *  @return Fixed value, rounded toward 0 (like a cast in C), JO_FIXED_MAX / JO_FIXED_MIN out of the range of a jo_fixed
 */
jo_fixed                                __jo_float_to_fixed(const float x);

/** @brief Convert jo engine fixed to float at run time (Internal usage, see jo_fixed2float())
 *  @param x Fixed
 *  @return Float value, rounded to the nearest (like the conversion of the compiler)
 */
float                                   __jo_fixed_to_float(const jo_fixed x);

/** @brief Convert float to jo engine fixed (avoid usage of GCC Soft Float)
 *  @param x Float to convert (from -32768 to 32767.99998: saturated outside)
 *  @return Fixed value (rounded toward 0)
 *  @remarks A constant is converted by the compiler; at run time, integers on the bits of the float (no float routine)
 */
static __jo_force_inline jo_fixed       jo_float2fixed(const float x)
{
    if (__builtin_constant_p(x))
        return ((jo_fixed)(x * (float)JO_FIXED_1));
    return (__jo_float_to_fixed(x));
}

/** @brief Convert jo engine fixed to float
 *  @param x Fixed to convert
 *  @return Float value
 *  @remarks A constant is converted by the compiler; at run time, integers (no float routine)
 */
static __jo_force_inline float          jo_fixed2float(const jo_fixed x)
{
    if (__builtin_constant_p(x))
        return ((float)x * JO_FIXED_1_DIV);
    return (__jo_fixed_to_float(x));
}

/** @brief A float times 2^shift, in integers on its bits (Internal usage)
 *  @param x Float
 *  @param shift Power of 2 added to its exponent
 *  @return x * 2^shift (0 when it becomes too small, the largest float when too big)
 */
float                                   __jo_float_scale2(const float x, const int shift);

/** @brief The sign of a float, in integers on its bits (Internal usage)
 *  @param x Float
 *  @return -1, 0 or 1
 */
static __jo_force_inline int            __jo_float_sign(const float x)
{
    unsigned int                        bits;

    bits = __jo_float_bits(x);
    if ((bits & 0x7FFFFFFFu) == 0)
        return (0);
    return ((bits & 0x80000000u) ? -1 : 1);
}

/** @brief Convert floats to fixed numbers with the same power of 2 for all, in integers (Internal usage)
 *  @param in Floats
 *  @param out Fixed numbers: in[k] * 2^shift
 *  @param count Number of values
 *  @param top The largest value is brought between 2^top and 2^(top + 1) (from -16 to 14)
 *  @return shift (0 if all the values are 0): the ratios and the directions are kept, the precision too
 */
int                                     __jo_floats_to_fixed_scaled(const float * const in, jo_fixed * const out, const int count,
                                                                    const int top);

/** @brief The angle of a vector of 2 floats (Internal usage, see jo_atan2f_rad())
 *  @param y First value
 *  @param x Second value
 *  @return Angle (-32768 to 32767, 65536 per turn), 0 if x and y are 0
 */
jo_angle                                __jo_atan2_floats(const float y, const float x);

/** @brief Convert jo_angle to fixed radian (Internal usage)
 *  @param angle jo_angle (65536 per turn)
 *  @return Radian (Q16.16): -pi to pi
 */
static __jo_force_inline jo_fixed       __jo_angle_to_fixed_rad(const jo_angle angle)
{
    // (angle x 2 pi / 65536 in Q16.16: angle x 2 pi)
    return ((jo_fixed)(((long long)angle * JO_FIXED_PI_2) >> 16));
}

/** @brief Wrap rad in [−pi pi]
 *  @param rad Fixed radian
 *  @return rad wrapped in [−pi pi]
 */
static __jo_force_inline jo_fixed       jo_fixed_wrap_to_pi(jo_fixed rad)
{
    // (far from the range: the turns removed at once, rad x 2^32 / (2 pi) by the high word of a product (dmuls.l), at
    // most one turn off. The loops alone made up to 5000 turns)
    if (rad > 2 * JO_FIXED_PI_2 || rad < -2 * JO_FIXED_PI_2)
        rad -= (int)(((long long)rad * 10430) >> 32) * JO_FIXED_PI_2;
    while (rad > JO_FIXED_PI) rad -= JO_FIXED_PI_2;
    while (rad <= -JO_FIXED_PI) rad += JO_FIXED_PI_2;
    return (rad);
}

/** @brief Wrap deg in [-180 180]
 *  @param deg Fixed degree
 *  @return deg wrapped in [-180 180]
 */
static __jo_force_inline jo_fixed       jo_fixed_wrap_to_180(jo_fixed deg)
{
    // (far from the range: the turns removed at once, deg x 2^32 / 360 by the high word of a product (dmuls.l), at most
    // one turn off. The loops alone made up to 90 turns)
    if (deg > 2 * JO_FIXED_360 || deg < -2 * JO_FIXED_360)
        deg -= (int)(((long long)deg * 182) >> 32) * JO_FIXED_360;
    while (deg > JO_FIXED_180) deg -= JO_FIXED_360;
    while (deg <= -JO_FIXED_180) deg += JO_FIXED_360;
    return (deg);
}

/** @brief x raised to the power of the integer part of y
 *  @param x First operand
 *  @param y Second operand
 *  @return x^y
 */
jo_fixed                                jo_fixed_pow(jo_fixed x, jo_fixed y);

/** @brief Multiply to fixed number
 *  @param x First operand
 *  @param y Second operand
 *  @return x * y
 *  @remarks Compiled as a single SH-2 instruction (dmuls.l) + 3 register moves
 */
static __jo_force_inline jo_fixed       jo_fixed_mult(const jo_fixed x, const jo_fixed y)
{
    return ((jo_fixed)(((long long)x * y) >> 16));
}

/** @brief Multiply to fixed number and keep the integer part: jo_fixed2int(jo_fixed_mult(x, y)), without overflow
 *  @param x First operand
 *  @param y Second operand
 *  @return Integer part of x * y (rounded down)
 *  @remarks The high word of the 64 bits product (dmuls.l + sts mach): faster than jo_fixed_mult() then a shift
 */
static __jo_force_inline int            jo_fixed_mult_to_int(const jo_fixed x, const jo_fixed y)
{
    int                                 high;

#ifdef JO_PC
    high = __jo_pc_mulh(x, y);
#else
    __asm__ ("dmuls.l %1, %2\n\t"
             "sts mach, %0"
             : "=r" (high)
             : "r" (x), "r" (y)
             : "mach", "macl");
#endif
    return (high);
}

/** @brief Dot product two fixed 3D points
 *  @param ptA Point A (first operand)
 *  @param ptB	Point B (second operand)
 *  @return ptA · ptB
 *  @remarks The sum is computed on 64 bits by the SH-2 multiply and accumulate unit (mac.l), so only the result must fit in a jo_fixed
 *  @remarks It's about twice faster than 3 calls of jo_fixed_mult()
 */
static __jo_force_inline jo_fixed       jo_fixed_dot(const jo_fixed ptA[3], const jo_fixed ptB[3])
{
#ifdef JO_PC
    return ((jo_fixed)(__jo_pc_mac(ptA, ptB, 3, 1) >> 16));
#else
    const jo_fixed                      *a;
    const jo_fixed                      *b;
    jo_fixed                            high;
    jo_fixed                            low;

    a = ptA;
    b = ptB;
    __asm__ ("clrmac\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "sts mach, %0\n\t"
             "sts macl, %1\n\t"
             "xtrct %0, %1"
             : "=&r" (high), "=&r" (low), "+r" (a), "+r" (b)
             : "m" (*(const jo_fixed (*)[3])ptA), "m" (*(const jo_fixed (*)[3])ptB)
             : "mach", "macl");
    return (low);
#endif
}

/** @brief Divide fixed-point numbers (expresses dividend / divisor)
 *  @param dividend (first operand)
 *  @param divisor  (second operand)
 *  @return dividend / divisor
 *  @remarks Uses the SH-2 division unit (64 bits / 32 bits in 39 cycles). The CPU waits automatically for the result.
 *  @remarks A divisor known by the compiler that is a whole number (jo_int2fixed(3), JO_FIXED_1 * 224) or a power of 2
 *           below 1 (JO_FIXED_1 / 2) costs a multiplication or a shift, not a division: same result
 *  @warning The result is undefined if divisor is 0 or if the quotient doesn't fit in a jo_fixed
 */
static __jo_force_inline jo_fixed       jo_fixed_div(const jo_fixed dividend, const jo_fixed divisor)
{
    if (__builtin_constant_p(divisor) && divisor != 0)
    {
        if ((divisor & (JO_FIXED_1 - 1)) == 0)
        {
            // (the division of the absolute values: the compiler shifts an unsigned number without a loop)
            const unsigned int  quotient = (dividend < 0 ? 0u - (unsigned int)dividend : (unsigned int)dividend) /
                                           (unsigned int)(divisor < 0 ? -(divisor / JO_FIXED_1) : divisor / JO_FIXED_1);

            return ((dividend < 0) != (divisor < 0) ? -(jo_fixed)quotient : (jo_fixed)quotient);
        }
        if (divisor > 0 && divisor < JO_FIXED_1 && (divisor & (divisor - 1)) == 0)
            return (dividend * (JO_FIXED_1 / divisor));
    }
    JO_SH2_DVSR = divisor;
    // 64 bits dividend: (dividend << 16)
    JO_SH2_DVDNTH = dividend >> 16;
    // Writing the low part starts the division
    JO_SH2_DVDNTL = dividend << 16;
    return ((jo_fixed)JO_SH2_QUOTIENT);
}

/** @brief Divide 2 integers (dividend / divisor, rounded toward 0 as in C)
 *  @param dividend (first operand)
 *  @param divisor  (second operand)
 *  @return dividend / divisor
 *  @remarks Uses the SH-2 division unit (32 bits / 32 bits in 39 cycles): faster than the division of the compiler
 *           (___sdivsi3, a routine of the library: about 3 times slower)
 *  @warning The result is undefined if divisor is 0
 */
static __jo_force_inline int            jo_int_div(const int dividend, const int divisor)
{
    JO_SH2_DVSR = divisor;
    // (writing the dividend starts the division. The quotient read in DVDNTL, as jo_fixed_div(): the register saved and
    // restored by the VBLANK interrupt)
    JO_SH2_START_DIV32(dividend);
    return (JO_SH2_QUOTIENT);
}

/** @brief Divide 2 unsigned integers (dividend / divisor, rounded down)
 *  @param dividend (first operand, any 32 bits value: the division unit divides a 64 bits value of high word 0)
 *  @param divisor  (second operand, below 2^31)
 *  @return dividend / divisor
 *  @remarks Uses the SH-2 division unit (64 bits / 32 bits in 39 cycles), like jo_fixed_div(): jo_int_div() takes a
 *           dividend of 2^31 or more as negative
 *  @warning The result is undefined if divisor is 0 or if the quotient is 2^31 or more
 */
static __jo_force_inline unsigned int   jo_uint_div(const unsigned int dividend, const unsigned int divisor)
{
    JO_SH2_DVSR = (int)divisor;
    JO_SH2_DVDNTH = 0;
    // Writing the low part starts the division
    JO_SH2_DVDNTL = (int)dividend;
    return ((unsigned int)JO_SH2_QUOTIENT);
}

/** @brief Arithmetic right shift by 8 bits (x >> 8, rounded toward minus infinity) of any value
 *  @param x Value
 *  @return x >> 8
 *  @remarks The SH-2 shifts arithmetically by one bit only: GCC calls a routine of its library (___ashiftrt_r4_8). Here
 *  the logical shift (shlr8) of x or of its complement
 */
static __jo_force_inline int            jo_shift_right8(const int x)
{
    return (x < 0 ? (int)~(~(unsigned int)x >> 8) : (int)((unsigned int)x >> 8));
}

/** @brief Arithmetic right shift by 8 bits (x >> 8) of a value in [-2^23, 2^23) (a 16 bits value x 0 to 256 for example)
 *  @param x Value
 *  @return x >> 8
 *  @remarks Without a branch: the logical shift of x + 2^23 (positive), minus 2^15
 *  @warning The result is wrong out of the range
 */
static __jo_force_inline int            jo_shift_right8_small(const int x)
{
    return ((int)(((unsigned int)x + (1u << 23)) >> 8) - (1 << 15));
}

/** @brief Start a fixed-point division in the background (see jo_fixed_div_result())
 *  @param dividend (first operand)
 *  @param divisor  (second operand)
 *  @remarks The SH-2 division unit computes the quotient in 39 cycles while the CPU executes other instructions
 *  @warning Don't start another division before reading the result
 */
static __jo_force_inline void           jo_fixed_div_start(const jo_fixed dividend, const jo_fixed divisor)
{
    JO_SH2_DVSR = divisor;
    JO_SH2_DVDNTH = dividend >> 16;
    JO_SH2_DVDNTL = dividend << 16;
}

/** @brief Get the result of the division started by jo_fixed_div_start()
 *  @return dividend / divisor
 *  @remarks The CPU waits automatically if the division is not finished
 */
static __jo_force_inline jo_fixed       jo_fixed_div_result(void)
{
    return ((jo_fixed)JO_SH2_QUOTIENT);
}

/** @brief Convert fixed degree to fixed radian
 *  @param deg Fixed angle in degree
 *  @return Fixed angle in radian, from -PI to PI (the angle is wrapped first: 270 degrees gives -PI / 2)
 */
static __jo_force_inline jo_fixed       jo_fixed_deg2rad(const jo_fixed deg)
{
    return (jo_fixed_mult(jo_fixed_wrap_to_180(deg), JO_FIXED_PI_DIV_180));
}

/** @brief Convert fixed radian to fixed degree
 *  @param rad Fixed angle in radian
 *  @return Fixed angle in degree, from -180 to 180 (the angle is wrapped first: 2 PI gives 0)
 */
static __jo_force_inline jo_fixed       jo_fixed_rad2deg(const jo_fixed rad)
{
    return (jo_fixed_mult(jo_fixed_wrap_to_pi(rad), JO_FIXED_180_DIV_PI));
}

/** @brief Returns the smallest (fixed) integer value greater than or equal to x
 *  @param x Fixed value
 *  @return Smallest (fixed) integer value greater than or equal to x
 */
static __jo_force_inline jo_fixed       jo_fixed_ceil(const jo_fixed x)
{
    return (x & 0xFFFF0000UL) + (x & 0x0000FFFFUL ? JO_FIXED_1 : 0);
}

/** @brief Returns the largest (fixed) integer value less than or equal to x
 *  @param x Fixed value
 *  @return largest (fixed) integer value less than or equal to x
 */
static __jo_force_inline jo_fixed       jo_fixed_floor(const jo_fixed x)
{
    return (x & 0xFFFF0000ul);
}

/*
██████╗  █████╗ ███╗   ██╗██████╗  ██████╗ ███╗   ███╗
██╔══██╗██╔══██╗████╗  ██║██╔══██╗██╔═══██╗████╗ ████║
██████╔╝███████║██╔██╗ ██║██║  ██║██║   ██║██╔████╔██║
██╔══██╗██╔══██║██║╚██╗██║██║  ██║██║   ██║██║╚██╔╝██║
██║  ██║██║  ██║██║ ╚████║██████╔╝╚██████╔╝██║ ╚═╝ ██║
╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═══╝╚═════╝  ╚═════╝ ╚═╝     ╚═╝
*/

/** @brief Get or set current random seed
 *  @remarks Set by jo_core_init() from the date. 0 and 2147483647 (2^31 - 1) are replaced by 1 at the next jo_random()
 *  (they would give the same number forever)
 */
extern int                      jo_random_seed;

/** @brief Get a random number
 *  @param max maximum value
 *  @return 1 to max
 *  @remarks Park-Miller generator (16807 * seed mod 2^31 - 1) computed without division (same sequence as before)
 */
int                             jo_random(int max);

/** @brief Get a random number in a range (jo_random() moved: a spread around 0, an index from 0)
 *  @param min The smallest value (negative too)
 *  @param max The largest value
 *  @return min to max
 *  @remarks jo_random_range(0, count - 1): an index of a table; jo_random_range(-spread, spread): around 0
 */
static  __jo_force_inline int   jo_random_range(const int min, const int max)
{
    return (min - 1 + jo_random(max - min + 1));
}

/** @brief Get a random number with a specific multiple
 *  @param max maximum value
 *  @param multiple multiple
 *  @return A multiple between 1 to max
 */
static  __jo_force_inline int	jo_random_using_multiple(int max, int multiple)
{
    // (the multiples from 1 x multiple to max: (jo_random(max) / multiple) * multiple gave 0 for the values under multiple)
    return (max < multiple ? multiple : jo_random(max / multiple) * multiple);
}

/** @brief Get a random number of a sequence of its own (the effects of a game: the same at each run, whatever the other
 *  calls of jo_random())
 *  @param seed The seed of the sequence (any value at the start; updated)
 *  @return 0 to 65535
 *  @remarks Linear congruential generator: seed = seed * 1103515245 + 12345, the high 16 bits (the low bits repeat soon).
 *  A number in a range: jo_random_seeded_range()
 */
static  __jo_force_inline int   jo_random_seeded(unsigned int * const seed)
{
    *seed = *seed * 1103515245u + 12345u;
    return ((int)(*seed >> 16));
}

/** @brief Get a random number of a sequence of its own (see jo_random_seeded()) in a range
 *  @param seed The seed of the sequence (any value at the start; updated)
 *  @param min The smallest value (negative too: a spread around 0)
 *  @param max The largest value (max - min under 65536)
 *  @return min to max
 *  @remarks A multiplication instead of a modulo (a division of libgcc): the 16 bits of jo_random_seeded() scaled
 */
static  __jo_force_inline int   jo_random_seeded_range(unsigned int * const seed, const int min, const int max)
{
    return (min + (int)(((unsigned int)jo_random_seeded(seed) * (unsigned int)(max - min + 1)) >> 16));
}

/*
███████╗ ██████╗ ██████╗ ████████╗
██╔════╝██╔═══██╗██╔══██╗╚══██╔══╝
███████╗██║   ██║██████╔╝   ██║
╚════██║██║▄▄ ██║██╔══██╗   ██║
███████║╚██████╔╝██║  ██║   ██║
╚══════╝ ╚══▀▀═╝ ╚═╝  ╚═╝   ╚═╝
*/

/** @brief Index of the highest bit set in a value (31 - number of leading zeros)
 *  @param x Value
 *  @return 0 to 31 (0 if x is 0 or 1)
 *  @remarks Binary search in 5 steps: the SH-2 has no instruction for it
 */
static  __jo_force_inline unsigned int  jo_highest_bit(unsigned int x)
{
    unsigned int                        bit;

    bit = 0;
    if (x & 0xffff0000)
    {
        bit = 16;
        x >>= 16;
    }
    if (x & 0xff00)
    {
        bit += 8;
        x >>= 8;
    }
    if (x & 0xf0)
    {
        bit += 4;
        x >>= 4;
    }
    if (x & 0xc)
    {
        bit += 2;
        x >>= 2;
    }
    if (x & 0x2)
        ++bit;
    return (bit);
}

/** @brief Fast Square root using fixed number
 *  @param value Value
 *  @return Sqrt(value), rounded down to 1/65536 (JO_FIXED_OVERFLOW if value is negative)
 *  @remarks A table and one step of Newton's method with the division unit (see jo_sqrt())
 */
jo_fixed                        jo_fixed_sqrt(jo_fixed value);

/** @brief Base 2 logarithm using fixed number: decibels (20 log10(x) = 6.0206 log2(x)), octaves, a time constant
 *  @param value Value (greater than 0)
 *  @return Log2(value), 1/65536 precision (-16 for the smallest value, 0 for JO_FIXED_1), JO_FIXED_MIN if value <= 0
 *  @remarks No table and no division: 16 squares of 64 bits, for the values computed once (not in a loop of each frame)
 */
jo_fixed                        jo_fixed_log2(const jo_fixed value);

/** @brief Fast square root
 *  @param value Value
 *  @return Integer part of Sqrt(value)
 *  @remarks A table and one step of Newton's method with the division unit (about 70 cycles)
 */
unsigned int                    jo_sqrt(unsigned int value);

/** @brief Distance on a plane without a square root: the longest axis plus 3/8 of the other one (an octagon, within 6 %)
 *  @param dx Difference on an axis, positive (JO_ABS())
 *  @param dz Difference on the other axis, positive
 *  @return Distance (the unit of dx and dz)
 */
static  __jo_force_inline int   jo_distance_2d_approx(const int dx, const int dz)
{
    return (dx > dz ? dx + ((dz * 3) >> 3) : dz + ((dx * 3) >> 3));
}

/** @brief Fast Square root using floating number
 *  @param value Value
 *  @return Sqrt(value)
 *  @warning Not precise
 */
static  __jo_force_inline float jo_sqrtf(float value)
{
    // A union avoids the strict aliasing issue of *(unsigned int *)&value (undefined behavior with -O2)
    union
    {
        float           f;
        unsigned int    i;
    }                   bits;

    bits.f = value;
    bits.i += 127 << 23;
    bits.i >>= 1;
    return (bits.f);
}

/*
██╗███╗   ██╗██╗   ██╗███████╗██████╗ ███████╗███████╗    ███████╗ ██████╗ ██████╗ ████████╗
██║████╗  ██║██║   ██║██╔════╝██╔══██╗██╔════╝██╔════╝    ██╔════╝██╔═══██╗██╔══██╗╚══██╔══╝
██║██╔██╗ ██║██║   ██║█████╗  ██████╔╝███████╗█████╗      ███████╗██║   ██║██████╔╝   ██║
██║██║╚██╗██║╚██╗ ██╔╝██╔══╝  ██╔══██╗╚════██║██╔══╝      ╚════██║██║▄▄ ██║██╔══██╗   ██║
██║██║ ╚████║ ╚████╔╝ ███████╗██║  ██║███████║███████╗    ███████║╚██████╔╝██║  ██║   ██║
╚═╝╚═╝  ╚═══╝  ╚═══╝  ╚══════╝╚═╝  ╚═╝╚══════╝╚══════╝    ╚══════╝ ╚══▀▀═╝ ╚═╝  ╚═╝   ╚═╝
AKA RECIPROCAL SQUARE ROOT
*/

/** @brief Fast Reciprocal Square root using fixed number
 *  @param value Value
 *  @return RSqrt(value), rounded to the nearest from the root of jo_fixed_sqrt() (0 or negative: JO_FIXED_MAX)
 *  @remarks jo_fixed_sqrt() and a division of the hardware unit
 */
jo_fixed        jo_fixed_rsqrt(jo_fixed value);

/** @brief Fast Reciprocal Square root using floating number
 *  @param value Value
 *  @return RSqrt(value)
 */
float           jo_rsqrt(float value);

/*
███████╗ ██████╗ ██╗         ██╗███╗   ██╗████████╗███████╗██████╗  ██████╗ ██████╗
██╔════╝██╔════╝ ██║         ██║████╗  ██║╚══██╔══╝██╔════╝██╔══██╗██╔═══██╗██╔══██╗
███████╗██║  ███╗██║         ██║██╔██╗ ██║   ██║   █████╗  ██████╔╝██║   ██║██████╔╝
╚════██║██║   ██║██║         ██║██║╚██╗██║   ██║   ██╔══╝  ██╔══██╗██║   ██║██╔═══╝
███████║╚██████╔╝███████╗    ██║██║ ╚████║   ██║   ███████╗██║  ██║╚██████╔╝██║
╚══════╝ ╚═════╝ ╚══════╝    ╚═╝╚═╝  ╚═══╝   ╚═╝   ╚══════╝╚═╝  ╚═╝ ╚═════╝ ╚═╝

*/

/** @brief See https://github.com/johannes-fetz/joengine/issues/42 */
# define __JO_DEG_TO_ANGLE_MAGIC    (182)

/** @brief Convert a degree to jo_angle using floating number
 *  @param deg Degree
 *  @return jo_angle
 */
static  __jo_force_inline jo_angle     jo_DEGtoANG(const float deg)
{
    // (in fixed numbers, from -32768 to 32767 degrees: deg x 65536 / 360, as jo_fixed_deg2ANGLE())
    return ((jo_angle)(((long long)jo_float2fixed(deg) * 11930465LL) >> 32));
}

/** @brief Convert a degree to jo_angle using integer
 *  @param deg Degree
 *  @return jo_angle
 */
static  __jo_force_inline jo_angle     jo_DEGtoANG_int(const int deg)
{
    unsigned int                        n;
    int                                 a;

    // deg * 65536 / 360 = deg * 8192 / 45: multiplication by 2^32 / 45 (rounded up) instead of a division.
    // Same result as the division for |deg| < 37000. Bigger: a full turn removed first (n * 8192 overflowed from 262144
    // degrees, jo_sin(1000000) was wrong; unsigned: -deg overflowed for the smallest int)
    n = deg < 0 ? 0u - (unsigned int)deg : (unsigned int)deg;
    if (n >= 37000u)
        n %= 360u;
    a = (int)(((long long)(n * 8192) * 95443718LL) >> 32);
    return ((jo_angle)(deg < 0 ? -a : a));
}


/** @brief Convert fixed radian to jo_angle
 *  @param rad Jo Engine fixed radian
 *  @return jo_angle
 */
static  __jo_force_inline jo_angle     jo_fixed_rad2ANGLE(const jo_fixed rad)
{
    // rad * 65536 / (2 pi) without floating point: 65536 / (2 pi) = 683565276 / 2^32 (Q16.16 input)
    return ((jo_angle)(((long long)rad * 683565276LL) >> 32));
}


/** @brief Sinus table: sin(x) for x in [0, pi/2] (1024 steps, Q16.16) (Internal usage, see math.c) */
extern const jo_fixed               __jo_sin_table[1025];

/** @brief Sinus of a table index (Internal usage)
 *  @param index 0 to 4095 (4096 steps per turn)
 *  @return Q16.16 fixed number
 */
static  __jo_force_inline jo_fixed     __jo_sin_index(const unsigned int index)
{
    if (index < 1024)
        return (__jo_sin_table[index]);
    if (index < 2048)
        return (__jo_sin_table[2048 - index]);
    if (index < 3072)
        return (-__jo_sin_table[index - 2048]);
    return (-__jo_sin_table[4096 - index]);
}

/** @brief Steps of a quarter of a turn in __jo_sin_table (4096 steps per turn) */
# define JO_SIN_QUARTER_STEPS           (1024)

/** @brief Table index of an angle (Internal usage)
 *  @param angle jo_angle
 *  @return 0 to 4095 (4096 steps per turn, rounded to the nearest)
 */
static  __jo_force_inline unsigned int __jo_angle_to_sin_index(const jo_angle angle)
{
    return (((((unsigned short)angle) + 8) >> 4) & 0xfff);
}

#ifdef JO_PC
/** @brief Between two steps of the table: a view that turns slowly goes evenly (a step is seen on a big picture)
 *  @param angle Angle, from 0 (unsigned: it wraps)
 */
static  __jo_force_inline jo_fixed     __jo_sin_between(const unsigned int angle)
{
    const jo_fixed                      from = __jo_sin_index((angle >> 4) & 0xfff);
    const jo_fixed                      to = __jo_sin_index(((angle >> 4) + 1) & 0xfff);

    return (from + (((to - from) * (int)(angle & 15) + 8) >> 4));
}
#endif

#if !defined(JO_PC) && defined(JO_COMPILE_WITH_PRECISE_SINUS_SUPPORT)
/** @brief Sinus and cosinus of an angle, between 2 steps of the table (Internal usage, JO_COMPILE_WITH_PRECISE_SINUS_MODULE = 1)
 *  @param angle Angle, 0 to 65535
 *  @param sin_value Sinus (Q16.16 fixed number)
 *  @param cos_value Cosinus (Q16.16 fixed number)
 */
void    __jo_sincos_between(const unsigned int angle, jo_fixed * const sin_value, jo_fixed * const cos_value);
#endif

/** @brief Sinus of an angle (table lookup, fast)
 *  @param angle jo_angle (0x10000 = 360 degrees, it wraps: for instance (jo_angle)(degrees * 182) for an angle that grows)
 *  @return Q16.16 fixed number
 *  @remarks Inlined: a table lookup costs less than a function call
 *  @remarks The table has 4096 steps per turn: the angle is rounded to the nearest step (50/65536 near at most). With
 *           JO_COMPILE_WITH_PRECISE_SINUS_MODULE = 1 in the makefile, jo_sin_angle(), jo_cos_angle() and jo_sincos_angle()
 *           go between 2 steps (1/65536 near, slower, same values as the PC version): a slow rotation is more even
 */
static  __jo_force_inline jo_fixed     jo_sin_angle(const jo_angle angle)
{
#ifdef JO_PC
    return (__jo_sin_between((unsigned short)angle));
#elif defined(JO_COMPILE_WITH_PRECISE_SINUS_SUPPORT)
    jo_fixed                            sin_value;
    jo_fixed                            cos_value;

    __jo_sincos_between((unsigned short)angle, &sin_value, &cos_value);
    return (sin_value);
#else
    return (__jo_sin_index(__jo_angle_to_sin_index(angle)));
#endif
}

/** @brief Cosinus of an angle (table lookup, fast)
 *  @param angle jo_angle (0x10000 = 360 degrees, it wraps)
 *  @return Q16.16 fixed number
 */
static  __jo_force_inline jo_fixed     jo_cos_angle(const jo_angle angle)
{
#ifdef JO_PC
    return (__jo_sin_between((unsigned short)angle + 0x4000u));
#elif defined(JO_COMPILE_WITH_PRECISE_SINUS_SUPPORT)
    jo_fixed                            sin_value;
    jo_fixed                            cos_value;

    __jo_sincos_between((unsigned short)angle, &sin_value, &cos_value);
    return (cos_value);
#else
    return (__jo_sin_index((__jo_angle_to_sin_index(angle) + 1024) & 0xfff));
#endif
}

/** @brief Sinus and cosinus of the same angle (table lookup, fast)
 *  @param angle jo_angle (0x10000 = 360 degrees, it wraps)
 *  @param sin_value Sinus (Q16.16 fixed number)
 *  @param cos_value Cosinus (Q16.16 fixed number)
 *  @remarks Same values as jo_sin_angle() and jo_cos_angle(), the angle is converted once
 */
static  __jo_force_inline void         jo_sincos_angle(const jo_angle angle, jo_fixed * const sin_value, jo_fixed * const cos_value)
{
#ifdef JO_PC
    *sin_value = jo_sin_angle(angle);
    *cos_value = jo_cos_angle(angle);
#elif defined(JO_COMPILE_WITH_PRECISE_SINUS_SUPPORT)
    __jo_sincos_between((unsigned short)angle, sin_value, cos_value);
#else
    const unsigned int                  index = __jo_angle_to_sin_index(angle);
    const unsigned int                  step = index & (JO_SIN_QUARTER_STEPS - 1);
    jo_fixed                            first;
    jo_fixed                            second;

    // (the 2 values of the quarter of the table read once, then placed by the quarter of the angle: 0: sin = first,
    // cos = second; 1: second, -first; 2: -first, -second; 3: -second, first)
    first = __jo_sin_table[step];
    second = __jo_sin_table[JO_SIN_QUARTER_STEPS - step];
    if (index & JO_SIN_QUARTER_STEPS)
    {
        *sin_value = second;
        *cos_value = -first;
    }
    else
    {
        *sin_value = first;
        *cos_value = second;
    }
    if (index & (JO_SIN_QUARTER_STEPS << 1))
    {
        *sin_value = -*sin_value;
        *cos_value = -*cos_value;
    }
#endif
}

/** @brief Convert fixed degree to jo_angle
 *  @param deg Jo Engine fixed degree
 *  @return jo_angle
 */
static  __jo_force_inline jo_angle     jo_fixed_deg2ANGLE(const jo_fixed deg)
{
    // deg * 65536 / 360 without floating point: 1 / 360 = 11930465 / 2^32 (Q16.16 input)
    return ((jo_angle)(((long long)deg * 11930465LL) >> 32));
}

/*
███████╗██╗███╗   ██╗██╗   ██╗███████╗
██╔════╝██║████╗  ██║██║   ██║██╔════╝
███████╗██║██╔██╗ ██║██║   ██║███████╗
╚════██║██║██║╚██╗██║██║   ██║╚════██║
███████║██║██║ ╚████║╚██████╔╝███████║
╚══════╝╚═╝╚═╝  ╚═══╝ ╚═════╝ ╚══════╝
*/

/** @brief Fast sinus computation using fixed number
 *  @param rad Fixed angle in radian
 *  @return Sin(rad)
 *  @remarks Table lookup (jo_sin_angle())
 */
static  __jo_force_inline jo_fixed	jo_fixed_sin(const jo_fixed rad)
{
    return (jo_sin_angle(jo_fixed_rad2ANGLE(rad)));
}

/** @brief Fast sinus computation
 *  @param deg Angle in degree (any value: negative or over 360, no modulo needed)
 *  @return Fixed Sin(deg)
 */
static  __jo_force_inline jo_fixed	jo_sin(const int deg)
{
    // Table lookup, without floating point
    return (jo_sin_angle(jo_DEGtoANG_int(deg)));
}

/** @brief Sinus computation
 *  @param deg Angle in degree
 *  @return Sin(deg) using floating number (slow)
 *  @warning slower than jo_sin() because it use floating point
 */
static  __jo_force_inline float	jo_sinf(const int deg)
{
    return (jo_fixed2float(jo_sin(deg)));
}

/** @brief Sinus computation
 *  @param rad Angle in radian
 *  @return Fixed Sin(rad)
 *  @warning slower than jo_sin() because it use floating point
 */
static  __jo_force_inline jo_fixed	jo_sin_rad(const float rad)
{
    return (jo_fixed_sin(jo_float2fixed(rad)));
}

/** @brief Sinus computation
 *  @param rad Angle in radian
 *  @return Sin(rad) using floating number (slow)
 *  @warning slower than jo_sin_rad() because it use floating point
 */
static  __jo_force_inline float	jo_sin_radf(const float rad)
{
    return (jo_fixed2float(jo_fixed_sin(jo_float2fixed(rad))));
}

/** @brief Fast sinus multiplication
 *  @param deg Angle in degree (any value: negative or over 360, no modulo needed)
 *  @param value Value
 *  @return value * Sin(deg)
 *  @remarks 64 bits product: value * Sin(deg) overflowed from |value| > 32767
 */
static  __jo_force_inline int	jo_sin_mult(const int value, const int deg)
{
    return (jo_fixed_mult(value, jo_sin(deg)));
}

/** @brief Fast sinus multiplication
 *  @param deg Angle in degree
 *  @param value Value
 *  @return value * Sin(deg) using floating number (slow)
 */
static  __jo_force_inline float	jo_sinf_mult(const float value, const int deg)
{
    return (jo_fixed2float(jo_fixed_mult(jo_float2fixed(value), jo_sin(deg))));
}

/*
 ██████╗ ██████╗ ███████╗██╗███╗   ██╗██╗   ██╗███████╗
██╔════╝██╔═══██╗██╔════╝██║████╗  ██║██║   ██║██╔════╝
██║     ██║   ██║███████╗██║██╔██╗ ██║██║   ██║███████╗
██║     ██║   ██║╚════██║██║██║╚██╗██║██║   ██║╚════██║
╚██████╗╚██████╔╝███████║██║██║ ╚████║╚██████╔╝███████║
 ╚═════╝ ╚═════╝ ╚══════╝╚═╝╚═╝  ╚═══╝ ╚═════╝ ╚══════╝

*/

/** @brief Fast cosinus computation using fixed number
 *  @param rad Fixed angle in radian
 *  @return Cos(rad)
 *  @remarks Table lookup (jo_cos_angle())
 */
static  __jo_force_inline jo_fixed	jo_fixed_cos(const jo_fixed rad)
{
    return (jo_cos_angle(jo_fixed_rad2ANGLE(rad)));
}

/** @brief Fast cosinus computation
 *  @param deg Angle in degree (any value: negative or over 360, no modulo needed)
 *  @return Fixed Cos(deg)
 */
static  __jo_force_inline jo_fixed	jo_cos(const int deg)
{
    // Table lookup, without floating point
    return (jo_cos_angle(jo_DEGtoANG_int(deg)));
}

/** @brief Sinus and cosinus of the same angle in degree (table lookup, fast)
 *  @param deg Angle in degree
 *  @param sin_value Fixed Sin(deg)
 *  @param cos_value Fixed Cos(deg)
 *  @remarks Same values as jo_sin() and jo_cos(), the angle is converted once
 */
static  __jo_force_inline void	jo_sincos(const int deg, jo_fixed * const sin_value, jo_fixed * const cos_value)
{
    jo_sincos_angle(jo_DEGtoANG_int(deg), sin_value, cos_value);
}

/** @brief Cosinus computation
 *  @param deg Angle in degree
 *  @return Cos(deg) using floating number (slow)
 *  @warning slower than jo_cos() because it use floating point
 */
static  __jo_force_inline float	jo_cosf(const int deg)
{
    return (jo_fixed2float(jo_cos(deg)));
}

/** @brief Cosinus computation
 *  @param rad Angle in radian
 *  @return Fixed Cos(rad)
 *  @warning slower than jo_cos() because it use floating point
 */
static  __jo_force_inline jo_fixed	jo_cos_rad(const float rad)
{
    return (jo_fixed_cos(jo_float2fixed(rad)));
}

/** @brief Cosinus computation
 *  @param rad Angle in radian
 *  @return Cos(rad) using floating number (slow)
 *  @warning slower than jo_cos_rad() because it use floating point
 */
static  __jo_force_inline float	jo_cos_radf(const float rad)
{
    return (jo_fixed2float(jo_fixed_cos(jo_float2fixed(rad))));
}

/** @brief Fast cosinus multiplication
 *  @param deg Angle in degree (any value: negative or over 360, no modulo needed)
 *  @param value Value
 *  @return value * Cos(deg)
 *  @remarks 64 bits product: value * Cos(deg) overflowed from |value| > 32767
 */
static  __jo_force_inline int	jo_cos_mult(const int value, const int deg)
{
    return (jo_fixed_mult(value, jo_cos(deg)));
}

/** @brief Fast cosinus multiplication
 *  @param deg Angle in degree
 *  @param value Value
 *  @return value * Cos(deg) using floating number (slow)
 */
static  __jo_force_inline float	jo_cosf_mult(const float value, const int deg)
{
    return (jo_fixed2float(jo_fixed_mult(jo_float2fixed(value), jo_cos(deg))));
}

/*
████████╗ █████╗ ███╗   ██╗ ██████╗ ███████╗███╗   ██╗████████╗
╚══██╔══╝██╔══██╗████╗  ██║██╔════╝ ██╔════╝████╗  ██║╚══██╔══╝
   ██║   ███████║██╔██╗ ██║██║  ███╗█████╗  ██╔██╗ ██║   ██║
   ██║   ██╔══██║██║╚██╗██║██║   ██║██╔══╝  ██║╚██╗██║   ██║
   ██║   ██║  ██║██║ ╚████║╚██████╔╝███████╗██║ ╚████║   ██║
   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝ ╚═════╝ ╚══════╝╚═╝  ╚═══╝   ╚═╝

*/

/** @brief Fast tangent computation
 *  @param deg Angle in degree
 *  @return Fixed Tan(deg)
 */
static __jo_force_inline jo_fixed    jo_tan(const int deg)
{
    jo_fixed                         sin_value;
    jo_fixed                         cos_value;

    jo_sincos(deg, &sin_value, &cos_value);
    return jo_fixed_div(sin_value, cos_value);
}

/** @brief Fast tangent of a jo_angle (table lookup and the division unit)
 *  @param angle jo_angle (0x10000 = 360 degrees, it wraps)
 *  @return Fixed Tan(angle): JO_FIXED_MAX at 90 degrees, JO_FIXED_MIN at 270 degrees (the cosinus is 0)
 *  @remarks Same values as jo_sin_angle() / jo_cos_angle()
 */
static __jo_force_inline jo_fixed    jo_tan_angle(const jo_angle angle)
{
    jo_fixed                         sin_value;
    jo_fixed                         cos_value;

    jo_sincos_angle(angle, &sin_value, &cos_value);
    if (cos_value == 0)
        return (sin_value > 0 ? JO_FIXED_MAX : JO_FIXED_MIN);
    return jo_fixed_div(sin_value, cos_value);
}

/** @brief Tangent computation
 *  @param deg Angle in degree
 *  @return Tan(deg) using floating number (slow)
 *  @warning slower than jo_tan() because it use floating point
 */
static __jo_force_inline float    jo_tanf(const float deg)
{
    return (jo_fixed2float(jo_tan_angle(jo_DEGtoANG(deg))));
}

/** @brief Tangent computation
 *  @param rad Angle in radian
 *  @return Fixed Tan(rad)
 *  @warning slower than jo_tan() because it use floating point
 */
static __jo_force_inline jo_fixed    jo_tan_rad(const float rad)
{
    jo_fixed                         sin_value;
    jo_fixed                         cos_value;

    jo_sincos_angle(jo_fixed_rad2ANGLE(jo_float2fixed(rad)), &sin_value, &cos_value);
    return jo_fixed_div(sin_value, cos_value);
}

/** @brief Tangent computation
 *  @param rad Angle in radian
 *  @return Tan(rad) using floating number (slow)
 *  @warning slower than jo_tan_rad() because it use floating point
 */
static __jo_force_inline float  jo_tan_radf(const float rad)
{
    return (jo_fixed2float(jo_tan_angle(jo_fixed_rad2ANGLE(jo_float2fixed(rad)))));
}

/*
 █████╗  ██████╗ ██████╗ ███████╗
██╔══██╗██╔════╝██╔═══██╗██╔════╝
███████║██║     ██║   ██║███████╗
██╔══██║██║     ██║   ██║╚════██║
██║  ██║╚██████╗╚██████╔╝███████║
╚═╝  ╚═╝ ╚═════╝ ╚═════╝ ╚══════╝
*/

/** @brief Arc cosinus in fixed numbers (Internal usage, see jo_acos_radf())
 *  @param cosinus Cosinus (-1 to 1, Q16.16: kept in the range)
 *  @return Acos(cosinus) in radian (Q16.16): 0 to PI
 */
jo_fixed                                __jo_acos_fixed_rad(jo_fixed cosinus);

/** @brief Fast Arc Cosinus computation
 *  @param angle Cosinus (-1 to 1)
 *  @return Acos(angle) in radian using floating number: PI for -1, PI/2 for 0, 0 for 1
 *  @remarks atan2(sqrt(1 - angle^2), angle) in fixed numbers (jo_fixed_sqrt(), jo_atan2_fixed()): the error is the one of
 *  the cosinus in fixed numbers (2^-16), 0.006 radian at most near 1 and -1, much less elsewhere. It was a straight line
 *  (pi / 2 x (1 - angle)): up to 0.33 radian off (19 degrees, at 0.77)
 */
static  __jo_force_inline float	jo_acos_radf(const float angle)
{
    return (jo_fixed2float(__jo_acos_fixed_rad(jo_float2fixed(angle))));
}

/*
 █████╗ ████████╗ █████╗ ███╗   ██╗██████╗
██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║╚════██╗
███████║   ██║   ███████║██╔██╗ ██║ █████╔╝
██╔══██║   ██║   ██╔══██║██║╚██╗██║██╔═══╝
██║  ██║   ██║   ██║  ██║██║ ╚████║███████╗
╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚══════╝

*/

/** @brief Fast ATAN2 computation in radian
 *  @param y First value
 *  @param x Second value
 *  @warning Y is the first operand (like Math.Atan2() in C#)
 *  @return ATAN2(Y, X)
 */
float                           jo_atan2f_rad(const float y, const float x);

/** @brief Fast ATAN2 computation in degree
 *  @param y First value
 *  @param x Second value
 *  @warning Y is the first operand (like Math.Atan2() in C#)
 *  @return ATAN2(Y, X)
 */
static __jo_force_inline int    jo_atan2f(const float y, const float x)
{
    // (the angle in degrees, rounded toward 0: 65536 / 360 = 8192 / 45)
    return ((int)__jo_atan2_floats(y, x) * 45 / 8192);
}

/** @brief ATAN2 as a jo_angle (65536 per turn, like jo_sin_angle() and the rotations of the 3D)
 *  @param y First value
 *  @param x Second value
 *  @return Angle (-32768 to 32767)
 *  @remarks Finer than jo_atan2_degrees() (a degree is 182 units of jo_angle): a camera aimed with it does not shake
 */
static __jo_force_inline jo_angle   jo_atan2_angle(const float y, const float x)
{
    return (__jo_atan2_floats(y, x));
}

/** @brief ATAN2 as a jo_angle without floating point (fixed numbers)
 *  @param y First value (Q16.16)
 *  @param x Second value (Q16.16)
 *  @warning Y is the first operand (like Math.Atan2() in C#)
 *  @return Angle (-32768 to 32767, 65536 per turn: like jo_atan2_angle()), 0 if x and y are 0
 *  @remarks Much faster than jo_atan2_angle() (the SH-2 has no FPU: about 100 us against 5 us), exact to one unit: a
 *           camera aimed with it does not shake. The heading of a vector (x = cos, z = sin): jo_atan2_fixed(z, x)
 */
jo_angle                        jo_atan2_fixed(const jo_fixed y, const jo_fixed x);

/** @brief ATAN2 in degree without floating point (fixed numbers)
 *  @param y First value (Q16.16)
 *  @param x Second value (Q16.16)
 *  @warning Y is the first operand (like Math.Atan2() in C#)
 *  @return ATAN2(Y, X) in degree, -179 to 180 (0 if x and y are 0). Error: about 1 degree at most (rounded down)
 *  @remarks Much faster than jo_atan2f() (the SH-2 has no FPU): a division and a polynomial. The heading of a vector
 *  (x = cos, z = sin, like jo_cos() / jo_sin()) is jo_atan2_degrees(z, x)
 */
int                             jo_atan2_degrees(const jo_fixed y, const jo_fixed x);

/** @brief An angle in degree brought in 0 to 359 (Internal usage)
 *  @param deg Angle in degree (any value)
 *  @return deg modulo 360, 0 to 359
 *  @remarks The quotient by the high word of a product (deg x 2^32 / 360, rounded up: at most 1 too high or too low), then
 *  one correction: the % of C was a product and a shift of libgcc (___ashiftrt_r4_8)
 */
static __jo_force_inline int    __jo_wrap_360(const int deg)
{
    int                         r;

    r = deg - jo_fixed_mult_to_int(deg, 11930465) * 360;
    if (r < 0)
        r += 360;
    else if (r >= 360)
        r -= 360;
    return (r);
}

/** @brief An angle in degree brought in 0 to 359 (a heading turned again and again)
 *  @param deg Angle in degree (any value)
 *  @return deg modulo 360, 0 to 359
 *  @remarks No division (the % of C on a negative angle gives a negative result, and calls libgcc)
 */
static __jo_force_inline int    jo_wrap_degrees(const int deg)
{
    if ((unsigned int)deg < 360)
        return (deg);
    if (deg > -360 && deg < 720)
        return (deg < 0 ? deg + 360 : deg - 360);
    return (__jo_wrap_360(deg));
}

/** @brief The shortest turn from an angle to another
 *  @param from Angle in degree (any value)
 *  @param to Angle in degree (any value)
 *  @return Degrees to add to from to face to: -180 to 179 (positive: the way of the increasing angles)
 */
static __jo_force_inline int    jo_degrees_difference(const int from, const int to)
{
    int                         d;

    d = jo_wrap_degrees(to - from);
    return (d >= 180 ? d - 360 : d);
}

/** @brief Turn an angle toward another angle, by the shortest way
 *  @param angle Current angle in degree (0 to 359)
 *  @param target Target angle in degree (any value)
 *  @param max_step Largest change in degree (positive)
 *  @return New angle in degree (0 to 359)
 */
static __jo_force_inline int    jo_turn_toward(const int angle, const int target, const int max_step)
{
    return (jo_wrap_degrees(angle + JO_CLAMP(jo_degrees_difference(angle, target), -max_step, max_step)));
}

/** @brief Turn a jo_angle toward another one, by the shortest way
 *  @param angle Current angle (jo_angle: 65536 per turn)
 *  @param target Target angle
 *  @param max_step Largest change (positive, under a half turn)
 *  @return New angle
 */
static __jo_force_inline jo_angle   jo_angle_turn_toward(const jo_angle angle, const jo_angle target, const jo_angle max_step)
{
    short                           d;

    // (the difference of 2 angles in 16 bits: the shortest way, -32768 to 32767)
    d = (short)(target - angle);
    if (d > max_step)
        return ((jo_angle)(angle + max_step));
    if (d < -max_step)
        return ((jo_angle)(angle - max_step));
    return (target);
}

/** @brief The sprite of an angle among sprites drawn in directions directions, the left half mirrored (a vehicle, a
 *  character seen from above): the sprites 0 to directions / 2 go from the angle 0 to a half turn, clockwise; the other
 *  angles show one of them flipped horizontally
 *  @param angle Angle (jo_angle: 65536 per turn)
 *  @param directions Number of directions in a turn (a power of 2: 8, 16, 32; a constant: the divisions become shifts)
 *  @param flip Output: true if the sprite is drawn flipped
 *  @return The sprite: 0 to directions / 2
 */
static __jo_force_inline int        jo_angle_to_direction(const jo_angle angle, const int directions, bool * const flip)
{
    unsigned int                    step;
    unsigned int                    d;

    step = JO_ANGLE_TURN / (unsigned int)directions;
    d = (((unsigned short)angle + step / 2) & (JO_ANGLE_TURN - 1)) / step;
    *flip = d > (unsigned int)directions / 2;
    return ((int)(*flip ? (unsigned int)directions - d : d));
}

/*
██╗   ██╗███████╗ ██████╗████████╗ ██████╗ ██████╗
██║   ██║██╔════╝██╔════╝╚══██╔══╝██╔═══██╗██╔══██╗
██║   ██║█████╗  ██║        ██║   ██║   ██║██████╔╝
╚██╗ ██╔╝██╔══╝  ██║        ██║   ██║   ██║██╔══██╗
 ╚████╔╝ ███████╗╚██████╗   ██║   ╚██████╔╝██║  ██║
  ╚═══╝  ╚══════╝ ╚═════╝   ╚═╝    ╚═════╝ ╚═╝  ╚═╝
*/

/*
    _______               __   _   __                __
   / ____(_)  _____  ____/ /  / | / /_  ______ ___  / /_  ___  _____
  / /_  / / |/_/ _ \/ __  /  /  |/ / / / / __ `__ \/ __ \/ _ \/ ___/
 / __/ / />  </  __/ /_/ /  / /|  / /_/ / / / / / / /_/ /  __/ /
/_/   /_/_/|_|\___/\__,_/  /_/ |_/\__,_/_/ /_/ /_/_.___/\___/_/

*/

/** @brief Compute cubic bezier curve point for vectors (using fixed numbers)
 *  @param t Value of the function on the curve [0 to JO_FIXED_1]
 *  @param p0 First vector
 *  @param p1 Second vector
 *  @param p2 Third vector
 *  @param p3 Fourth vector
 *  @param result output vector
 */
void    jo_vector_fixed_compute_bezier_point(const jo_fixed t, jo_vector_fixed p0, jo_vector_fixed p1, jo_vector_fixed p2, jo_vector_fixed p3, jo_vector_fixed *result);

/** @brief Add 2 vectors (using fixed numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector
 *  @remarks You can pass a or b address for result parameter
 */
static __jo_force_inline void jo_vector_fixed_add(const jo_vector_fixed * const a, const jo_vector_fixed * const b, jo_vector_fixed * const result)
{
    result->x = a->x + b->x;
    result->y = a->y + b->y;
    result->z = a->z + b->z;
}

/** @brief Multiply value to vector (using fixed numbers)
 *  @param a Vector
 *  @param s Constant
 *  @param result output vector
 *  @remarks You can pass a address for result parameter
 */
static __jo_force_inline void jo_vector_fixed_muls(const jo_vector_fixed * const a, const jo_fixed s, jo_vector_fixed * const result)
{
    result->x = jo_fixed_mult(a->x, s);
    result->y = jo_fixed_mult(a->y, s);
    result->z = jo_fixed_mult(a->z, s);
}

/** @brief Subtract 2 vectors (using fixed numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector (a - b)
 *  @remarks You can pass a or b address for result parameter
 */
static __jo_force_inline void jo_vector_fixed_sub(const jo_vector_fixed * const a, const jo_vector_fixed * const b, jo_vector_fixed * const result)
{
    result->x = a->x - b->x;
    result->y = a->y - b->y;
    result->z = a->z - b->z;
}

/** @brief Dot product of 2 vectors (using fixed numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @return a . b
 *  @remarks The sum is computed on 64 bits (mac.l): only the result must fit in a jo_fixed
 */
static __jo_force_inline jo_fixed jo_vector_fixed_dot(const jo_vector_fixed * const a, const jo_vector_fixed * const b)
{
    return (jo_fixed_dot((const jo_fixed *)a, (const jo_fixed *)b));
}

/** @brief Cross product of 2 vectors (using fixed numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector (a x b)
 *  @remarks result must not be a or b
 */
static __jo_force_inline void jo_vector_fixed_cross(const jo_vector_fixed * const a, const jo_vector_fixed * const b, jo_vector_fixed * const result)
{
    result->x = jo_fixed_mult(a->y, b->z) - jo_fixed_mult(a->z, b->y);
    result->y = jo_fixed_mult(a->z, b->x) - jo_fixed_mult(a->x, b->z);
    result->z = jo_fixed_mult(a->x, b->y) - jo_fixed_mult(a->y, b->x);
}

/** @brief Length of a vector (using fixed numbers)
 *  @param a Vector
 *  @return Length (rounded down to 1/65536: the exact integer part of the root, whatever the size of the vector)
 *  @remarks The squares are summed on 64 bits: no overflow inside, only the length must fit in a jo_fixed (up to 32767)
 */
jo_fixed jo_vector_fixed_length(const jo_vector_fixed * const a);

/** @brief Normalize a vector (using fixed numbers)
 *  @param a Vector
 *  @param result output vector: length 1 (0, 0, 0 if a is 0, 0, 0)
 *  @remarks You can pass a address for result parameter. Its length must fit in a jo_fixed (see jo_vector_fixed_length())
 *  @remarks Each axis is rounded to the nearest 1/65536. One division for the 3 axis (the inverse of the length, then 3
 *           products)
 */
void    jo_vector_fixed_normalize(const jo_vector_fixed * const a, jo_vector_fixed * const result);

/** @brief Direction and distance from a point to another, for a ray (jo_cells_ray_hit(), jo_entities_ray_hit())
 *  @param from Point
 *  @param to Point
 *  @param dir The direction from from to to, length 1 (output, when the result is not 0)
 *  @return Distance in whole units (Q16.16), 0 when the points are nearer than 1 unit (dir not written)
 *  @remarks The squares of the whole units are summed (up to 26 000 units apart), the direction to 1/65536: cheaper than
 *  jo_vector_fixed_normalize() (no 64 bits sum), the precision of a ray
 */
jo_fixed jo_vector_fixed_direction(const jo_pos3D_fixed * const from, const jo_pos3D_fixed * const to, jo_pos3D_fixed * const dir);

/** @brief Check if nothing is between 2 points: a line of sight, a way (the walls: jo_cells_is_line_clear(), and the
 *  obstacles of the game, see jo_path_build(), jo_entities_auto_aim())
 *  @param a Point
 *  @param b Point
 *  @return true if nothing is between
 */
typedef bool    (*jo_line_clear_function)(const jo_pos3D_fixed * const a, const jo_pos3D_fixed * const b);

/** @brief Add 2 vectors4 (using fixed numbers)
 *  @param a First vector4
 *  @param b Second vector4
 *  @param result output vector4
 *  @remarks You can pass a or b address for result parameter
 */
static __jo_force_inline void jo_vector4_fixed_add(const jo_vector4_fixed * const a, const jo_vector4_fixed * const b, jo_vector4_fixed * const result)
{
    result->x = a->x + b->x;
    result->y = a->y + b->y;
    result->z = a->z + b->z;
    result->w = JO_FIXED_1;
}

/** @brief Subtract 2 vectors4 (using fixed numbers)
 *  @param a First vector4
 *  @param b Second vector4
 *  @param result output vector4
 *  @remarks You can pass a or b address for result parameter
 */
static __jo_force_inline void jo_vector4_fixed_sub(const jo_vector4_fixed * const a, const jo_vector4_fixed * const b, jo_vector4_fixed * const result)
{
    result->x = a->x - b->x;
    result->y = a->y - b->y;
    result->z = a->z - b->z;
    result->w = JO_FIXED_1;
}

/** @brief Cross product of 2 vectors4 (using fixed numbers)
 *  @param a First vector4
 *  @param b Second vector4
 *  @param result output vector4
 */
static __jo_force_inline void jo_vector4_fixed_cross(const jo_vector4_fixed * const a, const jo_vector4_fixed * const b, jo_vector4_fixed * const result)
{
    result->x = jo_fixed_mult(a->y, b->z) - jo_fixed_mult(a->z, b->y);
    result->y = jo_fixed_mult(a->z, b->x) - jo_fixed_mult(a->x, b->z);
    result->z = jo_fixed_mult(a->x, b->y) - jo_fixed_mult(a->y, b->x);
    result->w = JO_FIXED_1;
}

/** @brief Dot product of 2 vectors4 (using fixed numbers)
 *  @param a First vector4
 *  @param b Second vector4
 *  @return Dot product
 */
static __jo_force_inline jo_fixed jo_vector4_fixed_dot(const jo_vector4_fixed * const a, const jo_vector4_fixed * const b)
{
    // x, y, z are contiguous (w is ignored)
    return (jo_fixed_dot((const jo_fixed *)a, (const jo_fixed *)b));
}

/** @brief Swap 2 vectors4 (using fixed numbers)
 *  @param a First vector4
 *  @param b Second vector4
 */
static __jo_force_inline void jo_vector4_swap(jo_vector4_fixed * const a, jo_vector4_fixed * const b)
{
    JO_SWAP(a->x, b->x);
    JO_SWAP(a->y, b->y);
    JO_SWAP(a->z, b->z);
    JO_SWAP(a->w, b->w);
}

/*
    ________            __  _                _   __                __
   / ____/ /___  ____ _/ /_(_)___  ____ _   / | / /_  ______ ___  / /_  ___  _____
  / /_  / / __ \/ __ `/ __/ / __ \/ __ `/  /  |/ / / / / __ `__ \/ __ \/ _ \/ ___/
 / __/ / / /_/ / /_/ / /_/ / / / / /_/ /  / /|  / /_/ / / / / / / /_/ /  __/ /
/_/   /_/\____/\__,_/\__/_/_/ /_/\__, /  /_/ |_/\__,_/_/ /_/ /_/_.___/\___/_/
                                /____/
*/

/** @brief Compute cubic bezier curve point for vectors (using floating numbers)
 *  @param t Value of the function on the curve [0.0f to 1.0f]
 *  @param p0 First vector
 *  @param p1 Second vector
 *  @param p2 Third vector
 *  @param p3 Fourth vector
 *  @param result output vector
 */
void    jo_vectorf_compute_bezier_point(const float t, jo_vectorf p0, jo_vectorf p1, jo_vectorf p2, jo_vectorf p3, jo_vectorf *result);

/*
** The functions of the vectors and of the matrices of floats convert them to fixed numbers and compute with them
** (integers only, no float routine). The values must fit in a jo_fixed (-32768 to 32767.99998, a precision of
** 1/65536), except the length, the normalization, the dot and cross products, the projection and the angle of vectors:
** brought to the same power of 2 first, any size
*/

/** @brief Add 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector
 *  @remarks You can pass a or b address for result parameter
 */
void jo_vectorf_add(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result);

/** @brief Add value to vector (using floating numbers)
 *  @param a Vector
 *  @param s Constant
 *  @param result output vector
 *  @remarks You can pass a address for result parameter
 */
void jo_vectorf_adds(const jo_vectorf * const a, const float s, jo_vectorf * const result);

/** @brief Subtract 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector
 *  @remarks You can pass a or b address for result parameter
 */
void jo_vectorf_sub(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result);

/** @brief Subtract value to vector (using floating numbers)
 *  @param a Vector
 *  @param s Constant
 *  @param result output vector
 *  @remarks You can pass a address for result parameter
 */
void jo_vectorf_subs(const jo_vectorf * const a, const float s, jo_vectorf * const result);

/** @brief Multiply 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector
 *  @remarks You can pass a or b address for result parameter
 */
void jo_vectorf_mul(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result);

/** @brief Multiply value to vector (using floating numbers)
 *  @param a Vector
 *  @param s Constant
 *  @param result output vector
 *  @remarks You can pass a address for result parameter
 */
void jo_vectorf_muls(const jo_vectorf * const a, const float s, jo_vectorf * const result);

/** @brief Divide 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector
 *  @remarks You can pass a or b address for result parameter
 */
void jo_vectorf_div(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result);

/** @brief Divide value to vector (using floating numbers)
 *  @param a Vector
 *  @param s Constant
 *  @param result output vector
 *  @remarks You can pass a address for result parameter
 */
void jo_vectorf_divs(const jo_vectorf * const a, const float s, jo_vectorf * const result);

/** @brief Get the length of a vector (using floating numbers)
 *  @param a Vector
 *  @return Vector length
 */
float  jo_vectorf_length(const jo_vectorf * const a);

/** @brief Get the dot product of 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @return a.b
 */
float  jo_vectorf_dot(const jo_vectorf * const a, const jo_vectorf * const b);

/** @brief Normalize a vector (using floating numbers)
 *  @param a Vector
 *  @param result output vector
 *  @remarks You can pass a address for result parameter
 */
void jo_vectorf_normalize(const jo_vectorf * const a, jo_vectorf * const result);

/** @brief Compute projection vector (using floating numbers)
 *  @param v Vector
 *  @param onto Vector
 *  @param result output vector
 */
void jo_vectorf_proj(const jo_vectorf * const v, const jo_vectorf * const onto, jo_vectorf * const result);

/** @brief Cross 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @param result output vector
 *  @warning Don't pass a or b address in result parameter
 */
void jo_vectorf_cross(const jo_vectorf * const a, const jo_vectorf * const b, jo_vectorf * const result);

/** @brief Get the angle between 2 vectors (using floating numbers)
 *  @param a First vector
 *  @param b Second vector
 *  @return Angle in radian using floating numbers
 */
float jo_vectorf_angle_between_radf(const jo_vectorf * const a, const jo_vectorf * const b);

/*
██╗  ██╗██╗  ██╗██╗  ██╗    ███╗   ███╗ █████╗ ████████╗██████╗ ██╗██╗  ██╗
██║  ██║╚██╗██╔╝██║  ██║    ████╗ ████║██╔══██╗╚══██╔══╝██╔══██╗██║╚██╗██╔╝
███████║ ╚███╔╝ ███████║    ██╔████╔██║███████║   ██║   ██████╔╝██║ ╚███╔╝
╚════██║ ██╔██╗ ╚════██║    ██║╚██╔╝██║██╔══██║   ██║   ██╔══██╗██║ ██╔██╗
     ██║██╔╝ ██╗     ██║    ██║ ╚═╝ ██║██║  ██║   ██║   ██║  ██║██║██╔╝ ██╗
     ╚═╝╚═╝  ╚═╝     ╚═╝    ╚═╝     ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝╚═╝  ╚═╝

*/

/** @brief Creates the identity matrix (using fixed numbers)
 *  @param result Result matrix
 */
static __jo_force_inline void   jo_matrix_identity(jo_matrix * const result)
{
    int                         i;

    for (i = 1; i < 15; ++i)
        JO_ZERO(result->table[i]);
    result->m00 = JO_FIXED_1;
    result->m11 = JO_FIXED_1;
    result->m22 = JO_FIXED_1;
    result->m33 = JO_FIXED_1;
}

/** @brief Creates the identity matrix (using floating numbers)
 *  @param result Result matrix
 */
static __jo_force_inline void   jo_matrixf_identity(jo_matrixf * const result)
{
    int                         i;

    for (i = 1; i < 15; ++i)
        result->table[i] = 0;
    result->m00 = 1;
    result->m11 = 1;
    result->m22 = 1;
    result->m33 = 1;
}

/** @brief Creates translation matrix (using fixed numbers)
 *  @param offset Offset vector
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrix_translation(const jo_vector_fixed * const offset, jo_matrix * const result)
{
    jo_matrix_identity(result);
    result->m30 = offset->x;
    result->m31 = offset->y;
    result->m32 = offset->z;
}

/** @brief Creates translation matrix (using floating numbers)
 *  @param offset Offset vector
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrixf_translation(const jo_vectorf * const offset, jo_matrixf * const result)
{
    jo_matrixf_identity(result);
    result->m30 = offset->x;
    result->m31 = offset->y;
    result->m32 = offset->z;
}

/** @brief Creates scaling matrix (using fixed numbers)
 *  @param scale Scale vector
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrix_scaling(const jo_vector_fixed * const scale, jo_matrix * const result)
{
    jo_matrix_identity(result);
    result->m00 = scale->x;
    result->m11 = scale->y;
    result->m22 = scale->z;
}

/** @brief Creates scaling matrix (using floating numbers)
 *  @param scale Scale vector
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrixf_scaling(const jo_vectorf * const scale, jo_matrixf * const result)
{
    jo_matrixf_identity(result);
    result->m00 = scale->x;
    result->m11 = scale->y;
    result->m22 = scale->z;
}

/** @brief Rotation matrix around the X axis (using fixed numbers)
 *  @param angle jo_angle (65536 per turn)
 *  @param result Output matrix
 */
static __jo_force_inline void jo_matrix_rotation_x_angle(const jo_angle angle, jo_matrix * const result)
{
    jo_matrix_identity(result);
    jo_sincos_angle(angle, &result->m12, &result->m11);
    result->m21 = -result->m12;
    result->m22 = result->m11;
}

/** @brief Rotation matrix around the X axis (radian, using floating numbers: converted, then jo_matrix_rotation_x_angle())
 *  @param angle_in_rad Angle in radian
 *  @param result Output matrix
 */
static __jo_force_inline void jo_matrix_rotation_x_rad(const float angle_in_rad, jo_matrix * const result)
{
    jo_matrix_rotation_x_angle(jo_fixed_rad2ANGLE(jo_float2fixed(angle_in_rad)), result);
}

/** @brief Creates rotating matrix (X axis) (using floating numbers)
 *  @param angle_in_rad Angle in radiant
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrixf_rotation_x_rad(const float angle_in_rad, jo_matrixf * const result)
{
    jo_matrixf_identity(result);
    result->m11 = jo_cos_radf(angle_in_rad);
    result->m12 = jo_sin_radf(angle_in_rad);
    result->m21 = -result->m12;
    result->m22 = result->m11;
}

/** @brief Rotation matrix around the Y axis (using fixed numbers)
 *  @param angle jo_angle (65536 per turn)
 *  @param result Output matrix
 */
static __jo_force_inline void jo_matrix_rotation_y_angle(const jo_angle angle, jo_matrix * const result)
{
    jo_matrix_identity(result);
    jo_sincos_angle(angle, &result->m20, &result->m00);
    result->m02 = -result->m20;
    result->m22 = result->m00;
}

/** @brief Rotation matrix around the Y axis (radian, using floating numbers: converted, then jo_matrix_rotation_y_angle())
 *  @param angle_in_rad Angle in radian
 *  @param result Output matrix
 */
static __jo_force_inline void jo_matrix_rotation_y_rad(const float angle_in_rad, jo_matrix * const result)
{
    jo_matrix_rotation_y_angle(jo_fixed_rad2ANGLE(jo_float2fixed(angle_in_rad)), result);
}

/** @brief Creates rotating matrix (Y axis) (using floating numbers)
 *  @param angle_in_rad Angle in radiant
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrixf_rotation_y_rad(const float angle_in_rad, jo_matrixf * const result)
{
    jo_matrixf_identity(result);
    result->m00 = jo_cos_radf(angle_in_rad);
    result->m20 = jo_sin_radf(angle_in_rad);
    result->m02 = -result->m20;
    result->m22 = result->m00;
}

/** @brief Rotation matrix around the Z axis (using fixed numbers)
 *  @param angle jo_angle (65536 per turn)
 *  @param result Output matrix
 */
static __jo_force_inline void jo_matrix_rotation_z_angle(const jo_angle angle, jo_matrix * const result)
{
    jo_matrix_identity(result);
    jo_sincos_angle(angle, &result->m01, &result->m00);
    result->m10 = -result->m01;
    result->m11 = result->m00;
}

/** @brief Rotation matrix around the Z axis (radian, using floating numbers: converted, then jo_matrix_rotation_z_angle())
 *  @param angle_in_rad Angle in radian
 *  @param result Output matrix
 */
static __jo_force_inline void jo_matrix_rotation_z_rad(const float angle_in_rad, jo_matrix * const result)
{
    jo_matrix_rotation_z_angle(jo_fixed_rad2ANGLE(jo_float2fixed(angle_in_rad)), result);
}

/** @brief Creates rotating matrix (Z axis) (using floating numbers)
 *  @param angle_in_rad Angle in radiant
 *  @param result Result matrix
 */
static __jo_force_inline void jo_matrixf_rotation_z_rad(const float angle_in_rad, jo_matrixf * const result)
{
    jo_matrixf_identity(result);
    result->m00 = jo_cos_radf(angle_in_rad);
    result->m01 = jo_sin_radf(angle_in_rad);
    result->m10 = -result->m01;
    result->m11 = result->m00;
}

/** @brief Creates transpose matrix (using fixed numbers)
 *  @param matrix Input matrix
 *  @param result Result matrix
 *  @warning matrix and result parameters must not be the same address
 */
static __jo_force_inline void jo_matrix_transpose(const jo_matrix * const matrix, jo_matrix * const result)
{
    result->m00 = matrix->m00;
    result->m10 = matrix->m01;
    result->m20 = matrix->m02;
    result->m30 = matrix->m03;
    result->m01 = matrix->m10;
    result->m11 = matrix->m11;
    result->m21 = matrix->m12;
    result->m31 = matrix->m13;
    result->m02 = matrix->m20;
    result->m12 = matrix->m21;
    result->m22 = matrix->m22;
    result->m32 = matrix->m23;
    result->m03 = matrix->m30;
    result->m13 = matrix->m31;
    result->m23 = matrix->m32;
    result->m33 = matrix->m33;
}

/** @brief Creates transpose matrix (using floating numbers)
 *  @param matrix Input matrix
 *  @param result Result matrix
 *  @warning matrix and result parameters must not be the same address
 */
static __jo_force_inline void jo_matrixf_transpose(const jo_matrixf * const matrix, jo_matrixf * const result)
{
    result->m00 = matrix->m00;
    result->m10 = matrix->m01;
    result->m20 = matrix->m02;
    result->m30 = matrix->m03;
    result->m01 = matrix->m10;
    result->m11 = matrix->m11;
    result->m21 = matrix->m12;
    result->m31 = matrix->m13;
    result->m02 = matrix->m20;
    result->m12 = matrix->m21;
    result->m22 = matrix->m22;
    result->m32 = matrix->m23;
    result->m03 = matrix->m30;
    result->m13 = matrix->m31;
    result->m23 = matrix->m32;
    result->m33 = matrix->m33;
}

/** @brief Dot product of 2 vectors of 4 fixed numbers (Internal usage)
 *  @param ptA First vector (4 contiguous fixed numbers)
 *  @param ptB Second vector (4 contiguous fixed numbers)
 *  @return ptA · ptB
 *  @remarks Sum on 64 bits by the multiply and accumulate unit (mac.l), like jo_fixed_dot()
 */
static __jo_force_inline jo_fixed       __jo_fixed_dot4(const jo_fixed ptA[4], const jo_fixed ptB[4])
{
#ifdef JO_PC
    return ((jo_fixed)(__jo_pc_mac(ptA, ptB, 4, 1) >> 16));
#else
    const jo_fixed                      *a;
    const jo_fixed                      *b;
    jo_fixed                            high;
    jo_fixed                            low;

    a = ptA;
    b = ptB;
    __asm__ ("clrmac\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "sts mach, %0\n\t"
             "sts macl, %1\n\t"
             "xtrct %0, %1"
             : "=&r" (high), "=&r" (low), "+r" (a), "+r" (b)
             : "m" (*(const jo_fixed (*)[4])ptA), "m" (*(const jo_fixed (*)[4])ptB)
             : "mach", "macl");
    return (low);
#endif
}

/** @brief A row of 3 numbers by the first 3 columns of a matrix: output[j] = sum of row[k] * a->m[k][j] (Internal usage)
 *  @param a Matrix
 *  @param row Row
 *  @param output Result (not the row, not in the matrix)
 *  @remarks On the Saturn the columns are read in place (no copy), and a sum is stored while the next one is computed
 */
static __jo_force_inline void   __jo_matrix_row3(const jo_matrix * const a, const jo_fixed row[3], jo_fixed output[3])
{
#ifdef JO_PC
    jo_fixed                    column[3];
    int                         j;
    int                         k;

    for (j = 0; j < 3; ++j)
    {
        for (k = 0; k < 3; ++k)
            column[k] = a->m[k][j];
        output[j] = (jo_fixed)(__jo_pc_mac(column, row, 3, 1) >> 16);
    }
#else
    const jo_fixed              *column;
    const jo_fixed              *b;
    jo_fixed                    high;
    jo_fixed                    low;

    column = a->m[0];
    b = row;
    __asm__ ("clrmac\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #-12, %1\n\t"
             "add #-32, %0\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "clrmac\n\t"
             "xtrct %3, %4\n\t"
             "mac.l @%1+, @%0+\n\t"
             "mov.l %4, @(0,%2)\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #-12, %1\n\t"
             "add #-32, %0\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "clrmac\n\t"
             "xtrct %3, %4\n\t"
             "mac.l @%1+, @%0+\n\t"
             "mov.l %4, @(4,%2)\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "xtrct %3, %4\n\t"
             "mov.l %4, @(8,%2)"
             : "+r" (column), "+r" (b), "+r" (output), "=&r" (high), "=&r" (low), "=m" (*(jo_fixed (*)[3])output)
             : "m" (*a), "m" (*(const jo_fixed (*)[3])row)
             : "mach", "macl");
#endif
}

/** @brief A row of 4 numbers by the first 4 columns of a matrix: output[j] = sum of row[k] * a->m[k][j] (Internal usage)
 *  @param a Matrix
 *  @param row Row
 *  @param output Result (not the row, not in the matrix)
 *  @remarks On the Saturn the columns are read in place (no copy), and a sum is stored while the next one is computed
 */
static __jo_force_inline void   __jo_matrix_row4(const jo_matrix * const a, const jo_fixed row[4], jo_fixed output[4])
{
#ifdef JO_PC
    jo_fixed                    column[4];
    int                         j;
    int                         k;

    for (j = 0; j < 4; ++j)
    {
        for (k = 0; k < 4; ++k)
            column[k] = a->m[k][j];
        output[j] = (jo_fixed)(__jo_pc_mac(column, row, 4, 1) >> 16);
    }
#else
    const jo_fixed              *column;
    const jo_fixed              *b;
    jo_fixed                    high;
    jo_fixed                    low;

    column = a->m[0];
    b = row;
    __asm__ ("clrmac\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #-16, %1\n\t"
             "add #-48, %0\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "clrmac\n\t"
             "xtrct %3, %4\n\t"
             "mac.l @%1+, @%0+\n\t"
             "mov.l %4, @(0,%2)\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #-16, %1\n\t"
             "add #-48, %0\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "clrmac\n\t"
             "xtrct %3, %4\n\t"
             "mac.l @%1+, @%0+\n\t"
             "mov.l %4, @(4,%2)\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #-16, %1\n\t"
             "add #-48, %0\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "clrmac\n\t"
             "xtrct %3, %4\n\t"
             "mac.l @%1+, @%0+\n\t"
             "mov.l %4, @(8,%2)\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "add #12, %0\n\t"
             "mac.l @%1+, @%0+\n\t"
             "sts mach, %3\n\t"
             "sts macl, %4\n\t"
             "xtrct %3, %4\n\t"
             "mov.l %4, @(12,%2)"
             : "+r" (column), "+r" (b), "+r" (output), "=&r" (high), "=&r" (low), "=m" (*(jo_fixed (*)[4])output)
             : "m" (*a), "m" (*(const jo_fixed (*)[4])row)
             : "mach", "macl");
#endif
}

/** @brief Multiply a matrix by a vector4 (using fixed numbers)
 *  @param m Matrix
 *  @param v Vector4
 *  @param result Result vector4
 *  @warning v and result parameters can be the same address
 *  @remarks Each element is a sum of 4 products on 64 bits (mac.l, the columns of m copied as rows): faster than 16
 *  jo_fixed_mult(), rounded once
 */
static __jo_force_inline void   jo_matrix_mul_vector4(const jo_matrix * const m, const jo_vector4_fixed * const v, jo_vector4_fixed * const result)
{
    jo_fixed                    in[4];

    // (the vector is copied first: result can be v)
    in[0] = v->x;
    in[1] = v->y;
    in[2] = v->z;
    in[3] = v->w;
    __jo_matrix_row4(m, in, (jo_fixed *)result);
}

/** @brief Multiply 2 matrix (using fixed numbers)
 *  @param a First matrix
 *  @param b Second matrix
 *  @param result Result matrix
 *  @warning a, b and result parameters must not be the same address
 *  @remarks Each element is a sum of products on 64 bits (mac.l). 2 affine matrix (last column 0, 0, 0, 1: rotations,
 *  scales, translations) take the short path of jo_matrix_mul_affine()
 */
void                            jo_matrix_mul(const jo_matrix * const a, const jo_matrix * const b, jo_matrix * const result);

/** @brief Multiply 2 affine matrix (using fixed numbers): rotations, scales and translations, the last column is 0, 0, 0, 1
 *  @param a First matrix
 *  @param b Second matrix
 *  @param result Result matrix
 *  @warning a, b and result parameters must not be the same address
 *  @warning The last column of a and b is not read: taken as 0, 0, 0, 1
 *  @remarks 12 sums of 3 products, not 16 sums of 4: about half of the time of a product of any 2 matrix. jo_matrix_mul()
 *           takes this path by itself when the last column of both matrix is 0, 0, 0, 1
 */
void                            jo_matrix_mul_affine(const jo_matrix * const a, const jo_matrix * const b, jo_matrix * const result);

/** @brief Multiply 2 matrix (using floating numbers)
 *  @param a First matrix
 *  @param b Second matrix
 *  @param result Result matrix
 *  @warning a, b and result parameters must not be the same address
 */

void   jo_matrixf_mul(const jo_matrixf * const a, const jo_matrixf * const b, jo_matrixf * const result);

/** @brief Creates a matrix to rotate around an axis by a given angle in radiant (using floating numbers)
 *  @param angle_in_rad Angle in radiant
 *  @param axis Axis
 *  @param result Result matrix
 */
void   jo_matrixf_rotation(const float angle_in_rad, const jo_vectorf * const axis, jo_matrixf * const result);

/** @brief Creates an orthographic projection matrix (using floating numbers)
 *  @param left Left (Cube)
 *  @param right Right (Cube)
 *  @param bottom Bottom (Cube)
 *  @param top Top (Cube)
 *  @param back Back (Cube)
 *  @param front Front (Cube)
 *  @param result Result matrix
 */
void jo_matrixf_ortho(const float left, const float right, const float bottom, const float top,
                                                   const float back, const float front, jo_matrixf * const result);

/** @brief Creates a perspective projection matrix for a camera (using floating numbers)
 *  @param vertical_field_of_view_in_deg Specifies the field of view angle, in degrees, in the y direction.
 *  @param aspect_ratio Specifies the aspect ratio that determines the field of view in the x direction. The aspect ratio is the ratio of x (width) to y (height).
 *  @param near_view_distance Specifies the distance from the viewer to the near clipping plane (always positive).
 *  @param far_view_distance Specifies the distance from the viewer to the far clipping plane (always positive).
 *  @param result Result matrix
 *  @remarks Similar to gluPerspective
 */
void jo_matrixf_perspective(const float vertical_field_of_view_in_deg, const float aspect_ratio,
                                                    const float near_view_distance, const float far_view_distance, jo_matrixf * const result);

/** @brief Builds a transformation matrix for a camera (using floating numbers)
 *  @param from Viewpoint
 *  @param to target
 *  @param up Defines the direction that's upwards for the camera
 *  @param result Result matrix
 */
void   jo_matrixf_look_at(const jo_vectorf * const from, const jo_vectorf * const to,
                                                     const jo_vectorf * const up, jo_matrixf * const result);

/** @brief Inverts an affine transformation matrix (using floating numbers)
 *  @param matrix Matrix
 *  @param result Result matrix
 */
void jo_matrixf_invert_affine(const jo_matrixf * const matrix, jo_matrixf * const result);

/** @brief Multiplies a 4x4 matrix with a 3D vector representing a point in 3D space (using floating numbers)
 *  @param matrix Matrix
 *  @param position Position
 *  @param result Result matrix
 */
void jo_matrixf_mul_pos(const jo_matrixf * const matrix, const jo_vectorf * const position,
                                                     jo_vectorf * const result);

/** @brief Multiplies a 4x4 matrix with a 3D vector representing a direction in 3D space (using floating numbers)
 *  @param matrix Matrix
 *  @param direction Direction
 *  @param result Result matrix
 */
void jo_matrixf_mul_dir(const jo_matrixf * const matrix, const jo_vectorf * const direction,
                                                     jo_vectorf * const result);

/*
███╗   ███╗██╗███████╗ ██████╗
████╗ ████║██║██╔════╝██╔════╝
██╔████╔██║██║███████╗██║
██║╚██╔╝██║██║╚════██║██║
██║ ╚═╝ ██║██║███████║╚██████╗
╚═╝     ╚═╝╚═╝╚══════╝ ╚═════╝

*/

/** @brief Linear interpolation which guarantees v = v1 when t = 1
 *  @param v0 First value
 *  @param v1 Second value
 *  @param t T [0, 1]
 *  @return Interpolation between two inputs (v0, v1) for a parameter (t) in the closed unit interval [0, 1].
 *  @remarks v0 + t x (v1 - v0): one product, rounded once (it was (1 - t) x v0 + t x v1: 2 products, 2 roundings)
 *  @warning v1 - v0 must fit in a jo_fixed
 */
static __jo_force_inline jo_fixed           jo_lerp(const jo_fixed v0, const jo_fixed v1, const jo_fixed t)
{
    return (v0 + jo_fixed_mult(t, v1 - v0));
}

/** @brief Linear interpolation of two vectors (see jo_lerp())
 *  @param a Vector at t = 0
 *  @param b Vector at t = 1
 *  @param t Position between them (0 to JO_FIXED_1)
 *  @param result The vector (can be a or b)
 */
static __jo_force_inline void               jo_vector_fixed_lerp(const jo_vector_fixed * const a, const jo_vector_fixed * const b,
                                                                 const jo_fixed t, jo_vector_fixed * const result)
{
    result->x = jo_lerp(a->x, b->x, t);
    result->y = jo_lerp(a->y, b->y, t);
    result->z = jo_lerp(a->z, b->z, t);
}

/** @brief Turn 2 axes of a frame by an angle in their plane (a heading on a track: its forward and its right turned by the
 *  heading): a' = a cos + b sin, b' = b cos - a sin
 *  @param a First axis (the forward)
 *  @param b Second axis (the right)
 *  @param angle Angle (from a toward b)
 *  @param out_a The first axis turned (not a or b)
 *  @param out_b The second axis turned (not a or b)
 */
static __jo_force_inline void               jo_vector_fixed_turn_axes(const jo_vector_fixed * const a, const jo_vector_fixed * const b,
                                                                      const jo_angle angle, jo_vector_fixed * const out_a,
                                                                      jo_vector_fixed * const out_b)
{
    jo_fixed                                sn;
    jo_fixed                                cs;

    jo_sincos_angle(angle, &sn, &cs);
    out_a->x = jo_fixed_mult(a->x, cs) + jo_fixed_mult(b->x, sn);
    out_a->y = jo_fixed_mult(a->y, cs) + jo_fixed_mult(b->y, sn);
    out_a->z = jo_fixed_mult(a->z, cs) + jo_fixed_mult(b->z, sn);
    out_b->x = jo_fixed_mult(b->x, cs) - jo_fixed_mult(a->x, sn);
    out_b->y = jo_fixed_mult(b->y, cs) - jo_fixed_mult(a->y, sn);
    out_b->z = jo_fixed_mult(b->z, cs) - jo_fixed_mult(a->z, sn);
}

/** @brief Check if float almost equals 0
 *  @param f floating point number
 *  @return true if the float almost equals 0 otherwise false
 */
static  __jo_force_inline bool	jo_is_float_equals_zero(const float f)
{
    // (|f| < 0.00000001f: the bits of 2 positive floats are in the same order as the floats)
    return ((__jo_float_bits(f) & 0x7FFFFFFFu) < 0x322BCC77u);
}

/** @brief Fast method to get if two square intersects (HitBox processing)
 *  @param x1 Horizontal position of the first square
 *  @param y1 Vertical position of the first square
 *  @param w1 Width of the first square
 *  @param h1 Height of the first square
 *  @param x2 Horizontal position of the second square
 *  @param y2 Vertical position of the second square
 *  @param w2 Width of the second square
 *  @param h2 Height of the second square
 *  @return true if squares collides otherwise false
 */
static  __jo_force_inline bool	jo_square_intersect(const int x1, const int y1, const int w1, const int h1,
        const int x2, const int y2, const int w2, const int h2)
{
    return ((x1 < x2 + w2) && (x2 < x1 + w1)) && ((y1 < y2 + h2) && (y2 < y1 + h1));
}

/** @brief Get the greatest common divisor
 *  @remarks PGCD in French
 *  @param a First value (> 0)
 *  @param b Second value (> 0)
 *  @return GCD(a, b)
 */
int     jo_gcd(int a, int b);

/** @brief Rotate a point on the plan with a specific origin
 *  @param point Point to rotate
 *  @param origin Rotation origin
 *  @param angle Angle in degrees
 *  @param result The new point coordinate
 *  @remarks result and point parameters can be the same pointer
 */
void            jo_planar_rotate(const jo_pos2D * const point, const jo_pos2D * const origin, const int angle, jo_pos2D * const result);

/** @brief Convert jo_8_directions to angle in degree
 *  @param direction Direction
 *  @return Angle in degree
 */
static __jo_force_inline short jo_direction_to_angle(const jo_8_directions direction)
{
    switch (direction)
    {
    case LEFT:
        return (180);
    case RIGHT:
        return (0);
    case UP:
        return (270);
    case DOWN:
        return (90);
    case UP_LEFT:
        return (225);
    case UP_RIGHT:
        return (315);
    case DOWN_LEFT:
        return (135);
    case DOWN_RIGHT:
        return (45);
    default:
        return (0);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* !__JO_MATH_H__ */

/*
** END OF FILE
*/

