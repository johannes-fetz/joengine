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

#define JO_BLOCK_FREE           (~0)
/** @brief The searches of jo_malloc_with_behaviour(): the slow memories, then the high work RAM */
#define JO_MALLOC_PASSES        (2)

typedef struct
{
    short           zone;
    /** @brief The previous block is free: its size is in its last word (the free blocks are merged with it in jo_free()) */
    unsigned short  previous_free;
    unsigned int    size;
#if defined(JO_DEBUG) && defined(JO_CORE_WATCHDOG)
    // (diagnostic: the code that asked for the block, see __jo_memory_check())
    unsigned int    caller;
#endif
}                   jo_memory_block;

static int __jo_memory_zone_index = 0;

typedef struct
{
    unsigned char       *begin;
    unsigned char       *high;
    unsigned char       *end;
    unsigned char       *first_free;    // A block at or before the first free block of the zone (the search of a free
                                        // block starts there: from the start, it went through all the blocks in use, about
                                        // 2 % of the loading of a level of a 3D game)
    unsigned int        free_size_bound;// Every free block of the zone is smaller: a bigger request skips the search (it
                                        // went through more than 1000 blocks of the low work RAM in the loading of a track)
}                       jo_memory_zone;

static jo_memory_zone   memory_zones[JO_MALLOC_MAX_MEMORY_ZONE];

void                    jo_add_memory_zone(unsigned char *ptr, unsigned int size_in_bytes)
{
#ifdef JO_DEBUG
    if (__jo_memory_zone_index >= JO_MALLOC_MAX_MEMORY_ZONE)
    {
        jo_core_error("Too many memory zone");
        return ;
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
    memory_zones[__jo_memory_zone_index].begin = ptr;
    memory_zones[__jo_memory_zone_index].high = ptr;
    memory_zones[__jo_memory_zone_index].first_free = ptr;
    memory_zones[__jo_memory_zone_index].end = ptr + size_in_bytes;
    memory_zones[__jo_memory_zone_index].free_size_bound = 0;
    // (not cleared: a block given again after jo_free() kept its content anyway. The samples and the test ROM give the
    // same results with zones filled with 0xA5 at start; clearing the low work RAM took time at each boot)
    ++__jo_memory_zone_index;
}

static  __jo_force_inline jo_memory_block    *jo_malloc_next_block(const jo_memory_block * const block)
{
    return ((jo_memory_block *)(((unsigned char *)block) + block->size));
}

/** @brief Mark a block free (not the last one of its zone): its size in its last word, the flag of the next block, the
 *  bound of the free blocks of the zone
 *  @param zone Memory zone
 *  @param block Block
 */
static  __jo_force_inline void  jo_malloc_set_free(jo_memory_zone * const zone, jo_memory_block * const block)
{
    jo_memory_block             *next;

    block->zone = JO_BLOCK_FREE;
    next = jo_malloc_next_block(block);
    ((unsigned int *)next)[-1] = block->size;
    next->previous_free = true;
    if (block->size >= zone->free_size_bound)
        zone->free_size_bound = block->size + sizeof(int);
}

/** @brief Merge a free block with the next free blocks of its zone
 *  @param zone Memory zone
 *  @param block Free block
 *  @return false if the block was the last block of the zone (it is given back to the zone)
 */
static bool             jo_malloc_merge_free_blocks(jo_memory_zone * const zone, jo_memory_block * const block)
{
    jo_memory_block     *next;

    next = jo_malloc_next_block(block);
    while ((unsigned char *)next < zone->high && next->zone == JO_BLOCK_FREE)
    {
        block->size += next->size;
        next = jo_malloc_next_block(block);
    }
    if ((unsigned char *)next >= zone->high)
    {
        zone->high = (unsigned char *)block;
        return (false);
    }
    jo_malloc_set_free(zone, block);
    return (true);
}

/** @brief Find a free block in a zone
 *  @param zone Zone index
 *  @param n Block size (header included, multiple of 4)
 *  @param same_size Only reuse a block with the same size
 *  @return The block or JO_NULL
 *  @remarks The adjacent free blocks are merged and a bigger block is split
 */
static jo_memory_block  *jo_malloc_find_free_block(const int zone, const unsigned int n, const bool same_size)
{
    jo_memory_block     *block;
    jo_memory_block     *remaining;
    jo_memory_block     *first;
    unsigned int        largest;

    if (n >= memory_zones[zone].free_size_bound)
        return (JO_NULL);
    // (the blocks before first_free are in use: the same block found as a search from the start)
    first = JO_NULL;
    JO_ZERO(largest);
    block = (jo_memory_block *)memory_zones[zone].first_free;
    while ((unsigned char *)block < memory_zones[zone].high)
    {
#ifdef JO_DEBUG
        if (block->size == 0 || JO_MOD_POW2(block->size, 4) != 0)
        {
            jo_core_error("Memory corrupt: Block size is null");
            return (JO_NULL);
        }
#endif
        if (block->zone == JO_BLOCK_FREE)
        {
            if (first == JO_NULL)
                first = block;
            if (!jo_malloc_merge_free_blocks(&memory_zones[zone], block))
            {
                // (given back to the zone: no free block after it)
                memory_zones[zone].first_free = first == block ? memory_zones[zone].high : (unsigned char *)first;
                memory_zones[zone].free_size_bound = largest != 0 ? largest + sizeof(int) : 0;
                return (JO_NULL);
            }
            if (block->size == n || (!same_size && block->size >= n))
            {
                // (the first free block is this one or its remaining part)
                if (first == block)
                    memory_zones[zone].first_free = (unsigned char *)block;
                // Split the block if the remaining part can hold another block
                if (block->size >= n + sizeof(*block) + sizeof(int))
                {
                    remaining = (jo_memory_block *)(((unsigned char *)block) + n);
                    remaining->size = block->size - n;
                    remaining->previous_free = false;
                    block->size = n;
                    jo_malloc_set_free(&memory_zones[zone], remaining);
                }
                else
                    jo_malloc_next_block(block)->previous_free = false;
                block->zone = zone;
                return (block);
            }
            if (block->size > largest)
                largest = block->size;
        }
        block = (jo_memory_block *)(((unsigned char *)block) + block->size);
    }
    memory_zones[zone].first_free = first != JO_NULL ? (unsigned char *)first : memory_zones[zone].high;
    memory_zones[zone].free_size_bound = largest != 0 ? largest + sizeof(int) : 0;
    return (JO_NULL);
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
    return (block->size >= sizeof(*block) && JO_MOD_POW2(block->size, 4) == 0 &&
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
 */
# define JO_MALLOC_WRONG_CONTEXT() \
    ((__jo_core_on_slave_cpu() && (jo_core_error("Not on the slave CPU (only the master CPU allocates)"), true)) || \
     ((__jo_core_get_sr() & JO_SH2_SR_INTERRUPT_MASK) != 0 && (jo_core_error("Not in an interrupt (a VBLANK callback)"), true)))

#endif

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
    if ((block = jo_malloc_find_free_block(zone, n, false)) != JO_NULL)
        return (block);
    // The last freed blocks may have been given back to the zone by jo_malloc_find_free_block()
    return (jo_malloc_new_block(zone, n));
}

void	                *jo_malloc_with_behaviour(unsigned int n, const jo_malloc_behaviour behaviour)
{
    register int        zone;
    int                 pass;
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
    // (a huge size, a negative number given as a size: n + the header wrapped around, a block smaller than its header)
    if (n > 0xFFFFFFFFu - sizeof(*block) - 3)
        return (JO_NULL);
    n += sizeof(*block);
    while (JO_MOD_POW2(n, 4))
        ++n;
    block = JO_NULL;
    for (JO_ZERO(pass); pass < JO_MALLOC_PASSES && block == JO_NULL; ++pass)
        for (JO_ZERO(zone); zone < __jo_memory_zone_index && block == JO_NULL; ++zone)
            if (jo_malloc_zone_in_pass(zone, pass))
                block = jo_malloc_in_zone(zone, n, behaviour);
    if (block == JO_NULL)
        return (JO_NULL);
#if defined(JO_DEBUG) && defined(JO_CORE_WATCHDOG)
    {
        const void              *caller = __builtin_return_address(0);

        block->caller = (unsigned int)caller;
    }
#endif
    return (block + 1);
}

void                            jo_reduce_memory_fragmentation(void)
{
    register int                zone;
    unsigned char               *ptr;
    jo_memory_block             *block;
    jo_memory_block             *last_free_block;

    for (JO_ZERO(zone); zone < __jo_memory_zone_index; ++zone)
    {
        ptr = memory_zones[zone].begin;
        last_free_block = JO_NULL;
        while (ptr < memory_zones[zone].high)
        {
            block = (jo_memory_block *)ptr;
            if (block->zone != JO_BLOCK_FREE)
                last_free_block = JO_NULL;
            if (block->zone == JO_BLOCK_FREE && last_free_block == JO_NULL)
                last_free_block = block;
            ptr += block->size;
        }
        if (last_free_block != JO_NULL)
            memory_zones[zone].high = (unsigned char *)last_free_block;
        if (memory_zones[zone].first_free > memory_zones[zone].high)
            memory_zones[zone].first_free = memory_zones[zone].high;
    }
}

inline void                     jo_free(const void * const p)
{
    jo_memory_block             *block;
    jo_memory_block             *previous;
    jo_memory_zone              *zone;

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
    if (block->size == 0 || JO_MOD_POW2(block->size, 4) != 0)
    {
        jo_core_error("Bad pointer: %x", (unsigned int)p);
        return ;
    }
    if (block->zone == JO_BLOCK_FREE)
    {
        jo_core_error("Pointer already freed: %x", (unsigned int)p);
        return ;
    }
#endif
    zone = &memory_zones[block->zone];
    block->zone = JO_BLOCK_FREE;
    if (block->previous_free)
    {
        previous = (jo_memory_block *)(((unsigned char *)block) - ((unsigned int *)block)[-1]);
#ifdef JO_DEBUG
        if (previous->zone != JO_BLOCK_FREE || jo_malloc_next_block(previous) != block)
        {
            jo_core_error("Memory corrupt: Bad previous block: %x", (unsigned int)p);
            return ;
        }
#endif
        previous->size += block->size;
        block = previous;
    }
    if ((unsigned char *)block < zone->first_free)
        zone->first_free = (unsigned char *)block;
    // Merged with the previous and the next free blocks, or given back to the zone if it's the last block
    jo_malloc_merge_free_blocks(zone, block);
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
            if (block->size == 0 || JO_MOD_POW2(block->size, 4) != 0)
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
