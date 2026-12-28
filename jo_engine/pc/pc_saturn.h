/** @file pc_saturn.h
 *  @brief The memory of the Saturn, read and written by the files of pc/. A number there has its high byte first, as on the
 *         Saturn: the code of the game and of the engine is compiled so (Compiler/COMMON/jo_pc_saturn.py), these files aren't.
 */
#ifndef PC_SATURN_H
#define PC_SATURN_H

#include <stddef.h>

typedef struct { unsigned short high_first; } pc_16;
typedef struct { unsigned int high_first; } pc_32;

static inline unsigned short    pc_get16(const volatile void *p) { return __builtin_bswap16(((const volatile pc_16 *)p)->high_first); }
static inline unsigned int      pc_get32(const volatile void *p) { return __builtin_bswap32(((const volatile pc_32 *)p)->high_first); }
static inline void              pc_put16(volatile void *p, unsigned int v) { ((volatile pc_16 *)p)->high_first = __builtin_bswap16((unsigned short)v); }
static inline void              pc_put32(volatile void *p, unsigned int v) { ((volatile pc_32 *)p)->high_first = __builtin_bswap32(v); }

/* An address as the Saturn's: 32 bits */
#define PC_AT(ADDRESS)          ((volatile unsigned char *)(size_t)(unsigned int)(ADDRESS))

#endif
