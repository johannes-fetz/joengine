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
/** @file malloc.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Malloc
 *  @bug No known bugs.
 */

#ifndef __JO_MALLOC_H__
# define __JO_MALLOC_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Define the total of memory zone available through jo_add_memory_zone()
  * @remarks MAIN RAM + 32MB RAM Extension
  * @warning Minimum is 9 for the engine with all modules
*/
#define JO_MALLOC_MAX_MEMORY_ZONE       (9)

/** @brief Extended RAM cartridge type */
typedef enum
{
    /** @brief No cartridge */
    CART_NONE,
    /** @brief 1 Mb cartridge */
    CART_8MBits,
    /** @brief 4 Mb cartridge */
    CART_32MBits
}               jo_extended_ram_cartridge_type;

/** @brief Malloc behaviour
 * JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE
 *     |          ^
 *     |          |
 *   Speed    efficiency
 *     |          |
 *     V          |
 * JO_MALLOC_TRY_REUSE_BLOCK
 *     |          ^
 *     |          |
 *   Speed    efficiency
 *     |          |
 *     V          |
 *   JO_FAST_ALLOCATION
 */
typedef enum
{
    /** @brief Default behaviour */
    JO_FAST_ALLOCATION,
    /** @brief A little bit slower but reduce memory fragmentation */
    JO_MALLOC_TRY_REUSE_BLOCK,
    /** @brief A little bit slower than JO_MALLOC_TRY_REUSE_BLOCK but reduce memory usage */
    JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE
}       jo_malloc_behaviour;

/** @brief dynamic memory allocator with specific behaviour
 *  @param n Segment size
 *  @param behaviour Allocation Behaviour
 *  @return a pointer to the allocated memory or NULL if failed
 *  @warning On the master CPU only, not in an interrupt (a VBLANK callback): the blocks are not shared (checked with
 *  JO_DEBUG, as jo_free())
 */
void	        *jo_malloc_with_behaviour(unsigned int n, const jo_malloc_behaviour behaviour);

/** @brief dynamic memory allocator
 *  @param n Segment size
 *  @return a pointer to the allocated memory or NULL if failed
 *  @remarks The memory isn't cleared (use jo_memset())
 */
static  __jo_force_inline void	*jo_malloc(unsigned int n)
{
    return jo_malloc_with_behaviour(n, JO_FAST_ALLOCATION);
}

/** @brief function frees the memory space pointed to by p
 *  @param p pointer that must have been returned by a previous call to jo_malloc() (JO_NULL: nothing is freed, an error with
 *  JO_DEBUG)
 */
void	        jo_free(const void * const p);

/** @brief Change the size of a block, its content kept (the smaller of the 2 sizes)
 *  @param p Block from jo_malloc() (JO_NULL: as jo_malloc(n))
 *  @param n New size (0: the block is freed, JO_NULL returned)
 *  @return The block (the same one if it could change in place: the free block after it or the end of its zone), or
 *  JO_NULL if there is no room (p is kept)
 *  @remarks Another block is taken with JO_FAST_ALLOCATION; the alignment of jo_malloc_aligned() can be lost
 */
void            *jo_realloc(void *p, unsigned int n);

/** @brief Allocate a block at an address multiple of an alignment (a buffer read by a DMA, a line of the cache)
 *  @param n Size
 *  @param alignment Power of 2 (bytes)
 *  @return The block (freed with jo_free()) or JO_NULL
 *  @remarks The bytes skipped before the block are free blocks for the other allocations
 */
void            *jo_malloc_aligned(unsigned int n, const unsigned int alignment);

/** @brief The memories of jo_malloc_largest_free_block() */
typedef enum
{
    /** @brief All the zones */
    JO_MALLOC_ALL_MEMORY,
    /** @brief The zones of the high work RAM */
    JO_MALLOC_HIGH_WORK_RAM,
    /** @brief The other zones (the low work RAM, the RAM cartridge) */
    JO_MALLOC_SLOW_MEMORY
}               jo_malloc_memory;

/** @brief The biggest size jo_malloc() can give now in a memory (instead of halving sizes with jo_malloc() and jo_free())
 *  @param memory The zones
 *  @return Bytes (0: none)
 *  @remarks jo_malloc() of this size succeeds; with the slow memories first (jo_malloc_set_slow_memory_first()), it can take
 *  a block of another memory
 */
unsigned int    jo_malloc_largest_free_block(const jo_malloc_memory memory);

/** @brief A block given to the function of jo_malloc_walk()
 *  @param ptr Address of the block (as returned by jo_malloc())
 *  @param size Bytes of the block
 *  @param used false: a free block
 *  @param caller The code that asked for the block (JO_DEBUG and JO_CORE_WATCHDOG), else JO_NULL
 *  @param user Value given to jo_malloc_walk()
 */
typedef void    (*jo_malloc_walker)(const void *ptr, unsigned int size, bool used, const void *caller, void *user);

/** @brief Call a function for each block of the zones, in their order (a list of the blocks still allocated: the leaks)
 *  @param walker Function
 *  @param user Value given to the function
 *  @warning The function must not allocate or free
 */
void            jo_malloc_walk(const jo_malloc_walker walker, void * const user);

/** @brief Check the blocks of the zones: their headers, the free blocks and their lists, the end of the blocks in use
 *  (JO_DEBUG: a block written past its end, with an error)
 *  @return false if the memory is corrupt
 */
bool            jo_malloc_check(void);

/** @brief Arena: a block of jo_malloc() given in parts, all of them freed at once (the data of a level: no fragmentation,
 *  no jo_free() for each part)
 */
typedef struct
{
    unsigned char   *begin;
    unsigned char   *current;
    unsigned char   *end;
}                   jo_arena;

/** @brief Allocate the block of an arena
 *  @param arena Arena
 *  @param size Bytes
 *  @param behaviour jo_malloc() behaviour
 *  @return false if there is no room
 */
bool            jo_arena_create(jo_arena * const arena, const unsigned int size, const jo_malloc_behaviour behaviour);

/** @brief Take bytes from an arena (aligned on 4 bytes)
 *  @param arena Arena
 *  @param n Bytes
 *  @return The bytes or JO_NULL if the arena is full
 */
void            *jo_arena_alloc(jo_arena * const arena, const unsigned int n);

/** @brief The place of an arena now, for jo_arena_release()
 *  @param arena Arena
 *  @return Mark
 */
static  __jo_force_inline void  *jo_arena_mark(const jo_arena * const arena)
{
    return (arena->current);
}

/** @brief Free all the bytes taken from an arena after a mark
 *  @param arena Arena
 *  @param mark Value of jo_arena_mark()
 */
void            jo_arena_release(jo_arena * const arena, const void * const mark);

/** @brief Free all the bytes taken from an arena (its block is kept)
 *  @param arena Arena
 */
static  __jo_force_inline void  jo_arena_reset(jo_arena * const arena)
{
    arena->current = arena->begin;
}

/** @brief Bytes left in an arena
 *  @param arena Arena
 *  @return Bytes
 */
static  __jo_force_inline unsigned int  jo_arena_get_free(const jo_arena * const arena)
{
    return ((unsigned int)(arena->end - arena->current));
}

/** @brief Give the block of an arena back to jo_malloc()
 *  @param arena Arena
 */
void            jo_arena_destroy(jo_arena * const arena);

/** @brief Obsolete and useless (a warning of the compiler for each call): jo_free() already merges a block with the free
 *  blocks before and after it, remove the call
 *  @deprecated Kept for the games that call it, it does nothing
 */
__attribute__((deprecated("obsolete and useless: jo_free() already merges the free blocks, remove the call")))
void            jo_reduce_memory_fragmentation(void);

/** @brief The next allocations take the slower memories first (the low work RAM, the RAM cartridge given by
 *  jo_add_memory_zone()), then the high work RAM when they are full
 *  @param enabled true for the data the CPUs read seldom (sounds copied in the sound RAM, files kept to be decompressed
 *  later), false again after them (the default: the zones in their order, the high work RAM first)
 */
void            jo_malloc_set_slow_memory_first(const bool enabled);

/** @brief Register a memory segment for jo_malloc() usage
 *  @param ptr Pointer to the beginning of the memory segment
 *  @param size_in_bytes Size of the memory segment in bytes
 *  @remarks See also JO_MALLOC_MAX_MEMORY_ZONE
 *  @remarks A zone in the low work RAM starts after the functions of the engine there (JO_LOW_WORK_RAM_FREE, see
 *  JO_LOW_WORK_RAM_CODE): jo_add_memory_zone(JO_WORK_RAM_LOW, size) gives what is free after them
 *  @remarks The part of the segment already in a zone is skipped (with JO_LOW_WORK_RAM_FOR_MALLOC = 1 in the makefile, the
 *  engine gives the whole low work RAM: a game that gives it too keeps working)
 */
void            jo_add_memory_zone(unsigned char *ptr, const unsigned int size_in_bytes);

#ifdef JO_COMPILE_WITH_RAM_CARD_SUPPORT

/** @brief Get the extended RAM cartridge type if available
 *  @return extended RAM cartridge type
 */
static  __jo_force_inline jo_extended_ram_cartridge_type      jo_get_extended_ram_cartridge_type(void)
{
    return (JO_RAM_CARTRIDGE_ID == JO_RAM_CARTRIDGE_ID_8MBITS ? CART_8MBits :
            JO_RAM_CARTRIDGE_ID == JO_RAM_CARTRIDGE_ID_32MBITS ? CART_32MBits : CART_NONE);
}

#endif

/** @brief Get memory usage percent
 *  @return memory usage percent
 *  @remarks jo_printf(0, 0, "Dynamic memory usage: %d%%  ", jo_memory_usage_percent());
 *  @remarks Also in the release builds (JO_DEBUG off): it walks the blocks of the memory
 */
int             jo_memory_usage_percent(void);

/** @brief Get memory fragmentation (Number of fragment in memory)
 *  @return Memory fragmentation
 *  @remarks jo_printf(0, 0, "Dynamic memory fragmentation count: %d  ", jo_memory_fragmentation());
 */
int             jo_memory_fragmentation(void);

#ifdef __cplusplus
}

# if __has_include(<new>)
#  include <new>
# else
/** @brief Placement new (C++): builds an object in the memory given (a compiler without the C++ standard library) */
inline void                         *operator new(__SIZE_TYPE__, void *ptr) noexcept
{
    return (ptr);
}

/** @brief Placement new of an array (C++) */
inline void                         *operator new[](__SIZE_TYPE__, void *ptr) noexcept
{
    return (ptr);
}
# endif
#endif

#endif /* !__JO_MALLOC_H__ */

/*
** END OF FILE
*/
