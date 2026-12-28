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
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/tools.h"
#include "jo/math.h"
#include "jo/malloc.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "internal/core.h"

/*
** A zone: its blocks one after the other from begin to high (the area after high is free), each one with a header. A free
** block is in the list of its size class (powers of 2, a bit per non-empty list) and writes its size in its last word: a
** block freed is merged with the free blocks before and after it, no two free blocks are neighbours and the last block
** of a zone is never free (it goes back to the area after high).
*/

#define JO_BLOCK_FREE           (~0)
/** @brief The searches of jo_malloc_with_behaviour(): the slow memories, then the high work RAM */
#define JO_MALLOC_PASSES        (2)
/** @brief Size and address unit of the blocks */
#define JO_MALLOC_UNIT          (sizeof(int))
/** @brief log2 of the smallest size class (the smallest block is 20 or 24 bytes) */
#define JO_MALLOC_FIRST_CLASS   (4)
/** @brief Size classes: 16 bytes to 8 MB (the bigger blocks are in the last one) */
#define JO_MALLOC_CLASSES       (20)
#ifdef JO_DEBUG
/** @brief The last word of a block in use (JO_DEBUG): a buffer written past its end is found by jo_free() */
# define JO_MALLOC_GUARD        (0xCAFEF00Du)
# define JO_MALLOC_GUARD_SIZE   (sizeof(unsigned int))
#else
# define JO_MALLOC_GUARD_SIZE   (0)
#endif

typedef struct
{
    short           zone;
    unsigned short  previous_free;
    unsigned int    size;
#if defined(JO_DEBUG) && defined(JO_CORE_WATCHDOG)
    // (diagnostic: the code that asked for the block, see __jo_memory_check())
    unsigned int    caller;
#endif
}                   jo_memory_block;

/** @brief The links of a free block (after its header) */
typedef struct      jo_free_links
{
    jo_memory_block *next;
    jo_memory_block *previous;
}                   jo_free_links;

/** @brief Smallest block: a free block holds its links and its size in its last word */
#define JO_MALLOC_MIN_BLOCK     (sizeof(jo_memory_block) + sizeof(jo_free_links) + JO_MALLOC_UNIT)

static int __jo_memory_zone_index = 0;

typedef struct
{
    unsigned char       *begin;
    unsigned char       *high;
    unsigned char       *end;
    unsigned int        classes;        // A bit per non-empty list of free blocks
    jo_memory_block     *free_blocks[JO_MALLOC_CLASSES];
}                       jo_memory_zone;

static jo_memory_zone   memory_zones[JO_MALLOC_MAX_MEMORY_ZONE];

/** @brief The bits of an address that are not the view of the memory (cache, cache through) */
#define JO_MALLOC_PHYSICAL_MASK         (0x0FFFFFFFu)
#define JO_MALLOC_PHYSICAL_ADDRESS(A)   ((A) & JO_MALLOC_PHYSICAL_MASK)

/** @brief Remove from a new zone the part already in a zone (the low work RAM given by the engine, then by the game)
 *  @param zone A zone
 *  @param begin Start of the new zone (changed)
 *  @param end End of the new zone (changed, begin when nothing is left)
 */
static void             jo_malloc_clip_zone(const jo_memory_zone * const zone, unsigned int * const begin, unsigned int * const end)
{
    const unsigned int  view = *begin & ~JO_MALLOC_PHYSICAL_MASK;
    const unsigned int  zone_begin = JO_MALLOC_PHYSICAL_ADDRESS((unsigned int)zone->begin);
    const unsigned int  zone_end = JO_MALLOC_PHYSICAL_ADDRESS((unsigned int)zone->end);
    unsigned int        b;
    unsigned int        e;

    b = JO_MALLOC_PHYSICAL_ADDRESS(*begin);
    e = JO_MALLOC_PHYSICAL_ADDRESS(*end);
    if (zone_end <= b || zone_begin >= e)
        return;
    // (a zone inside the new one: the bigger side is kept)
    if (zone_begin <= b || (zone_end < e && e - zone_end > zone_begin - b))
        b = JO_MIN(zone_end, e);
    else
        e = zone_begin;
    *begin = view | b;
    *end = view | JO_MAX(b, e);
}

void                    jo_add_memory_zone(unsigned char *ptr, unsigned int size_in_bytes)
{
    jo_memory_zone      *zone;
    unsigned int        begin;
    unsigned int        end;
    unsigned int        k;

#ifdef JO_DEBUG
    if (__jo_memory_zone_index >= JO_MALLOC_MAX_MEMORY_ZONE)
    {
        jo_core_error("Too many memory zone");
        return ;
    }
#endif
#ifdef JO_PC
    // (a game that gives the low work RAM by its address on the Saturn: it is somewhere else here)
    if (((unsigned int)ptr & 0x0FFFFFFF) - JO_PC_SATURN_LOW_RAM < JO_PC_LOW_RAM_SIZE)
        ptr += JO_WORK_RAM_LOW - JO_PC_SATURN_LOW_RAM - ((unsigned int)ptr & 0x20000000);
    // (its size worked out from that address too, "0x00200000 + SIZE - JO_LOW_WORK_RAM_FREE": as wrong as the address)
    if ((unsigned int)ptr - JO_WORK_RAM_LOW < JO_PC_LOW_RAM_SIZE)
    {
        if (size_in_bytes > JO_PC_LOW_RAM_SIZE)
            size_in_bytes += JO_WORK_RAM_LOW - JO_PC_SATURN_LOW_RAM;
        size_in_bytes = JO_MIN(size_in_bytes, JO_WORK_RAM_LOW + JO_PC_LOW_RAM_SIZE - (unsigned int)ptr);
    }
#endif
    // (the functions of the low work RAM (JO_LOW_WORK_RAM_CODE, see jo.linker): a zone that starts on them starts after
    // them, a game that gives the low work RAM from 0x00200000 keeps working)
    if (((unsigned int)ptr & 0x0FFFFFFF) < ((unsigned int)JO_LOW_WORK_RAM_FREE & 0x0FFFFFFF) &&
        ((unsigned int)ptr & 0x0FFFFFFF) + size_in_bytes > JO_WORK_RAM_LOW)
    {
        unsigned int    skipped;

        skipped = ((((unsigned int)JO_LOW_WORK_RAM_FREE & 0x0FFFFFFF) + 3u) & ~3u) - ((unsigned int)ptr & 0x0FFFFFFF);
        if (skipped >= size_in_bytes)
            return ;
        ptr += skipped;
        size_in_bytes -= skipped;
    }
    // (the blocks start and end on a word)
    begin = ((unsigned int)ptr + JO_MALLOC_UNIT - 1) & ~(JO_MALLOC_UNIT - 1);
    end = ((unsigned int)ptr + size_in_bytes) & ~(JO_MALLOC_UNIT - 1);
    for (k = 0; k < (unsigned int)__jo_memory_zone_index; ++k)
        jo_malloc_clip_zone(&memory_zones[k], &begin, &end);
    if (end <= begin)
        return ;
    zone = &memory_zones[__jo_memory_zone_index];
    zone->begin = (unsigned char *)begin;
    zone->high = (unsigned char *)begin;
    zone->end = (unsigned char *)end;
    zone->classes = 0;
    for (k = 0; k < JO_MALLOC_CLASSES; ++k)
        zone->free_blocks[k] = JO_NULL;
    // (not cleared: a block given again after jo_free() kept its content anyway. The samples and the test ROM give the
    // same results with zones filled with 0xA5 at start; clearing the low work RAM took time at each boot)
    ++__jo_memory_zone_index;
}

static  __jo_force_inline jo_memory_block    *jo_malloc_next_block(const jo_memory_block * const block)
{
    return ((jo_memory_block *)(((unsigned char *)block) + block->size));
}

static  __jo_force_inline jo_free_links  *jo_malloc_links(const jo_memory_block * const block)
{
    return ((jo_free_links *)(block + 1));
}

/** @brief Index of the highest bit set (the SH-2 has no instruction for it)
 *  @param x Value (not 0)
 *  @return 0 to 31
 */
static  __jo_force_inline unsigned int  jo_malloc_log2(unsigned int x)
{
    unsigned int                        k;

    JO_ZERO(k);
    if (x >= (1u << 16))
    {
        x >>= 16;
        k += 16;
    }
    if (x >= (1u << 8))
    {
        x >>= 8;
        k += 8;
    }
    if (x >= (1u << 4))
    {
        x >>= 4;
        k += 4;
    }
    if (x >= (1u << 2))
    {
        x >>= 2;
        k += 2;
    }
    if (x >= (1u << 1))
        ++k;
    return (k);
}

/** @brief Size class of a block: its free list
 *  @param size Block size
 *  @return 0 to JO_MALLOC_CLASSES - 1
 */
static  __jo_force_inline unsigned int  jo_malloc_class(const unsigned int size)
{
    unsigned int                        k;

    k = jo_malloc_log2(size);
    if (k < JO_MALLOC_FIRST_CLASS)
        return (0);
    k -= JO_MALLOC_FIRST_CLASS;
    return (k < JO_MALLOC_CLASSES ? k : JO_MALLOC_CLASSES - 1);
}

static void             jo_malloc_list_insert(jo_memory_zone * const zone, jo_memory_block * const block)
{
    const unsigned int  k = jo_malloc_class(block->size);
    jo_free_links       *links = jo_malloc_links(block);

    links->previous = JO_NULL;
    links->next = zone->free_blocks[k];
    if (links->next != JO_NULL)
        jo_malloc_links(links->next)->previous = block;
    zone->free_blocks[k] = block;
    zone->classes |= 1u << k;
}

static void             jo_malloc_list_remove(jo_memory_zone * const zone, jo_memory_block * const block)
{
    const unsigned int  k = jo_malloc_class(block->size);
    jo_free_links       *links = jo_malloc_links(block);

    if (links->previous != JO_NULL)
        jo_malloc_links(links->previous)->next = links->next;
    else
    {
        zone->free_blocks[k] = links->next;
        if (links->next == JO_NULL)
            zone->classes &= ~(1u << k);
    }
    if (links->next != JO_NULL)
        jo_malloc_links(links->next)->previous = links->previous;
}

/** @brief Make a block free (it has no free neighbour): merged with the area after high if it is the last block of its
 *  zone, else its size in its last word, the flag of the next block and its free list
 *  @param zone Memory zone
 *  @param block Block
 */
static void             jo_malloc_release_block(jo_memory_zone * const zone, jo_memory_block * const block)
{
    jo_memory_block     *next;

    block->zone = JO_BLOCK_FREE;
    next = jo_malloc_next_block(block);
    if ((unsigned char *)next >= zone->high)
    {
        zone->high = (unsigned char *)block;
        return ;
    }
    ((unsigned int *)next)[-1] = block->size;
    next->previous_free = true;
    jo_malloc_list_insert(zone, block);
}

/** @brief Free a block: merged with the free blocks before and after it
 *  @param zone Memory zone
 *  @param block Block in use
 */
static void             jo_malloc_free_block(jo_memory_zone * const zone, jo_memory_block *block)
{
    jo_memory_block     *next;

    if (block->previous_free)
    {
        jo_memory_block *previous = (jo_memory_block *)(((unsigned char *)block) - ((unsigned int *)block)[-1]);

        jo_malloc_list_remove(zone, previous);
        previous->size += block->size;
        block = previous;
    }
    next = jo_malloc_next_block(block);
    if ((unsigned char *)next < zone->high && next->zone == JO_BLOCK_FREE)
    {
        jo_malloc_list_remove(zone, next);
        block->size += next->size;
    }
    jo_malloc_release_block(zone, block);
}

/** @brief Keep the first n bytes of a block in use, the rest is freed if it can hold a block
 *  @param zone Memory zone
 *  @param block Block in use
 *  @param n New size (header included, multiple of 4)
 */
static void             jo_malloc_trim_block(jo_memory_zone * const zone, jo_memory_block * const block, const unsigned int n)
{
    jo_memory_block     *rest;

    if (block->size - n < JO_MALLOC_MIN_BLOCK)
        return ;
    rest = (jo_memory_block *)(((unsigned char *)block) + n);
    rest->size = block->size - n;
    rest->previous_free = false;
    block->size = n;
    jo_malloc_free_block(zone, rest);
}

/** @brief Take a free block for n bytes (the rest is split off if it can hold a block)
 *  @param zone Memory zone
 *  @param block Free block
 *  @param n Block size (header included, multiple of 4)
 *  @param zone_index Index of the zone
 */
static jo_memory_block  *jo_malloc_take_block(jo_memory_zone * const zone, jo_memory_block * const block,
                                              const unsigned int n, const int zone_index)
{
    jo_malloc_list_remove(zone, block);
    block->zone = zone_index;
    jo_malloc_next_block(block)->previous_free = false;
    jo_malloc_trim_block(zone, block, n);
    return (block);
}

/** @brief Find a free block in a zone
 *  @param zone Zone index
 *  @param n Block size (header included, multiple of 4)
 *  @param same_size Only reuse a block with the same size
 *  @return The block or JO_NULL
 *  @remarks The list of the size class of n first (the first block big enough: nothing lost to the classes), then the
 *  first block of the next non-empty class (all of them are big enough)
 */
static jo_memory_block  *jo_malloc_find_free_block(const int zone, const unsigned int n, const bool same_size)
{
    jo_memory_zone      *z = &memory_zones[zone];
    const unsigned int  k = jo_malloc_class(n);
    jo_memory_block     *block;
    unsigned int        bigger;

    for (block = z->free_blocks[k]; block != JO_NULL; block = jo_malloc_links(block)->next)
        if (block->size == n || (!same_size && block->size >= n))
            return (jo_malloc_take_block(z, block, n, zone));
    if (same_size || k + 1 >= JO_MALLOC_CLASSES)
        return (JO_NULL);
    bigger = z->classes & ~((2u << k) - 1);
    if (bigger == 0)
        return (JO_NULL);
    return (jo_malloc_take_block(z, z->free_blocks[jo_malloc_log2(bigger & (~bigger + 1))], n, zone));
}

/** @brief Allocate a block at the end of the used area of a zone
 *  @param zone Zone index
 *  @param n Block size (header included, multiple of 4)
 *  @return The block or JO_NULL if the zone is full
 */
static jo_memory_block  *jo_malloc_new_block(const int zone, const unsigned int n)
{
    jo_memory_block     *block;

    block = (jo_memory_block *)memory_zones[zone].high;
    // (the room left, not block + n: a huge n (jo_malloc(-100000)) wrapped the address around, the block was accepted
    // and the top of the zone went back over the blocks in use)
    if (n > (unsigned int)(memory_zones[zone].end - (unsigned char *)block))
        return (JO_NULL);
    memory_zones[zone].high += n;
    block->zone = zone;
    block->previous_free = false;
    block->size = n;
    return (block);
}

/** @brief Check the header of a block: a size that stays in the zone, its zone or free (a buffer written past its end
 *  breaks the header of the next block)
 *  @param block Block
 *  @param zone Index of the zone
 *  @return true if the header is valid
 */
static  __jo_force_inline bool  jo_malloc_valid_block(const jo_memory_block * const block, const int zone)
{
    return (block->size >= sizeof(*block) && JO_MOD_POW2(block->size, JO_MALLOC_UNIT) == 0 &&
            block->size <= (unsigned int)(memory_zones[zone].high - (const unsigned char *)block) &&
            (block->zone == JO_BLOCK_FREE || block->zone == zone));
}

#if defined(JO_DEBUG) && defined(JO_CORE_WATCHDOG)

const void                      *__jo_memory_check(unsigned int * const previous)
{
    register int                zone;
    const jo_memory_block       *block;
    const jo_memory_block       *last;

    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
    {
        last = JO_NULL;
        block = (const jo_memory_block *)memory_zones[zone].begin;
        while ((const unsigned char *)block < memory_zones[zone].high)
        {
            if (!jo_malloc_valid_block(block, zone))
            {
                previous[0] = (unsigned int)last;
                previous[1] = last != JO_NULL ? last->size : 0;
                previous[2] = last != JO_NULL ? last->caller : 0;
                previous[3] = last != JO_NULL ? (unsigned int)(unsigned short)last->zone : 0;
                return (block);
            }
            last = block;
            block = (const jo_memory_block *)(((const unsigned char *)block) + block->size);
        }
    }
    return (JO_NULL);
}

#endif

#ifdef JO_DEBUG

/** @brief Check if the memory is used from the slave CPU or from an interrupt (a VBLANK callback): the blocks of the zones
 *  are not shared, a jo_malloc() or a jo_free() in the middle of one of the master CPU broke them (any crash later)
 *  @return true with the error (in the function that uses it) if so
 *  @remarks Before the interrupts of the engine are set (the constructors of C++), the interrupts are masked: allowed
 */
# define JO_MALLOC_WRONG_CONTEXT() \
    ((__jo_core_on_slave_cpu() && (jo_core_error("Not on the slave CPU (only the master CPU allocates)"), true)) || \
     (__jo_core_started && (__jo_core_get_sr() & JO_SH2_SR_INTERRUPT_MASK) != 0 && \
      (jo_core_error("Not in an interrupt (a VBLANK callback)"), true)))

#endif

/** @brief Write the guard of a block in use (JO_DEBUG) */
static  __jo_force_inline void  jo_malloc_set_guard(jo_memory_block * const block)
{
#ifdef JO_DEBUG
    ((unsigned int *)jo_malloc_next_block(block))[-1] = JO_MALLOC_GUARD;
#else
    (void)block;
#endif
}

/** @brief Check the guard of a block in use (JO_DEBUG)
 *  @return false with the error if the block was written past its end
 */
static  __jo_force_inline bool  jo_malloc_check_guard(const jo_memory_block * const block)
{
#ifdef JO_DEBUG
    if (((const unsigned int *)jo_malloc_next_block(block))[-1] != JO_MALLOC_GUARD)
    {
        jo_core_error("Memory corrupt: Written past the end of %x", (unsigned int)(block + 1));
        return (false);
    }
#else
    (void)block;
#endif
    return (true);
}

/** @brief Size of the block of a request
 *  @param n Bytes asked
 *  @return Block size (header included, multiple of 4), 0 if too big
 */
static  __jo_force_inline unsigned int  jo_malloc_block_size(const unsigned int n)
{
    unsigned int                        size;

    // (a huge size, a negative number given as a size: n + the header wrapped around, a block smaller than its header)
    if (n > 0xFFFFFFFFu - sizeof(jo_memory_block) - JO_MALLOC_GUARD_SIZE - JO_MALLOC_UNIT)
        return (0);
    size = (n + sizeof(jo_memory_block) + JO_MALLOC_GUARD_SIZE + JO_MALLOC_UNIT - 1) & ~(JO_MALLOC_UNIT - 1);
    return (size < JO_MALLOC_MIN_BLOCK ? JO_MALLOC_MIN_BLOCK : size);
}

/** @brief Zone of a block in use */
static  __jo_force_inline jo_memory_zone    *jo_malloc_zone_of(const jo_memory_block * const block)
{
    return (&memory_zones[block->zone]);
}

/** @brief jo_malloc() takes the slower memories first (see jo_malloc_set_slow_memory_first()) */
static bool             __jo_malloc_slow_memory_first = false;

void                    jo_malloc_set_slow_memory_first(const bool enabled)
{
    __jo_malloc_slow_memory_first = enabled;
}

/** @brief A zone searched in a pass of jo_malloc_with_behaviour(): all the zones in one pass, or the slow memories in the
 *  first pass and the high work RAM in the second one */
static  __jo_force_inline bool  jo_malloc_zone_in_pass(const int zone, const int pass)
{
    if (!__jo_malloc_slow_memory_first)
        return (pass == 0);
    return (JO_IS_PTR_IN_HIGH_WORK_RAM(memory_zones[zone].begin) == (pass != 0));
}

static jo_memory_block  *jo_malloc_in_zone(const int zone, const unsigned int n, const jo_malloc_behaviour behaviour)
{
    jo_memory_block     *block;

    // Try to reuse a freed block first
    if (behaviour != JO_FAST_ALLOCATION &&
        (block = jo_malloc_find_free_block(zone, n, behaviour == JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE)) != JO_NULL)
        return (block);
    // New block at the end of the used area
    if ((block = jo_malloc_new_block(zone, n)) != JO_NULL)
        return (block);
    // The zone is full: any freed block is fine
    return (jo_malloc_find_free_block(zone, n, false));
}

/** @brief Allocate a block (the zones in the order of the passes)
 *  @param n Block size (header included, multiple of 4)
 *  @param behaviour Allocation behaviour
 *  @return The block or JO_NULL
 */
static jo_memory_block  *jo_malloc_block(const unsigned int n, const jo_malloc_behaviour behaviour)
{
    register int        zone;
    int                 pass;
    jo_memory_block     *block;

    block = JO_NULL;
    for (JO_ZERO(pass); pass < JO_MALLOC_PASSES && block == JO_NULL; ++pass)
        for (JO_ZERO(zone); zone < __jo_memory_zone_index && block == JO_NULL; ++zone)
            if (jo_malloc_zone_in_pass(zone, pass))
                block = jo_malloc_in_zone(zone, n, behaviour);
    return (block);
}

/** @brief The block given to the caller: its guard and the code that asked for it (JO_DEBUG) */
static  __jo_force_inline void  *jo_malloc_give(jo_memory_block * const block, const void * const caller)
{
    jo_malloc_set_guard(block);
#if defined(JO_DEBUG) && defined(JO_CORE_WATCHDOG)
    block->caller = (unsigned int)caller;
#else
    (void)caller;
#endif
    return (block + 1);
}

void	                *jo_malloc_with_behaviour(unsigned int n, const jo_malloc_behaviour behaviour)
{
    jo_memory_block     *block;

#ifdef JO_DEBUG
    if (n == 0)
    {
        jo_core_error("n must be greater than zero");
        return (JO_NULL);
    }
    if (JO_MALLOC_WRONG_CONTEXT())
        return (JO_NULL);
#endif
    if ((n = jo_malloc_block_size(n)) == 0 || (block = jo_malloc_block(n, behaviour)) == JO_NULL)
        return (JO_NULL);
    return (jo_malloc_give(block, __builtin_return_address(0)));
}

void                    *jo_malloc_aligned(unsigned int n, const unsigned int alignment)
{
    jo_memory_block     *block;
    jo_memory_block     *aligned;
    jo_memory_zone      *zone;
    unsigned int        size;
    unsigned int        address;
    unsigned int        gap;

#ifdef JO_DEBUG
    if (n == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0)
    {
        jo_core_error("Bad size or alignment (a power of 2)");
        return (JO_NULL);
    }
    if (JO_MALLOC_WRONG_CONTEXT())
        return (JO_NULL);
#endif
    if ((size = jo_malloc_block_size(n)) == 0)
        return (JO_NULL);
    if (alignment <= JO_MALLOC_UNIT)
        return ((block = jo_malloc_block(size, JO_FAST_ALLOCATION)) == JO_NULL ? JO_NULL :
                jo_malloc_give(block, __builtin_return_address(0)));
    // (room for a free block before the aligned one)
    if (size > 0xFFFFFFFFu - alignment - JO_MALLOC_MIN_BLOCK ||
        (block = jo_malloc_block(size + alignment + JO_MALLOC_MIN_BLOCK, JO_FAST_ALLOCATION)) == JO_NULL)
        return (JO_NULL);
    zone = jo_malloc_zone_of(block);
    address = (unsigned int)(block + 1);
    if (JO_MOD_POW2(address, alignment) != 0)
    {
        address = (address + JO_MALLOC_MIN_BLOCK + alignment - 1) & ~(alignment - 1);
        gap = address - (unsigned int)(block + 1);
        aligned = ((jo_memory_block *)address) - 1;
        aligned->zone = block->zone;
        aligned->size = block->size - gap;
        aligned->previous_free = false;
        block->size = gap;
        jo_malloc_free_block(zone, block);
        block = aligned;
    }
    jo_malloc_trim_block(zone, block, size);
    return (jo_malloc_give(block, __builtin_return_address(0)));
}

void                    *jo_realloc(void *p, unsigned int n)
{
    jo_memory_block     *block;
    jo_memory_block     *next;
    jo_memory_zone      *zone;
    unsigned int        size;
    unsigned int        kept;
    void                *q;

    if (p == JO_NULL)
        return (n == 0 ? JO_NULL : jo_malloc_with_behaviour(n, JO_FAST_ALLOCATION));
    if (n == 0)
    {
        jo_free(p);
        return (JO_NULL);
    }
    block = ((jo_memory_block *)p) - 1;
#ifdef JO_DEBUG
    if (JO_MALLOC_WRONG_CONTEXT())
        return (JO_NULL);
    if (block->zone == JO_BLOCK_FREE || block->zone < 0 || block->zone >= __jo_memory_zone_index ||
        !jo_malloc_valid_block(block, block->zone))
    {
        jo_core_error("Bad pointer: %x", (unsigned int)p);
        return (JO_NULL);
    }
#endif
    if (!jo_malloc_check_guard(block) || (size = jo_malloc_block_size(n)) == 0)
        return (JO_NULL);
    zone = jo_malloc_zone_of(block);
    if (size > block->size)
    {
        next = jo_malloc_next_block(block);
        if ((unsigned char *)next == zone->high && size - block->size <= (unsigned int)(zone->end - zone->high))
        {
            zone->high += size - block->size;
            block->size = size;
        }
        else if ((unsigned char *)next < zone->high && next->zone == JO_BLOCK_FREE && block->size + next->size >= size)
        {
            jo_malloc_list_remove(zone, next);
            block->size += next->size;
            jo_malloc_next_block(block)->previous_free = false;
        }
        else
        {
            if ((q = jo_malloc_with_behaviour(n, JO_FAST_ALLOCATION)) == JO_NULL)
                return (JO_NULL);
            kept = block->size - sizeof(*block) - JO_MALLOC_GUARD_SIZE;
            jo_memcpy(q, p, kept < n ? kept : n);
            jo_free(p);
            return (q);
        }
    }
    jo_malloc_trim_block(zone, block, size);
    jo_malloc_set_guard(block);
    return (p);
}

void                            jo_reduce_memory_fragmentation(void)
{
    // (nothing left to do: the free blocks are merged with their neighbours in jo_free(), the last one of a zone goes
    // back to the zone)
}

void                            jo_free(const void * const p)
{
    jo_memory_block             *block;

    if (p == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Null pointer");
#endif
        return ;
    }
    block = ((jo_memory_block *)p) - 1;
#ifdef JO_DEBUG
    if (JO_MALLOC_WRONG_CONTEXT())
        return ;
    if (block->size == 0 || JO_MOD_POW2(block->size, JO_MALLOC_UNIT) != 0)
    {
        jo_core_error("Bad pointer: %x", (unsigned int)p);
        return ;
    }
    if (block->zone == JO_BLOCK_FREE)
    {
        jo_core_error("Pointer already freed: %x", (unsigned int)p);
        return ;
    }
    if (block->previous_free)
    {
        const jo_memory_block   *previous = (const jo_memory_block *)(((const unsigned char *)block) -
                                                                      ((const unsigned int *)block)[-1]);

        if (previous->zone != JO_BLOCK_FREE || jo_malloc_next_block(previous) != block)
        {
            jo_core_error("Memory corrupt: Bad block before %x", (unsigned int)p);
            return ;
        }
    }
#endif
    if (!jo_malloc_check_guard(block))
        return ;
    jo_malloc_free_block(jo_malloc_zone_of(block), block);
}

/** @brief The zone is in the memory asked */
static  __jo_force_inline bool  jo_malloc_zone_in_memory(const int zone, const jo_malloc_memory memory)
{
    if (memory == JO_MALLOC_ALL_MEMORY)
        return (true);
    return (JO_IS_PTR_IN_HIGH_WORK_RAM(memory_zones[zone].begin) == (memory == JO_MALLOC_HIGH_WORK_RAM));
}

unsigned int            jo_malloc_largest_free_block(const jo_malloc_memory memory)
{
    register int        zone;
    unsigned int        largest;
    unsigned int        size;
    jo_memory_block     *block;

    JO_ZERO(largest);
    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
    {
        if (!jo_malloc_zone_in_memory(zone, memory))
            continue;
        size = (unsigned int)(memory_zones[zone].end - memory_zones[zone].high);
        if (size > largest)
            largest = size;
        if (memory_zones[zone].classes == 0)
            continue;
        for (block = memory_zones[zone].free_blocks[jo_malloc_log2(memory_zones[zone].classes)]; block != JO_NULL;
             block = jo_malloc_links(block)->next)
            if (block->size > largest)
                largest = block->size;
    }
    if (largest < JO_MALLOC_MIN_BLOCK)
        return (0);
    return (largest - sizeof(jo_memory_block) - JO_MALLOC_GUARD_SIZE);
}

void                    jo_malloc_walk(const jo_malloc_walker walker, void * const user)
{
    register int        zone;
    jo_memory_block     *block;
    const void          *caller;

    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
        for (block = (jo_memory_block *)memory_zones[zone].begin; (unsigned char *)block < memory_zones[zone].high;
             block = jo_malloc_next_block(block))
        {
            if (!jo_malloc_valid_block(block, zone))
                break;
#if defined(JO_DEBUG) && defined(JO_CORE_WATCHDOG)
            caller = block->zone == JO_BLOCK_FREE ? JO_NULL : (const void *)block->caller;
#else
            caller = JO_NULL;
#endif
            walker(block + 1, block->size - sizeof(*block) - (block->zone == JO_BLOCK_FREE ? 0 : JO_MALLOC_GUARD_SIZE),
                   block->zone != JO_BLOCK_FREE, caller, user);
        }
}

bool                    jo_malloc_check(void)
{
    register int        zone;
    unsigned int        k;
    unsigned int        free_count;
    unsigned int        listed;
    bool                previous_free;
    jo_memory_zone      *z;
    jo_memory_block     *block;
    jo_memory_block     *previous;

    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
    {
        z = &memory_zones[zone];
        JO_ZERO(free_count);
        previous_free = false;
        previous = JO_NULL;
        for (block = (jo_memory_block *)z->begin; (unsigned char *)block < z->high; block = jo_malloc_next_block(block))
        {
            if (!jo_malloc_valid_block(block, zone) || block->size < JO_MALLOC_MIN_BLOCK ||
                (block->previous_free != 0) != previous_free ||
                (previous_free && ((unsigned int *)block)[-1] != ((unsigned int)block - (unsigned int)previous)))
                return (false);
            if (block->zone == JO_BLOCK_FREE)
            {
                if (previous_free || (unsigned char *)jo_malloc_next_block(block) >= z->high)
                    return (false);
                ++free_count;
            }
#ifdef JO_DEBUG
            else if (!jo_malloc_check_guard(block))
                return (false);
#endif
            previous_free = block->zone == JO_BLOCK_FREE;
            previous = block;
        }
        if ((unsigned char *)block != z->high || z->high > z->end)
            return (false);
        JO_ZERO(listed);
        for (k = 0; k < JO_MALLOC_CLASSES; ++k)
        {
            if ((z->free_blocks[k] != JO_NULL) != ((z->classes & (1u << k)) != 0))
                return (false);
            for (previous = JO_NULL, block = z->free_blocks[k]; block != JO_NULL;
                 previous = block, block = jo_malloc_links(block)->next)
            {
                if ((unsigned char *)block < z->begin || (unsigned char *)block >= z->high ||
                    block->zone != JO_BLOCK_FREE || jo_malloc_class(block->size) != k ||
                    jo_malloc_links(block)->previous != previous || ++listed > free_count)
                    return (false);
            }
        }
        if (listed != free_count)
            return (false);
    }
    return (true);
}

bool                    jo_arena_create(jo_arena * const arena, const unsigned int size, const jo_malloc_behaviour behaviour)
{
    arena->begin = (unsigned char *)jo_malloc_with_behaviour(size, behaviour);
    arena->current = arena->begin;
    arena->end = arena->begin != JO_NULL ? arena->begin + size : JO_NULL;
    return (arena->begin != JO_NULL);
}

void                    *jo_arena_alloc(jo_arena * const arena, const unsigned int n)
{
    unsigned char       *p;
    const unsigned int  size = (n + JO_MALLOC_UNIT - 1) & ~(JO_MALLOC_UNIT - 1);

    if (size < n || size > (unsigned int)(arena->end - arena->current))
        return (JO_NULL);
    p = arena->current;
    arena->current += size;
    return (p);
}

void                    jo_arena_release(jo_arena * const arena, const void * const mark)
{
#ifdef JO_DEBUG
    if ((const unsigned char *)mark < arena->begin || (const unsigned char *)mark > arena->current)
    {
        jo_core_error("Bad arena mark: %x", (unsigned int)mark);
        return ;
    }
#endif
    arena->current = (unsigned char *)mark;
}

void                    jo_arena_destroy(jo_arena * const arena)
{
    if (arena->begin != JO_NULL)
        jo_free(arena->begin);
    arena->begin = JO_NULL;
    arena->current = JO_NULL;
    arena->end = JO_NULL;
}

int                     jo_memory_usage_percent(void)
{
    register int        zone;
    unsigned int        mem_total;
    unsigned int        mem_free;
    jo_memory_block     *block;

    JO_ZERO(mem_total);
    JO_ZERO(mem_free);
    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
    {
        mem_total += memory_zones[zone].end - memory_zones[zone].begin;
        if (memory_zones[zone].high < memory_zones[zone].end)
            mem_free += memory_zones[zone].end - memory_zones[zone].high;
        block = (jo_memory_block *)memory_zones[zone].begin;
        while ((unsigned char *)block < memory_zones[zone].high)
        {
            // A broken header: the blocks after it are not counted (shown by the error screens: they read it, a crash there
            // hid the error)
            if (!jo_malloc_valid_block(block, zone))
                break;
            if (block->zone == JO_BLOCK_FREE)
                mem_free += block->size;
            block = (jo_memory_block *)(((unsigned char *)block) + block->size);
        }
    }
    return (JO_PERCENT_USED(mem_total, mem_free));
}

int                     jo_memory_fragmentation(void)
{
    register int        zone;
    unsigned int        fragment;
    jo_memory_block     *block;

    JO_ZERO(fragment);
    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
    {
        block = (jo_memory_block *)memory_zones[zone].begin;
        while ((unsigned char *)block < memory_zones[zone].high)
        {
#ifdef JO_DEBUG
            if (block->size == 0 || JO_MOD_POW2(block->size, JO_MALLOC_UNIT) != 0)
            {
                jo_core_error("Memory corrupt: Block size is null");
                break;
            }
#endif
            block = (jo_memory_block *)(((unsigned char *)block) + block->size);
            ++fragment;
        }
    }
    return fragment;
}

/*
** END OF FILE
*/
