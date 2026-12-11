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
/** @file internal/vdp2_malloc.h
 *  @author Johannes Fetz
 *
 *  @brief VDP2 memory allocation: internal functions of the engine (see jo/vdp2_malloc.h)
 *  @warning Not part of the API: only for the source files of the engine (included after jo/vdp2_malloc.h). The games
 *  include jo/jo.h, which doesn't include this file
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_VDP2_MALLOC_H__
# define __JO_INTERNAL_VDP2_MALLOC_H__

/** @brief Whether jo_vdp2_malloc() would return the start of the bank A0 for n bytes (bitmap, line scroll, cells)
 *  @param n Size in bytes
 *  @return true if the next allocation of n bytes there is at JO_VDP2_VRAM_A0
 */
bool                            __jo_vdp2_a0_start_is_free(const unsigned int n);

/** @brief jo_vdp2_malloc() without the error message of JO_DEBUG when the memory is full: a try (the glows try their
 *  largest set of cells first, then smaller ones)
 *  @param usage The usage of the block
 *  @param n Size in bytes
 *  @return The block, JO_NULL if the memory is full
 */
void                            *__jo_vdp2_malloc_try(const jo_vdp2_ram_usage usage, const unsigned int n);

/** @brief A block at the start of a bank (a bitmap of NBG0 or NBG1 starts at the start of a bank: A0, A1, B0), after
 *  the blocks already allocated (the space before the start of the bank is in the block). Without error message
 *  @param n Size in bytes (it can go over the next banks)
 *  @return The block (free it with jo_vdp2_free()), JO_NULL if no bank is free
 */
void                            *__jo_vdp2_malloc_bank(const unsigned int n);

/** @brief The banks B0 and B1 whole (the second bitmap of NBG1, see jo_vdp2_enable_nbg1_double_buffer()). Without error
 *  message
 *  @return B0 (free B0 and B1 with jo_vdp2_free()), JO_NULL if a block is in B0 or B1 (the font of jo_printf())
 */
void                            *__jo_vdp2_malloc_b_banks(void);

/** @brief jo_vdp2_malloc() in the bank B0 first when the block near is there (the map of a screen in the bank of its cells)
 *  @param usage The usage of the block
 *  @param n Size in bytes
 *  @param near Another block (JO_NULL: jo_vdp2_malloc())
 *  @return The block, JO_NULL if the memory is full
 */
void                            *__jo_vdp2_malloc_near(const jo_vdp2_ram_usage usage, const unsigned int n, const void * const near);

/** @brief Free the palettes of the color RAM from a palette (see jo_palette_free_from())
 *  @param palette_id The first palette freed (the first one of the game at least)
 */
void                            __jo_vdp2_free_palettes_from(int palette_id);

/** @brief Called when palettes are freed, JO_NULL: none. Set by the modules that keep a block of the color RAM they
 *  created, when they create it (the glows of the 3D)
 *  @param palette_id First palette freed
 */
extern void                     (*__jo_vdp2_palettes_freed)(const int palette_id);

/** @brief The last palette created (see jo_create_palette()) */
extern int                      __jo_current_palette_id;

/** @brief The palettes of 256 colors of the color RAM mode (see jo_vdp2_set_color_ram_mode()): jo_create_palette() gives
 *  no more */
extern int                      __jo_vdp2_palette_count;

/** @brief The screens displayed by the VDP2 (JO_NBG0_SCREEN...: the bank B0 takes the blocks of the full banks only without
 *  the rotation screen, see jo_vdp2_malloc()) */
extern unsigned int             __jo_vdp2_displayed_screens;

#endif /* !__JO_INTERNAL_VDP2_MALLOC_H__ */

/*
** END OF FILE
*/
