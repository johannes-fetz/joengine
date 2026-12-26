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
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/image.h"
#include "jo/math.h"
#include "jo/colors.h"
#include "jo/vdp2.h"
#include "jo/mode7.h"
#include "internal/vdp2.h"

/** @brief Size of the line buffer (maximum output width) */
# define JO_MODE7_LINE_BUFFER_SIZE     (1024)
/** @brief Tiles read without a multiplication per pixel (see jo_do_mode7_floor()) */
# define JO_MODE7_SCALED_TILE_MAX_SIZE (1 << 22)

static unsigned short * __mode7_buffer = JO_NULL;

/** @brief Free the cache of the previous initialization if the output height changed
 *  @param params Mode7 parameters
 *  @param height New output height
 */
static void     jo_mode7_check_cache_size(jo_mode7 * const params, const unsigned short height)
{
    if (params->__cache.output_height != height)
        jo_free_mode7(params);
}

static bool     jo_common_init_mode7(jo_mode7 * const params, const unsigned short tile_width, const unsigned short tile_height)
{
    int         screen_y;
    int         fconst_zy;

    // (a negative horizon wrote before the tables, a scale of 0 divides by 0)
    if (params->horizon < 0 || params->scale_x == 0)
    {
#ifdef JO_DEBUG
        jo_core_error("Wrong horizon (%d) or scale_x (%d)", (int)params->horizon, (int)params->scale_x);
#endif
        return (false);
    }
    if (params->__cache.output_width > JO_MODE7_LINE_BUFFER_SIZE)
    {
#ifdef JO_DEBUG
        jo_core_error("Output too wide (max=%d)", JO_MODE7_LINE_BUFFER_SIZE);
#endif
        return (false);
    }
    if (__mode7_buffer == JO_NULL)
        // 2 line buffers: a line is copied by the DMA controller while the next one is computed
        __mode7_buffer = jo_malloc(2 * JO_MODE7_LINE_BUFFER_SIZE * sizeof(*__mode7_buffer));
    if (__mode7_buffer == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory #1");
#endif
        return (false);
    }
    params->__cache.tile_mask_x = tile_width - 1;
    params->__cache.tile_mask_y = tile_height - 1;
    params->__cache.output_width_sizeof = params->__cache.output_width * sizeof(*params->__cache.output);
    params->__cache.output_width_div2 = JO_DIV_BY_2(params->__cache.output_width);
    if (params->__cache.distance == JO_NULL)
        params->__cache.distance = jo_malloc(params->__cache.output_height * sizeof(*params->__cache.distance));
    if (params->__cache.distance == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory #2");
#endif
        return (false);
    }
    if (params->__cache.line_dy == JO_NULL)
        params->__cache.line_dy = jo_malloc(params->__cache.output_height * sizeof(*params->__cache.line_dy));
    if (params->__cache.line_dy == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory #3");
#endif
        return (false);
    }
    fconst_zy = JO_MULT_BY_1024(params->space_z * params->scale_y);
    for (screen_y = params->horizon; screen_y < params->__cache.output_height; ++screen_y)
    {
        if (screen_y == 0)
            params->__cache.distance[screen_y] = fconst_zy;
        else
            params->__cache.distance[screen_y] = jo_int_div(fconst_zy, screen_y);
        params->__cache.line_dy[screen_y] = jo_int_div(params->__cache.distance[screen_y], params->scale_x);
    }
    return (true);
}

void            jo_update_screen_output_coord_for_mode7(jo_mode7 * const params)
{
    params->__cache.output_y_start = params->horizon + params->output_top;
    params->__cache.output = ((unsigned short *)JO_VDP2_VRAM_A0 + params->__cache.output_y_start * JO_VDP2_WIDTH) + params->output_left;
}

bool        jo_init_mode7_for_screen_output(jo_mode7 * const params, const unsigned short tile_width, const unsigned short tile_height)
{
    // (the output: the NBG1 bitmap, allocated at its first use)
    if (!__jo_vdp2_reserve_nbg1_bitmap())
        return (false);
    jo_mode7_check_cache_size(params, __jo_screen.background_height);
    params->__cache.output_width = __jo_screen.background_width;
    params->__cache.output_height = __jo_screen.background_height;
    params->__cache.output_y_start = params->horizon + params->output_top;
    params->__cache.output = ((unsigned short *)JO_VDP2_VRAM_A0 + params->__cache.output_y_start * JO_VDP2_WIDTH) + params->output_left;
    params->__cache.output_line_width = JO_VDP2_WIDTH;
    return (jo_common_init_mode7(params, tile_width, tile_height));
}

bool        jo_init_mode7_for_image_output(jo_mode7 *const params, const unsigned short tile_width, const unsigned short tile_height, jo_img * const output_image)
{
    jo_mode7_check_cache_size(params, output_image->height);
    params->__cache.output_width = output_image->width;
    params->__cache.output_height = output_image->height;
    params->__cache.output_line_width = output_image->width;
    if (output_image->data == JO_NULL)
        output_image->data = jo_malloc(output_image->width * output_image->height * sizeof(*output_image->data));
    if (output_image->data == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory");
#endif
        return (false);
    }
    params->__cache.output_y_start = params->horizon + params->output_top;
    params->__cache.output = output_image->data + params->__cache.output_y_start * output_image->width;
    return (jo_common_init_mode7(params, tile_width, tile_height));
}

void        jo_free_mode7(jo_mode7 * const params)
{
    if (params->__cache.line_dy != JO_NULL)
    {
        jo_free(params->__cache.line_dy);
        params->__cache.line_dy = JO_NULL;
    }
    if (params->__cache.distance != JO_NULL)
    {
        jo_free(params->__cache.distance);
        params->__cache.distance = JO_NULL;
    }
}

void                jo_do_mode7_floor(const jo_img * const tile, const int cam_x, const int cam_y, const jo_mode7 * const params)
{
    register int    output_y;
    int             fspace_y;
    register int    i;
    unsigned short  *tile_ptr;
    unsigned short  *dst;
    unsigned short  *buffer;
    int             dy;
    // (in the tile, the horizontal of the screen is its y (rows), the depth its x (columns))
    const int       cam_x_fixed_value = JO_MULT_BY_1024(cam_x);
    // Local copies: the stores in the line buffer could alias the cache fields (they would be reloaded for each pixel)
    const int       width = params->__cache.output_width;
    const int       tile_width = tile->width;
    const unsigned int tile_mask_y = params->__cache.tile_mask_y;
    const unsigned int row_size = (unsigned int)tile_width * sizeof(*tile->data);
    const unsigned int row_mask = tile_mask_y * row_size;
    // (the offsets in 10 bits of fraction: modulo 2^32, exact while the tile is smaller than 2^22 bytes)
    const bool      scaled = JO_IS_POW2(tile_width) && (unsigned int)tile->height * row_size <= JO_MODE7_SCALED_TILE_MAX_SIZE;

    // (the hidden bitmap of the double buffer of NBG1, see jo_vdp2_enable_nbg1_double_buffer())
    dst = __jo_vdp2_nbg1_draw_address(params->__cache.output);
    for (output_y = params->__cache.output_y_start; output_y < params->__cache.output_height; ++output_y)
    {
        // The copy of this buffer (2 lines before) is finished: jo_dma_copy_async() waits for the previous copy
        buffer = __mode7_buffer + (output_y & 1) * JO_MODE7_LINE_BUFFER_SIZE;
        dy = params->__cache.line_dy[output_y];
        fspace_y = cam_x_fixed_value - params->__cache.output_width_div2 * dy;
        tile_ptr = tile->data + ((cam_y + JO_DIV_BY_1024(params->__cache.distance[output_y])) & params->__cache.tile_mask_x);
        if (scaled)
        {
            // (y multiplied by the size of a row of the tile: the offset of the texel without a multiplication)
            unsigned int    offset = (unsigned int)fspace_y * row_size;
            const unsigned int step = (unsigned int)dy * row_size;
            const unsigned char * const rows = (const unsigned char *)tile_ptr;

            #pragma GCC unroll 4
            for (JO_ZERO(i); i < width; ++i)
            {
                buffer[i] = *(const unsigned short *)(rows + ((offset >> 10) & row_mask));
                offset += step;
            }
        }
        else
        {
            #pragma GCC unroll 4
            for (JO_ZERO(i); i < width; ++i)
            {
                // Unsigned shift: 2 instructions instead of a call to the libgcc (same result after the mask)
                buffer[i] = *(tile_ptr + (((unsigned int)fspace_y >> 10) & tile_mask_y) * tile_width);
                fspace_y += dy;
            }
        }
        jo_dma_copy_async(buffer, dst, params->__cache.output_width_sizeof);
        dst += params->__cache.output_line_width;
    }
    jo_dma_wait();
}

/*
** END OF FILE
*/
