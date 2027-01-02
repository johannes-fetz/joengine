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
/** @file smooth_camera.c
 *  @author Johannes Fetz
 *
 *  @brief Smooth camera: the image of the 3D slides at each field between 2 images (see jo/smooth_camera.h)
 */

#ifdef JO_COMPILE_WITH_3D_SUPPORT

#include <stdbool.h>
#include "jo/jo.h"
#include "internal/core.h"
#include "internal/vdp1_command_pipeline.h"
#include "internal/vdp2.h"
#include "internal/3d.h"

/** @brief Images remembered between their drawing and their display (a power of 2) */
# define IMAGES                 (8)
# define IMAGE_OF_FRAME(TAG)    (&images[(TAG) & (IMAGES - 1)])
/** @brief The width of the image is a multiple of 8 (the erase of the VDP1): the margin a multiple of 4 */
# define MARGIN_STEP            (4)
/** @brief The mean of x * x over a width W centered on 0 is W * W / 12 (see jo_3d_smooth_camera_begin()) */
# define MEAN_SQUARE_DIVISOR    (12)

/** @brief An image of the 3D (written by the frame, read by the VBLANK) */
typedef struct
{
    unsigned int                tag;                // Number of its frame
    jo_angle                    yaw;
    jo_fixed                    distance;           // Pixels of slide for a tangent of 1
    bool                        used;
}                               view_image;

static view_image               images[IMAGES];
static bool                     running = false;
static bool                     in_image = false;
static int                      current_margin = 0;
static int                      vblank_event = -1;
static bool                     rbg0_was_displayed;
static jo_smooth_camera_input   input_function = JO_NULL;
static jo_smooth_camera_background background_function = JO_NULL;
/** @brief The image displayed: the number of its frame, the fields since its first one, the fields that the image before lasted */
static unsigned int             shown_tag = 0;
static int                      shown_fields = 0;
static int                      last_duration = 1;
#ifdef JO_PC
/** @brief The pictures between 2 frames are drawn by the computer: nothing slides, the functions of the game are still called */
static bool                     replaced = false;
static int                      asked_margin = 0;
#endif

/** @brief How far the view turned since the image was drawn (the angle of the next image: drawn when this one is displayed) */
static short                    turned_since(const view_image * const image)
{
    const view_image            *next;
    int                         turned;

    if (input_function != JO_NULL)
        return ((short)(input_function() - image->yaw));
    next = IMAGE_OF_FRAME(image->tag + 1);
    if (!next->used || next->tag != image->tag + 1)
        return (0);
    turned = (short)(next->yaw - image->yaw);
    if (shown_fields >= last_duration)
        return ((short)turned);
    return ((short)jo_int_div(turned * shown_fields, last_duration));
}

static void                     each_field(void)
{
    const view_image            *image;
    jo_fixed                    slide = 0;
    jo_fixed                    most;
    unsigned int                tag;
    short                       turned;

    ++shown_fields;
    if (__jo_vdp1_displayed_frame_changed(&tag))
    {
        last_duration = JO_MAX(shown_fields, 1);
        JO_ZERO(shown_fields);
        shown_tag = tag;
    }
    image = IMAGE_OF_FRAME(shown_tag);
    if (!image->used || image->tag != shown_tag)
    {
        if (input_function != JO_NULL)
            input_function();
    }
    else
    {
        turned = turned_since(image);
        // (a turn of a quarter or more: a cut, its tangent has no meaning)
        if (JO_ABS((int)turned) >= JO_DEG_TO_ANGLE(90))
            JO_ZERO(turned);
        most = jo_int2fixed(current_margin);
        slide = JO_CLAMP(jo_fixed_mult(image->distance, jo_tan_angle((jo_angle)turned)), -most, most);
#ifdef JO_PC
        if (replaced)
            JO_ZERO(turned);
#endif
        if (background_function != JO_NULL)
            background_function((jo_angle)(image->yaw + turned));
    }
#ifdef JO_PC
    if (replaced)
        return;
#endif
    // (the image starts at the left of its margin)
    jo_vdp2_rotate_frame_buffer(0, JO_FIXED_1, 0, 0, -jo_int2fixed(current_margin) - slide, 0);
    __jo_vdp2_commit_in_vblank();
}

bool                            jo_3d_smooth_camera_enable(const int margin)
{
    const int                   rounded = (margin + MARGIN_STEP - 1) & ~(MARGIN_STEP - 1);

#ifdef JO_PC
    asked_margin = margin;
    if (running && replaced != __jo_pc_turns_smoothly())
        jo_3d_smooth_camera_disable();
    replaced = __jo_pc_turns_smoothly();
    if (replaced)
    {
        if (!running)
        {
            jo_memset(images, 0, sizeof(images));
            vblank_event = jo_core_add_vblank_callback(each_field);
            running = true;
        }
        return (true);
    }
#endif
    if (__jo_screen.hires || __jo_screen.interlace || rounded < 0 || jo_core_get_screen_width() + 2 * rounded > JO_VDP1_FB_WIDTH ||
        jo_3d_transparency_is_running() || jo_3d_render_to_image_get() != JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Smooth camera: margin %d not possible here", margin);
#endif
        return (false);
    }
    if (!running)
    {
        if (!jo_vdp2_enable_frame_buffer_rotation())
        {
#ifdef JO_DEBUG
            jo_core_error("Smooth camera: out of VDP2 memory");
#endif
            return (false);
        }
        jo_memset(images, 0, sizeof(images));
        rbg0_was_displayed = (jo_get_displayed_screens() & JO_RBG0_SCREEN) != 0;
        __jo_vdp2_release_rotation_banks(true);
        jo_set_displayed_screens(jo_get_displayed_screens() | JO_RBG0_SCREEN);
        vblank_event = jo_core_add_vblank_callback(each_field);
        running = true;
    }
    current_margin = rounded;
    __jo_vdp1_set_extra_width(2 * rounded);
    return (true);
}

void                            jo_3d_smooth_camera_disable(void)
{
    if (!running)
        return;
    jo_3d_smooth_camera_end();
    running = false;
    jo_core_remove_vblank_callback(vblank_event);
#ifdef JO_PC
    if (replaced)
        return;
#endif
    __jo_vdp1_set_extra_width(0);
    JO_ZERO(current_margin);
    jo_vdp2_disable_frame_buffer_rotation();
    __jo_vdp2_release_rotation_banks(false);
    if (!rbg0_was_displayed)
        jo_set_displayed_screens(jo_get_displayed_screens() & ~JO_RBG0_SCREEN);
}

int                             jo_3d_smooth_camera_get_margin(const jo_angle turn, const int fields)
{
    const int                   angle = turn * fields;
    int                         pixels;

    if (angle >= JO_DEG_TO_ANGLE(45))
        return (JO_3D_SMOOTH_CAMERA_MAX_MARGIN);
    pixels = jo_fixed2int(jo_fixed_mult(jo_3d_get_projection_distance(), jo_tan_angle((jo_angle)angle))) + MARGIN_STEP;
    // (the slide is the mean move over the screen, more than the one of its middle: 1/8 more)
    pixels += pixels / 8;
    return (JO_MIN(pixels & ~(MARGIN_STEP - 1), JO_3D_SMOOTH_CAMERA_MAX_MARGIN));
}

/** @brief The width of the screen for the 3D (its tests of what is out of the view, its projections) */
static void                     set_3d_width(const int width)
{
    __jo_screen.width = (short)width;
    __jo_screen.width_2 = (short)JO_DIV_BY_2(width);
    __jo_3d_screen_width_changed();
}

void                            jo_3d_smooth_camera_begin(const jo_angle yaw, const jo_angle pitch)
{
    const jo_fixed              distance = jo_3d_get_projection_distance();
    const int                   width = jo_core_get_screen_width();
    view_image                  *image;
    unsigned int                sr;

    if (!running || in_image)
        return;
#ifdef JO_PC
    if (replaced != __jo_pc_turns_smoothly())       // (the setting has changed)
        jo_3d_smooth_camera_enable(asked_margin);
#endif
    in_image = true;
    image = IMAGE_OF_FRAME(__jo_vdp1_frame_tag());
    sr = __jo_core_disable_interrupts();
    image->tag = __jo_vdp1_frame_tag();
    image->yaw = yaw;
    // A turn moves the sides of the image faster than its middle, 1 + (x / distance)^2 times: the slide is the mean over the
    // screen. Looking up or down, the image moves less
    image->distance = jo_fixed_mult(distance + jo_fixed_div(jo_int2fixed(width * width / MEAN_SQUARE_DIVISOR), distance), jo_cos_angle(pitch));
    image->used = true;
    __jo_core_restore_interrupts(sr);
    if (current_margin > 0)
        set_3d_width(width + 2 * current_margin);
}

void                            jo_3d_smooth_camera_end(void)
{
    if (!in_image)
        return;
    in_image = false;
    if (current_margin == 0)
        return;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    jo_core_wait_for_slave();
#endif
    set_3d_width(jo_core_get_screen_width() - 2 * current_margin);
}

void                            jo_3d_smooth_camera_set_input(const jo_smooth_camera_input input)
{
    input_function = input;
}

void                            jo_3d_smooth_camera_set_background(const jo_smooth_camera_background background)
{
    background_function = background;
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
